// SPDX-License-Identifier: Apache-2.0
#include "ado/sql.hpp"

#include <fstream>
#include <ios>

namespace ado::sql {

void Buffer::append_name(const std::string& name) {
    if (dialect_ != nullptr && dialect_->is_reserved(name)) {
        const char quote = dialect_->get_identifier_quote();
        buf_ += quote;
        buf_ += name;
        buf_ += quote;
    } else {
        buf_ += name;
    }
}

// --- Query ------------------------------------------------------------------

void Query::clear() {
    parameters::List::clear();
    join.clear();
    filter.clear();
    sql.clear();
}

void Query::set_dialect(const dialects::Dialect* d) {
    parameters::AbstractList::set_dialect(d);
    sql.set_dialect(d);
    filter.set_dialect(d);
    join.set_dialect(d);
}

void Query::set_parameters(const parameters::AbstractList& from) {
    parameters::List::set_parameters(from);
    if (const auto* q = dynamic_cast<const Query*>(&from)) {
        filter = q->filter;
        join = q->join;
    }
}

// --- UpdateQuery ------------------------------------------------------------

void UpdateQuery::add_field(const std::string& name) {
    ++pos_;
    if (pos_ > 1) {
        set_fields_.append(",");
        fields_.append(",");
    }
    set_fields_.append_name(name);
    if (is_update_stmt_) set_fields_.append(" = ?");
    fields_.append("?");
}

void UpdateQuery::set_dialect(const dialects::Dialect* d) {
    set_fields_.set_dialect(d);
    fields_.set_dialect(d);
    Query::set_dialect(d);
}

void UpdateQuery::save_field(const std::string& name, bool value) {
    add_field(name);
    bind_param(pos_, value);
}

void UpdateQuery::save_field(const std::string& name, int value) {
    add_field(name);
    bind_param(pos_, value);
}

void UpdateQuery::save_field(const std::string& name, long long value) {
    add_field(name);
    bind_param(pos_, value);
}

void UpdateQuery::save_field(const std::string& name, double value) {
    add_field(name);
    bind_param(pos_, value);
}

void UpdateQuery::save_field(const std::string& name, EntityType value) {
    add_field(name);
    add_param(static_cast<int>(value));
}

void UpdateQuery::save_field(const std::string& name, const Time& value) {
    add_field(name);
    add_param(value);
}

void UpdateQuery::save_field(const std::string& name, const std::string& value) {
    add_field(name);
    bind_param(pos_, value);
}

void UpdateQuery::save_field(const std::string& name, const char* value) {
    save_field(name, std::string(value));
}

void UpdateQuery::save_field(const std::string& name, const BlobRef& value) {
    add_field(name);
    bind_param(pos_, value);
}

void UpdateQuery::save_null_field(const std::string& name) {
    add_field(name);
    bind_null_param(pos_);
}

void UpdateQuery::append_fields(bool mode) {
    sql.append(mode ? fields_.to_string() : set_fields_.to_string());
}

// --- read_file --------------------------------------------------------------

void read_file(const std::string& path, const std::function<void(const std::string&)>& process) {
    std::ifstream file(path);
    if (!file) {
        throw std::ios_base::failure("cannot open SQL file: " + path);
    }
    std::string sql;
    std::string line;
    while (std::getline(file, line)) {
        if (!sql.empty()) sql += ' ';
        for (char c : line) {
            if (c == ';') {
                if (!sql.empty()) process(sql);
                sql.clear();
            } else {
                sql += c;
            }
        }
    }
    if (!sql.empty()) process(sql);
}

}  // namespace ado::sql
