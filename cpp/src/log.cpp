// SPDX-License-Identifier: Apache-2.0
#include "ado/log.hpp"

#include <iostream>

namespace ado::log {

namespace {
Sink& sink() {
    static Sink s;
    return s;
}
}  // namespace

void set_sink(Sink new_sink) { sink() = std::move(new_sink); }

void warn(const std::string& logger, const std::string& message) {
    if (sink()) {
        sink()(logger, message);
    } else {
        std::cerr << "WARN  " << logger << " - " << message << '\n';
    }
}

}  // namespace ado::log
