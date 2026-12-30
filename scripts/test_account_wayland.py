"""Opt-in Wayland integration test with isolated headless Sway and synthetic input."""
import argparse
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import select
import shutil
import subprocess as sp
import tempfile
import time


def stop(proc):
    if proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except sp.TimeoutExpired:
            proc.kill()
            proc.wait()


@contextmanager
def compositor(runtime, mode):
    env = dict(os.environ, XDG_RUNTIME_DIR=str(runtime), WLR_BACKENDS="headless",
               WLR_HEADLESS_OUTPUTS="1", WLR_RENDERER="pixman", WLR_LIBINPUT_NO_DEVICES="1")
    for key in ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "SWAYSOCK", "I3SOCK", "WAYLAND_DEBUG"):
        env.pop(key, None)
    config = runtime / "fixture.conf"
    config.write_text(f"xwayland disable\noutput * mode {mode} scale 1\ndefault_border none\n"
                      "focus_follows_mouse no\ninput * repeat_delay 150\ninput * repeat_rate 25\n")
    server = sp.Popen(["sway", "-c", config], env=env, stdout=sp.DEVNULL)
    try:
        for _ in range(100):
            displays = [p for p in runtime.glob("wayland-*") if p.is_socket()]
            ipc = list(runtime.glob("sway-ipc*.sock"))
            if server.poll() is not None:
                raise RuntimeError("private compositor exited")
            if len(displays) == len(ipc) == 1:
                break
            time.sleep(.05)
        else:
            raise TimeoutError("private compositor startup")
        env.update(WAYLAND_DISPLAY=displays[0].name, SWAYSOCK=str(ipc[0]))

        def run(*command):
            # Wait on a pipe so Python does not measure its timed waitpid backoff.
            return sp.run(command, env=env, check=True, timeout=6, stdout=sp.PIPE).stdout

        yield server, env, run
    finally:
        stop(server)


def wait_focused(run, app, size):
    def focused(node):
        if node.get("pid") == app.pid and node.get("app_id") == "io.gpui.c" and node.get("focused"):
            return (node["rect"]["width"], node["rect"]["height"]) == size
        return any(focused(child) for child in node["nodes"] + node["floating_nodes"])

    deadline = time.monotonic() + 5
    while time.monotonic() < deadline and app.poll() is None:
        if focused(json.loads(run("swaymsg", "-r", "-t", "get_tree"))):
            return
        time.sleep(.03)
    raise RuntimeError("account window did not receive focus")


def parity(runtime, build, output):
    # The app runs unchanged. Only the checked-in, empty X11 fixtures are decoded.
    from PIL import Image

    binary = build / "account_app"
    directory = Path(__file__).resolve().parents[1] / "docs/linux"
    frames = []
    with compositor(runtime, "390x640") as (_, env, run):
        version = json.loads(run("swaymsg", "-r", "-t", "get_version"))["human_readable"]
        for theme in ("dark", "light"):
            command = [binary, "--wayland"] + (["--light"] if theme == "light" else [])
            app = sp.Popen(command, env=env)
            try:
                wait_focused(run, app, (390, 640))
                for state, key in (("email", None), ("password", "Tab"), ("errors", "Return")):
                    name = f"{state}-{theme}.png"
                    ref = directory / name
                    with Image.open(ref) as image:
                        if image.size != (390, 640) or image.mode != "RGBA" or image.getextrema()[3] != (255, 255):
                            raise ValueError(f"Invalid reference {name}")
                        expected = image.convert("RGB").tobytes()
                    start = time.perf_counter_ns()
                    if key:
                        run("wtype", "-s", "120", "-k", key)
                    attempts = 0
                    deadline = time.monotonic() + 4
                    while True:
                        attempts += 1
                        data = run("grim", "-t", "ppm", "-")
                        header = b"P6\n390 640\n255\n"
                        pixels = data[len(header):]
                        if not data.startswith(header) or len(pixels) != len(expected):
                            raise ValueError(f"{name} attempt {attempts}: unexpected PPM header or size")
                        if pixels == expected:
                            break
                        if app.poll() is not None or time.monotonic() >= deadline:
                            different = sum(pixels[i:i+3] != expected[i:i+3] for i in range(0, len(pixels), 3))
                            raise RuntimeError(f"{name} after {attempts} attempts: {different} differing RGB pixels")
                        time.sleep(.03)
                    elapsed = time.perf_counter_ns() - start
                    frames.append(dict(name=name, source_sha256=hashlib.sha256(ref.read_bytes()).hexdigest(),
                                       rgb_sha256=hashlib.sha256(pixels).hexdigest(), differing_pixels=0,
                                       attempts=attempts, verification_ns=elapsed))
                    print(name, "matched", attempts, flush=True)
                run("swaymsg", f"[pid={app.pid}] kill")
                if app.wait(timeout=3):
                    raise RuntimeError("compact account did not exit cleanly")
            finally:
                stop(app)
    tools = {name: hashlib.sha256(Path(shutil.which(name)).read_bytes()).hexdigest()
             for name in ("sway", "grim", "wtype")}
    output.write_text(json.dumps(dict(tools_sha256=tools, sway=version, renderer="headless pixman", scale=1, width=390, height=640,
        binary_sha256=hashlib.sha256(binary.read_bytes()).hexdigest(),
        scope="One verification per state. Includes grim startup, polling and RGB comparison. "
              "Tab and Return include wtype startup and 120 ms delay. No physical input or display latency.",
        frames=frames), indent=2) + "\n")


def test(runtime, args):
    build = args.build
    with compositor(runtime, "1120x760") as (server, env, run):
        run(build / "account_app", "--wayland", "--smoke")
        samples = []
        if args.bench:
            for _ in range(21):
                start = time.perf_counter_ns()
                run(build / "account_app", "--wayland", "--smoke")
                samples.append(time.perf_counter_ns() - start)
        app = sp.Popen([build / "test_account_wayland"], env=env, stdout=sp.PIPE)

        def expect(label):
            if not select.select([app.stdout], [], [], 4)[0] or app.stdout.readline().strip() != label.encode():
                raise RuntimeError(f"expected transition {label}")
            print(label, flush=True)

        try:
            expect("ready")
            wait_focused(run, app, (1120, 760))
            run("wtype", "-s", "120", "-k", "Return")
            expect("invalid")
            if args.capture:
                time.sleep(.2)
                run("grim", args.capture)
            run("wtype", "-s", "120", "-M", "shift", "-k", "Tab", "-m", "shift")
            expect("reverse")
            run("wtype", "-s", "120", "-k", "Tab", "-P", "x", "-s", "600", "-p", "x")
            expect("repeat")
            run("wtype", "-s", "120", "-P", "BackSpace", "-s", "1100", "-p", "BackSpace")
            expect("cleared")
            run("wtype", "-s", "120", "-M", "ctrl", "-k", "a", "-m", "ctrl", "ış@b.cğ",
                "-k", "BackSpace", "-k", "Tab", "ü", "-k", "Return")
            expect("short")
            run("wtype", "-s", "120", "xxxxxxx", "-k", "Return")
            expect("accepted")
            time.sleep(.2)
            run("swaymsg", '[app_id="^io[.]gpui[.]c$"] kill')
            if app.wait(timeout=3):
                raise RuntimeError("missing clean xdg close")
            print("closed")
            if args.bench:
                args.bench.write_text(json.dumps({
                    "scenario": "account_app --wayland --smoke, process launch to exit including first submission",
                    "display": "private Sway, headless pixman 1120x760",
                    "warmups": 1, "samples_ns": samples, "median_ns": sorted(samples)[10],
                }, indent=2) + "\n")
        finally:
            stop(app)

        # A disconnected compositor must wake an idle host with an I/O
        # error. Exercise the actual demo loop after the clean close case.
        demo = sp.Popen([build / "account_app", "--wayland"], env=env, stderr=sp.PIPE)
        try:
            for _ in range(80):
                tree = sp.check_output(["swaymsg", "-r", "-t", "get_tree"], env=env, timeout=2)
                if b"GPUI-C Account" in tree:
                    break
                time.sleep(.05)
            else:
                raise RuntimeError("demo did not map")
            stop(server)
            _, errors = demo.communicate(timeout=3)
            if demo.returncode != 1 or b"Account frame failed" not in errors:
                raise RuntimeError("missing display disconnect error")
            print("disconnect detected")
        finally:
            stop(demo)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("build", type=Path, nargs="?", default=Path("build/release-gsap"))
    parser.add_argument("--bench", type=Path, help="save process timing samples as JSON")
    parser.add_argument("--capture", type=Path, help="save the empty validation state with grim")
    parser.add_argument("--parity", type=Path, help="also verify compact RGB against X11 and write JSON")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        test(Path(tmp), args)
    if args.parity:
        with tempfile.TemporaryDirectory() as tmp:
            parity(Path(tmp), args.build, args.parity)
