# snowflake-rs

Rust modernization of the ADO Snowflake ID generator
(`ADO.Sequences.Snowflake`, introduced in ADO v2.5.0). The Ada code in this
repository is untouched; this directory is a standalone Cargo workspace:

- `crates/snowflake-core` — pure-logic, lock-free generator (no I/O)
- `crates/snowflake-svc` — Axum HTTP service exposing named generators

## Ada → Rust mapping

| Ada (`src/ado-sequences-snowflake.ads/.adb`) | Rust |
|---|---|
| generic `Node_Bits`, `Sequence_Bits` | `Layout { node_bits, sequence_bits }` |
| `Dynamic_Predicate => Sequence_Bits + Node_Bits < 32` | `Layout::new` validation |
| defaults `Node_Bits => 10, Sequence_Bits => 12` | `Layout::default()` |
| `Node_Last`, `Sequence_Last`, `Timestamp_Last` | `Layout::max_node/max_sequence/max_timestamp` |
| `Create_Snowflake_Generator (Factory, Name, Epoch, Node)` | `SnowflakeGenerator::new(layout, epoch, node_id)` |
| `Allocate (Gen, Session, Id)` | `SnowflakeGenerator::next_id() -> Result<u64, Error>` |
| `Factory.Set_Generator (S)` / `S.Allocate (name, Id)` | `Registry::set_generator` / `Registry::allocate` |
| — (not present) | `decompose(layout, id) -> Parts` |

The bit layout is identical: `[timestamp ms since epoch | node | sequence]`,
so IDs produced with the same layout/epoch/node decompose the same way as the
Ada generator's (`cargo run --example parity` demonstrates this with the Ada
test configuration: `Node_Bits => 10, Sequence_Bits => 12`, nodes 10 and 11).

## Deficiencies in the Ada version fixed here

| # | Ada behavior | Rust behavior | Regression test |
|---|---|---|---|
| 1 | `Gen.Sequence + 1` raises `Constraint_Error` after 2^Sequence_Bits IDs in one ms | waits for the next millisecond | `sequence_overflow_waits_instead_of_erroring` |
| 2 | backwards clock silently duplicates IDs | `Error::ClockDrift` beyond a 10 ms tolerance | `backwards_clock_returns_clock_drift` |
| 3 | not internally thread-safe (external locking required) | lock-free CAS on a single `AtomicU64` | `concurrent_generation_yields_zero_duplicates` (16 threads, 1M IDs, 0 dups) |
| 4 | future epoch / out-of-range node silently misbehave | rejected at construction | `future_epoch_and_bad_node_rejected` |

## Benchmarks

`cargo bench` (criterion), default layout (12 sequence bits):

| Benchmark | Throughput |
|---|---|
| single thread | ~4.09M IDs/sec |
| 8 threads, shared generator | ~4.09M IDs/sec |

Both saturate the layout's theoretical ceiling of 4,096 IDs per millisecond
(= 4.096M IDs/sec): the generator is not the bottleneck, the bit layout is.
Wider sequence fields raise the ceiling proportionally.

## Service

Configuration is via environment variables only:

| Variable | Meaning |
|---|---|
| `SNOWFLAKE_NODE_ID` | node/machine ID (required) |
| `SNOWFLAKE_EPOCH` | epoch, unix milliseconds (required) |
| `SNOWFLAKE_NODE_BITS` | node bits (default 10) |
| `SNOWFLAKE_SEQ_BITS` | sequence bits (default 12) |
| `SNOWFLAKE_LISTEN` | listen address (default `0.0.0.0:8080`) |

```sh
SNOWFLAKE_NODE_ID=7 SNOWFLAKE_EPOCH=1735689600000 cargo run -p snowflake-svc

# Allocate 5 IDs for the "user" table (mirrors S.Allocate ("user", Id)):
curl -X POST 'http://localhost:8080/v1/ids?name=user&count=5'

# Decompose an ID:
curl 'http://localhost:8080/v1/ids/17293822569102704647/decompose'

# Health:
curl 'http://localhost:8080/healthz'
```

### Security hardening (STIG / NIST 800-53)

- Whitelist input validation: `name` must match `^[a-zA-Z0-9_-]{1,64}$`,
  `count` must be 1..=1000; anything else is a generic 400 (SI-10, V-220631/632).
- Structured JSON audit logging via `tracing` for every allocation and every
  validation failure, including client IP and timestamp (AU-2/AU-3, V-220635).
- Generic error bodies (`{"error":"An error occurred"}`); details only in
  internal logs (SI-11, V-220641).
- Security headers on all responses: HSTS, `X-Frame-Options: DENY`,
  `X-Content-Type-Options: nosniff`, `Content-Security-Policy: default-src 'self'`.
- No hardcoded configuration; env vars only.
- **Deployment requirement (SC-8, V-220634):** terminate TLS 1.2+ in front of
  the service (load balancer or reverse proxy); the container itself serves
  plain HTTP on 8080.

## Build & test

```sh
cargo test                              # unit + parity + property + regression + HTTP tests
cargo clippy --all-targets -- -D warnings
cargo fmt --all --check
cargo bench                             # criterion throughput benchmarks
docker build -t snowflake-svc .         # multi-stage, distroless, non-root
```
