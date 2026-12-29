"""Measure explicit and ordinary activations with the same painted controls."""
import argparse
import json
import math
import platform
import random
import shutil
import statistics
import sys
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright

from bench_tab_keys import Handler

SEED = 7017
RUN = """async ({sequence, n}) => {
  const {instance:a, runtime:r} = window.__gpuiDocs;
  const frame = () => new Promise(resolve => requestAnimationFrame(resolve));
  const now = () => performance.now();
  const check = (ok,msg) => { if (!ok) throw Error(msg); };
  await frame();
  const root = a.a11yRoot;
  const buttons = [...root.querySelectorAll("button")];
  const [x,y] = buttons.map(el=>el.dataset.gpuiId);
  const inputs = ["expanded","undo_expanded"].map(k=>document.getElementById("ctrl-"+k));
  check(crossOriginIsolated && !document.querySelector(".inspector").open &&
        x==="1020" && y==="1021", "setup");
  const alternating = [x,y,x,y,x,y,x,y], changing = [x,y,x,y,x,y,y,y];
  const expected = [true,false], metrics={}, hashes={};
  const log = (key,ms) => (metrics[key] ??= []).push(Math.round(ms*1000));
  let paints = 0, later = 0, idle = 0, phase = "";
  const onFrame = a.onFrame;
  a.onFrame = function(info) {
    if (info.rendered) {
      if (phase==="paint") paints++;
      else if (phase==="drain") later++;
      else if (phase==="idle") idle++;
    }
    onFrame.call(a,info);
  };
  function verify(i) {
    check(buttons[i]===document.activeElement,"DOM focus");
    buttons.forEach((el,k)=>{
      const info = a.inspect(el.dataset.gpuiId);
      check(info.state.focused===(i===k) && info.state.expanded===expected[k] &&
        el.ariaExpanded===String(expected[k]) &&
        document.getElementById(el.getAttribute("aria-controls")).hidden!==expected[k] &&
        inputs[k].checked===expected[k] && JSON.parse(inputs[k].dataset.gpuiState).checked===expected[k] &&
        JSON.stringify(info.state)===el.dataset.gpuiState,"state");
    });
  }
  // Every sample starts on the first header. Ordinary activation preserves
  // each intermediate focus. Batch promises only the final focus.
  async function sample(mode,ids,record) {
    phase = "";
    check(a.focus(x),"initial focus");
    a.stepNow(now());
    await frame();
    verify(0);
    const previous = paints;
    const key = mode+(ids===alternating ? ".even" : ".changed");
    phase = "paint";
    const start = now();
    let ok = true;
    if (mode==="batch") ok = a.activateMany(ids);
    else for (const id of ids) if (!a.activate(id)) ok = false;
    const dispatched = now();
    const rc = a.stepNow(dispatched);
    const painted = now();
    phase = "drain";
    await frame();
    const end = now();
    check(ok && rc===1 && paints===previous+1,"commit");
    phase = "idle";
    check(a.stepNow(now())===0,"idle");
    phase = "";
    if (ids===changing) { expected[0]=!expected[0]; expected[1]=!expected[1]; }
    verify(1);
    const hash = a.ex.gpui_web_fb_hash_lo(a.handle)>>>0;
    const stateKey = expected.join();
    hashes[stateKey] ??= hash;
    check(hashes[stateKey]===hash,"hash");
    if (record) {
      log(key+".dispatch",dispatched-start);
      log(key+".refresh",painted-dispatched);
      log(key+".sync",painted-start);
      log(key+".next",end-start);
    }
  }
  for (let j=-4;j<n;j++) {
    for (const mode of j%2 ? sequence : [...sequence].reverse()) {
      await sample(mode,alternating,j>=0);
      await sample(mode,changing,j>=0);
    }
  }
  check(later===0 && idle===0,"unexpected extra paint");
  // Separate instrumented pass. Nested intervals overlap and are not added.
  let probe;
  for (const button of buttons) {
    const focus = button.focus;
    button.focus = function(opts) {
      const t = now();
      focus.call(this,opts);
      if (probe) probe.focus += now()-t;
    };
  }
  for (const type of ["focusin","focusout"]) {
    let start;
    root.addEventListener(type,()=>{ start=now(); },true);
    root.addEventListener(type,()=>{ if(probe) probe[type]+=now()-start; });
  }
  const validate = a._isGroupControl;
  a._isGroupControl = function(node) {
    const t=now(), ok=validate.call(this,node);
    if (probe) probe.membership+=now()-t;
    return ok;
  };
  for(let j=0;j<n;j++) for (const mode of sequence) {
    a.focus(x);
    a.stepNow(now());
    probe={focus:0,focusin:0,focusout:0,membership:0};
    if (mode==="batch") check(a.activateMany(alternating),"batch");
    else for(const id of alternating) check(a.activate(id),"ordinary");
    for(const [k,v] of Object.entries(probe)) log(mode+".trace."+k,v);
    probe=null;
    a.stepNow(now());
    verify(1);
    await frame();
  }
  return {variant:r.meta.variant,metrics,hashes,paints,later,idle};
}"""


def measure(browser, url, width, variant, pointer, sequence, samples):
    page = browser.new_page(viewport={"width":width,"height":900}, reduced_motion="reduce")
    errors = []
    page.on("pageerror", lambda err: errors.append(str(err)))
    page.goto(f"{url}/components/accordion/?variant={variant}")
    page.wait_for_function("() => window.__gpuiDocs?.instance")
    if pointer == "heading":
        page.locator(".accordion-layer button").last.hover()
    else:
        page.mouse.move(1,1)
    result = page.evaluate(RUN, dict(sequence=sequence,n=samples))
    page.close()
    if errors or result["variant"] != variant:
        raise RuntimeError((errors, result["variant"]))
    return result


def summarize(samples):
    return dict(median=statistics.median(samples),
                p95=sorted(samples)[math.ceil(.95*len(samples))-1], samples=samples)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("root",type=Path,help="Parent of trusted base/ and candidate/ sites")
    parser.add_argument("--smoke",action="store_true")
    args = parser.parse_args()
    rng = random.Random(SEED)
    n = 2 if args.smoke else 12
    trials = []
    groups = {}
    handler = partial(Handler,directory=str(args.root))
    with ThreadingHTTPServer(("127.0.0.1",0),handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}"
        for session in range(1 if args.smoke else 4):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            version = browser.version
            if session%2 == 0:
                order = [(width,v,p,s) for width,v in [(390,"scalar"),(1360,"simd128")]
                         for p in ("parked","heading") for s in ("base","candidate")]
                rng.shuffle(order)
            else:
                order.reverse()
            for width,variant,pointer,site in order:
                modes = ["ordinary"] if site=="base" else ["ordinary","batch"]
                rng.shuffle(modes)
                result = measure(browser,url+"/"+site,width,variant,pointer,modes,n)
                item = groups.setdefault((width,pointer),dict(width=width,variant=variant,
                    pointer=pointer,hashes=result["hashes"],metrics={}))
                if result["hashes"] != item["hashes"]:
                    raise RuntimeError("Final frame mismatch")
                for key,values in result.pop("metrics").items():
                    item["metrics"].setdefault(site+"."+key,[]).extend(values)
                trials.append(dict(session=session,site=site,width=width,pointer=pointer,order=modes,**result))
            browser.close()
            print("Finished session",session+1,file=sys.stderr,flush=True)
        server.shutdown()
    for item in groups.values():
        item["metrics"] = {k:summarize(v) for k,v in item["metrics"].items()}
    print(json.dumps(dict(chromium=version,host=platform.platform(),unit="us",seed=SEED,
        warmup=4,samples=n,trials=trials,runs=list(groups.values())),separators=(",",":")))
