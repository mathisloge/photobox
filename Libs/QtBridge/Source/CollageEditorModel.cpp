// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/CollageEditorModel.hpp"
#include <QStringList>
#include <exception>
#include <expected>
#include <filesystem>
#include <optional>
#include <utility>
#include <boost/scope/scope_exit.hpp>

namespace Pbox::Ui
{
CollageEditorModel::CollageEditorModel(AdminRequests &requests, AdminSessionModel &sessions, QObject *parent)
    : QObject{parent}
    , requests_{requests}
    , sessions_{sessions}
{}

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
    tasks_.run(readSlots(session.collage->template_file, session.id, choose));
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
    tasks_.run(renderPreview(session.id, *session.collage, edits_));
}

int CollageEditorModel::rowStillUsing(const std::string &session_id, const std::filesystem::path &file) const
{
    const int row = sessions_.rowOf(session_id);
    if (row < 0)
    {
        return -1;
    }
    const auto &collage = sessions_.sessions()[static_cast<std::size_t>(row)].collage;
    return collage.has_value() and collage->template_file == file ? row : -1;
}

GuiTask<void> CollageEditorModel::readSlots(std::filesystem::path file, std::string session_id, ChooseSlots choose)
{
    // Empty when the request failed. Otherwise the slots, or why the template cannot be read.
    std::optional<std::expected<std::vector<std::string>, std::string>> slots;
    try
    {
        slots = co_await tasks_.answer(requests_.templateSlots(file));
    }
    catch (...)
    {
        // A failure leaves the answer empty.
    }
    // The admin may have moved the session or picked another template meanwhile.
    const int row = rowStillUsing(session_id, file);
    if (row < 0)
    {
        co_return;
    }
    if (not slots.has_value())
    {
        setAnswer(session_id, {}, tr("Die Collage-Vorlage kann nicht gelesen werden"));
        co_return;
    }
    auto &read = *slots;
    if (not read.has_value())
    {
        // The reason stays in English like every template problem, after a German sentence.
        setAnswer(session_id,
                  {},
                  tr("Die Collage-Vorlage kann nicht gelesen werden: %1").arg(QString::fromStdString(read.error())));
        co_return;
    }
    if (choose == ChooseSlots::All)
    {
        QStringList all;
        for (const auto &slot : *read)
        {
            all.append(QString::fromStdString(slot));
        }
        sessions_.setData(sessions_.index(row), all, AdminSessionModel::SlotsRole);
    }
    sessions_.setAvailableSlots(row, std::move(*read));
}

GuiTask<void> CollageEditorModel::renderPreview(std::string session_id, CollageSettings collage, std::uint64_t edits)
{
    // Empty when the request failed. Otherwise the preview, or why it cannot be made.
    std::optional<std::expected<EncodedImage, std::string>> answer;
    {
        // Another preview may start once this one is answered, also when the box shut down first. A stop only
        // comes while the box shuts down, so the page needs no word about it then.
        const boost::scope::scope_exit answered{[this] { previewing_ = false; }};
        try
        {
            answer = co_await tasks_.answer(requests_.previewCollage(std::move(collage)));
        }
        catch (...)
        {
            // A failure leaves the answer empty.
        }
    }
    // A preview made from what was before does not show, the page only hears that the wait is over.
    if (edits != edits_)
    {
        Q_EMIT changed();
        co_return;
    }
    if (not answer.has_value())
    {
        setAnswer(session_id, {}, tr("Die Vorschau konnte nicht gemacht werden"));
        co_return;
    }
    auto &rendered = *answer;
    if (not rendered.has_value())
    {
        setAnswer(session_id, {}, tr("Die Vorschau geht nicht: %1").arg(QString::fromStdString(rendered.error())));
        co_return;
    }
    try
    {
        QString source;
        if (previews_ != nullptr)
        {
            previews_->store(*rendered);
            source = previews_->source();
        }
        setAnswer(session_id, std::move(source), {});
    }
    catch (const std::exception &error)
    {
        setAnswer(session_id, {}, tr("Die Vorschau geht nicht: %1").arg(QString::fromUtf8(error.what())));
    }
}
} // namespace Pbox::Ui
