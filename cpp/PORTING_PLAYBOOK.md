# Port an ADO package from Ada to C++ [v1]

## Overview
Port one Ada package of Ada Database Objects (`src/ado-<name>.ads/.adb`) to
C++17 under `cpp/`, with a parity test derived from the Ada regression test,
and open a PR. Run once per row of the manifest in `cpp/MIGRATION.md`.

## What's Needed From User
- The Ada package name to port (e.g. `ADO.Caches`)
- Optionally, a PR to base the work on if the previous manifest row is not merged yet

<phase name="Inventory" id="1">
## Inventory

1. Read `cpp/MIGRATION.md` and confirm every package the target depends on
   (its `with` clauses) is already marked **done**. If not, stop and report.
2. Read the Ada spec and body and the matching `regtests/src/ado-<name>-tests.adb`.
3. List every public subprogram, type and constant; note Ada idioms that need a
   mapping decision (tagged types, discriminated records, controlled types,
   access types, generics, exceptions, `'Image` formatting).

<verification>
- All dependencies of the target package are marked done in the manifest
- Every public declaration of the Ada spec is listed with its planned C++ equivalent
- The regression test for the package has been read and its expected values noted
</verification>
</phase>

<phase name="Port" id="2">
## Port

1. Create `cpp/include/ado/<name>.hpp` and `cpp/src/<name>.cpp` in namespace
   `ado::<name>`, following the type mapping table in `cpp/MIGRATION.md`.
2. Keep Ada semantics (1-based positions, `'Image` leading space, `NULL`
   rendering, exception → `std::runtime_error`-derived type with the same name).
3. Add the sources to `add_library(ado ...)` in `cpp/CMakeLists.txt`.
4. Build with the project's warning flags (`-Werror`) and fix all diagnostics.

<verification>
- `cmake --build cpp/build` succeeds with zero warnings
- No public Ada subprogram was dropped without a note in MIGRATION.md
- No new third-party dependency was introduced
</verification>
</phase>

<phase name="Parity tests" id="3">
## Parity tests

1. Port `regtests/src/ado-<name>-tests.adb` to `cpp/tests/test_<name>.cpp`
   using `cpp/tests/harness.hpp`; copy expected strings verbatim from Ada.
2. Register the executable in the `foreach` loop of `cpp/CMakeLists.txt`.
3. Run `ctest --test-dir cpp/build --output-on-failure`.
4. If a test fails, decide whether the C++ port or the test expectation is
   wrong by re-reading the Ada body — never change an expectation to make the
   port pass unless the Ada code demonstrably produces the new value.
5. Regression check of the whole tree: run the full CTest suite (not just the
   new executable) and, if GNAT is installed, `make build test` for the Ada
   side to prove the Ada reference is untouched. ADO has no frontend, so the
   org's "record the UI still working" step is replaced by attaching the CTest
   and Ada test logs to the PR.

<verification>
- Every `T_*` procedure in the Ada test has a C++ counterpart
- All CTest suites pass locally
- Any intentional behavioural difference is documented in MIGRATION.md "Component notes"
</verification>
</phase>

<phase name="Deliver" id="4">
## Deliver

1. Update the manifest row status to **done** and add component notes.
2. Commit with a message containing `feature` (e.g. `feature: port ADO.Caches to C++`).
3. Open a PR titled `Port ADO.<Name> (Ada→C++)`; describe mapping decisions and
   link the Ada regtest that was mirrored. End the description with
   `Devin-Org: engineering` on its own line.

<verification>
- MIGRATION.md manifest and notes are updated
- CI workflow `cpp.yml` is green on the PR
- PR description ends with the `Devin-Org: engineering` line
</verification>
</phase>

## Specifications
- The Ada sources in `src/` are never modified by a porting PR.
- Ada regression tests are never modified; the C++ test mirrors them.

## Advice and Pointers
- `Long_Float'Image` → `ado::parameters::ada_image_float`; `Integer'Image` →
  `ado::utils::ada_image`.
- `Ada.Calendar.Formatting.Image` → `ado::parameters::image_time`.
- Use `std::variant` for discriminated records and `std::shared_ptr` for
  `Ada.Finalization.Controlled` reference types.

## Forbidden Actions
- Do not port more than one manifest row per PR.
- Do not add a database client library before phase 6 of the manifest.
- Do not change expected values in tests to match the port.
