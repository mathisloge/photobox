// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <expected>
#include <filesystem>
#include <string>

namespace Pbox
{
/**
 * Copies a file the admin picked into a folder of the box and returns its new name there.
 *
 * A name that is taken gets "-2", "-3" and so on before the extension, so
 * no file is ever overwritten. The copy goes to a hidden temporary file
 * first and is renamed when complete, so a stick pulled during the copy
 * leaves nothing behind. Blocks, so it runs on the controller's settings thread.
 */
std::expected<std::filesystem::path, std::string> importFile(const std::filesystem::path &source,
                                                             const std::filesystem::path &into);
} // namespace Pbox
