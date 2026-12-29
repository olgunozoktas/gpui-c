"""Matched visible Accordion. Pass a directory with base/ and candidate/ sites."""
import argparse
import json
import math
import shutil
import statistics
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright

from bench_tab_keys import Handler


SETUP = """async () => {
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
    draining = true;
    await frame();
    draining = false;
    idle = true;
    check(a.stepNow(now()) === 0);
    counts.idle++;
    idle = false;
  };
  window.collect = async n => {
    for (let j=0;j<n+8;j++) {
      for (const i of [0,1]) {
        const mode = (j+i)%2 ? "agent" : "synthetic";
        run(mode,i,()=>mode === "agent" ? check(a.activate(ids[i])) : buttons[i].click(),j>=8);
        await drain();
      }
    }
    for (let j=0;j<n/2;j++) {
      for (const mode of j%2 ? ["forced","burst"] : ["burst","forced"]) {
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
    return {variant:r.meta.variant,metrics,counts};
  };
}"""


def measure(browser, url, width, variant, n):
    page = browser.new_page(viewport={"width": width, "height": 900}, reduced_motion="reduce")
    errors = []
    page.on("pageerror", lambda err: errors.append(str(err)))
    page.goto(f"{url}/components/accordion/?variant={variant}")
    page.wait_for_function("() => window.__gpuiDocs?.instance")
    page.evaluate(SETUP)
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
    page.close()
    if errors or len(result["metrics"]["mouse.total"]) != n or result["variant"] != variant:
        raise RuntimeError((errors, result["variant"]))
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("root", type=Path)
    parser.add_argument("--samples", type=int, default=24)
    args = parser.parse_args()
    if args.samples < 2 or args.samples % 2:
        parser.error("use a positive even sample count")
    handler = partial(Handler, directory=str(args.root))
    runs = []
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}"
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        for width, variant in [(1360,"simd128"), (390,"scalar")]:
            pair = {}
            for name in ("base","candidate","candidate","base"):
                result = measure(browser, url+"/"+name, width, variant, args.samples)
                item = pair.setdefault(name, dict(site=name, width=width, variant=variant, metrics={}, counts=[]))
                item["counts"].append(result["counts"])
                for key, values in result["metrics"].items():
                    item["metrics"].setdefault(key, []).extend(values)
            for item in pair.values():
                for key, values in item["metrics"].items():
                    item["metrics"][key] = dict(median=statistics.median(values),
                        p95=sorted(values)[math.ceil(.95*len(values))-1], samples=values)
                runs.append(item)
        print(json.dumps(dict(chromium=browser.version, unit="us", order="ABBA", warmup=8, runs=runs), indent=2))
        browser.close()
        server.shutdown()
