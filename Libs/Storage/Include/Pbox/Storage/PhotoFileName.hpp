// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <string>
#include <Pbox/Core/PhotoStorage.hpp>

namespace Pbox
{
/**
 * The file name a photo is saved under, such as "2026-11-14_20-15-03_single_photo.jpg".
 *
 * The time is the session's start in the box's local time, so the photos of
 * one session sort next to each other. Characters other than letters, digits,
 * "-" and "_" in the session id become "-", so any id makes a safe name.
 */
std::string photoFileName(const PhotoName &name);
} // namespace Pbox
