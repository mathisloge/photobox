// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <expected>
#include <stop_token>
#include <string>
#include <vector>
#include <Pbox/Core/Printer.hpp>

/**
 * @file
 * What the admin chooses a printer from. Both calls block, so they run on the controller's settings thread.
 */

namespace Pbox
{
/**
 * The printers set up in CUPS, the default one first.
 *
 * Printers CUPS only found on the network are left out, because the box
 * prints to queues set up with CUPS's own tools. Without CUPS, or when it
 * does not answer, the list is empty. A stop ends the wait early and gives an empty list.
 */
std::vector<PrinterQueue> listCupsQueues(std::chrono::milliseconds timeout, std::stop_token stop = {});

/**
 * The paper sizes a printer offers, each once, the borderless ones marked.
 *
 * @param destination A CUPS queue name, or an IPP address for a printer CUPS does not know.
 * @param timeout How long each step may wait on the printer.
 * @param stop Ends the wait early, which is told as a failure.
 * @returns the sizes, or why the printer could not be asked.
 */
std::expected<std::vector<PaperSize>, std::string> listPaperSizes(const std::string &destination,
                                                                  std::chrono::milliseconds timeout,
                                                                  std::stop_token stop = {});
} // namespace Pbox
