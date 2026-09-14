// ado-parameters-tests -- Test query parameters and SQL expansion
// (C++ port of regtests/src/ado-parameters-tests.adb)
// SPDX-License-Identifier: Apache-2.0
#include <map>
#include <stdexcept>

#include "ado/log.hpp"
#include "ado/parameters.hpp"
#include "harness.hpp"

using namespace ado;
using namespace ado::parameters;
using harness::assert_equals;

namespace {

class TestDialect : public dialects::Dialect {
public:
    bool is_reserved(const std::string&) const override { return false; }
    char get_identifier_quote() const override { return '`'; }
    void escape_sql(std::string& buffer, const BlobRef& item) const override {
        buffer += '\'';
        for (std::uint8_t c : item->data) {
            switch (c) {
            case 0: buffer += "\\0"; break;
            case '\r': buffer += "\\r"; break;
            case '\n': buffer += "\\n"; break;
            case '\\': case '\'': case '"':
                buffer += '\\';
                buffer += static_cast<char>(c);
                break;
            default: buffer += static_cast<char>(c);
            }
        }
        buffer += '\'';
    }
    using Dialect::escape_sql;
};

// Stand-in for ADO.Caches.Cache_Manager + ADO.Caches.Discrete (Integer).
class MapExpander : public Expander {
public:
    std::map<std::string, std::map<std::string, int>> groups;

    Parameter expand(const std::string& group, const std::string& name) const override {
        auto g = groups.find(group);
        if (g == groups.end()) throw std::runtime_error("no group " + group);
        auto v = g->second.find(name);
        if (v == g->second.end()) throw std::runtime_error("no value " + name);
        Parameter p;
        p.type = ParameterType::T_INTEGER;
        p.value = v->second;
        return p;
    }
};

template <typename T>
void test_add_param(T value, const std::string& name) {
    List sql;
    for (int i = 0; i < 100; ++i) sql.add_param(value);
    assert_equals(100, static_cast<long long>(sql.length()), "Invalid param list for " + name);
}

template <typename T>
void test_bind_param(T value, const std::string& name) {
    List sql;
    for (int i = 0; i < 100; ++i) sql.bind_param("a_parameter_name", value);
    assert_equals(1, static_cast<long long>(sql.length()), "Invalid param list for " + name);
}

void test_expand_sql() {
    List sql;
    TestDialect d;
    sql.set_dialect(&d);
    sql.bind_param(1, "select '");
    sql.bind_param(2, "from");
    sql.bind_param("user_id", "23");
    sql.bind_param("object_23_identifier", 44);
    sql.bind_param("bool", true);
    sql.bind_param(6, false);
    sql.bind_param("_date", std::chrono::system_clock::now());
    sql.bind_null_param("_null");

    auto check = [&](const std::string& pattern, const std::string& expect) {
        assert_equals(expect, sql.expand(pattern), "Invalid SQL expansion");
    };
    check("?", "'select '''");
    check(":2", "'from'");
    check(":6", "0");
    check(":user_id", "'23'");
    check(":bool", "1");
    check(":_null", "NULL");

    check("select :1 :2 :3 :4 :5 :6", "select 'select ''' 'from' '23' 44 1 0");
    check("select ? ? ? ? ? ?", "select 'select ''' 'from' '23' 44 1 0");
    check("select ? :2 :user_id :object_23_identifier :bool :6",
          "select 'select ''' 'from' '23' 44 1 0");
    check("select \\:1 \\:2 \\:3 \\:4 \\:5 \\:6", "select :1 :2 :3 :4 :5 :6");
}

void test_expand_error() {
    List sql;
    auto check = [&](const std::string& pattern, const std::string& expect) {
        assert_equals(expect, sql.expand(pattern), "Invalid SQL expansion");
    };
    check(":<", "<");
    check(":234", "");
    check(":name", "");
    check("select :", "select :");
}

void test_expand_types() {
    List sql;
    TestDialect d;
    sql.set_dialect(&d);
    sql.bind_param(1, 2.5);
    sql.bind_param(2, -1.0);
    sql.bind_param(3, 10000000000000LL);
    sql.bind_param("tok", Token{"NOW()"});
    sql.bind_param("ids", utils::IdentifierVector{1, 2, 3});
    sql.bind_param("blob", create_blob(std::vector<std::uint8_t>{'a', '\'', '\n'}));
    sql.bind_param("ent", EntityType{7});
    sql.bind_param(8, EntityType{9});

    assert_equals(" 2.50000000000000E+00", sql.expand(":1"), "Long_Float image");
    assert_equals("-1.00000000000000E+00", sql.expand(":2"), "Long_Float image");
    assert_equals("10000000000000", sql.expand(":3"), "Long_Long_Integer image");
    assert_equals("NOW()", sql.expand(":tok"), "Token is injected verbatim");
    assert_equals(" 1, 2, 3", sql.expand(":ids"), "Identifier list uses 'Image");
    assert_equals("'a\\'\\n'", sql.expand(":blob"), "Blob escaped by dialect");
    assert_equals("7", sql.expand(":ent"), "Entity_Type by name");
    assert_equals("9", sql.expand(":8"), "Entity_Type by position");

    Time t = std::chrono::system_clock::from_time_t(0) + std::chrono::milliseconds(120);
    sql.bind_param("d", t);
    assert_equals("'1970-01-01 00:00:00.12'", sql.expand(":d"), "Date image");
}

void test_expand_with_expander() {
    List sql;
    TestDialect d;
    MapExpander c;
    sql.set_expander(&c);
    auto& m = c.groups["test-group"];
    auto& p = c.groups["G2"];
    m["value-1"] = 123;
    m["2"] = 2;
    m["a name"] = 10;
    p["1"] = 10;
    p["a"] = 0;
    p["c"] = 1;
    sql.set_dialect(&d);

    auto check = [&](const std::string& content, const std::string& expect) {
        assert_equals(expect, sql.expand(content), "Invalid expand for SQL '" + content + "'");
    };
    check("$test-group[2]", "2");
    check("$test-group[a name]", "10");
    check("SELECT * FROM user WHERE id = $test-group[2]+$test-group[value-1]",
          "SELECT * FROM user WHERE id = 2+123");
    check("SELECT * FROM user WHERE id = $G2[a]+$test-group[value-1]",
          "SELECT * FROM user WHERE id = 0+123");
    p["a"] = 1;
    check("SELECT * FROM user WHERE id = $G2[a]+$test-group[value-1]",
          "SELECT * FROM user WHERE id = 1+123");
    check("SELECT * FROM user WHERE id = 2$G2[titi]+$test[value-1]1",
          "SELECT * FROM user WHERE id = 2+1");
    p.erase("a");
    check("SELECT * FROM user WHERE id = $G2[a]+$test-group[value-1]",
          "SELECT * FROM user WHERE id = +123");
}

void test_add_parameter_positions() {
    List sql;
    sql.bind_param(1, 10);
    sql.bind_param(2, 20);
    sql.bind_param(1, 11);  // replace
    assert_equals(2, static_cast<long long>(sql.length()), "replace keeps length");
    assert_equals(11, sql.element(1).num(), "replaced value");
    bool threw = false;
    try {
        sql.bind_param(5, 50);
    } catch (const std::out_of_range&) {
        threw = true;
    }
    harness::assert_true(threw, "gap in positions raises out_of_range (Constraint_Error)");
}

}  // namespace

int main() {
    ado::log::set_sink([](const std::string&, const std::string&) {});
    harness::Suite s;
    s.add("Test ADO.Parameters.Expand", test_expand_sql);
    s.add("Test ADO.Parameters.Expand (invalid params)", test_expand_error);
    s.add("Test ADO.Parameters.Expand (types)", test_expand_types);
    s.add("Test ADO.Parameters.Add_Param (Boolean)", [] { test_add_param(false, "Boolean"); });
    s.add("Test ADO.Parameters.Add_Param (Integer)", [] { test_add_param(10, "Integer"); });
    s.add("Test ADO.Parameters.Add_Param (Long_Long_Integer)",
          [] { test_add_param(10000000000000LL, "Long_Long_Integer"); });
    s.add("Test ADO.Parameters.Add_Param (Identifier)",
          [] { test_add_param(Identifier{100}, "Identifier"); });
    s.add("Test ADO.Parameters.Add_Param (Calendar)",
          [] { test_add_param(std::chrono::system_clock::now(), "Time"); });
    s.add("Test ADO.Parameters.Add_Param (String)",
          [] { test_add_param(std::string("0123456789ABCDEF"), "String"); });
    s.add("Test ADO.Parameters.Bind_Param (Boolean)", [] { test_bind_param(false, "Boolean"); });
    s.add("Test ADO.Parameters.Bind_Param (Integer)", [] { test_bind_param(10, "Integer"); });
    s.add("Test ADO.Parameters.Bind_Param (Long_Long_Integer)",
          [] { test_bind_param(10000000000000LL, "Long_Long_Integer"); });
    s.add("Test ADO.Parameters.Bind_Param (Identifier)",
          [] { test_bind_param(Identifier{100}, "Identifier"); });
    s.add("Test ADO.Parameters.Bind_Param (Calendar)",
          [] { test_bind_param(std::chrono::system_clock::now(), "Time"); });
    s.add("Test ADO.Parameters.Bind_Param (String)",
          [] { test_bind_param(std::string("0123456789ABCDEF"), "String"); });
    s.add("Test ADO.Parameters.Bind_Param (Entity_Type)",
          [] { test_bind_param(EntityType{100}, "Entity_Type"); });
    s.add("Test ADO.Parameters.Expand (cache expander)", test_expand_with_expander);
    s.add("Test ADO.Parameters.Add_Parameter (positions)", test_add_parameter_positions);
    return s.run();
}
