"""Matched visible Accordion. Pass a directory with base/ and candidate/ sites."""
import argparse
import json
import math
import platform
import re
import shutil
import statistics
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright

from bench_tab_keys import Handler


SETUP = """async ({trace,swap}) => {
  const {instance:a, runtime:r} = window.__gpuiDocs;
  const frame = () => new Promise(resolve => requestAnimationFrame(resolve));
  await frame();
  const buttons = [...document.querySelectorAll(".accordion-layer button")];
  const check = ok => { if (!ok) throw Error("Accordion contract"); };
  check(crossOriginIsolated && buttons.length === 2 && !document.querySelector(".inspector").open);
  const ids = buttons.map(el => el.dataset.gpuiId);
  const inputs = ["expanded","undo_expanded"].map(k => document.getElementById("ctrl-"+k));
  const now = () => performance.now();
  let sample, start, pending, draining = false, idle = false;
  const metrics = {};
  const add = (key, value) => (metrics[key] ??= []).push(value);
  const counts = {idle:0, idlePaints:0, burstPaints:0, forcedPaints:0, outsidePaints:0, followUpPaints:0};
  const windows = [];
  let events = [], modeName, lastY = a.inspect(ids[1]).bounds.y;
  const hash = () => a.ex.gpui_web_fb_hash_lo(a.handle) >>> 0;
  if (trace) {
    for (const type of ["pointerenter","pointermove","pointerleave","focusin","focusout"]) {
      document.addEventListener(type, ev => {
        if (ev.target === a.canvas) events.push("canvas."+type);
        else if (buttons.includes(ev.target)) events.push(ev.target.dataset.gpuiId+"."+type);
      }, true);
    }
  }
  const callback = a.onFrame;
  a.onFrame = function(t) {
    const t0 = now();
    callback.call(a,t);
    if (sample && t.rendered) {
      sample.host = now()-t0;
      sample.c = t.frameMs;
      sample.paints++;
    } else if (t.rendered) counts[idle ? "idlePaints" : draining ? "followUpPaints" : "outsidePaints"]++;
  };
  for (const name of ["_present","_syncA11y"]) {
    const fn = a[name];
    a[name] = function() {
      const t = now();
      fn.call(a);
      if (sample) sample[name] = now()-t;
    };
  }
  const state = [true,false];
  function verify(i) {
    check(document.activeElement === buttons[i]);
    buttons.forEach((b,j) => {
      const info = a.inspect(ids[j]);
      check(info.state.focused === (i === j) && info.state.expanded === state[j] &&
        b.ariaExpanded === String(state[j]) && inputs[j].checked === state[j] &&
        JSON.parse(inputs[j].dataset.gpuiState).checked === state[j] &&
        document.getElementById(b.getAttribute("aria-controls")).hidden !== state[j]);
    });
  }
  function run(mode,i,operation,record) {
    sample = {paints:0,focus:0};
    modeName = mode;
    const t0 = now();
    operation();
    const t1 = now();
    a.stepNow(t1);
    const t2 = now();
    const rect = buttons[1].getBoundingClientRect();
    const t3 = now();
    check(rect.width > 0 && sample.paints === 1);
    state[i] = !state[i];
    verify(i);
    if (record) {
      Object.assign(sample,{dispatch:t1-t0, refresh:t2-t1, layout:t3-t2,total:t3-t0});
      for (const [key,value] of Object.entries(sample))
        if (key !== "paints") add(mode+"."+key, value*1000);
    }
    sample = null;
  }
  buttons.forEach((button,i) => {
    const focus = button.focus, click = button.onclick;
    button.focus = function(opts) {
      const t = now();
      focus.call(button,opts);
      if (sample) sample.focus += now()-t;
    };
    button.addEventListener("pointerdown", () => { start = now(); });
    button.addEventListener("focus", () => { if (start != null) pending = now()-start; });
    button.onclick = ev => {
      if (!ev.isTrusted) return click(ev);
      check(document.activeElement === button && pending != null);
      if (window.record) add("mouse.downToFocus",pending*1000);
      start = pending = null;
      run("mouse",i,()=>click(ev),window.record);
    };
  });
  window.drain = async () => {
    // Sample after the timed work. Keep native event order within each window.
    const y = trace ? a.inspect(ids[1]).bounds.y : 0;
    const before = trace ? hash() : 0;
    const paints = counts.followUpPaints;
    if (trace) events.push("drain");
    draining = true;
    await frame();
    draining = false;
    if (trace) {
      const extra = counts.followUpPaints - paints;
      const after = hash();
      check(before === after);
      windows.push([modeName,lastY,y,events,extra,before,after]);
      events = [];
      lastY = y;
    }
    idle = true;
    check(a.stepNow(now()) === 0);
    counts.idle++;
    idle = false;
  };
  window.collect = async n => {
    for (let j=0;j<n+8;j++) {
      for (const i of [0,1]) {
        const mode = (j+i+Number(swap))%2 ? "agent" : "synthetic";
        run(mode,i,()=>mode === "agent" ? check(a.activate(ids[i])) : buttons[i].click(),j>=8);
        await drain();
      }
    }
    for (let j=0;j<n/2;j++) {
      for (const mode of j%2 ? ["forced","burst"] : ["burst","forced"]) {
        modeName = mode;
        sample = {paints:0};
        const t = now();
        for (let k=0;k<8;k++) {
          check(a.activate(ids[k%2]));
          if (mode === "forced") a.stepNow(now());
        }
        if (mode === "burst") a.stepNow(now());
        add(mode,(now()-t)*1000);
        counts[mode+"Paints"] += sample.paints;
        check(sample.paints === (mode === "burst" ? 1 : 8));
        sample = null;
        verify(1);
        await drain();
      }
    }
    check(!counts.idlePaints);
    return {variant:r.meta.variant,metrics,counts,windows};
  };
  window.stationary = async n => {
    await frame();
    events = [];
    const index = windows.length;
    for (let j=0;j<n;j++) {
      run("parked",j%2,()=>check(a.activate(ids[j%2])),false);
      await drain();
    }
    return windows.slice(index);
  };
}"""


def measure(browser, url, width, variant, n, trace=False, swap=False):
    page = browser.new_page(viewport={"width": width, "height": 900}, reduced_motion="reduce")
    errors = []
    page.on("pageerror", lambda err: errors.append(str(err)))
    page.goto(f"{url}/components/accordion/?variant={variant}")
    page.wait_for_function("() => window.__gpuiDocs?.instance")
    page.evaluate(SETUP, dict(trace=trace,swap=swap))
    for i in range(n + 8):
        x, y = page.evaluate("""i => {
          window.record = i >= 8;
          const b = document.querySelectorAll(".accordion-layer button")[i%2];
          b.scrollIntoView({block:"nearest"});
          const box = b.getBoundingClientRect();
          return [box.x+box.width/2,box.y+box.height/2];
        }""", i)
        page.mouse.click(x, y)
        page.evaluate("drain()")
    result = page.evaluate("n => collect(n)", n)
    if trace:
        # Park off both headings and repeat the same alternating IDs.
        page.mouse.move(1, 1)
        result["parked"] = page.evaluate("n => stationary(n)", 2*(n+8))
    page.close()
    if errors or len(result["metrics"]["mouse.total"]) != n or result["variant"] != variant:
        raise RuntimeError((errors, result["variant"]))
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("root", type=Path)
    parser.add_argument("--samples", type=int, default=24)
    parser.add_argument("--trace", action="store_true", help="Two sessions with event attribution and parked control")
    args = parser.parse_args()
    if args.samples < 2 or args.samples % 2:
        parser.error("use a positive even sample count")
    handler = partial(Handler, directory=str(args.root))
    runs = []
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}"
        orders = ["ABBA", "BAAB"] if args.trace else ["ABBA"]
        pairs = {}
        for order in orders:
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            version = browser.version
            for width, variant in [(1360,"simd128"), (390,"scalar")]:
                for letter in order:
                    name = "base" if letter == "A" else "candidate"
                    result = measure(browser, url+"/"+name, width, variant, args.samples, args.trace, order=="BAAB")
                    item = pairs.setdefault((width,name), dict(site=name, width=width, variant=variant,
                                                               metrics={}, counts=[]))
                    item["counts"].append(result["counts"])
                    if args.trace:
                        item.setdefault("trials", []).append(dict(order=order,
                            windows=result["windows"], parked=result["parked"]))
                    for key, values in result["metrics"].items():
                        item["metrics"].setdefault(key, []).extend(values)
            browser.close()
        for item in pairs.values():
            for key, values in item["metrics"].items():
                item["metrics"][key] = dict(median=statistics.median(values),
                    p95=sorted(values)[math.ceil(.95*len(values))-1], samples=values)
            runs.append(item)
        report = dict(chromium=version, unit="us", order="/".join(orders), warmup=8, runs=runs)
        if args.trace:
            cmake = Path(__file__).resolve().parents[1]/"build/web-scalar-gsap/CMakeFiles"
            metadata = max(cmake.glob("*/CMakeCCompiler.cmake"), key=lambda p:p.stat().st_mtime).read_text()
            compiler = " ".join(re.findall(r'set\(CMAKE_C_COMPILER_(?:ID|VERSION) "([^"]+)"\)',metadata))
            report.update(host=platform.platform(),
                cpu=next(line.split(":",1)[1].strip() for line in Path("/proc/cpuinfo").read_text().splitlines()
                         if line.startswith("model name")),
                compiler=compiler, script="bench_accordion_visible.py --trace",
                fields=["mode","previousY","y","events","extraPaints","beforeHash","afterHash"])
        print(json.dumps(report, indent=None if args.trace else 2))
        server.shutdown()
