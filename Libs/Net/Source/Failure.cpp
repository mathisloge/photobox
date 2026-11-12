// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Net/Failure.hpp"
#include <boost/system/system_error.hpp>

namespace Pbox
{
std::string describeFailure(const std::exception &failure)
{
    if (const auto *system = dynamic_cast<const boost::system::system_error *>(&failure))
    {
        return system->code().message();
    }
    return failure.what();
}

std::string describeFailure(const std::exception_ptr &failure)
{
    if (not failure)
    {
        return "unknown error";
    }
    try
    {
        std::rethrow_exception(failure);
    }
    catch (const std::exception &exception)
    {
        return describeFailure(exception);
    }
    catch (...)
    {
        return "unknown error";
    }
}
} // namespace Pbox
