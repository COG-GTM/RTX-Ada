// SPDX-License-Identifier: Apache-2.0
#include "ado/utils.hpp"

namespace ado::utils {

Object to_object(Identifier id) {
    if (id == NO_IDENTIFIER) return std::nullopt;
    return static_cast<long long>(id);
}

Identifier to_identifier(const Object& value) {
    if (!value.has_value()) return NO_IDENTIFIER;
    return static_cast<Identifier>(*value);
}

std::size_t hash(Identifier key) {
    return key < 0 ? static_cast<std::size_t>(-key) : static_cast<std::size_t>(key);
}

std::string ada_image(long long value) {
    std::string s = std::to_string(value);
    if (value >= 0) s.insert(s.begin(), ' ');
    return s;
}

std::string to_parameter_list(const IdentifierVector& list) {
    std::string result;
    bool need_comma = false;
    for (Identifier id : list) {
        if (need_comma) result += ',';
        result += ada_image(id);
        need_comma = true;
    }
    return result;
}

}  // namespace ado::utils
