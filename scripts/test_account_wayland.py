"""Opt-in Wayland integration test with isolated headless Sway and synthetic input."""
import argparse
import json
import os
from pathlib import Path
import select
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


def test(runtime, args):
    build = args.build
    env = dict(os.environ, XDG_RUNTIME_DIR=str(runtime), WLR_BACKENDS="headless",
               WLR_RENDERER="pixman", WLR_LIBINPUT_NO_DEVICES="1")
    for key in ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "SWAYSOCK", "I3SOCK"):
        env.pop(key, None)
    config = runtime / "fixture.conf"
    config.write_text("xwayland disable\noutput * mode 1120x760\ndefault_border none\n"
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

        def run(*args):
            # Wait on a pipe so Python does not measure its timed waitpid backoff.
            sp.run(args, env=env, check=True, timeout=6, stdout=sp.PIPE)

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
            time.sleep(.2)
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
    finally:
        stop(server)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("build", type=Path, nargs="?", default=Path("build/release-gsap"))
    parser.add_argument("--bench", type=Path, help="save process timing samples as JSON")
    parser.add_argument("--capture", type=Path, help="save the empty validation state with grim")
    with tempfile.TemporaryDirectory() as tmp:
        test(Path(tmp), parser.parse_args())
