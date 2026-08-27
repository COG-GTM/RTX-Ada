//! Ports of the assertions in the Ada test
//! `regtests/src/ado-sequences-tests.adb::Test_Snowflake_Factory`.

use std::time::{Duration, SystemTime};

use snowflake_core::{Layout, Registry, SnowflakeGenerator};

fn ada_test_epoch() -> SystemTime {
    // The Ada test uses Ada.Calendar.Clock as epoch; use "now minus 1s".
    SystemTime::now() - Duration::from_secs(1)
}

/// Ada: 1_000 allocations on "user", each strictly greater than the previous.
#[test]
fn ids_strictly_increase() {
    let generator =
        SnowflakeGenerator::new(Layout::default(), ada_test_epoch(), 10).expect("generator");
    let mut prev = generator.next_id().expect("id");
    for _ in 0..1_000 {
        let id = generator.next_id().expect("id");
        assert_ne!(id, prev, "Invalid id was allocated");
        assert!(id > prev, "Snowflake ID is not increasing");
        prev = id;
    }
}

/// Ada: interleaved "user" (node 10) and "post" (node 11) allocations never collide.
#[test]
fn different_nodes_never_collide() {
    let epoch = ada_test_epoch();
    let registry = Registry::new();
    registry.set_generator(
        "user",
        SnowflakeGenerator::new(Layout::default(), epoch, 10).expect("generator"),
    );
    registry.set_generator(
        "post",
        SnowflakeGenerator::new(Layout::default(), epoch, 11).expect("generator"),
    );
    for _ in 0..1_000 {
        let post_id = registry.allocate("post").expect("registered").expect("id");
        let user_id = registry.allocate("user").expect("registered").expect("id");
        assert_ne!(post_id, user_id, "Invalid id allocation");
    }
}

/// Ada: the factory resolves generators by name (`Set_Generator` / `Allocate`).
#[test]
fn registry_resolves_by_name() {
    let registry = Registry::new();
    registry.set_generator(
        "user",
        SnowflakeGenerator::new(Layout::default(), ada_test_epoch(), 1).expect("generator"),
    );
    assert!(registry.contains("user"));
    assert!(!registry.contains("post"));
    assert!(registry.allocate("user").is_some());
    assert!(registry.allocate("post").is_none());
}
