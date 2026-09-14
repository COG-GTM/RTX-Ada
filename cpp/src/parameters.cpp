// SPDX-License-Identifier: Apache-2.0
#include "ado/parameters.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <stdexcept>

#include "ado/log.hpp"

namespace ado::parameters {

namespace {

const char* const LOG = "ADO.Parameters";

Parameter make(ParameterType type, std::string name, std::size_t position,
               decltype(Parameter::value) value) {
    Parameter p;
    p.type = type;
    p.name = std::move(name);
    p.position = position;
    p.value = std::move(value);
    return p;
}

}  // namespace

// Ada Long_Float'Image: " 1.00000000000000E+00" (leading space when non-negative).
std::string image_long_float(double value) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.14E", value);
    std::string s(buf);
    if (value >= 0) s.insert(s.begin(), ' ');
    return s;
}

// Ada.Calendar.Formatting.Image (Time, Include_Time_Fraction => True), UTC.
std::string image_time(const Time& time) {
    using namespace std::chrono;
    const auto secs = time_point_cast<seconds>(time);
    const auto frac = duration_cast<milliseconds>(time - secs).count() / 10;
    std::time_t t = system_clock::to_time_t(secs);
    std::tm tm{};
    gmtime_r(&t, &tm);
    char buf[64];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d:%02d.%02d", tm.tm_year + 1900,
                  tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec,
                  static_cast<int>(frac % 100));
    return buf;
}

// --- Bind by name -----------------------------------------------------------

void AbstractList::bind_param(const std::string& name, bool value) {
    add_parameter(make(ParameterType::T_BOOLEAN, name, 0, value));
}

void AbstractList::bind_param(const std::string& name, int value) {
    add_parameter(make(ParameterType::T_INTEGER, name, 0, value));
}

void AbstractList::bind_param(const std::string& name, long long value) {
    add_parameter(make(ParameterType::T_LONG_INTEGER, name, 0, value));
}

void AbstractList::bind_param(const std::string& name, EntityType value) {
    add_parameter(make(ParameterType::T_LONG_INTEGER, name, 0, static_cast<long long>(value)));
}

void AbstractList::bind_param(const std::string& name, const std::string& value) {
    add_parameter(make(ParameterType::T_STRING, name, 0, value));
}

void AbstractList::bind_param(const std::string& name, const char* value) {
    bind_param(name, std::string(value));
}

void AbstractList::bind_param(const std::string& name, const Token& value) {
    add_parameter(make(ParameterType::T_TOKEN, name, 0, value.value));
}

void AbstractList::bind_param(const std::string& name, const BlobRef& value) {
    add_parameter(make(ParameterType::T_BLOB, name, 0, value));
}

void AbstractList::bind_param(const std::string& name, const utils::IdentifierVector& value) {
    add_parameter(make(ParameterType::T_LIST, name, 0, utils::to_parameter_list(value)));
}

void AbstractList::bind_param(const std::string& name, const Time& value) {
    add_parameter(make(ParameterType::T_DATE, name, 0, value));
}

void AbstractList::bind_null_param(const std::string& name) {
    add_parameter(make(ParameterType::T_NULL, name, 0, std::monostate{}));
}

// --- Bind by position -------------------------------------------------------

namespace {
template <typename V>
void bind_positional(AbstractList& list, ParameterType type, std::size_t position, V value) {
    if (position == 0) position = list.length() + 1;
    list.add_parameter(make(type, "", position, std::move(value)));
}
}  // namespace

void AbstractList::bind_param(std::size_t position, bool value) {
    bind_positional(*this, ParameterType::T_BOOLEAN, position, value);
}

void AbstractList::bind_param(std::size_t position, long long value) {
    bind_positional(*this, ParameterType::T_LONG_INTEGER, position, value);
}

void AbstractList::bind_param(std::size_t position, double value) {
    bind_positional(*this, ParameterType::T_LONG_FLOAT, position, value);
}

void AbstractList::bind_param(std::size_t position, int value) {
    bind_positional(*this, ParameterType::T_INTEGER, position, value);
}

void AbstractList::bind_param(std::size_t position, EntityType value) {
    bind_positional(*this, ParameterType::T_INTEGER, position, static_cast<int>(value));
}

void AbstractList::bind_param(std::size_t position, const std::string& value) {
    bind_positional(*this, ParameterType::T_STRING, position, value);
}

void AbstractList::bind_param(std::size_t position, const char* value) {
    bind_param(position, std::string(value));
}

void AbstractList::bind_param(std::size_t position, const Time& value) {
    bind_positional(*this, ParameterType::T_DATE, position, value);
}

void AbstractList::bind_param(std::size_t position, const BlobRef& value) {
    bind_positional(*this, ParameterType::T_BLOB, position, value);
}

void AbstractList::bind_null_param(std::size_t position) {
    bind_positional(*this, ParameterType::T_NULL, position, std::monostate{});
}

// --- Expand -----------------------------------------------------------------

std::string AbstractList::expand(const std::string& sql) const {
    const std::size_t max = length();
    std::string buffer;

    auto replace_parameter = [&](const Parameter& param) {
        switch (param.type) {
        case ParameterType::T_LONG_INTEGER:
            buffer += std::to_string(param.long_num());
            break;
        case ParameterType::T_INTEGER:
            buffer += std::to_string(param.num());
            break;
        case ParameterType::T_LONG_FLOAT:
            buffer += image_long_float(param.flt());
            break;
        case ParameterType::T_BOOLEAN:
            dialect_->escape_sql(buffer, param.boolean());
            break;
        case ParameterType::T_DATE:
            buffer += '\'';
            buffer += image_time(param.time());
            buffer += '\'';
            break;
        case ParameterType::T_NULL:
            buffer += "NULL";
            break;
        case ParameterType::T_TOKEN:
        case ParameterType::T_LIST:
            buffer += param.str();
            break;
        case ParameterType::T_BLOB:
            dialect_->escape_sql(buffer, param.data());
            break;
        default:
            dialect_->escape_sql(buffer, param.str());
            break;
        }
    };

    auto replace_position = [&](std::size_t position) {
        if (position == 0 || position > max) {
            log::warn(LOG, "Invalid parameter '" + std::to_string(position) + "' in query '" +
                               sql + "'");
        } else {
            query_element(position, replace_parameter);
        }
    };

    // Parameters lists are small (1-3 entries), so a linear search beats a hash map.
    auto replace_name = [&](const std::string& name) {
        bool found = false;
        for (std::size_t i = 1; i <= max && !found; ++i) {
            query_element(i, [&](const Parameter& param) {
                if (param.name == name) {
                    replace_parameter(param);
                    found = true;
                }
            });
        }
        if (!found) {
            log::warn(LOG, "Parameter '" + name + "' not found in query '" + sql + "'");
        }
    };

    auto replace_expander = [&](const std::string& group, const std::string& name) {
        if (expander_ == nullptr) {
            log::warn(LOG, "There is no expander to evaluate $" + group + "[" + name + "]");
            return;
        }
        try {
            replace_parameter(expander_->expand(group, name));
        } catch (...) {
            log::warn(LOG, "No value $" + group + "[" + name + "] in the cache expander");
        }
    };

    auto is_digit = [](char c) { return c >= '0' && c <= '9'; };
    auto is_name_char = [&](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || is_digit(c) || c == '_';
    };

    const std::size_t last = sql.size();
    std::size_t num = 0;
    std::size_t pos = 0;
    std::size_t first_pos = 0;
    auto flush = [&]() {
        if (first_pos < pos) buffer.append(sql, first_pos, pos - first_pos);
    };

    while (pos < last) {
        char c = sql[pos];
        if (c == '\\') {
            flush();
            first_pos = pos + 1;
            if (pos + 1 >= last) break;
            pos += 2;

        } else if (c == ':' && pos + 1 < last) {
            flush();
            ++pos;
            c = sql[pos];
            if (is_digit(c)) {
                num = 0;
                while (true) {
                    num = num * 10 + static_cast<std::size_t>(c - '0');
                    ++pos;
                    if (pos >= last) break;
                    c = sql[pos];
                    if (!is_digit(c)) break;
                }
                replace_position(num);
                first_pos = pos;
            } else {
                const std::size_t start_pos = pos;
                while (is_name_char(c)) {
                    ++pos;
                    if (pos >= last) break;
                    c = sql[pos];
                }
                replace_name(sql.substr(start_pos, pos - start_pos));
                first_pos = pos;
            }

        } else if (c == '?') {
            flush();
            ++num;
            replace_position(num);
            ++pos;
            first_pos = pos;

        } else if (c == '$') {
            flush();
            // $group[var-name]
            ++pos;
            const std::size_t group_start = pos;
            std::size_t group_end = 0;
            while (pos < last && sql[pos] != '[') ++pos;
            if (pos < last) {
                group_end = pos;
                while (pos < last && sql[pos] != ']') ++pos;
                if (pos < last) {
                    replace_expander(sql.substr(group_start, group_end - group_start),
                                     sql.substr(group_end + 1, pos - group_end - 1));
                    ++pos;
                }
            }
            first_pos = pos;

        } else {
            ++pos;
        }
    }
    if (first_pos < last) buffer.append(sql, first_pos, last - first_pos);
    return buffer;
}

// --- List -------------------------------------------------------------------

void List::add_parameter(const Parameter& param) {
    if (param.position == 0) {
        auto it = std::find_if(params_.begin(), params_.end(),
                               [&](const Parameter& p) { return p.name == param.name; });
        if (it != params_.end()) {
            *it = param;
        } else {
            params_.push_back(param);
        }
    } else if (param.position == params_.size() + 1) {
        params_.push_back(param);
    } else {
        if (param.position > params_.size()) {
            throw std::out_of_range("parameter position out of range");
        }
        params_[param.position - 1] = param;
    }
}

void List::set_parameters(const AbstractList& from) {
    params_ = dynamic_cast<const List&>(from).params_;
}

Parameter List::element(std::size_t position) const {
    if (position == 0 || position > params_.size()) {
        throw std::out_of_range("parameter position out of range");
    }
    return params_[position - 1];
}

void List::query_element(std::size_t position,
                         const std::function<void(const Parameter&)>& process) const {
    if (position == 0 || position > params_.size()) {
        throw std::out_of_range("parameter position out of range");
    }
    process(params_[position - 1]);
}

}  // namespace ado::parameters
