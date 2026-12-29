mod hover;
mod scene;

use gpui::{ListAlignment, ListOffset, ListState, px};
use std::{hint::black_box, time::Instant};

const ROWS: usize = 50000;

fn list() -> ListState {
    let state = ListState::new(0, ListAlignment::Top, px(0.));
    state.reset_with_uniform_height(ROWS, px(24.));
    state
}

fn anchor(state: &ListState) -> u64 {
    let top = state.logical_scroll_top();
    ((top.item_ix as u64) << 32) | u64::from(f32::from(top.offset_in_item).to_bits())
}

fn open(frame: u32) -> u64 {
    let state = list();
    state.scroll_by(px((frame * 193 + 1) as f32));
    anchor(&state)
}

fn scroll(state: &ListState, frame: u32, jump: bool) -> u64 {
    state.scroll_to(ListOffset {
        item_ix: 0,
        offset_in_item: px(0.),
    });
    let mut last = 0;
    let mut hash = 0u64;
    for i in 0..512 {
        let target = if jump {
            1 + (i * 73939 + frame * 977) % 1199000
        } else {
            1 + (i.min(512 - i) * 37 + frame % 24)
        };
        state.scroll_by(px(target as f32 - last as f32));
        hash = hash.wrapping_mul(257).wrapping_add(anchor(state));
        last = target;
    }
    hash
}

fn restore(state: &ListState, frame: u32) -> u64 {
    let mut hash = 0u64;
    for i in 0..512 {
        state.scroll_to(ListOffset {
            item_ix: ((i * 1877 + frame * 73) % 49960) as usize,
            offset_in_item: px(((i + frame) % 24) as f32),
        });
        let top = -state.scroll_px_offset_for_scrollbar().y;
        hash = hash
            .wrapping_mul(257)
            .wrapping_add(f32::from(top).to_bits() as u64);
    }
    hash
}

fn measure(name: &str, run: impl Fn(u32) -> u64) {
    for frame in 0..40 {
        let start = Instant::now();
        let checksum = black_box(run(black_box(frame)));
        let ns = start.elapsed().as_nanos();
        println!("{name} {frame} {checksum} {ns}");
    }
}

fn main() {
    measure("open", open);
    let state = list();
    measure("wheel", |f| scroll(&state, f, false));
    measure("jump", |f| scroll(&state, f, true));
    measure("restore", |f| restore(&state, f));
    measure("hover", hover::run);
    measure("scene", scene::run);
}
