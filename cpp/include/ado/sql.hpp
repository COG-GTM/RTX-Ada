// ADO SQL -- Basic SQL Generation (C++ port of ADO.SQL)
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <functional>
#include <string>

#include "ado/ado.hpp"
#include "ado/dialects.hpp"
#include "ado/parameters.hpp"

namespace ado::sql {

// Accumulates an SQL statement, quoting reserved names through the dialect.
class Buffer {
public:
    void clear() { buf_.clear(); }
    void set_dialect(const dialects::Dialect* d) { dialect_ = d; }
    const dialects::Dialect* get_dialect() const { return dialect_; }

    void append(const std::string& sql) { buf_ += sql; }
    void append_name(const std::string& name);
    void append_value(const std::string& value) { buf_ += value; }
    void append_value(const char* value) { buf_ += value; }
    void append_value(long long value) { buf_ += std::to_string(value); }
    void append_value(int value) { buf_ += std::to_string(value); }

    const std::string& to_string() const { return buf_; }
    bool empty() const { return buf_.empty(); }
    void set(const std::string& s) { buf_ = s; }

private:
    const dialects::Dialect* dialect_ = nullptr;
    std::string buf_;
};

// SQL request (or fragment) together with its parameters, filter and join clauses.
class Query : public parameters::List {
public:
    Buffer sql;
    Buffer filter;
    Buffer join;

    void clear() override;
    void set_dialect(const dialects::Dialect* d);

    void set_filter(const std::string& f) { filter.set(f); }
    bool has_filter() const { return !filter.empty(); }
    const std::string& get_filter() const { return filter.to_string(); }

    void set_join(const std::string& j) { join.set(j); }
    bool has_join() const { return !join.empty(); }
    const std::string& get_join() const { return join.to_string(); }

    // Copies the parameters; when `from` is a Query the filter and join are copied too.
    void set_parameters(const parameters::AbstractList& from) override;

    std::string expand() const { return parameters::AbstractList::expand(sql.to_string()); }
};

// Helpers to build an INSERT or UPDATE statement field by field.
class UpdateQuery : public Query {
public:
    void set_dialect(const dialects::Dialect* d);

    void save_field(const std::string& name, bool value);
    void save_field(const std::string& name, int value);
    void save_field(const std::string& name, long long value);  // Long_Long_Integer / Identifier
    void save_field(const std::string& name, double value);
    void save_field(const std::string& name, EntityType value);
    void save_field(const std::string& name, const Time& value);
    void save_field(const std::string& name, const std::string& value);
    void save_field(const std::string& name, const char* value);
    void save_field(const std::string& name, const BlobRef& value);
    void save_null_field(const std::string& name);

    bool has_save_fields() const { return pos_ > 0; }
    void set_insert_mode() { is_update_stmt_ = false; }

    // mode=false appends "a = ?,b = ?" (UPDATE); mode=true appends "?,?" (INSERT values).
    void append_fields(bool mode = false);

    const Buffer& set_fields() const { return set_fields_; }
    const Buffer& fields() const { return fields_; }

private:
    void add_field(const std::string& name);

    std::size_t pos_ = 0;
    Buffer set_fields_;
    Buffer fields_;
    bool is_update_stmt_ = true;
};

// Read the file for SQL statements separated by ';' and call `process` for each one.
// Throws std::ios_base::failure if the file cannot be opened.
void read_file(const std::string& path, const std::function<void(const std::string&)>& process);

}  // namespace ado::sql
