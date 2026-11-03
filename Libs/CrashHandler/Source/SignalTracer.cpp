// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
#include <cpptrace/basic.hpp>

// Reads the frames of a crashed program from stdin and prints them with their names.
int main()
{
    cpptrace::object_trace trace;
    cpptrace::safe_object_frame frame{};
    while (std::fread(&frame, sizeof(frame), 1, stdin) == 1)
    {
        trace.frames.push_back(frame.resolve());
    }
    trace.resolve().print();
}
