use std::sync::Arc;
use std::time::{Duration, SystemTime};

use criterion::{criterion_group, criterion_main, Criterion, Throughput};
use snowflake_core::{Layout, SnowflakeGenerator};

fn single_thread(c: &mut Criterion) {
    let epoch = SystemTime::now() - Duration::from_secs(60);
    let generator = SnowflakeGenerator::new(Layout::default(), epoch, 1).expect("generator");
    let mut group = c.benchmark_group("throughput");
    group.throughput(Throughput::Elements(1));
    group.bench_function("single_thread_next_id", |b| {
        b.iter(|| generator.next_id().expect("id"))
    });
    group.finish();
}

fn multi_thread(c: &mut Criterion) {
    const THREADS: usize = 8;
    const IDS_PER_THREAD: u64 = 10_000;
    let epoch = SystemTime::now() - Duration::from_secs(60);
    let generator = Arc::new(SnowflakeGenerator::new(Layout::default(), epoch, 1).expect("gen"));
    let mut group = c.benchmark_group("throughput");
    group.throughput(Throughput::Elements(THREADS as u64 * IDS_PER_THREAD));
    group.sample_size(10);
    group.bench_function("eight_threads_next_id", |b| {
        b.iter(|| {
            let handles: Vec<_> = (0..THREADS)
                .map(|_| {
                    let generator = Arc::clone(&generator);
                    std::thread::spawn(move || {
                        for _ in 0..IDS_PER_THREAD {
                            generator.next_id().expect("id");
                        }
                    })
                })
                .collect();
            for handle in handles {
                handle.join().expect("thread");
            }
        })
    });
    group.finish();
}

criterion_group!(benches, single_thread, multi_thread);
criterion_main!(benches);
