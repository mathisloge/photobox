// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/AdminViewModel.hpp"
#include <QDate>
#include <QFileInfo>
#include <QVariantMap>
#include <algorithm>
#include <cstdint>
#include <functional>
#include <iterator>
#include <ranges>
#include <utility>
#include <Pbox/Logging/LogBuffer.hpp>

namespace Pbox::Ui
{
namespace
{
using namespace std::chrono_literals;

constexpr int kWrongPinsBeforeLock = 5;
constexpr auto kPinLock = 30s;

// Every PIN takes as long to compare, so the time it takes says nothing about its digits.
bool samePin(const std::string &typed, const std::string &expected)
{
    std::uint8_t difference = typed.size() == expected.size() ? 0 : 1;
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        const char typed_digit = i < typed.size() ? typed[i] : '\0';
        difference |= static_cast<std::uint8_t>(typed_digit ^ expected[i]);
    }
    return difference == 0;
}

SettingsProblem busyProblem()
{
    return {.file = {},
            .line = std::nullopt,
            .field = {},
            .message = "another change is still being applied, try again once it is done"};
}

SettingsProblem dateProblem()
{
    return {.file = {}, .line = std::nullopt, .field = "date", .message = "must be a date like 2026-11-14"};
}

// Qt also reads "2026/11/14" or a trailing letter as a date. Only the form shown is taken, so the
// field never rewrites what is being typed.
std::optional<QDate> strictDate(const QString &text)
{
    const auto parsed = QDate::fromString(text, Qt::ISODate);
    if (not parsed.isValid() or parsed.toString(Qt::ISODate) != text)
    {
        return std::nullopt;
    }
    return parsed;
}

std::chrono::year_month_day dateFrom(const QDate &date)
{
    return std::chrono::year{date.year()} / static_cast<unsigned>(date.month()) / static_cast<unsigned>(date.day());
}

QString dateText(const std::optional<std::chrono::year_month_day> &date)
{
    if (not date.has_value())
    {
        return {};
    }
    return QDate{static_cast<int>(date->year()),
                 static_cast<int>(static_cast<unsigned>(date->month())),
                 static_cast<int>(static_cast<unsigned>(date->day()))}
        .toString(Qt::ISODate);
}

BrokenFile brokenFile(bool replace)
{
    if (replace)
    {
        return BrokenFile::Replace;
    }
    return BrokenFile::Keep;
}
} // namespace

AdminViewModel::AdminViewModel(BoxController &controller,
                               Clock clock,
                               std::chrono::milliseconds idle_timeout,
                               QObject *parent)
    : QObject{parent}
    , controller_{controller}
    , clock_{std::move(clock)}
    , dispatcher_{this}
    , sessions_{this}
    , box_{controller, this}
    , camera_{controller.cameraSettings(), this}
    , status_{this}
{
    connect(&camera_, &CameraPageModel::applied, this, &AdminViewModel::setCameraValue);
    connect(&camera_, &CameraPageModel::writingChanged, this, &AdminViewModel::busyChanged);
    connect(this, &AdminViewModel::unlockedChanged, this, &AdminViewModel::updateCameraHold);
    updateCameraHold();
    // Editing a device page counts as a touch, like editing the event.
    connect(&box_, &AdminBoxModel::draftChanged, this, &AdminViewModel::touch);
    // Sessions name their buzzers, so they follow what the ESPHome page does to them.
    connect(box_.esphome(), &EspHomeModel::removed, &sessions_, &AdminSessionModel::dropTrigger);
    connect(box_.esphome(), &EspHomeModel::renamed, &sessions_, &AdminSessionModel::renameTrigger);
    lock_tick_.setInterval(1s);
    connect(&lock_tick_, &QTimer::timeout, this, [this] {
        if (lockedSeconds() == 0)
        {
            lock_tick_.stop();
        }
        Q_EMIT lockedSecondsChanged();
    });
    // The menu closes on its own after this, so a box left open does not stay open to guests.
    idle_.setSingleShot(true);
    idle_.setInterval(idle_timeout);
    connect(&idle_, &QTimer::timeout, this, &AdminViewModel::lock);
    // Late reports after this view model is gone are dropped by the dispatcher.
    controller_.setStatusObserver(
        [dispatcher = dispatcher_, this] { dispatcher.post([this] { status_.setRows(controller_.status()); }); });
    controller_.photobox().addObserver([dispatcher = dispatcher_, this](const GuestState &state) {
        dispatcher.post([this, paused = state.paused, health = state.camera_health] {
            setPaused(paused);
            followCamera(health);
        });
    });
    // Problems point at rows by their place, so moving or removing a session makes them wrong.
    const auto forget_session_problems = [this] {
        forgetProblemsWhere([](const SettingsProblem &problem) { return problem.field.starts_with("sessions["); });
    };
    connect(&sessions_, &QAbstractItemModel::rowsInserted, this, forget_session_problems);
    connect(&sessions_, &QAbstractItemModel::rowsRemoved, this, forget_session_problems);
    connect(&sessions_, &QAbstractItemModel::rowsMoved, this, forget_session_problems);
    // A session's buzzers are told apart by their place too, so a new pick makes their problems wrong.
    connect(&sessions_,
            &QAbstractItemModel::dataChanged,
            this,
            [this](const QModelIndex &, const QModelIndex &, const QList<int> &roles) {
                if (roles.contains(AdminSessionModel::TriggersRole))
                {
                    forgetProblemsWhere([](const SettingsProblem &problem) {
                        return problem.field.starts_with("sessions[") and problem.field.contains(".triggers[");
                    });
                }
            });
    // The same goes for the ESPHome rows.
    const auto forget_device_problems = [this] {
        forgetProblemsWhere([](const SettingsProblem &problem) { return problem.field.starts_with("esphome["); });
    };
    connect(box_.esphome(), &QAbstractItemModel::rowsInserted, this, forget_device_problems);
    connect(box_.esphome(), &QAbstractItemModel::rowsRemoved, this, forget_device_problems);
    const auto forget_target_problems = [this] {
        forgetProblemsWhere([](const SettingsProblem &problem) { return problem.field.starts_with("storage["); });
    };
    connect(box_.storage(), &QAbstractItemModel::rowsInserted, this, forget_target_problems);
    connect(box_.storage(), &QAbstractItemModel::rowsRemoved, this, forget_target_problems);
    status_.setRows(controller_.status());
    reload();
}

AdminViewModel::~AdminViewModel()
{
    controller_.setStatusObserver({});
    // The controller completes every change it still had once it shut down.
    stdexec::sync_wait(scope_.on_empty());
}

bool AdminViewModel::unlocked() const
{
    return unlocked_;
}

bool AdminViewModel::pinSet() const
{
    return saved_.menu_pin.has_value() and not saved_.menu_pin->empty();
}

bool AdminViewModel::repairNeeded() const
{
    return not saved_.menu_pin.has_value();
}

bool AdminViewModel::eventBroken() const
{
    return saved_.event_broken;
}

int AdminViewModel::lockedSeconds() const
{
    const auto left = locked_until_ - clock_();
    if (left <= std::chrono::steady_clock::duration::zero())
    {
        return 0;
    }
    return static_cast<int>(std::chrono::ceil<std::chrono::seconds>(left).count());
}

bool AdminViewModel::busy() const
{
    // A value on its way to the camera joins the draft when the camera answers, so nothing may take the draft before.
    return busy_ or camera_.writing();
}

bool AdminViewModel::waitingForGuests() const
{
    return busy_ and paused_;
}

bool AdminViewModel::boxBroken() const
{
    return saved_.box_broken;
}

QString AdminViewModel::eventName() const
{
    return QString::fromStdString(draft_.name);
}

void AdminViewModel::setEventName(const QString &name)
{
    touch();
    const auto wanted = name.toStdString();
    if (std::exchange(draft_.name, wanted) != wanted)
    {
        Q_EMIT draftChanged();
    }
}

QString AdminViewModel::eventDate() const
{
    // A half typed date stays in the field, so editing another field does not wipe it.
    if (date_problem_.has_value())
    {
        return typed_date_;
    }
    return dateText(draft_.date);
}

void AdminViewModel::setEventDate(const QString &date)
{
    touch();
    if (date.isEmpty())
    {
        draft_.date.reset();
    }
    else
    {
        const auto parsed = strictDate(date);
        // A half typed date keeps the last good one, the field says what is wrong, and nothing applies meanwhile.
        if (not parsed.has_value())
        {
            // eventDate() shows what was typed, so a new key changes it.
            if (std::exchange(typed_date_, date) != date)
            {
                Q_EMIT draftChanged();
            }
            // Each key would otherwise rebuild the same list.
            if (not std::exchange(date_problem_, dateProblem()).has_value())
            {
                problemsUpdated();
            }
            return;
        }
        draft_.date = dateFrom(*parsed);
    }
    if (std::exchange(date_problem_, std::nullopt).has_value())
    {
        problemsUpdated();
    }
    Q_EMIT draftChanged();
}

int AdminViewModel::countdown() const
{
    return static_cast<int>(draft_.countdown.count());
}

void AdminViewModel::setCountdown(int seconds)
{
    touch();
    if (std::exchange(draft_.countdown, std::chrono::seconds{seconds}) != std::chrono::seconds{seconds})
    {
        Q_EMIT draftChanged();
    }
}

int AdminViewModel::previewDuration() const
{
    return static_cast<int>(draft_.preview_duration.count());
}

void AdminViewModel::setPreviewDuration(int seconds)
{
    touch();
    if (std::exchange(draft_.preview_duration, std::chrono::seconds{seconds}) != std::chrono::seconds{seconds})
    {
        Q_EMIT draftChanged();
    }
}

int AdminViewModel::printConfirmDelay() const
{
    return static_cast<int>(draft_.print_confirm_delay.count());
}

void AdminViewModel::setPrintConfirmDelay(int seconds)
{
    touch();
    if (std::exchange(draft_.print_confirm_delay, std::chrono::seconds{seconds}) != std::chrono::seconds{seconds})
    {
        Q_EMIT draftChanged();
    }
}

AdminBoxModel *AdminViewModel::box()
{
    return &box_;
}

AdminSessionModel *AdminViewModel::sessions()
{
    return &sessions_;
}

QVariantList AdminViewModel::events() const
{
    QVariantList events;
    for (const auto &event : saved_.events)
    {
        events.append(QVariantMap{{QStringLiteral("id"), QString::fromStdString(event.id)},
                                  {QStringLiteral("name"), QString::fromStdString(event.name)},
                                  {QStringLiteral("date"), dateText(event.date)}});
    }
    return events;
}

QString AdminViewModel::currentEvent() const
{
    return QString::fromStdString(saved_.event_id);
}

DeviceStatusModel *AdminViewModel::status()
{
    return &status_;
}

QStringList AdminViewModel::logLines() const
{
    return log_lines_;
}

QVariantList AdminViewModel::problems() const
{
    return shown_problems_;
}

QVariantMap AdminViewModel::fieldProblems() const
{
    return field_problems_;
}

void AdminViewModel::problemsUpdated()
{
    // Built once per change, because every field of the pages reads them.
    QVariantList shown;
    QVariantMap by_field;
    for (const auto &problem : shownProblems())
    {
        const auto field = QString::fromStdString(problem.field);
        const auto message = QString::fromStdString(problem.message);
        shown.append(QVariantMap{{QStringLiteral("file"), QString::fromStdString(problem.file.generic_string())},
                                 {QStringLiteral("line"), problem.line.value_or(0)},
                                 {QStringLiteral("field"), field},
                                 {QStringLiteral("message"), message}});
        if (not field.isEmpty() and not by_field.contains(field))
        {
            by_field.insert(field, message);
        }
    }
    shown_problems_ = std::move(shown);
    field_problems_ = std::move(by_field);
    Q_EMIT problemsChanged();
}

bool AdminViewModel::unlock(const QString &pin)
{
    touch();
    if (lockedSeconds() > 0)
    {
        return false;
    }
    // A box.json that cannot be read gives no PIN to check against, so nothing opens the menu then.
    if (not saved_.menu_pin.has_value())
    {
        return false;
    }
    const auto &expected = *saved_.menu_pin;
    // A fresh box has no PIN yet, so the admin opens and asks for one.
    if (expected.empty() or samePin(pin.toStdString(), expected))
    {
        wrong_pins_ = 0;
        if (not std::exchange(unlocked_, true))
        {
            // The menu covers the guest screen, so no buzzer may start a session behind it.
            controller_.photobox().holdStarts(true);
            Q_EMIT unlockedChanged();
        }
        // Now the admin is in, so the idle lock starts counting.
        touch();
        return true;
    }
    if (++wrong_pins_ >= kWrongPinsBeforeLock)
    {
        wrong_pins_ = 0;
        locked_until_ = clock_() + kPinLock;
        lock_tick_.start();
        Q_EMIT lockedSecondsChanged();
    }
    return false;
}

void AdminViewModel::lock()
{
    idle_.stop();
    if (std::exchange(unlocked_, false))
    {
        // Guests come next, and they must not be photographed with a value that was only tried.
        camera_.restore(saved_.event.camera);
        draft_.camera = saved_.event.camera;
        controller_.photobox().holdStarts(false);
        Q_EMIT unlockedChanged();
    }
}

void AdminViewModel::apply(bool replace_broken)
{
    touch();
    // A date that does not parse would be saved as the old one, so nothing is applied while it stands.
    if (date_problem_.has_value())
    {
        return;
    }
    auto event = draft_;
    event.sessions = sessions_.sessions();
    const auto broken = brokenFile(replace_broken);
    // A broken box.json the admin allows to replace is written even without an edit.
    if (not box_.changed(saved_.box) and not(replace_broken and saved_.box_broken))
    {
        run(Change::Event, controller_.applyEvent(std::move(event), broken));
        return;
    }
    auto box = box_.draft();
    // The PIN has its own way in, so the box keeps the one it has.
    box.admin_pin = saved_.box.admin_pin;
    const bool event_changed = event != saved_.event;
    run(Change::BoxThenEvent,
        controller_.applyBox(std::move(box), broken) |
            stdexec::let_value([&controller = controller_, event = std::move(event), broken, event_changed](
                                   std::vector<SettingsProblem> problems) mutable -> ApplySender {
                // A refused box stops here, so the event is not applied on top of it. A saved box also reports
                // what is wrong with the saved event, which this new event may just be fixing.
                const bool refused = std::ranges::any_of(
                    problems, [](const SettingsProblem &problem) { return problem.file == kBoxFile; });
                if (refused or not event_changed)
                {
                    return stdexec::just(std::move(problems));
                }
                return controller.applyEvent(std::move(event), broken);
            }));
}

void AdminViewModel::discard()
{
    touch();
    // The camera's answer would bring the value back into the draft, so the page waits for it.
    if (camera_.writing())
    {
        return;
    }
    problems_.clear();
    // The camera took the values at once, so it needs them back as well.
    camera_.restore(saved_.event.camera);
    reload();
}

QString AdminViewModel::collageSession() const
{
    return collage_session_;
}

QString AdminViewModel::collagePreview() const
{
    return collage_preview_;
}

QString AdminViewModel::collageProblem() const
{
    return collage_problem_;
}

bool AdminViewModel::previewingCollage() const
{
    return previewing_collage_;
}

void AdminViewModel::setCollagePreviews(CollagePreviewProvider *previews)
{
    collage_previews_ = previews;
}

void AdminViewModel::setCollageAnswer(std::string session_id, QString preview, QString problem)
{
    collage_session_ = QString::fromStdString(session_id);
    collage_preview_ = std::move(preview);
    collage_problem_ = std::move(problem);
    Q_EMIT collageChanged();
}

void AdminViewModel::useTemplate(int row, const QString &relative_path)
{
    touch();
    if (not unlocked_ or row < 0 or row >= sessions_.rowCount())
    {
        return;
    }
    sessions_.setData(sessions_.index(row), relative_path, AdminSessionModel::TemplateRole);
    // What was shown is about the template before.
    ++collage_edits_;
    setCollageAnswer({}, {}, {});
    readSlotsOf(sessions_.sessions()[static_cast<std::size_t>(row)], ChooseSlots::All);
}

void AdminViewModel::readTemplateSlots(int row)
{
    if (not unlocked_ or row < 0 or row >= sessions_.rowCount())
    {
        return;
    }
    readSlotsOf(sessions_.sessions()[static_cast<std::size_t>(row)], ChooseSlots::KeepChosen);
}

void AdminViewModel::readSlotsOf(const SessionSettings &session, ChooseSlots choose)
{
    if (not session.collage.has_value())
    {
        return;
    }
    const auto file = session.collage->template_file;
    const auto session_id = session.id;
    const auto answered = [this, file, session_id](auto &&use) {
        // The admin may have moved the session or picked another template meanwhile.
        const int row = sessions_.rowOf(session_id);
        if (row < 0)
        {
            return;
        }
        const auto &collage = sessions_.sessions()[static_cast<std::size_t>(row)].collage;
        if (collage.has_value() and collage->template_file == file)
        {
            use(row);
        }
    };
    spawnOnGui(
        scope_,
        dispatcher_,
        controller_.templateSlots(file),
        [this, answered, session_id, choose](std::expected<std::vector<std::string>, std::string> slots) {
            answered([&](int row) {
                if (not slots.has_value())
                {
                    // The reason stays in English like every template problem, after a German sentence.
                    setCollageAnswer(session_id,
                                     {},
                                     tr("Die Collage-Vorlage kann nicht gelesen werden: %1")
                                         .arg(QString::fromStdString(slots.error())));
                    return;
                }
                if (choose == ChooseSlots::All)
                {
                    QStringList all;
                    for (const auto &slot : *slots)
                    {
                        all.append(QString::fromStdString(slot));
                    }
                    sessions_.setData(sessions_.index(row), all, AdminSessionModel::SlotsRole);
                }
                sessions_.setAvailableSlots(row, std::move(*slots));
            });
        },
        [this, answered, session_id](Ended ended) {
            if (ended == Ended::Failed)
            {
                answered([&](int) {
                    setCollageAnswer(session_id, {}, tr("Die Collage-Vorlage kann nicht gelesen werden"));
                });
            }
        });
}

void AdminViewModel::previewSession(int row)
{
    touch();
    if (not unlocked_ or previewing_collage_ or row < 0 or row >= sessions_.rowCount())
    {
        return;
    }
    const auto &session = sessions_.sessions()[static_cast<std::size_t>(row)];
    if (not session.collage.has_value())
    {
        return;
    }
    previewing_collage_ = true;
    Q_EMIT collageChanged();
    spawnOnGui(
        scope_,
        dispatcher_,
        controller_.previewCollage(*session.collage),
        [this, session_id = session.id, edits = collage_edits_](std::expected<EncodedImage, std::string> preview) {
            previewing_collage_ = false;
            if (edits != collage_edits_)
            {
                Q_EMIT collageChanged();
                return;
            }
            if (not preview.has_value())
            {
                setCollageAnswer(
                    session_id, {}, tr("Die Vorschau geht nicht: %1").arg(QString::fromStdString(preview.error())));
                return;
            }
            try
            {
                QString source;
                if (collage_previews_ != nullptr)
                {
                    collage_previews_->store(*preview);
                    source = collage_previews_->source();
                }
                setCollageAnswer(session_id, std::move(source), {});
            }
            catch (const std::exception &error)
            {
                setCollageAnswer(
                    session_id, {}, tr("Die Vorschau geht nicht: %1").arg(QString::fromUtf8(error.what())));
            }
        },
        [this, session_id = session.id, edits = collage_edits_](Ended ended) {
            previewing_collage_ = false;
            if (ended == Ended::Failed and edits == collage_edits_)
            {
                setCollageAnswer(session_id, {}, tr("Die Vorschau konnte nicht gemacht werden"));
            }
            else
            {
                Q_EMIT collageChanged();
            }
        });
}

CameraPageModel *AdminViewModel::camera()
{
    return &camera_;
}

void AdminViewModel::setCameraValue(const QString &id, const QString &value)
{
    touch();
    draft_.camera[id.toStdString()] = value.toStdString();
    Q_EMIT draftChanged();
}

void AdminViewModel::switchEvent(const QString &id, bool replace_broken)
{
    touch();
    run(Change::OtherEvent, controller_.switchEvent(id.toStdString(), brokenFile(replace_broken)));
}

void AdminViewModel::createEvent(const QString &name, const QString &date, bool replace_broken)
{
    touch();
    std::optional<std::chrono::year_month_day> day = std::nullopt;
    if (not date.isEmpty())
    {
        const auto parsed = strictDate(date);
        if (not parsed.has_value())
        {
            setProblems({dateProblem()});
            return;
        }
        day = dateFrom(*parsed);
    }
    run(Change::OtherEvent, controller_.createEvent(name.toStdString(), day, brokenFile(replace_broken)));
}

void AdminViewModel::setPin(const QString &pin, bool replace_broken)
{
    touch();
    auto box = saved_.box;
    box.admin_pin = pin.toStdString();
    run(Change::Box, controller_.applyBox(std::move(box), brokenFile(replace_broken)));
}

void AdminViewModel::importFile(const QUrl &file, int place)
{
    touch();
    if (not unlocked_)
    {
        Q_EMIT importFailed(tr("Das Menü ist gesperrt"));
        return;
    }
    // The pick buttons are off while a copy runs, so nobody waits for an answer to this.
    if (importing_)
    {
        return;
    }
    if (place != 0 and place != 1)
    {
        Q_EMIT importFailed(tr("Für diese Datei gibt es keinen Platz"));
        return;
    }
    if (not file.isLocalFile())
    {
        Q_EMIT importFailed(tr("Die Datei liegt nicht auf dieser Box"));
        return;
    }
    const auto where = place == 1 ? ImportPlace::Certificates : ImportPlace::Templates;
    setImporting(true);
    spawnOnGui(
        scope_,
        dispatcher_,
        controller_.importFile(file.toLocalFile().toStdString(), where),
        [this, place](std::expected<std::filesystem::path, std::string> copied) {
            setImporting(false);
            if (copied)
            {
                Q_EMIT imported(QString::fromStdString(copied->generic_string()), place);
                return;
            }
            // The system's reason stays in English, after a German sentence that says what failed.
            Q_EMIT importFailed(
                tr("Die Datei konnte nicht kopiert werden: %1").arg(QString::fromStdString(copied.error())));
        },
        [this](Ended ended) {
            setImporting(false);
            // A stop only comes while the box shuts down, and then no page waits for the copy.
            if (ended == Ended::Failed)
            {
                Q_EMIT importFailed(tr("Die Datei konnte nicht kopiert werden"));
            }
        });
}

bool AdminViewModel::importing() const
{
    return importing_;
}

void AdminViewModel::setImporting(bool importing)
{
    if (std::exchange(importing_, importing) != importing)
    {
        Q_EMIT importingChanged();
    }
}

QUrl AdminViewModel::stickFolder() const
{
    // Raspberry Pi OS mounts sticks under /media/<user>, udisks on other systems under /run/media/<user>.
    const auto user = qEnvironmentVariable("USER");
    for (const auto &candidate : {QStringLiteral("/media/%1").arg(user), QStringLiteral("/run/media/%1").arg(user)})
    {
        if (not user.isEmpty() and QFileInfo{candidate}.isDir())
        {
            return QUrl::fromLocalFile(candidate);
        }
    }
    return QUrl::fromLocalFile(QStringLiteral("/media"));
}

void AdminViewModel::refreshLog()
{
    // The waiting photos change without a report, so their rows are read again with the log.
    status_.setRows(controller_.status());
    QStringList lines;
    for (const auto &line : recentLogLines())
    {
        lines.append(QString::fromStdString(line));
    }
    if (lines != log_lines_)
    {
        log_lines_ = std::move(lines);
        Q_EMIT logLinesChanged();
    }
}

QString AdminViewModel::problemFor(const QString &field) const
{
    // The map holds each field's first problem, built once per change.
    return field_problems_.value(field).toString();
}

void AdminViewModel::touch()
{
    if (unlocked_)
    {
        idle_.start();
    }
}

void AdminViewModel::forgetProblemsWhere(const std::function<bool(const SettingsProblem &)> &wrong)
{
    if (std::erase_if(saved_.problems, wrong) + std::erase_if(problems_, wrong) > 0)
    {
        problemsUpdated();
    }
}

void AdminViewModel::reload(BoxDraft box_draft)
{
    // What the camera was given until now is saved or taken back.
    camera_.forgetChanges();
    // An answer about a collage as it was edited says nothing about the one just saved.
    ++collage_edits_;
    setCollageAnswer({}, {}, {});
    // The snapshot brings the saved files' own problems, so they show next to their fields from the first look on.
    saved_ = controller_.snapshot();
    draft_ = saved_.event;
    sessions_.setSessions(saved_.event.sessions);
    // The sessions model holds the edited list, so the draft keeps none that could be read by mistake.
    draft_.sessions.clear();
    if (box_draft == BoxDraft::Reset)
    {
        box_.reset(saved_.box);
    }
    else
    {
        box_.adoptSavedEvent(saved_.box);
    }
    // The date field shows the saved date again, so its old mistake is gone.
    date_problem_.reset();
    Q_EMIT settingsChanged();
    Q_EMIT draftChanged();
    problemsUpdated();
}

std::vector<SettingsProblem> AdminViewModel::shownProblems() const
{
    // A date that does not parse comes first, because it is what the date field shows.
    // A mistake in the saved files stays until it is fixed, and the last change adds its own.
    std::vector<SettingsProblem> shown;
    if (date_problem_.has_value())
    {
        shown.push_back(*date_problem_);
    }
    for (const auto &problem : std::views::concat(saved_.problems, problems_))
    {
        if (not std::ranges::contains(shown, problem))
        {
            shown.push_back(problem);
        }
    }
    return shown;
}

void AdminViewModel::run(Change change, ApplySender sender)
{
    // A page left open after the lock, such as the new PIN, must not change anything.
    if (not unlocked_)
    {
        return;
    }
    // One change at a time, so a second one never clears the first one's busy state.
    // A value still on its way to the camera would be missing from what this change saves.
    if (busy())
    {
        // The note joins what is shown, which the running change replaces once it is done.
        auto shown = problems_;
        if (not std::ranges::contains(shown, busyProblem()))
        {
            shown.push_back(busyProblem());
        }
        setProblems(std::move(shown));
        return;
    }
    setBusy(true);
    spawnOnGui(
        scope_,
        dispatcher_,
        std::move(sender),
        [this, change](std::vector<SettingsProblem> problems) { finished(change, std::move(problems)); },
        [this, change](Ended ended) {
            // A stop only comes while the box shuts down, so there is nothing left to show.
            if (ended == Ended::Stopped)
            {
                setBusy(false);
                return;
            }
            finished(change,
                     {{.file = {}, .line = std::nullopt, .field = {}, .message = "the change failed, see the log"}});
        });
}

void AdminViewModel::finished(Change change, std::vector<SettingsProblem> problems)
{
    setBusy(false);
    const auto snapshot = controller_.snapshot();
    // Saved means the files changed. Problems without a change keep the edits for fixing.
    // A broken file replaced with the same values changes only its flags, and the banner must still go.
    const bool saved = snapshot.event != saved_.event or snapshot.box != saved_.box or
                       snapshot.event_id != saved_.event_id or snapshot.box_broken != saved_.box_broken or
                       snapshot.event_broken != saved_.event_broken or snapshot.menu_pin != saved_.menu_pin;
    // Taken before the reload, so the problems are built once for the whole change.
    const bool problems_changed = problems != problems_;
    problems_ = std::move(problems);
    // A box that was saved with an event that was refused keeps the event's edits, so they can be fixed.
    const bool event_saved = snapshot.event != saved_.event or snapshot.event_id != saved_.event_id or
                             snapshot.event_broken != saved_.event_broken;
    const bool keeps_event_draft = change == Change::Box or (change == Change::BoxThenEvent and not event_saved);
    if (saved and not keeps_event_draft)
    {
        // Another event may not name what the admin only tried on the camera, so it would stay there for good.
        if (change == Change::OtherEvent)
        {
            camera_.restore(snapshot.event.camera);
        }
        // The box does not belong to an event, so what was typed for it stays when the event changes.
        const bool keeps_box_draft = change == Change::OtherEvent and box_.changed(saved_.box);
        reload(keeps_box_draft ? BoxDraft::Keep : BoxDraft::Reset);
    }
    else if (saved)
    {
        // Only the box layer changed, so the event's unsaved edits stay. So do the event's problems as they
        // were, because a row problem dropped after a move would otherwise come back at the wrong row.
        const auto box_file = [](const SettingsProblem &problem) { return problem.file == kBoxFile; };
        auto event_problems = std::move(saved_.problems);
        std::erase_if(event_problems, box_file);
        // A broken box.json that was replaced holds only defaults now, so the device pages start from them.
        const bool replaced = saved_.box_broken and not snapshot.box_broken;
        saved_ = snapshot;
        // The box draft was saved as a whole then, so it starts from the saved box again.
        if (replaced or change == Change::BoxThenEvent)
        {
            box_.reset(saved_.box);
        }
        else
        {
            box_.adoptSavedPin(saved_.box.admin_pin);
        }
        std::erase_if(saved_.problems, std::not_fn(box_file));
        std::ranges::move(event_problems, std::back_inserter(saved_.problems));
        Q_EMIT settingsChanged();
        problemsUpdated();
    }
    else if (problems_changed)
    {
        problemsUpdated();
    }
}

void AdminViewModel::setProblems(std::vector<SettingsProblem> problems)
{
    if (problems != problems_)
    {
        problems_ = std::move(problems);
        problemsUpdated();
    }
}

void AdminViewModel::setBusy(bool busy)
{
    if (std::exchange(busy_, busy) != busy)
    {
        updateCameraHold();
        Q_EMIT busyChanged();
        Q_EMIT waitingForGuestsChanged();
    }
}

void AdminViewModel::followCamera(DeviceHealth health)
{
    // Only the open menu shows the settings, and asking a camera during a session would take its time from the guests.
    if (std::exchange(camera_health_, health) != health and unlocked_)
    {
        camera_.refresh();
    }
}

void AdminViewModel::updateCameraHold()
{
    camera_.setHeld(busy_ or not unlocked_);
}

void AdminViewModel::setPaused(bool paused)
{
    if (std::exchange(paused_, paused) != paused)
    {
        Q_EMIT waitingForGuestsChanged();
    }
}
} // namespace Pbox::Ui
