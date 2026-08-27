//! Property tests over arbitrary valid layouts.

use std::time::{Duration, SystemTime};

use proptest::prelude::*;
use snowflake_core::{decompose, Layout, SnowflakeGenerator};

fn valid_layout() -> impl Strategy<Value = Layout> {
    (1u8..=20, 1u8..=20)
        .prop_filter("node_bits + sequence_bits < 32", |(n, s)| n + s < 32)
        .prop_map(|(n, s)| Layout::new(n, s).expect("valid layout"))
}

proptest! {
    /// decompose(next_id()) round-trips node and stays within field bounds.
    #[test]
    fn decompose_round_trips(layout in valid_layout(), node_seed in any::<u64>()) {
        let node_id = node_seed % (layout.max_node() + 1);
        let epoch = SystemTime::now() - Duration::from_secs(60);
        let generator = SnowflakeGenerator::new(layout, epoch, node_id).expect("generator");
        for _ in 0..64 {
            let id = generator.next_id().expect("id");
            let parts = generator.decompose(id);
            prop_assert_eq!(parts.node_id, node_id);
            prop_assert!(parts.sequence <= layout.max_sequence());
            prop_assert!(parts.timestamp_ms <= layout.max_timestamp());
            // Recompose bit-for-bit.
            let recomposed = (parts.timestamp_ms
                << (layout.node_bits() + layout.sequence_bits()))
                | (parts.node_id << layout.sequence_bits())
                | parts.sequence;
            prop_assert_eq!(recomposed, id);
        }
    }

    /// The sequence field never exceeds 2^sequence_bits - 1.
    #[test]
    fn sequence_never_exceeds_max(layout in valid_layout()) {
        let epoch = SystemTime::now() - Duration::from_secs(60);
        let generator = SnowflakeGenerator::new(layout, epoch, 0).expect("generator");
        let burst = (layout.max_sequence() + 2).min(8_192);
        for _ in 0..burst {
            let id = generator.next_id().expect("id");
            prop_assert!(decompose(layout, id).sequence <= layout.max_sequence());
        }
    }

    /// Node IDs above the layout maximum are rejected (Ada deficiency #4).
    #[test]
    fn out_of_range_node_rejected(layout in valid_layout(), extra in 1u64..1_000) {
        let epoch = SystemTime::now() - Duration::from_secs(60);
        let node_id = layout.max_node() + extra;
        prop_assert!(SnowflakeGenerator::new(layout, epoch, node_id).is_err());
    }
}
