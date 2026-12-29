// Keep the scene, pointer paths and hit ordering in sync with hover_bench.h.
use gpui::{Bounds, Pixels, point, px, size};

const COUNT: usize = 2 + 8 * 2 + 36 * 2 + 44 * 14;

pub fn run(frame: u32) -> u64 {
    // Paint order: panes, tabs and close buttons, files and icons, then code.
    let mut rects = [Bounds::<Pixels>::default(); COUNT];
    let mut next = 0;
    let mut add = |x: u32, y: u32, w: u32, h: u32| {
        rects[next] = Bounds::new(
            point(px(x as f32), px(y as f32)),
            size(px(w as f32), px(h as f32)),
        );
        next += 1;
    };
    add(0, 0, 240, 960);
    add(240, 0, 1200, 960);
    for tab in 0..8 {
        let x = 240 + tab * 148;
        add(x, 0, 148, 40);
        add(x + 124, 12, 16, 16);
    }
    for file in 0..36 {
        let y = 48 + file * 24;
        add(4, y, 232, 24);
        add(12 + 12 * (file % 4), y + 4, 16, 16);
    }
    for row in 0..44 {
        let y = 48 + row * 20;
        let line = row + frame % 4096;
        add(240, y, 1200, 20);
        add(244, y, 48, 20);
        let mut x = 304 + 24 * (line % 5);
        for word in 0..12 {
            let width = 8 * (2 + (line * 3 + word * 7) % 10);
            add(x, y + 1, width, 18);
            x += width + 8;
        }
    }
    debug_assert_eq!(next, COUNT);

    let mut checksum = 0_u64;
    let mut hits = [0_u8; COUNT];
    let phase = frame.wrapping_mul(137);
    for step in 0..16 {
        // Replay one sweep over the file tree, tabs, gutter or source text.
        let (x, y) = match phase % 4 {
            0 => (22 + phase % 192, 52 + (phase % 780) + step * 5),
            1 => (248 + phase % 1050 + step * 7, 20),
            2 => (270, 52 + phase % 760 + step * 7),
            _ => (300 + phase % 780 + step * 9, 58 + (phase % 44) * 20),
        };
        let pointer = point(px(x as f32 + 0.5), px(y as f32 + 0.5));
        for (hit, rect) in hits.iter_mut().zip(&rects) {
            *hit = u8::from(rect.contains(&pointer));
        }
        // Include all nested targets, in paint order, and separate pointer events.
        checksum = checksum.wrapping_mul(257).wrapping_add(step as u64);
        for (i, &hit) in hits.iter().enumerate() {
            if hit != 0 {
                checksum = checksum.wrapping_mul(1009).wrapping_add(i as u64 + 1);
            }
        }
    }
    checksum
}
