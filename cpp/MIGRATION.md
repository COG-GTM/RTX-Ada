# Ada Database Objects — Ada → C++ migration

This directory holds the incremental C++17 port of the Ada Database Objects
(ADO) library found in `../src`. The Ada code stays the reference implementation
until every component below is ported and passes its parity tests; the two
implementations live side by side in the repository for the duration of the
migration.

## Goals and ground rules

- **Behavioural parity first.** Each ported component is validated against the
  Ada regression tests (`../regtests`) re-expressed in C++ (`tests/`). Expected
  strings come from the Ada tests verbatim — the C++ port adapts to them, not
  the other way round.
- **One component per PR.** Follow the order in the manifest; each PR ports a
  package (spec + body + its regtest), extends `CMakeLists.txt`, and updates the
  status table below.
- **Idiomatic C++, Ada semantics.** Ada `tagged`/`interface` types → abstract
  classes; discriminated records → `std::variant`; `Unbounded_String` →
  `std::string`; `Ada.Calendar.Time` → `std::chrono::system_clock::time_point`;
  controlled/ref-counted types → `std::shared_ptr`; 1-based Ada positions are
  kept in public APIs where the Ada API exposes them (parameter positions).
- **No new third-party dependencies** until the driver layer needs the native
  client libraries (`libsqlite3`, `libmysqlclient`, `libpq`).

## Build & test

```sh
cmake -S cpp -B cpp/build -DCMAKE_BUILD_TYPE=Debug
cmake --build cpp/build -j
ctest --test-dir cpp/build --output-on-failure
```

Compiled with `-Wall -Wextra -Wpedantic -Werror`. CI runs the same steps
(`.github/workflows/cpp.yml`).

## Type mapping

| Ada                                  | C++                                              |
|--------------------------------------|--------------------------------------------------|
| `ADO.Int64`, `Long_Long_Integer`     | `ado::Int64` (`long long`)                       |
| `ADO.Identifier` (range -2**47..)    | `ado::Identifier` (`Int64` + `IDENTIFIER_FIRST/LAST`) |
| `ADO.Entity_Type` (0 .. 2**16-1)     | `ado::EntityType` (`std::uint16_t`)              |
| `ADO.Object_Id`                      | `ado::ObjectId`                                  |
| `ADO.Nullable_*`                     | `ado::Nullable<T>` (`std::optional`-like)        |
| `ADO.Blob`, `ADO.Blob_Ref`           | `ado::Blob`, `ado::BlobRef = std::shared_ptr<Blob>` |
| `Ada.Calendar.Time`                  | `ado::Time` (`std::chrono::system_clock::time_point`) |
| `Util.Beans.Objects.Object` (ids)    | `ado::utils::Object` (`std::optional<long long>`) |
| `Util.Log.Loggers`                   | `ado::log` (pluggable sink)                      |
| `Util.Tests` (AUnit)                 | `tests/harness.hpp` + CTest                      |

## Migration manifest

Order follows the package dependency graph (leaves first). Sizes are Ada
spec+body line counts.

| # | Ada package(s)                                         | LOC  | C++ target                         | Status |
|---|--------------------------------------------------------|------|------------------------------------|--------|
| 1 | `ADO`                                                  | 193  | `include/ado/ado.hpp`, `src/ado.cpp` | **done** |
| 1 | `ADO.Utils`                                            | 102  | `utils.hpp/.cpp`                   | **done** |
| 1 | `ADO.Dialects`                                         | 97   | `dialects.hpp/.cpp`                | **done** |
| 1 | `ADO.Parameters`                                       | 1061 | `parameters.hpp/.cpp`              | **done** (`tests/test_parameters.cpp`) |
| 1 | `ADO.SQL`                                              | 667  | `sql.hpp/.cpp`                     | **done** (`tests/test_sql.cpp`) |
| 2 | `ADO.Caches`, `ADO.Caches.Discrete`                    | 353  | `caches.hpp/.cpp`                  | todo |
| 2 | `ADO.Configs`                                          | 437  | `configs.hpp/.cpp`                 | todo |
| 2 | `ADO.Utils.Streams`, `ADO.Utils.Serialize`             | 222  | `utils/streams.hpp`, `utils/serialize.hpp` | todo |
| 3 | `ADO.Schemas`, `.Entities`, `.Databases`               | 1160 | `schemas/*.hpp/.cpp`               | todo |
| 3 | `ADO.Connections`                                      | 324  | `connections.hpp/.cpp`             | todo |
| 3 | `ADO.Statements`, `ADO.Statements.Create`              | 1909 | `statements.hpp/.cpp`              | todo |
| 4 | `ADO.Sessions`, `.Sources`, `.Entities`, `.Factory`    | 1238 | `sessions/*.hpp/.cpp`              | todo |
| 4 | `ADO.Objects`, `ADO.Objects.Cache`                     | 1721 | `objects.hpp/.cpp`                 | todo |
| 4 | `ADO.Queries`, `ADO.Queries.Loaders`                   | 991  | `queries.hpp/.cpp`                 | todo |
| 5 | `ADO.Sequences`, `.HiLo`, `.Snowflake`                 | 759  | `sequences/*.hpp/.cpp`             | todo |
| 5 | `ADO.Audits`, `ADO.Datasets`, `ADO.Model`, `ADO.C`     | 1095 | misc                               | todo |
| 6 | `drivers/` `sqlite/` (SQLite + SQLCipher driver)       |      | `drivers/sqlite/`                  | todo |
| 6 | `drivers/` `mysql/`                                    |      | `drivers/mysql/`                   | todo |
| 6 | `drivers/` `postgresql/`                               |      | `drivers/postgresql/`              | todo |
| 7 | `regtests/` (remaining suites), `samples/`             |      | `tests/`, `samples/`               | todo |

Out of scope for the port: `dynamo.xml` / Dynamo code generation, the Debian
packaging and Alire manifest (Ada-specific build tooling).

## Component notes

### Phase 1 (this PR)

- `ADO.Parameters.Expand` — the SQL expander is ported character-for-character:
  `?` (sequential), `:nnn` (positional, 1-based), `:name`, `$group[name]`
  (via the `Expander` interface) and `\x` escaping. Missing parameters expand to
  the empty string, exactly as the Ada tests require. Named parameters occupy
  list positions, so `?` counts them (Ada behaviour; see `test_query`).
- `Ada.Calendar.Formatting.Image (Include_Time_Fraction => True)` is emitted as
  `YYYY-MM-DD HH:MM:SS.hh` (UTC, two fraction digits) in `image_time`.
- `Long_Float'Image` is reproduced (`' 1.50000000000000E+00'`) so that
  `T_LONG_FLOAT` parameters produce identical SQL.
- `ADO.Parameters.List.Set_Parameters` requires a `List` source; passing another
  `Abstract_List` implementation raises `std::bad_cast`, mirroring the Ada
  view conversion.
- `Util.Log` is replaced by a minimal sink (`log.hpp`) so the library has no
  logging dependency; hosts can route messages to their own logger.

## Porting workflow

See `PORTING_PLAYBOOK.md` for the per-component checklist used to produce each
migration PR.
