//! Regression tests for each documented deficiency of the Ada implementation.

use std::collections::HashSet;
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::Arc;
use std::time::{Duration, SystemTime};

use snowflake_core::{Clock, Error, Layout, SnowflakeGenerator};

/// A test clock whose reading is controlled by the test.
#[derive(Clone, Default)]
struct MockClock {
    now_ms: Arc<AtomicU64>,
}

impl MockClock {
    fn set(&self, ms: u64) {
        self.now_ms.store(ms, Ordering::SeqCst);
    }
}

impl Clock for MockClock {
    fn now_unix_millis(&self) -> u64 {
        self.now_ms.load(Ordering::SeqCst)
    }
}

/// Deficiency #1: the Ada version raises `Constraint_Error` when more than
/// 2^Sequence_Bits IDs are requested in one millisecond. The Rust version
/// waits for the next millisecond instead.
#[test]
fn sequence_overflow_waits_instead_of_erroring() {
    let layout = Layout::new(10, 4).expect("layout"); // 16 IDs per millisecond
    let epoch = SystemTime::now() - Duration::from_secs(1);
    let generator = SnowflakeGenerator::new(layout, epoch, 1).expect("generator");
    let burst = layout.max_sequence() + 2; // 2^sequence_bits + 1 allocations
    let mut prev = 0u64;
    for _ in 0..burst {
        let id = generator.next_id().expect("burst allocation must not fail");
        assert!(id > prev);
        prev = id;
    }
}

/// Deficiency #2: the Ada version silently generates duplicates when the
/// clock moves backwards. The Rust version returns `Error::ClockDrift`.
#[test]
fn backwards_clock_returns_clock_drift() {
    let clock = MockClock::default();
    clock.set(1_000_000);
    let generator =
        SnowflakeGenerator::with_clock(Layout::default(), SystemTime::UNIX_EPOCH, 1, clock.clone())
            .expect("generator");
    generator.next_id().expect("first id");

    // Move the clock backwards beyond the tolerance.
    clock.set(1_000_000 - 5_000);
    match generator.next_id() {
        Err(Error::ClockDrift { .. }) => {}
        other => panic!("expected ClockDrift, got {other:?}"),
    }

    // Once the clock recovers, generation resumes.
    clock.set(1_000_001);
    generator.next_id().expect("id after recovery");
}

/// Small backwards drift (within tolerance) is absorbed without duplicates.
#[test]
fn small_drift_within_tolerance_is_absorbed() {
    let clock = MockClock::default();
    clock.set(1_000_000);
    let generator =
        SnowflakeGenerator::with_clock(Layout::default(), SystemTime::UNIX_EPOCH, 1, clock.clone())
            .expect("generator");
    let first = generator.next_id().expect("id");
    clock.set(1_000_000 - 2); // within CLOCK_DRIFT_TOLERANCE_MS
    let second = generator.next_id().expect("id");
    assert!(second > first);
}

/// Deficiency #3: the Ada version is not internally thread-safe. The Rust
/// version is lock-free: 16 threads generating 1M IDs total produce zero
/// duplicates.
#[test]
fn concurrent_generation_yields_zero_duplicates() {
    const THREADS: usize = 16;
    const IDS_PER_THREAD: usize = 62_500; // 16 * 62_500 = 1_000_000

    let epoch = SystemTime::now() - Duration::from_secs(1);
    let generator =
        Arc::new(SnowflakeGenerator::new(Layout::default(), epoch, 3).expect("generator"));

    let handles: Vec<_> = (0..THREADS)
        .map(|_| {
            let generator = Arc::clone(&generator);
            std::thread::spawn(move || {
                (0..IDS_PER_THREAD)
                    .map(|_| generator.next_id().expect("id"))
                    .collect::<Vec<u64>>()
            })
        })
        .collect();

    let mut seen = HashSet::with_capacity(THREADS * IDS_PER_THREAD);
    for handle in handles {
        for id in handle.join().expect("thread") {
            assert!(seen.insert(id), "duplicate ID generated: {id}");
        }
    }
    assert_eq!(seen.len(), THREADS * IDS_PER_THREAD);
}

/// Deficiency #4: the Ada version accepts a future epoch and out-of-range
/// nodes silently. The Rust version rejects both at construction.
#[test]
fn future_epoch_and_bad_node_rejected() {
    let future = SystemTime::now() + Duration::from_secs(3_600);
    assert_eq!(
        SnowflakeGenerator::new(Layout::default(), future, 1).err(),
        Some(Error::EpochInFuture)
    );

    let epoch = SystemTime::now() - Duration::from_secs(1);
    assert_eq!(
        SnowflakeGenerator::new(Layout::default(), epoch, 1_024).err(),
        Some(Error::NodeOutOfRange {
            node_id: 1_024,
            max: 1_023
        })
    );
    assert!(SnowflakeGenerator::new(Layout::default(), epoch, 1_023).is_ok());
}
