// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/CollageEditorModel.hpp"
#include <QStringList>
#include <exception>
#include <filesystem>
#include <utility>

namespace Pbox::Ui
{
CollageEditorModel::CollageEditorModel(BoxController &controller, AdminSessionModel &sessions, QObject *parent)
    : QObject{parent}
    , controller_{controller}
    , sessions_{sessions}
    , dispatcher_{this}
{}

CollageEditorModel::~CollageEditorModel()
{
    // The controller completes everything it still had once it shut down.
    stdexec::sync_wait(scope_.on_empty());
}

void CollageEditorModel::setLocked(bool locked)
{
    locked_ = locked;
}

void CollageEditorModel::forgetAnswers()
{
    ++edits_;
    setAnswer({}, {}, {});
}

QString CollageEditorModel::session() const
{
    return session_id_;
}

QString CollageEditorModel::preview() const
{
    return preview_;
}

QString CollageEditorModel::problem() const
{
    return problem_;
}

bool CollageEditorModel::previewing() const
{
    return previewing_;
}

void CollageEditorModel::setPreviews(CollagePreviewProvider *previews)
{
    previews_ = previews;
}

void CollageEditorModel::setAnswer(std::string session_id, QString preview, QString problem)
{
    session_id_ = QString::fromStdString(session_id);
    preview_ = std::move(preview);
    problem_ = std::move(problem);
    Q_EMIT changed();
}

void CollageEditorModel::useTemplate(int row, const QString &relative_path)
{
    Q_EMIT touched();
    if (locked_ or row < 0 or row >= sessions_.rowCount())
    {
        return;
    }
    sessions_.setData(sessions_.index(row), relative_path, AdminSessionModel::TemplateRole);
    // What was shown is about the template before.
    ++edits_;
    setAnswer({}, {}, {});
    readSlotsOf(sessions_.sessions()[static_cast<std::size_t>(row)], ChooseSlots::All);
}

void CollageEditorModel::readTemplateSlots(int row)
{
    if (locked_ or row < 0 or row >= sessions_.rowCount())
    {
        return;
    }
    readSlotsOf(sessions_.sessions()[static_cast<std::size_t>(row)], ChooseSlots::KeepChosen);
}

void CollageEditorModel::readSlotsOf(const SessionSettings &session, ChooseSlots choose)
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
                    setAnswer(session_id,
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
                answered([&](int) { setAnswer(session_id, {}, tr("Die Collage-Vorlage kann nicht gelesen werden")); });
            }
        });
}

void CollageEditorModel::previewSession(int row)
{
    Q_EMIT touched();
    if (locked_ or previewing_ or row < 0 or row >= sessions_.rowCount())
    {
        return;
    }
    const auto &session = sessions_.sessions()[static_cast<std::size_t>(row)];
    if (not session.collage.has_value())
    {
        return;
    }
    previewing_ = true;
    Q_EMIT changed();
    spawnOnGui(
        scope_,
        dispatcher_,
        controller_.previewCollage(*session.collage),
        [this, session_id = session.id, edits = edits_](std::expected<EncodedImage, std::string> answer) {
            previewing_ = false;
            if (edits != edits_)
            {
                Q_EMIT changed();
                return;
            }
            if (not answer.has_value())
            {
                setAnswer(
                    session_id, {}, tr("Die Vorschau geht nicht: %1").arg(QString::fromStdString(answer.error())));
                return;
            }
            try
            {
                QString source;
                if (previews_ != nullptr)
                {
                    previews_->store(*answer);
                    source = previews_->source();
                }
                setAnswer(session_id, std::move(source), {});
            }
            catch (const std::exception &error)
            {
                setAnswer(session_id, {}, tr("Die Vorschau geht nicht: %1").arg(QString::fromUtf8(error.what())));
            }
        },
        [this, session_id = session.id, edits = edits_](Ended ended) {
            previewing_ = false;
            if (ended == Ended::Failed and edits == edits_)
            {
                setAnswer(session_id, {}, tr("Die Vorschau konnte nicht gemacht werden"));
            }
            else
            {
                Q_EMIT changed();
            }
        });
}
} // namespace Pbox::Ui
