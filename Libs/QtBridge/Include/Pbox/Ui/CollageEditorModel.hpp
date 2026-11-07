// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QString>
#include <cstdint>
#include <filesystem>
#include <string>
#include <Pbox/Box/AdminRequests.hpp>
#include <Pbox/Settings/Settings.hpp>
#include <QtQmlIntegration/qqmlintegration.h>
#include "AdminSessionModel.hpp"
#include "CollagePreviewProvider.hpp"
#include "GuiTasks.hpp"

namespace Pbox::Ui
{
/**
 * What the collage editor asks of the box: a template's slots and a preview.
 *
 * Both take a moment, so the answers come later and are looked up by the
 * session's id, because rows may have moved. Lives on the GUI thread. The
 * controller must be shut down before this is destroyed, because what it
 * still waits for completes then.
 */
class CollageEditorModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by AdminViewModel")
    /// The session the last answer is about, by id, and that answer: a preview's address or a problem.
    Q_PROPERTY(QString session READ session NOTIFY changed FINAL)
    Q_PROPERTY(QString preview READ preview NOTIFY changed FINAL)
    Q_PROPERTY(QString problem READ problem NOTIFY changed FINAL)
    /// While a preview is made. One at a time, because each renders the whole collage.
    Q_PROPERTY(bool previewing READ previewing NOTIFY changed FINAL)

  public:
    CollageEditorModel(AdminRequests &requests, AdminSessionModel &sessions, QObject *parent = nullptr);
    CollageEditorModel(const CollageEditorModel &) = delete;
    CollageEditorModel &operator=(const CollageEditorModel &) = delete;
    CollageEditorModel(CollageEditorModel &&) = delete;
    CollageEditorModel &operator=(CollageEditorModel &&) = delete;
    ~CollageEditorModel() override = default;

    QString session() const;
    QString preview() const;
    QString problem() const;
    bool previewing() const;
    /// Where previews go for QML to show. The engine owns it, and without it nothing is shown.
    void setPreviews(CollagePreviewProvider *previews);
    /// A locked menu picks nothing and previews nothing, even from a page that was left open.
    void setLocked(bool locked);
    /// The sessions were read anew, so what was said about them is over, and so is a preview on its way.
    void forgetAnswers();

    /// Makes the session a collage with this template, and chooses all its slots once they are read.
    Q_INVOKABLE void useTemplate(int row, const QString &relative_path);
    /// Reads the slots of the session's template, for the admin to choose from. The chosen ones stay.
    Q_INVOKABLE void readTemplateSlots(int row);
    /// Makes a preview of the session's collage as it is edited.
    Q_INVOKABLE void previewSession(int row);

  Q_SIGNALS:
    void changed();
    /// The admin did something, which keeps the menu open.
    void touched();

  private:
    enum class ChooseSlots : std::uint8_t
    {
        KeepChosen,
        All,
    };
    void readSlotsOf(const SessionSettings &session, ChooseSlots choose);
    /// Reads a template's slots and hands them to the session that still uses that template.
    GuiTask<void> readSlots(std::filesystem::path file, std::string session_id, ChooseSlots choose);
    /// Renders a preview of a collage and shows it, unless the admin changed something meanwhile.
    GuiTask<void> renderPreview(std::string session_id, CollageSettings collage, std::uint64_t edits);
    /// The session's row, while it still uses the template. Otherwise -1, because the answer is for something gone.
    int rowStillUsing(const std::string &session_id, const std::filesystem::path &file) const;
    void setAnswer(std::string session_id, QString preview, QString problem);

    AdminRequests &requests_;
    AdminSessionModel &sessions_;
    CollagePreviewProvider *previews_{nullptr};
    QString session_id_;
    QString preview_;
    QString problem_;
    bool previewing_{false};
    bool locked_{false};
    // Raised by a pick and a reload, so a preview made from what was before does not show when it comes.
    std::uint64_t edits_{0};
    // Last, so its flows end before anything they touch goes.
    GuiTasks tasks_;
};
} // namespace Pbox::Ui
