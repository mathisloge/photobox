// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <array>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <Pbox/Testing/TempDir.hpp>
#include <arpa/inet.h>
#include <cups/cups.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace Pbox::Testing
{
/// A socket on a port the kernel picked. It listens only when asked to.
class LocalSocket
{
  public:
    explicit LocalSocket(bool listen)
        : fd_{::socket(AF_INET, SOCK_STREAM, 0)}
    {
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t length = sizeof address;
        if (fd_ < 0 or ::bind(fd_, reinterpret_cast<sockaddr *>(&address), sizeof address) != 0 or
            ::getsockname(fd_, reinterpret_cast<sockaddr *>(&address), &length) != 0 or
            (listen and ::listen(fd_, 8) != 0))
        {
            ::close(fd_);
            throw std::runtime_error{"no local port for the test"};
        }
        port_ = ntohs(address.sin_port);
    }
    LocalSocket(const LocalSocket &) = delete;
    LocalSocket &operator=(const LocalSocket &) = delete;
    LocalSocket(LocalSocket &&) = delete;
    LocalSocket &operator=(LocalSocket &&) = delete;
    ~LocalSocket()
    {
        ::close(fd_);
    }

    int port() const noexcept
    {
        return port_;
    }

  private:
    int fd_;
    int port_{0};
};

/// A port nothing listens on right now, taken from the kernel.
inline int freePort()
{
    return LocalSocket{false}.port();
}

inline bool accepts(int port)
{
    const int socket_fd = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    const bool connected = ::connect(socket_fd, reinterpret_cast<sockaddr *>(&address), sizeof address) == 0;
    ::close(socket_fd);
    return connected;
}

// CUPS reads the server from the environment on every thread, while cupsSetServer() only sets the calling one.
class CupsServerForTest
{
  public:
    explicit CupsServerForTest(const std::string &server)
    {
        setenv("CUPS_SERVER", server.c_str(), 1);
    }
    CupsServerForTest(const CupsServerForTest &) = delete;
    CupsServerForTest &operator=(const CupsServerForTest &) = delete;
    CupsServerForTest(CupsServerForTest &&) = delete;
    CupsServerForTest &operator=(CupsServerForTest &&) = delete;
    ~CupsServerForTest()
    {
        unsetenv("CUPS_SERVER");
    }
};

/**
 * CUPS's own IPP printer simulator, run for one test.
 *
 * It keeps every document it receives in a temporary folder, so a test can
 * look at what was printed without a CUPS daemon or a real printer.
 */
class IppEvePrinter
{
  public:
    IppEvePrinter()
        : port_{freePort()}
    {
        const char *program = std::getenv("IPPEVEPRINTER");
        if (program == nullptr)
        {
            throw std::runtime_error{"IPPEVEPRINTER is not set"};
        }
        const auto port = std::to_string(port_);
        const auto spool = spool_.path().string();
        std::vector<std::string> arguments{program,
                                           "-r",
                                           "off",
                                           "-n",
                                           "localhost",
                                           "-p",
                                           port,
                                           "-d",
                                           spool,
                                           "-k",
                                           "-f",
                                           "image/jpeg",
                                           "Photobox Test"};
        std::vector<char *> argv;
        for (auto &argument : arguments)
        {
            argv.push_back(argument.data());
        }
        argv.push_back(nullptr);
        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        // Its request log would drown the test output, so it goes to a file that a failure can quote.
        const auto log = log_.path() / "ippeveprinter.log";
        posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        posix_spawn_file_actions_adddup2(&actions, STDOUT_FILENO, STDERR_FILENO);
        const int result = posix_spawn(&pid_, program, &actions, nullptr, argv.data(), environ);
        posix_spawn_file_actions_destroy(&actions);
        if (result != 0)
        {
            throw std::runtime_error{std::format("ippeveprinter did not start: {}", result)};
        }
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
        while (not accepts(port_))
        {
            if (std::chrono::steady_clock::now() > deadline)
            {
                stop();
                std::ifstream in{log};
                const std::string output{std::istreambuf_iterator<char>{in}, {}};
                throw std::runtime_error{std::format("ippeveprinter did not open its port:\n{}", output)};
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{20});
        }
    }
    IppEvePrinter(const IppEvePrinter &) = delete;
    IppEvePrinter &operator=(const IppEvePrinter &) = delete;
    IppEvePrinter(IppEvePrinter &&) = delete;
    IppEvePrinter &operator=(IppEvePrinter &&) = delete;
    ~IppEvePrinter()
    {
        stop();
    }

    std::string uri() const
    {
        return std::format("ipp://localhost:{}/ipp/print", port_);
    }

    std::vector<std::filesystem::path> documents() const
    {
        std::vector<std::filesystem::path> files;
        for (const auto &entry : std::filesystem::directory_iterator{spool_.path()})
        {
            if (entry.path().extension() == ".jpg")
            {
                files.push_back(entry.path());
            }
        }
        return files;
    }

    /// One attribute of a job as ippeveprinter recorded it, or an empty text if the job lacks it.
    std::string jobAttribute(int job_id, const char *name) const
    {
        const std::unique_ptr<http_t, decltype(&httpClose)> http{
            httpConnect2("localhost", port_, nullptr, AF_UNSPEC, HTTP_ENCRYPTION_IF_REQUESTED, 1, 5000, nullptr),
            &httpClose};
        // Without a connection, libcups would ask the machine's own CUPS server instead.
        if (not http)
        {
            throw std::runtime_error{"ippeveprinter cannot be reached"};
        }
        auto *request = ippNewRequest(IPP_OP_GET_JOB_ATTRIBUTES);
        ippAddString(request, IPP_TAG_OPERATION, IPP_TAG_URI, "printer-uri", nullptr, uri().c_str());
        ippAddInteger(request, IPP_TAG_OPERATION, IPP_TAG_INTEGER, "job-id", job_id);
        ippAddString(request, IPP_TAG_OPERATION, IPP_TAG_KEYWORD, "requested-attributes", nullptr, "all");
        const std::unique_ptr<ipp_t, decltype(&ippDelete)> response{cupsDoRequest(http.get(), request, "/ipp/print"),
                                                                    &ippDelete};
        auto *attribute = ippFindAttribute(response.get(), name, IPP_TAG_ZERO);
        if (attribute == nullptr)
        {
            return {};
        }
        std::array<char, 1024> text{};
        ippAttributeString(attribute, text.data(), text.size());
        return text.data();
    }

  private:
    void stop() noexcept
    {
        if (pid_ > 0)
        {
            ::kill(pid_, SIGTERM);
            ::waitpid(pid_, nullptr, 0);
            pid_ = 0;
        }
    }

    TempDir spool_;
    TempDir log_;
    int port_;
    pid_t pid_{0};
};
} // namespace Pbox::Testing
