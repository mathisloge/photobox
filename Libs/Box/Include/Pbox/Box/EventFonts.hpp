// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <expected>
#include <filesystem>
#include <functional>
#include <set>
#include <string>

namespace Pbox
{
/**
 * Makes an event's fonts known to collage renders.
 *
 * lunasvg cannot forget a font, so a font it already got must not be added
 * again with every change of devices. Only used on the settings thread, so it
 * needs no lock.
 */
class EventFonts
{
  public:
    /// Gives the family name, or why the file was refused.
    using Register = std::function<std::expected<std::string, std::string>(const std::filesystem::path &)>;

    /// Registers fonts with the collage renderer.
    EventFonts();
    /// Tests pass their own, because the renderer's font table cannot be read back.
    explicit EventFonts(Register register_font);

    /// Registers the event's "fonts" folder. A file that is no font only costs a line in the log, and is not tried
    /// again.
    void load(const std::filesystem::path &event_folder);

    /**
     * Registers one font the admin picked.
     *
     * @return The family name, or why the file was refused. A refused file is not remembered.
     */
    std::expected<std::string, std::string> add(const std::filesystem::path &file);

  private:
    Register register_font_;
    std::set<std::filesystem::path> known_;
};
} // namespace Pbox
