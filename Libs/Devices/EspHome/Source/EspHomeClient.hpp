// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <Pbox/Core/DeviceHealth.hpp>
#include <Pbox/Core/DeviceSenders.hpp>
#include <Pbox/Net/Url.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <exec/asio/asio_thread_pool.hpp>
#include <exec/async_scope.hpp>
#include <stdexec/execution.hpp>
#include "Pbox/Devices/EspHome/EspHomeOptions.hpp"
#include "Pbox/Devices/EspHome/EventStream.hpp"

namespace Pbox
{
/**
 * Follows one ESPHome device's event stream and sends it commands.
 *
 * It reconnects on its own, so a device that is switched off and on again
 * comes back without help. Everything runs on the client's own thread, and the
 * callbacks are called there.
 */
class EspHomeClient
{
  public:
    struct Events
    {
        /**
         * A new stream is open. The device sends every current state right after.
         *
         * Commands sent while no stream was open were dropped, so the owner sends its wanted one again here.
         */
        std::move_only_function<void()> connected;
        std::move_only_function<void(const StateEvent &event)> state;
    };

    /// Throws std::invalid_argument for an address it cannot use.
    EspHomeClient(EspHomeOptions options, Events events);
    EspHomeClient(const EspHomeClient &) = delete;
    EspHomeClient &operator=(const EspHomeClient &) = delete;
    EspHomeClient(EspHomeClient &&) = delete;
    EspHomeClient &operator=(EspHomeClient &&) = delete;
    /// Terminates unless shutdown() has completed.
    ~EspHomeClient();

    /// Starts following the stream. Call it once, after the owner is ready for events.
    void start();

    /**
     * Sends a command such as "/light/StatusLight/turn_off". Safe from any thread.
     *
     * One command runs at a time. While it runs, only the newest waiting one
     * is kept, so a slow device never gets a backlog. A command is dropped
     * while no stream is open, because the device could not take it.
     */
    void post(std::string path);

    /// Follows the rules of Camera::setHealthObserver(). The observer must not call back into the client.
    void setHealthObserver(HealthObserver observer);
    ShutdownSender shutdown();

  private:
    stdexec::task<void> follow();
    stdexec::task<void> streamOnce(bool &opened);
    void queue(std::string path);
    stdexec::task<void> sendCommands();
    stdexec::task<void> command(std::string path);
    void report(DeviceHealth health, const std::string &reason);

    EspHomeOptions options_;
    HttpAddress address_;
    Events events_;
    std::mutex health_mutex_;
    DeviceHealth health_{DeviceHealth::Connecting};
    HealthObserver observer_;
    // Only touched on the client's thread.
    std::optional<std::string> waiting_;
    // Where the open stream reached the device. Empty while no stream is open.
    std::optional<boost::asio::ip::tcp::endpoint> reached_;
    // The last command the device took on the open stream. Sending it again would change nothing.
    std::optional<std::string> sent_;
    bool sending_{false};
    std::atomic_bool shut_down_{false};
    exec::asio::asio_thread_pool pool_{1};
    exec::async_scope scope_;
};
} // namespace Pbox
