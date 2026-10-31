// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <exec/any_sender_of.hpp>
#include <stdexec/execution.hpp>

namespace Pbox
{
/// Lets type-erased senders forward a stop request to the operation they wrap.
using StopQuery = exec::queries<stdexec::inplace_stop_token(stdexec::get_stop_token_t) noexcept>;

/// What every device returns from shutdown(). It never fails, because shutting down must always finish.
using ShutdownSender =
    exec::any_sender<exec::any_receiver<stdexec::completion_signatures<stdexec::set_value_t()>, StopQuery>>;
} // namespace Pbox
