// ado-dialects -- Driver support for basic SQL Generation (C++ port of ADO.Dialects)
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <string>

#include "ado/ado.hpp"

namespace ado::dialects {

// Database specific characteristics used when building SQL: reserved
// keywords, how to quote them and how to escape special characters.
class Dialect {
public:
    virtual ~Dialect() = default;

    virtual bool is_reserved(const std::string& name) const = 0;
    virtual char get_identifier_quote() const = 0;

    // Default implementation only doubles the single quote.
    virtual void escape_sql(std::string& buffer, const std::string& item) const;
    virtual void escape_sql(std::string& buffer, const BlobRef& item) const = 0;
    virtual void escape_sql(std::string& buffer, bool item) const;
};

}  // namespace ado::dialects
