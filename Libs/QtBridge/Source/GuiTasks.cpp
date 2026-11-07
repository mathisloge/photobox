// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/GuiTasks.hpp"
#include <QCoreApplication>
#include <QEvent>
#include <chrono>
#include <exception>
#include <thread>
#include <Pbox/Core/Describe.hpp>
#include <Pbox/Logging/Logger.hpp>
#include <boost/scope/scope_fail.hpp>

DEFINE_LOGGER(gui_tasks);

namespace Pbox::Ui
{
GuiTasks::~GuiTasks()
{
    queue_.closed = true;
    scope_.request_stop();
    // Only this model's own hops are delivered, so nobody else's code runs while the model goes away.
    while (running_ > 0)
    {
        QCoreApplication::sendPostedEvents(&queue_.receiver, QEvent::MetaCall);
        if (running_ > 0)
        {
            // An answer is still on its way from another thread.
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
    }
    // Every flow has ended, so the join completes at once.
    stdexec::sync_wait(scope_.join());
}

void GuiTasks::run(GuiTask<void> task)
{
    ++running_;
    // A flow that could not be started must not be counted, or the destructor would wait for it forever.
    const boost::scope::scope_fail not_started{[this] { --running_; }};
    stdexec::spawn(
        stdexec::write_env(std::move(task), stdexec::prop{stdexec::get_start_scheduler, GuiScheduler{queue_}}) |
            stdexec::upon_error([](std::exception_ptr error) noexcept {
                LOG_ERROR(logger_gui_tasks(), "A flow on the GUI thread failed: {}", describe(error));
            }) |
            stdexec::upon_stopped([]() noexcept {}) | stdexec::then([this]() noexcept { --running_; }),
        scope_.get_token());
}
} // namespace Pbox::Ui
