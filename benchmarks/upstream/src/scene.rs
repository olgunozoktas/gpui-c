//! Fresh 1280×720 telemetry dashboard, including allocation and finish.
//! GPUI records paint operations, tracks overlap and sorts draw order. GPUI-C
//! keeps insertion order and counts batches. Neither run rasterizes or shapes text.
use gpui::{Bounds, ContentMask, Corners, Quad, ScaledPixels as Px, Scene, point, rgb, size};

fn bounds(x: u32, y: u32, w: u32, h: u32) -> Bounds<Px> {
    Bounds::new(
        point(Px(x as f32), Px(y as f32)),
        size(Px(w as f32), Px(h as f32)),
    )
}

pub fn run(frame: u32) -> u64 {
    let mut scene = Scene::default();
    let viewport = bounds(0, 0, 1280, 720);
    let mut quad = |rect, radius, color| {
        scene.insert_primitive(Quad {
            bounds: rect,
            content_mask: ContentMask { bounds: viewport },
            background: rgb(color).into(),
            corner_radii: Corners::all(Px(radius)),
            ..Default::default()
        });
    };
    quad(viewport, 0.0, 0x101622);
    for panel in 0..12 {
        let x = 16 + (panel % 4) * 316;
        let y = 16 + (panel / 4) * 232;
        quad(bounds(x, y, 300, 216), 10.0, 0x202a3c);
        for line in 1..=3 {
            quad(bounds(x + 16, y + 196 - line * 44, 268, 1), 0.0, 0x34425c);
        }
        for bar in 0..60 {
            let sample = (frame % 256 + bar) % 256;
            let height = 8 + (sample * (panel + 5) + sample * sample / 17) % 168;
            let color = if height >= 150 { 0xf59e0b } else { 0x38bdf8 };
            quad(
                bounds(x + 30 + 4 * bar, y + 196 - height, 3, height),
                1.0,
                color,
            );
        }
    }
    scene.finish();
    assert_eq!(scene.quads.len(), 769);
    // Order-independent checksum of every finished rectangle, not a pixel hash.
    scene
        .quads
        .iter()
        .fold(scene.quads.len() as u64, |sum, quad| {
            let b = quad.bounds;
            let packed = ((b.origin.x.0 as u64) << 48)
                | ((b.origin.y.0 as u64) << 32)
                | ((b.size.width.0 as u64) << 16)
                | b.size.height.0 as u64;
            let mixed = (packed ^ (packed >> 30)).wrapping_mul(0xbf58476d1ce4e5b9);
            let mixed = (mixed ^ (mixed >> 27)).wrapping_mul(0x94d049bb133111eb);
            sum.wrapping_add(mixed ^ (mixed >> 31))
        })
}
