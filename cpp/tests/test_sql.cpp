// ado-sql-tests -- SQL tests (C++ port of regtests/src/ado-sql-tests.adb, extended
// with Query / Update_Query generation checks)
// SPDX-License-Identifier: Apache-2.0
#include <set>

#include "ado/log.hpp"
#include "ado/sql.hpp"
#include "harness.hpp"

using namespace ado;
using harness::assert_equals;

#ifndef ADO_REGTESTS_DIR
#define ADO_REGTESTS_DIR "../regtests"
#endif

namespace {

class SqliteLikeDialect : public dialects::Dialect {
public:
    bool is_reserved(const std::string& name) const override {
        static const std::set<std::string> keywords{"key", "order", "group", "select"};
        return keywords.count(name) != 0;
    }
    char get_identifier_quote() const override { return '`'; }
    void escape_sql(std::string& buffer, const BlobRef& item) const override {
        buffer += "X'";
        static const char* hex = "0123456789ABCDEF";
        for (std::uint8_t c : item->data) {
            buffer += hex[c >> 4];
            buffer += hex[c & 0x0F];
        }
        buffer += '\'';
    }
    using Dialect::escape_sql;
};

void test_read_file() {
    int count = 0;
    auto process = [&](const std::string& sql) {
        assert_equals(")", sql.substr(sql.size() - 1), "statement must end with ')'");
        if (sql.front() == 'I') {
            harness::assert_matches("INSERT .*", sql, "invalid SQL");
        } else {
            harness::assert_matches(".*CREATE TABLE.*", sql, "invalid SQL");
        }
        ++count;
    };
    sql::read_file(std::string(ADO_REGTESTS_DIR) + "/files/read-1.sql", process);
    assert_equals(6, count, "Invalid number of SQL statements");

    count = 0;
    sql::read_file(std::string(ADO_REGTESTS_DIR) + "/files/read-2.sql", process);
    assert_equals(3, count, "Invalid number of SQL statements");
}

void test_buffer() {
    SqliteLikeDialect d;
    sql::Buffer b;
    b.set_dialect(&d);
    b.append("SELECT ");
    b.append_name("key");
    b.append(", ");
    b.append_name("name");
    b.append(" FROM t WHERE id = ");
    b.append_value(42);
    b.append(" AND big = ");
    b.append_value(10000000000000LL);
    assert_equals("SELECT `key`, name FROM t WHERE id = 42 AND big = 10000000000000",
                  b.to_string(), "Buffer content");
    b.clear();
    assert_equals("", b.to_string(), "Buffer cleared");
}

void test_query() {
    SqliteLikeDialect d;
    sql::Query q;
    q.set_dialect(&d);
    q.sql.append("SELECT * FROM user WHERE name = :name AND id = ?");
    q.add_param(5);
    q.bind_param("name", "O'Brien");
    q.set_filter("status = 1");
    q.set_join("LEFT JOIN role r ON r.user_id = user.id");
    assert_equals("SELECT * FROM user WHERE name = 'O''Brien' AND id = 5", q.expand(),
                  "Query expansion");
    harness::assert_true(q.has_filter() && q.has_join(), "filter and join set");

    sql::Query copy;
    copy.set_parameters(q);
    assert_equals("status = 1", copy.get_filter(), "filter copied by Set_Parameters");
    assert_equals("LEFT JOIN role r ON r.user_id = user.id", copy.get_join(),
                  "join copied by Set_Parameters");
    assert_equals(2, static_cast<long long>(copy.length()), "parameters copied");

    q.clear();
    harness::assert_true(!q.has_filter() && !q.has_join() && q.length() == 0 && q.sql.empty(),
                         "Clear resets everything");
}

void test_update_query() {
    SqliteLikeDialect d;
    sql::UpdateQuery u;
    u.set_dialect(&d);
    harness::assert_true(!u.has_save_fields(), "no fields initially");
    u.save_field("name", "Joe");
    u.save_field("order", 3);
    u.save_field("active", true);
    u.save_field("score", 1.5);
    u.save_field("owner", Identifier{77});
    u.save_field("kind", EntityType{2});
    u.save_null_field("deleted_at");
    harness::assert_true(u.has_save_fields(), "fields recorded");

    u.sql.append("UPDATE user SET ");
    u.append_fields();
    u.sql.append(" WHERE id = ?");
    u.add_param(9);
    assert_equals(
        "UPDATE user SET name = 'Joe',`order` = 3,active = 1,score =  1.50000000000000E+00,"
        "owner = 77,kind = 2,deleted_at = NULL WHERE id = 9",
        u.expand(), "UPDATE statement");
}

void test_insert_query() {
    SqliteLikeDialect d;
    sql::UpdateQuery u;
    u.set_dialect(&d);
    u.set_insert_mode();
    u.save_field("id", Identifier{1});
    u.save_field("name", "Ann");
    u.save_field("data", create_blob(std::vector<std::uint8_t>{0x01, 0xAB}));
    u.sql.append("INSERT INTO user (");
    u.append_fields();
    u.sql.append(") VALUES (");
    u.append_fields(true);
    u.sql.append(")");
    assert_equals("INSERT INTO user (id,name,data) VALUES (1,'Ann',X'01AB')", u.expand(),
                  "INSERT statement");
}

}  // namespace

int main() {
    ado::log::set_sink([](const std::string&, const std::string&) {});
    harness::Suite s;
    s.add("Test ADO.SQL.Read_File", test_read_file);
    s.add("Test ADO.SQL.Buffer", test_buffer);
    s.add("Test ADO.SQL.Query", test_query);
    s.add("Test ADO.SQL.Update_Query (update)", test_update_query);
    s.add("Test ADO.SQL.Update_Query (insert)", test_insert_query);
    return s.run();
}
