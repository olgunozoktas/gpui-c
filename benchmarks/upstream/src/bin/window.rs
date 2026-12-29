// The external observer ends the sample at the first viewable X11 window.
use gpui::{
    App, AppContext, Bounds, Context, IntoElement, Render, Styled, TitlebarOptions, Window,
    WindowBounds, WindowOptions, div, point, px, rgb, size,
};
use std::io::{self, Write};

struct Probe;

impl Render for Probe {
    fn render(&mut self, _: &mut Window, _: &mut Context<Self>) -> impl IntoElement {
        div().size_full().bg(rgb(0x00ffff))
    }
}

fn main() {
    gpui_platform::application().run(|cx: &mut App| {
        let options = WindowOptions {
            window_bounds: Some(WindowBounds::Windowed(Bounds::new(
                point(px(0.), px(0.)),
                size(px(640.), px(480.)),
            ))),
            titlebar: Some(TitlebarOptions {
                title: Some("GPUI Window Probe".into()),
                ..Default::default()
            }),
            ..Default::default()
        };

        let start = std::time::SystemTime::now()
            .duration_since(std::time::UNIX_EPOCH)
            .unwrap();
        println!("START {}", start.as_nanos());
        io::stdout().flush().expect("flush start marker");
        let opening = cx.open_window(options, |_, cx| cx.new(|_| Probe));
        cx.spawn(async move |_| {
            if let Err(error) = opening.await {
                eprintln!("GPUI failed to open the window: {error:#}");
                std::process::exit(1);
            }
        })
        .detach();
    });
}
