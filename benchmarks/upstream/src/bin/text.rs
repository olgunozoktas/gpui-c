//! Linux GPUI shape_line with a warm font and prebuilt inputs. GPUI constructs
//! decoration runs and caches layouts. No glyph rasterization is requested here.
use gpui::{SharedString, TextRun, TextSystem, WindowTextSystem, font, px};
use std::{sync::Arc, time::Instant};

const BATCH: usize = 64;

fn code(index: usize) -> SharedString {
    format!("    let value = samples[{index:04}].saturating_add(offset);").into()
}

fn main() {
    let verify = std::env::var_os("CHECK_GLYPHS").is_some();
    let backend = gpui_platform::bench_text_system();
    let style = TextRun {
        font: font("DejaVu Sans Mono"),
        len: code(0).len(),
        ..Default::default()
    };
    let id = backend
        .font_id(&style.font)
        .expect("install DejaVu Sans Mono");
    let text = WindowTextSystem::new(Arc::new(TextSystem::new(backend)));
    let runs = [style];
    // Prime every digit and the repeated line, never a changing line.
    for index in (9001..9010).chain([0]) {
        let shaped = text.shape_line(code(index), px(16.), &runs, None);
        assert_eq!(shaped.runs.len(), 1);
        assert_eq!(shaped.runs[0].font_id, id);
    }
    for name in ["text_repeat", "text_change", "text_scroll"] {
        for frame in 0..40 {
            let inputs: Vec<_> = (0..BATCH)
                .map(|row| {
                    code(match name {
                        "text_change" => frame * BATCH + row + 1,
                        "text_scroll" => 5000 + frame + row,
                        _ => 0,
                    })
                })
                .collect();
            let mut ids = 0u64;
            let mut glyphs = 0;
            let mut width = 0.0f64;
            let start = Instant::now();
            for line in &inputs {
                let shaped = text.shape_line(line.clone(), px(16.), &runs, None);
                if verify {
                    for run in &shaped.runs {
                        for glyph in &run.glyphs {
                            ids = ids.wrapping_mul(1009).wrapping_add(glyph.id.0 as u64);
                        }
                    }
                }
                glyphs += shaped.runs.iter().map(|r| r.glyphs.len()).sum::<usize>();
                width += f64::from(f32::from(shaped.width));
            }
            let ns = start.elapsed().as_nanos();
            assert_eq!(glyphs, BATCH * runs[0].len);
            assert!(width.is_finite() && width > 0.);
            println!("{name} {frame} {glyphs} {ns} {width:.6} {ids}");
        }
    }
}
