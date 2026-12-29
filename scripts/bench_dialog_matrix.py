"""Matched four-cycle bursts. Supply the directory from prepare_dialog_matrix plus candidate/."""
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

SEED = 6901
CELLS = ["h0r0", "h0r1", "h1r0", "h1r1", "base", "candidate"]
PROFILE = """async ({n,traceFirst}) => {
  const {instance:a,runtime} = window.__gpuiDocs;
  const frame = () => new Promise(resolve=>requestAnimationFrame(resolve));
  const now = () => performance.now();
  const check = ok => { if (!ok) throw Error("Invalid dialog transition"); };
  await frame();
  await frame();
  check(crossOriginIsolated && !a.getProp("open") && !document.querySelector(".inspector").open);
  const times = {plain:[],traced:[]}, stages = [], hashes = {};
  const restore = [];
  let active;
  function wrap(obj,key,label) {
    const fn = obj[key];
    const own = Object.hasOwn(obj,key);
    obj[key] = function(...args) {
      const start = now();
      const value = fn.apply(this,args);
      if (active) active[label] += now()-start;
      return value;
    };
    restore.push(()=>{ if (own) obj[key] = fn; else delete obj[key]; });
  }
  const modes = traceFirst ? ["traced","plain"] : ["plain","traced"];
  for (const mode of modes) {
    if (mode === "traced") {
      wrap(a,"_present","present");
      wrap(a,"_syncA11y","mirror");
      wrap(a,"onFrame","host");
      wrap(HTMLDialogElement.prototype,"showModal","show");
      wrap(HTMLDialogElement.prototype,"close","close");
      wrap(HTMLElement.prototype,"focus","focus");
      wrap(a.canvas,"getBoundingClientRect","rect");
    }
    for (let j=-2;j<n;j++) {
      active = mode==="traced" ? {draw:0,present:0,mirror:0,host:0,show:0,close:0,focus:0,rect:0} : null;
      let elapsed=0;
      for (let i=0;i<8;i++) {
        const open = i%2===0, id = open ? "1032" : "1030";
        const start = now();
        const accepted = a.activate(open ? "1030" : "1032");
        const rc = a.stepNow(now());
        elapsed += now()-start;
        if (active) active.draw += a.ex.gpui_web_last_frame_ms(a.handle);
        check(accepted && rc===1 && a.getProp("open")===open &&
              document.activeElement?.dataset.gpuiId===id && a.inspect(id)?.state.focused &&
              !!document.querySelector("dialog:modal")===open);
        if (j===-1 && i<2) hashes[id]=a.ex.gpui_web_fb_hash_lo(a.handle)>>>0;
      }
      if (j>=0) {
        times[mode].push(Math.round(elapsed*1000));
        if (active) stages.push(Object.values(active).map(v=>Math.round(v*1000)));
      }
      active = null;
      const skips = a.ex.gpui_web_idle_skips(a.handle);
      await frame();
      check(a.ex.gpui_web_idle_skips(a.handle)===skips+1 && a.stepNow(now())===0);
    }
    while (restore.length) restore.pop()();
  }
  return {variant:runtime.meta.variant,hashes,times,stages};
}"""


def visit(browser, url, width, n, trace_first):
    page = browser.new_page(viewport={"width":width,"height":900}, reduced_motion="reduce")
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.goto(url+"/components/dialog/?variant=auto")
    page.wait_for_function("() => window.__gpuiDocs?.instance")
    trial = page.evaluate(PROFILE, dict(n=n, traceFirst=trace_first))
    page.close()
    if errors or trial["variant"] != "simd128":
        raise RuntimeError((errors,trial["variant"]))
    return trial


def collect(root, sessions, n):
    rng = random.Random(SEED)
    handler = partial(Handler,directory=str(root))
    trials = []
    hashes = {}
    with ThreadingHTTPServer(("127.0.0.1",0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}"
        for session in range(sessions):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            version = browser.version
            if session%2 == 0:
                order = CELLS.copy()
                rng.shuffle(order)
            else:
                order.reverse()
            for width in ((1360,390) if session%2==0 else (390,1360)):
                trace_first = (session%2==0) == (width==1360)
                for site in order:
                    row = visit(browser,url+"/"+site,width,n,trace_first)
                    if hashes.setdefault(width,row["hashes"]) != row["hashes"]:
                        raise ValueError("Frame mismatch")
                    trials.append(dict(session=session,width=width,site=site,traceFirst=trace_first,**row))
            browser.close()
            print(f"Session {session+1}/{sessions}",file=sys.stderr,flush=True)
        server.shutdown()
    return dict(chromium=version,host=platform.platform(),seed=SEED,unit="us",samples=n,
                sessions=sessions,stageKeys=["draw","present","mirror","host","show","close","focus","rect"],
                trials=trials)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("root",type=Path)
    parser.add_argument("--smoke",action="store_true")
    args = parser.parse_args()
    print(json.dumps(collect(args.root,1 if args.smoke else 8,1 if args.smoke else 12)))
