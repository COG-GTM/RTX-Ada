//! Lock-free Snowflake ID generator.
//!
//! Rust port of the Ada `ADO.Sequences.Snowflake` generic package.
//! IDs are 64-bit values laid out as:
//!
//! ```text
//! [ timestamp (ms since epoch) | node ID | sequence ]
//!     64 - node_bits - seq_bits    node_bits   sequence_bits
//! ```
//!
//! The Ada generic parameters `Node_Bits` / `Sequence_Bits` map to [`Layout`].

use std::collections::HashMap;
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::RwLock;
use std::time::{Duration, SystemTime, UNIX_EPOCH};

/// Maximum tolerated backwards clock movement before reporting an error.
pub const CLOCK_DRIFT_TOLERANCE_MS: u64 = 10;

/// Errors returned by layout validation and ID generation.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Error {
    /// `node_bits + sequence_bits` must be in `1..32` and each part non-zero.
    InvalidLayout { node_bits: u8, sequence_bits: u8 },
    /// The configured epoch is in the future.
    EpochInFuture,
    /// The node ID does not fit in `node_bits`.
    NodeOutOfRange { node_id: u64, max: u64 },
    /// The system clock moved backwards beyond the tolerated drift.
    ClockDrift { last_ms: u64, now_ms: u64 },
    /// The timestamp no longer fits in the timestamp field.
    TimestampOverflow,
}

impl std::fmt::Display for Error {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Error::InvalidLayout {
                node_bits,
                sequence_bits,
            } => write!(
                f,
                "invalid layout: node_bits={node_bits} sequence_bits={sequence_bits} \
                 (each must be > 0 and node_bits + sequence_bits < 32)"
            ),
            Error::EpochInFuture => write!(f, "epoch is in the future"),
            Error::NodeOutOfRange { node_id, max } => {
                write!(f, "node id {node_id} out of range (max {max})")
            }
            Error::ClockDrift { last_ms, now_ms } => {
                write!(f, "clock moved backwards: last={last_ms}ms now={now_ms}ms")
            }
            Error::TimestampOverflow => write!(f, "timestamp overflow"),
        }
    }
}

impl std::error::Error for Error {}

/// Bit layout configuration, mirroring the Ada generic parameters
/// `Node_Bits` and `Sequence_Bits` and the Ada `Dynamic_Predicate`
/// `Sequence_Bits + Node_Bits < 32`.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Layout {
    node_bits: u8,
    sequence_bits: u8,
}

impl Default for Layout {
    /// The Ada defaults: `Node_Bits => 10, Sequence_Bits => 12`.
    fn default() -> Self {
        Layout {
            node_bits: 10,
            sequence_bits: 12,
        }
    }
}

impl Layout {
    pub fn new(node_bits: u8, sequence_bits: u8) -> Result<Self, Error> {
        if node_bits == 0 || sequence_bits == 0 || node_bits as u16 + sequence_bits as u16 >= 32 {
            return Err(Error::InvalidLayout {
                node_bits,
                sequence_bits,
            });
        }
        Ok(Layout {
            node_bits,
            sequence_bits,
        })
    }

    pub fn node_bits(&self) -> u8 {
        self.node_bits
    }

    pub fn sequence_bits(&self) -> u8 {
        self.sequence_bits
    }

    /// `Node_Last` in the Ada package.
    pub fn max_node(&self) -> u64 {
        (1u64 << self.node_bits) - 1
    }

    /// `Sequence_Last` in the Ada package.
    pub fn max_sequence(&self) -> u64 {
        (1u64 << self.sequence_bits) - 1
    }

    /// `Timestamp_Last` in the Ada package.
    pub fn max_timestamp(&self) -> u64 {
        let ts_bits = 64 - self.node_bits - self.sequence_bits;
        if ts_bits >= 64 {
            u64::MAX
        } else {
            (1u64 << ts_bits) - 1
        }
    }
}

/// Decomposed parts of a snowflake ID.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Parts {
    /// Milliseconds since the generator's epoch.
    pub timestamp_ms: u64,
    pub node_id: u64,
    pub sequence: u64,
}

/// Split an ID into its `(timestamp, node, sequence)` parts for a layout.
pub fn decompose(layout: Layout, id: u64) -> Parts {
    let seq_mask = layout.max_sequence();
    let node_mask = layout.max_node();
    Parts {
        timestamp_ms: id >> (layout.node_bits + layout.sequence_bits),
        node_id: (id >> layout.sequence_bits) & node_mask,
        sequence: id & seq_mask,
    }
}

/// Millisecond clock abstraction; injectable for deterministic tests.
pub trait Clock: Send + Sync {
    /// Current time as milliseconds since the Unix epoch.
    fn now_unix_millis(&self) -> u64;
}

/// Real wall-clock time.
#[derive(Debug, Default, Clone, Copy)]
pub struct SystemClock;

impl Clock for SystemClock {
    fn now_unix_millis(&self) -> u64 {
        SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .map(|d| d.as_millis() as u64)
            .unwrap_or(0)
    }
}

/// Lock-free Snowflake ID generator.
///
/// The Ada `Snowflake_Generator` record keeps `Cur_Tms` and `Sequence` as
/// separate mutable fields protected by external locking; here both are
/// packed into a single [`AtomicU64`] (`timestamp << sequence_bits | sequence`)
/// updated with a CAS loop, making `next_id` safe to call from any number of
/// threads without a lock.
pub struct SnowflakeGenerator<C: Clock = SystemClock> {
    layout: Layout,
    node_part: u64,
    epoch_ms: u64,
    /// Packed `(timestamp_ms << sequence_bits) | sequence`.
    state: AtomicU64,
    clock: C,
}

impl SnowflakeGenerator<SystemClock> {
    /// Create a generator using the system clock.
    ///
    /// Mirrors the Ada `Create_Snowflake_Generator`, with the validation the
    /// Ada version lacks: a future epoch or out-of-range node is rejected.
    pub fn new(layout: Layout, epoch: SystemTime, node_id: u64) -> Result<Self, Error> {
        Self::with_clock(layout, epoch, node_id, SystemClock)
    }
}

impl<C: Clock> SnowflakeGenerator<C> {
    /// Create a generator with a custom clock (used by tests).
    pub fn with_clock(
        layout: Layout,
        epoch: SystemTime,
        node_id: u64,
        clock: C,
    ) -> Result<Self, Error> {
        if node_id > layout.max_node() {
            return Err(Error::NodeOutOfRange {
                node_id,
                max: layout.max_node(),
            });
        }
        let epoch_ms = epoch
            .duration_since(UNIX_EPOCH)
            .map_err(|_| Error::EpochInFuture)?
            .as_millis() as u64;
        if epoch_ms > clock.now_unix_millis() {
            return Err(Error::EpochInFuture);
        }
        Ok(SnowflakeGenerator {
            layout,
            node_part: node_id << layout.sequence_bits,
            epoch_ms,
            state: AtomicU64::new(0),
            clock,
        })
    }

    pub fn layout(&self) -> Layout {
        self.layout
    }

    /// Split an ID generated by this generator into its parts.
    pub fn decompose(&self, id: u64) -> Parts {
        decompose(self.layout, id)
    }

    /// Allocate the next ID (the Ada `Allocate` procedure).
    ///
    /// Differences from the Ada version:
    /// - sequence overflow waits for the next millisecond instead of raising
    ///   `Constraint_Error`;
    /// - a backwards clock beyond [`CLOCK_DRIFT_TOLERANCE_MS`] returns
    ///   [`Error::ClockDrift`] instead of silently emitting duplicates;
    /// - the update is lock-free and thread-safe.
    pub fn next_id(&self) -> Result<u64, Error> {
        let seq_bits = self.layout.sequence_bits;
        let max_seq = self.layout.max_sequence();
        loop {
            let now_ms = self.clock.now_unix_millis().saturating_sub(self.epoch_ms);
            let state = self.state.load(Ordering::Acquire);
            let last_ts = state >> seq_bits;
            let last_seq = state & max_seq;

            let (ts, seq) = if now_ms > last_ts {
                (now_ms, 0)
            } else if last_ts - now_ms <= CLOCK_DRIFT_TOLERANCE_MS {
                // Same millisecond (or tolerable drift): bump the sequence.
                if last_seq == max_seq {
                    // Sequence exhausted for this millisecond: wait it out.
                    std::thread::sleep(Duration::from_micros(100));
                    continue;
                }
                (last_ts, last_seq + 1)
            } else {
                return Err(Error::ClockDrift {
                    last_ms: last_ts,
                    now_ms,
                });
            };

            if ts > self.layout.max_timestamp() {
                return Err(Error::TimestampOverflow);
            }

            let new_state = (ts << seq_bits) | seq;
            if self
                .state
                .compare_exchange_weak(state, new_state, Ordering::AcqRel, Ordering::Acquire)
                .is_ok()
            {
                let id = (ts << (self.layout.node_bits + seq_bits)) | self.node_part | seq;
                return Ok(id);
            }
        }
    }
}

/// Named-generator registry mirroring ADO's session factory
/// (`Set_Generator (name)` / `Allocate (name)`).
pub struct Registry<C: Clock = SystemClock> {
    generators: RwLock<HashMap<String, SnowflakeGenerator<C>>>,
}

impl<C: Clock> Default for Registry<C> {
    fn default() -> Self {
        Registry {
            generators: RwLock::new(HashMap::new()),
        }
    }
}

impl<C: Clock> Registry<C> {
    pub fn new() -> Self {
        Self::default()
    }

    /// Register a generator under a name (the Ada `Set_Generator`).
    pub fn set_generator(&self, name: &str, generator: SnowflakeGenerator<C>) {
        self.generators
            .write()
            .expect("registry lock poisoned")
            .insert(name.to_string(), generator);
    }

    pub fn contains(&self, name: &str) -> bool {
        self.generators
            .read()
            .expect("registry lock poisoned")
            .contains_key(name)
    }

    /// Allocate an ID from the named generator (the Ada `Allocate`).
    pub fn allocate(&self, name: &str) -> Option<Result<u64, Error>> {
        self.generators
            .read()
            .expect("registry lock poisoned")
            .get(name)
            .map(|g| g.next_id())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn default_layout_matches_ada_defaults() {
        let layout = Layout::default();
        assert_eq!(layout.node_bits(), 10);
        assert_eq!(layout.sequence_bits(), 12);
        assert_eq!(layout.max_sequence(), 4095);
        assert_eq!(layout.max_node(), 1023);
    }

    #[test]
    fn layout_rejects_invalid_bit_counts() {
        assert!(Layout::new(0, 12).is_err());
        assert!(Layout::new(10, 0).is_err());
        assert!(Layout::new(16, 16).is_err());
        assert!(Layout::new(20, 12).is_err());
        assert!(Layout::new(10, 12).is_ok());
        assert!(Layout::new(13, 10).is_ok());
    }
}
