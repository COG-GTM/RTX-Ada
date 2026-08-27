//! Prints decomposed IDs using the same layout/epoch/node as the Ada test
//! (`Node_Bits => 10, Sequence_Bits => 12`, nodes 10 and 11) to show
//! bit-for-bit layout compatibility with `ADO.Sequences.Snowflake`.

use std::time::{Duration, SystemTime};

use snowflake_core::{Layout, SnowflakeGenerator};

fn main() {
    let layout = Layout::default(); // Node_Bits => 10, Sequence_Bits => 12
    let epoch = SystemTime::now() - Duration::from_secs(1);

    println!("Layout: node_bits=10 sequence_bits=12 (Ada test configuration)");
    for node in [10u64, 11u64] {
        let generator = SnowflakeGenerator::new(layout, epoch, node).expect("generator");
        println!("-- node {node} (Ada: Create_Snowflake_Generator (..., {node})) --");
        for _ in 0..5 {
            let id = generator.next_id().expect("id");
            let parts = generator.decompose(id);
            println!(
                "id={id:>20}  timestamp_ms={:>6}  node={:>4}  sequence={:>4}  bits={id:064b}",
                parts.timestamp_ms, parts.node_id, parts.sequence
            );
        }
    }
}
