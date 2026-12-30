"""Capture 760×320 light and dark reference frames from the packaged scalar GSAP-C WASM.

Run after packaging dist/web-gsap with Playwright and Chromium installed.
--check needs only Python's standard library and the checked-in sources.
These are software renderer references, not executions on native devices.
"""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct


ROOT = Path(__file__).resolve().parents[1]
PREVIEWS = ROOT / "docs/previews"
RECORD = Path(__file__).with_suffix(".json")
MODULE = "gpui-c-scalar.wasm"
WIDTH, HEIGHT = 760, 320

# Like gpui-c.js _present(), copy the actual RGBA framebuffer to an opaque
# canvas. No host fonts, browser layout, user state or wall-clock animation.
CAPTURE = """async ({encoded, width, height, scenes, gsap, direct}) => {
    let now = 0;
    const bytes = Uint8Array.from(atob(encoded), ch => ch.charCodeAt(0));
    const {instance} = await WebAssembly.instantiate(bytes, {env:{now_ms:() => now}});
    const ex = instance.exports;
    if (ex.gpui_web_abi_version() !== 2 || Boolean(ex.gpui_web_gsap_live_bindings) !== gsap)
        throw Error("Expected matching profile and web ABI 2");
    const canvas = document.createElement("canvas");
    canvas.width = width;
    canvas.height = height;
    const ctx = canvas.getContext("2d", {alpha:false});
    const images = {};
    for (const {id, scene, props} of scenes) {
        now = 0;
        const h = direct ? ex.gpui_web_create_scene(width, height, 1, scene)
                         : ex.gpui_web_create(width, height, 1);
        if (!h) throw Error("Cannot create " + id);
        try {
            if (direct && (ex.gpui_web_frame_count(h) || ex.gpui_web_fb_ptr(h) ||
                           ex.gpui_web_fb_hash_lo(h) || ex.gpui_web_fb_width(h) || ex.gpui_web_fb_height(h)))
                throw Error("Premature frame for " + id);
            if (!direct && ex.gpui_web_select_scene(h, scene)) throw Error("Unknown scene " + id);
            for (const [kind, key, value] of props) {
                if (ex["gpui_web_set_prop_" + kind](h, key, value))
                    throw Error("Invalid property " + key + " for " + id);
            }
            const animated = id.split("/").pop() === "gsap-adapter";
            if (animated && ex.gpui_web_action(h, 7)) throw Error("Playback failed");
            for (let frame = 1; frame <= (animated ? 9 : 1); frame++) {
                now = frame * 1000 / 60;
                const result = ex.gpui_web_step(h, now);
                if (direct && (ex.gpui_web_frame_count(h) !== frame || ex.gpui_web_last_frame_allocs(h)))
                    throw Error("Unexpected paint count or allocation for " + id);
                if (result < 0 || !(result & 1)) throw Error("Missing frame for " + id);
            }
            const ptr = ex.gpui_web_fb_ptr(h);
            if (!ptr || ex.gpui_web_fb_width(h) !== width || ex.gpui_web_fb_height(h) !== height)
                throw Error("Invalid framebuffer for " + id);
            const pixels = new Uint8ClampedArray(ex.memory.buffer, ptr, width * height * 4);
            ctx.putImageData(new ImageData(pixels, width, height), 0, 0);
            images[id] = canvas.toDataURL("image/png").split(",")[1];
        } finally {
            ex.gpui_web_destroy(h);
        }
    }
    return images;
}"""


def digest(data):
    return hashlib.sha256(data).hexdigest()


def inputs():
    scenes = []
    for item in json.loads((ROOT / "docs/catalog.json").read_text())["components"]:
        if not item["browser_capable"]:
            continue
        slug = item["id"]
        if not re.fullmatch("[a-z0-9-]+", slug):
            raise ValueError(slug)
        if any(p["id"] == 1 and (p["key"], p["kind"]) != ("dark", "i32") for p in item["props"]):
            raise ValueError(f"{slug} conflicts with the theme ABI")
        base = [[p["kind"], p["id"], 1 if slug == "dialog" and p["key"] == "open" else p["default"]]
                 for p in item["props"] if p["id"] != 1]
        # Theme property 1 is supported by the shared ABI, including the
        # animated dashboard, which does not list a theme control.
        for prefix, dark in (("", 1), ("light/", 0)):
            scenes.append(dict(id=prefix + slug, scene=item["scene_id"],
                               props=[["i32", 1, dark], *base]))
    if not scenes or len({s["id"] for s in scenes}) != len(scenes):
        raise ValueError("Expected distinct browser component IDs")
    # Hash rendering inputs only. Editorial copy and per-build revisions
    # should not force users to regenerate unchanged frames.
    paths = {Path(__file__).resolve(), ROOT / "deps/manifest.json", ROOT / "CMakeLists.txt",
             ROOT / "examples/animated_dashboard_scene.c", ROOT / "examples/animated_dashboard_scene.h"}
    for directory in ("src", "include", "wasm"):
        paths.update(p for p in (ROOT / directory).rglob("*") if p.suffix in {".c", ".h"})
    hashes = {p.relative_to(ROOT).as_posix(): digest(p.read_bytes()) for p in sorted(paths)}
    return scenes, digest(json.dumps([scenes, hashes], sort_keys=True).encode())


def render(directory, scenes, module=MODULE, *, gsap=True, direct=False):
    from playwright.sync_api import sync_playwright

    wasm = (directory / module).read_bytes()
    manifest = json.loads((directory / "manifest.json").read_text())
    if manifest["gsap_enabled"] is not gsap or manifest["files"][module]["sha256"] != digest(wasm):
        raise ValueError("Expected an intact package for the requested GSAP profile")
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        page = browser.new_page()
        frames = page.evaluate(CAPTURE, dict(encoded=base64.b64encode(wasm).decode(),
                                             width=WIDTH, height=HEIGHT, scenes=scenes, gsap=gsap, direct=direct))
        source = dict(module=module, sha256=digest(wasm), chromium=browser.version)
        browser.close()
    return source, {slug: base64.b64decode(data, validate=True) for slug, data in frames.items()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Verify source and PNG digests without rendering")
    parser.add_argument("--wasm-dir", type=Path, default=ROOT / "dist/web-gsap")
    args = parser.parse_args()
    scenes, fingerprint = inputs()
    ids = {s["id"] for s in scenes}
    if args.check:
        record = json.loads(RECORD.read_text())
        source = record["renderer"]
        images = {p.relative_to(PREVIEWS).with_suffix("").as_posix(): p.read_bytes()
                  for p in PREVIEWS.rglob("*.png")}
    else:
        source, images = render(args.wasm_dir, scenes)
    if images.keys() != ids:
        raise SystemExit(f"Unexpected or missing previews: {sorted(images.keys() ^ ids)}")
    for slug, image in images.items():
        if not image.startswith(b"\x89PNG\r\n\x1a\n") or image[16:24] != struct.pack(">II", WIDTH, HEIGHT):
            raise SystemExit(f"Invalid preview for {slug}")
    checksums = {slug: digest(image) for slug, image in images.items()}
    if len(set(checksums.values())) != len(images):
        raise SystemExit("Duplicate reference frames")
    expected = dict(inputs_sha256=fingerprint, renderer=source, width=WIDTH, height=HEIGHT, png_sha256=checksums)
    if args.check:
        if record != expected:
            raise SystemExit("Stale catalog previews. Rebuild web-gsap and run scripts/render_catalog.py")
    else:
        (PREVIEWS / "light").mkdir(parents=True, exist_ok=True)
        for slug, data in images.items():
            (PREVIEWS / (slug + ".png")).write_bytes(data)
        RECORD.write_text(json.dumps(expected, indent=2, sort_keys=True) + "\n")
    print("Verified" if args.check else "Rendered", len(images), "catalog previews")


if __name__ == "__main__":
    main()
