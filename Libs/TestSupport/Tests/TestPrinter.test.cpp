// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstddef>
#include <stdexcept>
#include <vector>
#include <Pbox/Testing/TestPrinter.hpp>
#include <catch2/catch_test_macros.hpp>
#include <exec/async_scope.hpp>
#include <stdexec/execution.hpp>

using Pbox::Testing::TestPrinter;

namespace
{
struct JobResult
{
    bool done{false};
    bool failed{false};
    bool stopped{false};
};

void spawnJob(exec::async_scope &scope, TestPrinter &printer, int copies, JobResult &result)
{
    scope.spawn(printer.print({.image = Pbox::EncodedImage{std::vector<std::byte>(2)}, .copies = copies}) |
                stdexec::then([&] { result.done = true; }) |
                stdexec::upon_error([&](std::exception_ptr) { result.failed = true; }) |
                stdexec::upon_stopped([&] { result.stopped = true; }));
}
} // namespace

TEST_CASE("a job waits until the test completes it", "[testprinter]")
{
    TestPrinter printer;
    exec::async_scope scope;
    JobResult first;
    JobResult second;
    spawnJob(scope, printer, 2, first);
    spawnJob(scope, printer, 3, second);
    REQUIRE(printer.pendingJobs() == 2);
    REQUIRE(printer.oldestJob().copies == 2);
    printer.completeJob();
    REQUIRE(first.done);
    REQUIRE(printer.oldestJob().copies == 3);
    printer.failJob(std::make_exception_ptr(std::runtime_error{"jam"}));
    REQUIRE(second.failed);
    REQUIRE(printer.pendingJobs() == 0);
    REQUIRE(printer.receivedJobs() == 2);
    stdexec::sync_wait(scope.on_empty());
}

TEST_CASE("a stopped job leaves the queue", "[testprinter]")
{
    TestPrinter printer;
    exec::async_scope scope;
    JobResult result;
    spawnJob(scope, printer, 1, result);
    scope.request_stop();
    REQUIRE(result.stopped);
    REQUIRE(printer.pendingJobs() == 0);
    stdexec::sync_wait(scope.on_empty());
}

TEST_CASE("a refused job throws once", "[testprinter]")
{
    TestPrinter printer;
    printer.refuseNextJob();
    REQUIRE_THROWS_AS(printer.print({}), std::runtime_error);
    exec::async_scope scope;
    JobResult result;
    spawnJob(scope, printer, 1, result);
    REQUIRE(printer.pendingJobs() == 1);
    printer.completeJob();
    stdexec::sync_wait(scope.on_empty());
}
