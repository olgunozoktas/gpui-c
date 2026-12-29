// Measure a finished GPUI Scene through a readable RGBA image.
use gpui::{Bounds, ContentMask, DevicePixels, Quad, ScaledPixels as P, Scene, point, rgb, size};
use std::time::Instant;

fn main() -> gpui::Result<()> {
    let profile = std::env::var_os("PROFILE_PASS").is_some();
    let dump = std::env::var_os("DUMP_FRAMES").is_some();
    let mut renderer = gpui_platform::current_headless_renderer()?.expect("no headless renderer");
    let extent = size(DevicePixels(640), DevicePixels(480));
    for frame in 0..40u32 {
        let mut scene = Scene::default();
        let mut rect = |x: u32, y: u32, w: u32, h: u32, color| {
            let bounds = Bounds::new(
                point(P(x as f32), P(y as f32)),
                size(P(w as f32), P(h as f32)),
            );
            scene.insert_primitive(Quad {
                bounds,
                content_mask: ContentMask { bounds },
                background: rgb(color).into(),
                ..Default::default()
            });
        };
        rect(0, 0, 640, 480, 0x000000);
        for i in 0..96 {
            let height = 12 + (i * 53 + frame * 7) % 368;
            rect(
                32 + 6 * i,
                440 - height,
                4,
                height,
                if height > 320 { 0xff0000 } else { 0x00ffff },
            );
        }
        scene.finish();
        if profile {
            renderer.render_scene(&scene, extent)?;
            let stats = renderer.take_gpu_stats()?;
            assert_eq!(stats.frame_times.len(), 1, "missing GPU timestamps");
            println!("pass {frame} {}", stats.frame_times[0].as_nanos());
            continue;
        }
        let start = Instant::now();
        let image = renderer.render_scene_to_image(&scene, extent)?;
        let ns = start.elapsed().as_nanos();
        assert_eq!(image.dimensions(), (640, 480));
        if dump {
            use std::io::Write;
            std::io::stdout().write_all(image.as_raw())?;
            continue;
        }
        let hash = image
            .as_raw()
            .iter()
            .fold(0u64, |h, &b| h.wrapping_mul(257).wrapping_add(b as u64));
        println!("raster {frame} {hash} {ns}");
    }
    Ok(())
}
