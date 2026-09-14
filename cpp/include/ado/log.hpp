// Minimal replacement for Util.Log.Loggers used by the ported packages.
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <functional>
#include <string>

namespace ado::log {

using Sink = std::function<void(const std::string& logger, const std::string& message)>;

// Replace the default sink (stderr).  Passing an empty function restores the default.
void set_sink(Sink sink);

void warn(const std::string& logger, const std::string& message);

}  // namespace ado::log
