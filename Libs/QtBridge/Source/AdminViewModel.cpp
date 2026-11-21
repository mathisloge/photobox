// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/AdminViewModel.hpp"
#include <QDate>
#include <QFileInfo>
#include <QVariantMap>
#include <algorithm>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <Pbox/Logging/LogBuffer.hpp>
#include <Pbox/Logging/Logger.hpp>
#include <boost/scope/scope_exit.hpp>
#include "ProblemMaps.hpp"
#include "WarningText.hpp"

DEFINE_LOGGER(admin);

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

// A problem in box.json means the box was not saved.
bool refused(const std::vector<SettingsProblem> &problems)
{
    return std::ranges::any_of(problems, [](const SettingsProblem &problem) { return problem.file == kBoxFile; });
}

SettingsProblem busyProblem()
{
    return {.file = {},
            .line = std::nullopt,
            .field = {},
            .message = "another change is still being applied, try again once it is done"};
}

ImportPlace importPlaceFrom(int place)
{
    switch (place)
    {
    case 1:
        return ImportPlace::Certificates;
    case 2:
        return ImportPlace::Fonts;
    default:
        return ImportPlace::Templates;
    }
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
    : SectionHost{parent}
    , controller_{controller}
    , clock_{std::move(clock)}
    , dispatcher_{this}
    , event_{*this, this}    // Its sections only connect to this host while it is built, as the box's do.
    , sessions_{*this, this} // Its sections only connect to this host while it is built.
    , box_{controller.adminRequests(), controller.deviceStatus(), *this, this}
    // Its section only connects to this host while it is built.
    , camera_{controller.cameraSettings(), event_, *this, this}
    , collage_{controller.adminRequests(), sessions_, this}
    , status_{this}
{
    connect(&camera_, &CameraPageModel::writingChanged, this, &AdminViewModel::busyChanged);
    connect(this, &AdminViewModel::unlockedChanged, this, &AdminViewModel::updateCameraHold);
    updateCameraHold();
    connect(&collage_, &CollageEditorModel::touched, this, &AdminViewModel::touch);
    // What the collage editor said about the sessions is over once a section read them again, and so is a preview
    // on its way.
    connect(&sessions_, &AdminSessionModel::reloaded, &collage_, &CollageEditorModel::forgetAnswers);
    connect(this, &AdminViewModel::unlockedChanged, &collage_, [this] { collage_.setLocked(not unlocked_); });
    collage_.setLocked(not unlocked_);
    // Editing a device page counts as a touch, like editing the event.
    connect(&box_, &AdminBoxModel::draftChanged, this, &AdminViewModel::touch);
    connect(&event_, &AdminEventModel::touched, this, &AdminViewModel::touch);
    connect(&event_, &AdminEventModel::dateProblemChanged, this, &AdminViewModel::problemsUpdated);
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
    controller_.deviceStatus().setObserver([dispatcher = dispatcher_, this] {
        dispatcher.post([this] { status_.setRows(controller_.deviceStatus().rows()); });
    });
    controller_.photobox().addObserver([dispatcher = dispatcher_, this](const GuestState &state) {
        dispatcher.post([this, paused = state.paused, health = state.camera_health, warnings = state.warnings] {
            setPaused(paused);
            followCamera(health);
            followWarnings(warnings);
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
    status_.setRows(controller_.deviceStatus().rows());
    reload();
}

AdminViewModel::~AdminViewModel()
{
    // The camera page ends its open writes while it goes away, after the members declared after it are gone.
    // Its last signals must not reach this half-destroyed object as busyChanged.
    // Nor may they reach its section, which reads this host.
    QObject::disconnect(&camera_, &CameraPageModel::writingChanged, this, &AdminViewModel::busyChanged);
    QObject::disconnect(&camera_, nullptr, camera_.section(), nullptr);
    controller_.deviceStatus().setObserver({});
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

AdminEventModel *AdminViewModel::eventFields()
{
    return &event_;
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
                                  {QStringLiteral("date"), AdminEventModel::dateText(event.date)}});
    }
    return events;
}

QString AdminViewModel::currentEvent() const
{
    return QString::fromStdString(saved_.event_id);
}

QString AdminViewModel::eventName() const
{
    return QString::fromStdString(saved_.event.name);
}

bool AdminViewModel::replaceBroken() const
{
    return replace_broken_;
}

void AdminViewModel::setReplaceBroken(bool replace)
{
    if (std::exchange(replace_broken_, replace) != replace)
    {
        LOG_TRACE_L1(logger_admin(), "Replacing a broken file on the next save is now {}", replace);
        Q_EMIT replaceBrokenChanged();
    }
}

DeviceStatusModel *AdminViewModel::status()
{
    return &status_;
}

QVariantList AdminViewModel::guestWarnings() const
{
    return guest_warnings_;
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
    auto maps = problemMaps(shownProblems());
    shown_problems_ = std::move(maps.shown);
    field_problems_ = std::move(maps.by_field);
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
    // Nobody is there to ask, so the open page's edits go, and a save that still runs leaves the page for nowhere.
    leaving_ = nullptr;
    if (open_section_ != nullptr)
    {
        open_section_->discard();
    }
    // The next person starts without what the last one's change left.
    setProblems({});
    clearNewEventProblems();
    // The discard counts as a touch, so the timer stops after it.
    idle_.stop();
    // The next person decides again whether a broken file may go.
    setReplaceBroken(false);
    if (std::exchange(unlocked_, false))
    {
        // Guests come next, and they must not be photographed with a value that was only tried.
        camera_.restore(saved_.event.camera);
        event_.setCameraValues(saved_.event.camera);
        controller_.photobox().holdStarts(false);
        Q_EMIT unlockedChanged();
    }
}

void AdminViewModel::apply(bool replace_broken)
{
    touch();
    // A date that does not parse would be saved as the old one, so nothing is applied while it stands.
    if (event_.dateProblem().has_value())
    {
        return;
    }
    auto event = event_.draft();
    event.sessions = sessions_.sessions();
    const auto broken = brokenFile(replace_broken);
    // A broken box.json the admin allows to replace is written even without an edit.
    if (not box_.changed(saved_.box) and not(replace_broken and saved_.box_broken))
    {
        run(Change::Event, applied(controller_.applyEvent(std::move(event), broken)));
        return;
    }
    auto box = box_.draft();
    // The PIN has its own way in, so the box keeps the one it has.
    box.admin_pin = saved_.box.admin_pin;
    // A broken event the admin allows to replace is written even without an edit.
    const bool event_changed = event != saved_.event or (replace_broken and saved_.event_broken);
    run(Change::BoxThenEvent,
        applyBoxThenEvent(std::move(box), event_changed ? std::optional{std::move(event)} : std::nullopt, broken));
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

CollageEditorModel *AdminViewModel::collage()
{
    return &collage_;
}

CameraPageModel *AdminViewModel::camera()
{
    return &camera_;
}

void AdminViewModel::switchEvent(const QString &id, bool replace_broken)
{
    touch();
    run(Change::OtherEvent, applied(controller_.switchEvent(id.toStdString(), brokenFile(replace_broken))));
}

void AdminViewModel::createEvent(const QString &name, const QString &date, bool replace_broken)
{
    touch();
    // Each try starts clean, so a field that was fixed loses its old mistake.
    clearNewEventProblems();
    std::optional<std::chrono::year_month_day> day = std::nullopt;
    if (not date.isEmpty())
    {
        day = AdminEventModel::parseDate(date);
        // It belongs to the new event's field, so the running event's date shows nothing.
        if (not day.has_value())
        {
            LOG_TRACE_L1(logger_admin(), "The new event's date does not parse, so no event is created");
            setNewEventProblem(QString::fromStdString(AdminEventModel::wrongDate().message));
            return;
        }
    }
    run(Change::OtherEvent, created(controller_.createEvent(name.toStdString(), day, brokenFile(replace_broken))));
}

void AdminViewModel::setPin(const QString &pin, bool replace_broken)
{
    touch();
    auto box = saved_.box;
    box.admin_pin = pin.toStdString();
    run(Change::Box, applied(controller_.applyBox(std::move(box), brokenFile(replace_broken))));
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
    if (place < 0 or place > 2)
    {
        Q_EMIT importFailed(tr("Für diese Datei gibt es keinen Platz"));
        return;
    }
    if (not file.isLocalFile())
    {
        Q_EMIT importFailed(tr("Die Datei liegt nicht auf dieser Box"));
        return;
    }
    const auto where = importPlaceFrom(place);
    setImporting(true);
    tasks_.run(copyFile(file.toLocalFile().toStdString(), where, place));
}

GuiTask<void> AdminViewModel::copyFile(std::filesystem::path source, ImportPlace place, int shown_place)
{
    // Empty when the request failed. Otherwise where the copy went, or why it could not be made.
    std::optional<std::expected<std::filesystem::path, std::string>> copied;
    {
        // The pick buttons come back once the copy is answered, also when the box shut down first.
        const boost::scope::scope_exit answered{[this] { setImporting(false); }};
        try
        {
            copied = co_await tasks_.answer(controller_.adminRequests().importFile(std::move(source), place));
        }
        catch (...)
        {
            // A failure leaves the answer empty.
        }
    }
    if (not copied.has_value())
    {
        Q_EMIT importFailed(tr("Die Datei konnte nicht kopiert werden"));
        co_return;
    }
    auto &copy = *copied;
    if (not copy.has_value())
    {
        // The system's reason stays in English, after a German sentence that says what failed.
        Q_EMIT importFailed(tr("Die Datei konnte nicht kopiert werden: %1").arg(QString::fromStdString(copy.error())));
        co_return;
    }
    Q_EMIT imported(QString::fromStdString(copy->generic_string()), shown_place);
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

void AdminViewModel::refreshStatus()
{
    status_.setRows(controller_.deviceStatus().rows());
}

void AdminViewModel::refreshLog()
{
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

AdminSection *AdminViewModel::openSection() const
{
    return open_section_;
}

void AdminViewModel::setOpenSection(AdminSection *section)
{
    if (open_section_ == section)
    {
        return;
    }
    LOG_TRACE_L1(logger_admin(),
                 "The open section is now {}",
                 section != nullptr ? section->label().toStdString() : std::string{"none"});
    open_section_ = section;
    // A leave that waited belonged to the page before.
    leaving_ = nullptr;
    Q_EMIT openSectionChanged();
}

QString AdminViewModel::newEventProblem() const
{
    return new_event_problem_;
}

QString AdminViewModel::newEventNameProblem() const
{
    return new_event_name_problem_;
}

void AdminViewModel::setNewEventProblem(QString problem)
{
    if (new_event_problem_ != problem)
    {
        new_event_problem_ = std::move(problem);
        Q_EMIT newEventProblemChanged();
    }
}

void AdminViewModel::setNewEventNameProblem(QString problem)
{
    if (new_event_name_problem_ != problem)
    {
        new_event_name_problem_ = std::move(problem);
        Q_EMIT newEventProblemChanged();
    }
}

void AdminViewModel::clearNewEventProblems()
{
    setNewEventProblem({});
    setNewEventNameProblem({});
}

bool AdminViewModel::requestLeave()
{
    touch();
    // Its own save ends by reading the saved part again, so the page has nothing to lose while it runs.
    const bool free = open_section_ == nullptr or not open_section_->changed() or open_section_->saving();
    LOG_TRACE_L1(logger_admin(),
                 "Leaving {} {}",
                 open_section_ != nullptr ? open_section_->label().toStdString() : std::string{"a page"},
                 free ? "goes at once" : "asks first");
    if (free)
    {
        leaving_ = nullptr;
    }
    return free;
}

void AdminViewModel::answerLeave(int answer)
{
    touch();
    LOG_TRACE_L1(logger_admin(), "The admin answered {} to leaving the page", answer);
    leaving_ = nullptr;
    if (answer != 1 and answer != 2)
    {
        return;
    }
    // Without a section nothing holds edits, so the way is open.
    if (open_section_ == nullptr)
    {
        Q_EMIT leaveAllowed();
        return;
    }
    AdminSection &section = *open_section_;
    if (answer == 1)
    {
        // A discard waits for the running change, so the edits would stay behind.
        if (section.busy())
        {
            return;
        }
        section.discard();
        Q_EMIT leaveAllowed();
        return;
    }
    // Set before the save starts, so its end finds it however soon it comes.
    leaving_ = &section;
    section.apply();
    if (section.saving() or leaving_ != &section)
    {
        return;
    }
    leaving_ = nullptr;
    // Nothing was left to save. A refusal or a blocker keeps the admin on the page, next to its problems.
    if (not section.changed())
    {
        Q_EMIT leaveAllowed();
    }
}

const SettingsSnapshot &AdminViewModel::saved() const
{
    return saved_;
}

bool AdminViewModel::replaces(SettingsFile file) const
{
    const bool broken = file == SettingsFile::Box ? saved_.box_broken : saved_.event_broken;
    return replace_broken_ and broken;
}

void AdminViewModel::saveBox(AdminSection &section, BoxSettings box)
{
    touch();
    // The PIN has its own way in, so the box keeps the one it has.
    box.admin_pin = saved_.box.admin_pin;
    runSave(section, applied(controller_.applyBox(std::move(box), brokenFile(replace_broken_))));
}

void AdminViewModel::saveEvent(AdminSection &section, EventSettings event)
{
    touch();
    runSave(section, applied(controller_.applyEvent(std::move(event), brokenFile(replace_broken_))));
}

void AdminViewModel::reloadFileProblems()
{
    saved_.problems = controller_.snapshot().problems;
    problemsUpdated();
}

void AdminViewModel::runSave(AdminSection &section, GuiTask<std::vector<SettingsProblem>> change_flow)
{
    // A page left open after the lock must not change anything.
    if (not unlocked_)
    {
        return;
    }
    // One change at a time, and a value still on its way to the camera would be missing from what is saved.
    if (busy())
    {
        section.saveFinished({busyProblem()}, false);
        return;
    }
    // The menu's last change is over, and the section shows its own save's problems.
    if (not problems_.empty())
    {
        problems_.clear();
        problemsUpdated();
    }
    section.setSaving(true);
    setBusy(true);
    tasks_.run(finishSave(&section, std::move(change_flow)));
}

GuiTask<void> AdminViewModel::finishSave(QPointer<AdminSection> section,
                                         GuiTask<std::vector<SettingsProblem>> change_flow)
{
    // The section stops saving also when the box shut down first and this flow ends early.
    const boost::scope::scope_exit stopped_saving{[section] {
        if (section != nullptr)
        {
            section->setSaving(false);
        }
    }};
    std::optional<std::vector<SettingsProblem>> problems;
    {
        // Not busy any more once the save is answered, also when the box shut down first.
        const boost::scope::scope_exit answered{[this] { setBusy(false); }};
        try
        {
            problems = co_await std::move(change_flow);
        }
        catch (...)
        {
            // A failure leaves the answer empty.
        }
    }
    if (not problems.has_value())
    {
        problems = std::vector<SettingsProblem>{
            {.file = {}, .line = std::nullopt, .field = {}, .message = "the change failed, see the log"}};
    }
    const auto snapshot = controller_.snapshot();
    // Saved means the files changed. A broken file replaced with the same values changes only its flags.
    const bool saved = snapshot.event != saved_.event or snapshot.box != saved_.box or
                       snapshot.event_id != saved_.event_id or snapshot.box_broken != saved_.box_broken or
                       snapshot.event_broken != saved_.event_broken or snapshot.menu_pin != saved_.menu_pin;
    const bool box_saved = snapshot.box != saved_.box;
    if (saved)
    {
        // The other file's problems stay as they were, because a row problem dropped after a move would otherwise
        // come back at the wrong row.
        const bool box_file_saved = section == nullptr or section->file() == SettingsFile::Box;
        const auto of_saved_file = [box_file_saved](const SettingsProblem &problem) {
            return (problem.file == kBoxFile) == box_file_saved;
        };
        auto kept = std::move(saved_.problems);
        std::erase_if(kept, of_saved_file);
        saved_ = snapshot;
        std::erase_if(saved_.problems, std::not_fn(of_saved_file));
        std::ranges::move(kept, std::back_inserter(saved_.problems));
    }
    if (section != nullptr)
    {
        section->setSaving(false);
        section->saveFinished(std::move(*problems), saved);
    }
    if (saved)
    {
        Q_EMIT settingsChanged();
        problemsUpdated();
    }
    // Whether the camera can keep photos follows the box setting, so the page's note is read again.
    if (box_saved)
    {
        camera_.refresh();
    }
    // Last, so the next page sees the saved state.
    if (section != nullptr and leaving_ == section)
    {
        leaving_ = nullptr;
        if (saved and not section->changed())
        {
            Q_EMIT leaveAllowed();
        }
    }
}

void AdminViewModel::forgetProblemsWhere(const std::function<bool(const SettingsProblem &)> &wrong)
{
    // The open page's last save names rows the same way.
    if (open_section_ != nullptr)
    {
        open_section_->forgetProblemsWhere(wrong);
    }
    if (std::erase_if(saved_.problems, wrong) + std::erase_if(problems_, wrong) > 0)
    {
        problemsUpdated();
    }
}

void AdminViewModel::reload(BoxDraft box_draft)
{
    // What the camera was given until now is saved or taken back.
    camera_.forgetChanges();
    collage_.forgetAnswers();
    // The snapshot brings the saved files' own problems, so they show next to their fields from the first look on.
    const auto running = saved_.event_id;
    saved_ = controller_.snapshot();
    // Another event runs now, so the last try at a new one is over.
    if (saved_.event_id != running)
    {
        clearNewEventProblems();
    }
    event_.reset(saved_.event);
    sessions_.setSessions(saved_.event.sessions);
    if (box_draft == BoxDraft::Reset)
    {
        box_.reset(saved_.box);
    }
    else
    {
        box_.adoptSavedEvent(saved_.box);
    }
    Q_EMIT settingsChanged();
    problemsUpdated();
}

std::vector<SettingsProblem> AdminViewModel::shownProblems() const
{
    // A date that does not parse comes first, because it is what the date field shows.
    // A mistake in the saved files stays until it is fixed, and the last change adds its own.
    std::vector<SettingsProblem> shown;
    if (event_.dateProblem().has_value())
    {
        shown.push_back(*event_.dateProblem());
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

void AdminViewModel::run(Change change, GuiTask<std::vector<SettingsProblem>> change_flow)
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
    tasks_.run(finish(change, std::move(change_flow)));
}

GuiTask<void> AdminViewModel::finish(Change change, GuiTask<std::vector<SettingsProblem>> change_flow)
{
    std::optional<std::vector<SettingsProblem>> problems;
    {
        // Not busy any more once the change is answered, also when the box shut down first.
        const boost::scope::scope_exit answered{[this] { setBusy(false); }};
        try
        {
            problems = co_await std::move(change_flow);
        }
        catch (...)
        {
            // A failure leaves the answer empty.
        }
    }
    if (not problems.has_value())
    {
        problems = std::vector<SettingsProblem>{
            {.file = {}, .line = std::nullopt, .field = {}, .message = "the change failed, see the log"}};
    }
    finished(change, std::move(*problems));
}

GuiTask<std::vector<SettingsProblem>> AdminViewModel::applied(ApplySender sender)
{
    co_return co_await tasks_.answer(std::move(sender));
}

GuiTask<std::vector<SettingsProblem>> AdminViewModel::created(ApplySender sender)
{
    auto problems = co_await tasks_.answer(std::move(sender));
    // The store checks the new name and date, which belong to the list's fields, not the running event's.
    auto name = takeFieldProblem(problems, "name");
    auto date = takeFieldProblem(problems, "date");
    LOG_TRACE_L1(logger_admin(),
                 "Creating an event ended with {} problems, the name refused {}, the date refused {}",
                 problems.size(),
                 not name.isEmpty(),
                 not date.isEmpty());
    setNewEventNameProblem(std::move(name));
    if (not date.isEmpty())
    {
        setNewEventProblem(std::move(date));
    }
    co_return problems;
}

GuiTask<std::vector<SettingsProblem>> AdminViewModel::applyBoxThenEvent(BoxSettings box,
                                                                        std::optional<EventSettings> event,
                                                                        BrokenFile broken)
{
    auto problems = co_await tasks_.answer(controller_.applyBox(std::move(box), broken));
    // A refused box stops here, so the event is not applied on top of it. A saved box also reports what is wrong
    // with the saved event, which this new event may just be fixing.
    if (refused(problems) or not event.has_value())
    {
        co_return problems;
    }
    co_return co_await tasks_.answer(controller_.applyEvent(std::move(*event), broken));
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
    const bool box_saved = snapshot.box != saved_.box;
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
    // Whether the camera can keep photos follows the box setting, so the page's note is read again.
    if (box_saved)
    {
        camera_.refresh();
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

void AdminViewModel::followWarnings(const std::vector<GuestWarning> &warnings)
{
    QVariantList shown;
    std::string named;
    for (const auto &warning : warnings)
    {
        shown.append(QVariantMap{
            {QStringLiteral("id"), QString::fromStdString(warning.id)},
            {QStringLiteral("text"), warningText(warning)},
            {QStringLiteral("hint"), warning.staff_hint.has_value() ? warningText(*warning.staff_hint) : QString{}}});
        named += named.empty() ? warning.id : ", " + warning.id;
    }
    if (shown == guest_warnings_)
    {
        return;
    }
    guest_warnings_ = std::move(shown);
    LOG_TRACE_L1(logger_admin(), "The guests now see [{}]", named);
    Q_EMIT guestWarningsChanged();
}

void AdminViewModel::setPaused(bool paused)
{
    if (std::exchange(paused_, paused) != paused)
    {
        Q_EMIT waitingForGuestsChanged();
    }
}
} // namespace Pbox::Ui
