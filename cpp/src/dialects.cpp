// SPDX-License-Identifier: Apache-2.0
#include "ado/dialects.hpp"

namespace ado::dialects {

void Dialect::escape_sql(std::string& buffer, const std::string& item) const {
    buffer += '\'';
    for (char c : item) {
        if (c == '\'') buffer += '\'';
        buffer += c;
    }
    buffer += '\'';
}

void Dialect::escape_sql(std::string& buffer, bool item) const {
    buffer += item ? '1' : '0';
}

}  // namespace ado::dialects
