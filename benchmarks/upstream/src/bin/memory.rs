// One list size per fresh Linux process. Keep warmup and probes in sync with memory.c.
use gpui::{ListAlignment, ListState, px};
use std::{env, fs, hint::black_box};

fn anonymous_kib() -> i64 {
    let rollup = fs::read_to_string("/proc/self/smaps_rollup").expect("read smaps_rollup");
    let mut fields = rollup
        .lines()
        .find_map(|line| line.strip_prefix("Anonymous:"))
        .expect("missing Anonymous field")
        .split_whitespace();
    let kib = fields
        .next()
        .unwrap()
        .parse()
        .expect("anonymous RSS in KiB");
    assert_eq!(fields.next(), Some("kB"));
    kib
}

fn probe(rows: usize) -> (ListState, u64) {
    let state = ListState::new(0, ListAlignment::Top, px(0.));
    state.reset_with_uniform_height(rows, px(24.));
    assert_eq!(state.item_count(), rows);
    let mut checksum = 0_u64;
    let mut last = 0;
    // Visit 512 permuted positions, leaving 40 rows for a 960 px viewport.
    // Every pixel offset in both workloads is an exactly representable f32.
    for i in 0..512 {
        let row = (i * 193 % 512) * (rows - 41) / 511;
        let target = row * 24 + 1 + i % 23;
        state.scroll_by(px(target as f32 - last as f32));
        let anchor = state.logical_scroll_top();
        assert_eq!(anchor.item_ix, row);
        assert_eq!(f32::from(anchor.offset_in_item), (target % 24) as f32);
        checksum = checksum.wrapping_mul(257).wrapping_add(target as u64);
        last = target;
    }
    (state, checksum)
}

fn main() {
    let rows = match env::args().nth(1).as_deref() {
        Some("50000") => 50_000,
        Some("500000") => 500_000,
        _ => panic!("expected row count 50000 or 500000"),
    };
    black_box(anonymous_kib());
    drop(black_box(probe(256)));
    let before = anonymous_kib();
    let (state, checksum) = probe(rows);
    let after = anonymous_kib();
    drop(black_box(state));
    println!(
        "{{\"rows\":{rows},\"before_kib\":{before},\"after_kib\":{after},\"delta_kib\":{},\"checksum\":{checksum}}}",
        after - before
    );
}
