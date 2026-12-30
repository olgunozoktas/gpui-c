"""Cross old and new ABI 2 browser loaders and packages of the same GSAP profile."""
import argparse
import shutil
from pathlib import Path

from playwright.sync_api import sync_playwright


MOUNT = """async ([loader, binary, variant]) => {
    const {loadGpuiWasmModule} = await import('/' + loader + '/gpui-c.js');
    const rt = await loadGpuiWasmModule({baseDir:'/' + binary, forceScalar:variant === 'scalar'});
    const ex = rt.exports, modern = binary === 'new';
    if (rt.meta.variant !== variant || rt.meta.hasSimd128 !== (variant === 'simd128') ||
        (typeof ex.gpui_web_create_scene === 'function') !== modern) throw Error('wrong binary');

    const canvas = document.querySelector('canvas'), mirror = document.querySelector('div');
    const opts = {width:760, height:320, a11yRoot:mirror};
    const clean = handle => {
        if (!handle || ex.gpui_web_step(handle, 0) !== -1 || mirror.childElementCount ||
            canvas.tabIndex !== 0 || canvas.hasAttribute('data-gpui-id')) throw Error('mount leaked');
    };
    // A host exception after publication must unwind both the DOM and C handle.
    const failure = Error('host callback');
    let failed;
    try {
        rt.mountCanvas(canvas, {...opts, sceneId:106, onFrame(frame) {
            failed = frame.handle;
            throw failure;
        }});
    } catch (error) {
        if (error !== failure) throw error;
    }
    clean(failed);

    const trace = {gsap:rt.meta.hasGsap};
    for (const scene of [undefined, 0, 1, 2, 3, 4, 5, 101, 107, 108, 111, 106]) {
        const explicit = scene !== undefined, frames = [];
        const app = rt.mountCanvas(canvas, {...opts, ...(explicit ? {sceneId:scene} : {}),
            onFrame({handle, frameMs, ...frame}) {
                if (!Number.isFinite(frameMs) || !handle) throw Error('bad frame');
                frames.push({frame, root:{...canvas.dataset},
                    nodes:[...mirror.querySelectorAll('[data-gpui-mirror]')].map(el => ({...el.dataset}))});
            }
        });
        const h = app.handle, id = String(scene ?? 0);
        if (frames.length !== 1 || frames[0].frame.rendered !== explicit ||
            frames[0].frame.allocs !== 0 || canvas.dataset.gpuiScene !== id ||
            frames[0].root.gpuiScene !== (explicit ? id : undefined))
            throw Error('initial callback ' + scene);
        const paints = explicit && (loader === 'old' || scene === 5) ? 2 : 1;
        if (modern && ex.gpui_web_frame_count(h) !== paints) throw Error('paint count ' + scene);
        const agents = [...mirror.querySelectorAll('[data-gpui-mirror]')].map(el =>
            app.inspect(el.dataset.gpuiId));
        trace[scene ?? 'default'] = {first:frames[0], root:{...canvas.dataset}, agents};
        if (scene === 106) {
            if (agents.length !== 4 || !agents[0].state.selected || app.getProp('tab') !== 0)
                throw Error('initial tab state');
            window.tabsApp = app;
        } else {
            app.destroy();
            clean(h);
        }
    }
    return trace;
}"""

KEYBOARD = """() => {
    const app = window.tabsApp;
    app.stepNow(performance.now());
    const el = document.querySelectorAll('[role=tab]')[1], info = app.inspect(el.dataset.gpuiId);
    if (document.activeElement !== el || app.getProp('tab') !== 1 || !info.state.selected ||
        !info.state.focused || JSON.stringify(info.state) !== el.dataset.gpuiState)
        throw Error('keyboard selection');
    app.destroy();
}"""


def check(browser, packages, loader, binary, variant):
    page = browser.new_page()
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    origin = "http://localhost/"
    page.route(origin, lambda route: route.fulfill(
        content_type="text/html", body='<canvas tabindex="0"></canvas><div></div>'))
    for name, folder in packages.items():
        for file in ("gpui-c.js", "manifest.json", f"gpui-c-{variant}.wasm"):
            page.route(origin + name + "/" + file, lambda route, _request, path=folder / file: route.fulfill(path=path))
    page.goto(origin)
    trace = page.evaluate(MOUNT, [loader, binary, variant])
    page.keyboard.press("Tab")
    page.keyboard.press("ArrowRight")
    page.evaluate(KEYBOARD)
    page.close()
    assert not errors, errors
    return trace


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("old", type=Path)
    parser.add_argument("new", type=Path)
    packages = vars(parser.parse_args())
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        for variant in ("scalar", "simd128"):
            baseline = check(browser, packages, "old", "old", variant)
            for loader, binary in (("old", "new"), ("new", "old"), ("new", "new")):
                trace = check(browser, packages, loader, binary, variant)
                for key in baseline:
                    assert trace[key] == baseline[key], (variant, loader, binary, key)
            print(browser.version, variant, "all four loader and WASM combinations passed")
        browser.close()


if __name__ == "__main__":
    main()
