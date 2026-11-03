// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <thread>
#include <unistd.h>

// A tracer that never finishes. Its output goes away first, so it does not hold up whoever reads the crashed program's.
int main()
{
    ::close(STDOUT_FILENO);
    ::close(STDERR_FILENO);
    std::this_thread::sleep_for(std::chrono::minutes{1});
}
