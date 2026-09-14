// ADO Parameters -- Parameters for queries (C++ port of ADO.Parameters)
// SPDX-License-Identifier: Apache-2.0
//
// Query parameters are represented by the Parameter type which can hold almost all
// database types (boolean, numbers, strings, dates, blobs).  Parameters are stored in
// an AbstractList / List.
//
// A parameter is added with bind_param (by name or by position) or add_param (appended
// at the end, using the next position):
//
//     query.bind_param("name", "Joe");     // SELECT * FROM user WHERE name = :name
//     query.add_param("Joe");              // SELECT * FROM user WHERE name = ?
//
// The Expander interface lets $group[var-name] references be replaced by values that
// are global to a session or application.
#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <variant>
#include <vector>

#include "ado/ado.hpp"
#include "ado/dialects.hpp"
#include "ado/utils.hpp"

namespace ado::parameters {

// A raw SQL fragment injected verbatim (not escaped).
struct Token {
    std::string value;
};

enum class ParameterType {
    T_NULL,
    T_STRING,
    T_TOKEN,
    T_LIST,
    T_DATE,
    T_LONG_INTEGER,
    T_INTEGER,
    T_BOOLEAN,
    T_LONG_FLOAT,
    T_BLOB
};

struct Parameter {
    ParameterType type = ParameterType::T_NULL;
    std::size_t position = 0;
    std::string name;
    std::variant<std::monostate, long long, int, bool, double, Time, BlobRef, std::string> value;

    long long long_num() const { return std::get<long long>(value); }
    int num() const { return std::get<int>(value); }
    bool boolean() const { return std::get<bool>(value); }
    double flt() const { return std::get<double>(value); }
    const Time& time() const { return std::get<Time>(value); }
    const BlobRef& data() const { return std::get<BlobRef>(value); }
    // Valid for T_STRING, T_TOKEN and T_LIST.
    const std::string& str() const { return std::get<std::string>(value); }
};

class Expander {
public:
    virtual ~Expander() = default;

    // Look up `name` in `group` and return the parameter to inject into the SQL.
    // May return a T_NULL parameter or throw when the value is not found.
    virtual Parameter expand(const std::string& group, const std::string& name) const = 0;
};

class AbstractList {
public:
    virtual ~AbstractList() = default;

    void set_dialect(const dialects::Dialect* d) { dialect_ = d; }
    const dialects::Dialect* get_dialect() const { return dialect_; }
    void set_expander(const Expander* expander) { expander_ = expander; }
    const Expander* get_expander() const { return expander_; }

    virtual void add_parameter(const Parameter& param) = 0;
    virtual void set_parameters(const AbstractList& from) = 0;
    virtual std::size_t length() const = 0;
    // Positions are 1-based; throws std::out_of_range when invalid.
    virtual Parameter element(std::size_t position) const = 0;
    virtual void query_element(std::size_t position,
                               const std::function<void(const Parameter&)>& process) const = 0;
    virtual void clear() = 0;

    void bind_param(const std::string& name, bool value);
    void bind_param(const std::string& name, long long value);  // Long_Long_Integer / Identifier
    void bind_param(const std::string& name, int value);
    void bind_param(const std::string& name, EntityType value);
    void bind_param(const std::string& name, const std::string& value);
    void bind_param(const std::string& name, const char* value);
    void bind_param(const std::string& name, const Time& value);
    void bind_param(const std::string& name, const Token& value);
    void bind_param(const std::string& name, const BlobRef& value);
    void bind_param(const std::string& name, const utils::IdentifierVector& value);

    // Position 0 means "append at end" (Length + 1).
    void bind_param(std::size_t position, bool value);
    void bind_param(std::size_t position, long long value);  // Long_Long_Integer / Identifier
    void bind_param(std::size_t position, double value);
    void bind_param(std::size_t position, int value);
    void bind_param(std::size_t position, EntityType value);
    void bind_param(std::size_t position, const std::string& value);
    void bind_param(std::size_t position, const char* value);
    void bind_param(std::size_t position, const Time& value);
    void bind_param(std::size_t position, const BlobRef& value);
    void bind_null_param(std::size_t position);
    void bind_null_param(const std::string& name);

    void add_param(bool value) { bind_param(std::size_t{0}, value); }
    void add_param(long long value) { bind_param(std::size_t{0}, value); }
    void add_param(int value) { bind_param(std::size_t{0}, value); }
    void add_param(const std::string& value) { bind_param(std::size_t{0}, value); }
    void add_param(const char* value) { bind_param(std::size_t{0}, value); }
    void add_param(const Time& value) { bind_param(std::size_t{0}, value); }
    void add_null_param() { bind_null_param(std::size_t{0}); }

    // Expand the SQL string with the query parameters:
    //   ?             next positional parameter
    //   :nnn          parameter at index nnn
    //   :name         parameter named `name`
    //   $group[name]  value provided by the Expander
    //   \x            literal x
    // Strings are escaped through the dialect.  A missing parameter expands to "".
    std::string expand(const std::string& sql) const;

private:
    const dialects::Dialect* dialect_ = nullptr;
    const Expander* expander_ = nullptr;
};

class List : public AbstractList {
public:
    void add_parameter(const Parameter& param) override;
    void set_parameters(const AbstractList& from) override;
    std::size_t length() const override { return params_.size(); }
    Parameter element(std::size_t position) const override;
    void query_element(std::size_t position,
                       const std::function<void(const Parameter&)>& process) const override;
    void clear() override { params_.clear(); }

private:
    std::vector<Parameter> params_;
};

// Formatting helpers shared with ADO.SQL (Ada 'Image / Formatting.Image equivalents).
std::string image_long_float(double value);
std::string image_time(const Time& time);

}  // namespace ado::parameters
