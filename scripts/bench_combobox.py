"""Time the shipped portable picker in a local Chromium page."""
import argparse
import gzip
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

ROOT = Path(__file__).resolve().parents[1]
SEED = 7410
SETUP = """async size => {
  const {mountCombobox} = await import("./combobox.js");
  const choices = Array.from({length:size}, (_,i) => ({
    key:"k"+i, label:"City "+String(i).padStart(6,"0"), detail:"Zone "+(i%100)
  }));
  window.create = () => mountCombobox(document.querySelector("#host"),{options:choices});
  if (!crossOriginIsolated) throw Error("Expected isolated clock");
}"""

RUN = """async n => {
 const frame = () => new Promise(resolve=>requestAnimationFrame(resolve));
 const now = ()=>performance.now();
 const check = ok=>{if(!ok) throw Error("Invalid picker sample")};
 const metrics={};
 const add = (name,ms)=>(metrics[name]??=[]).push(Math.round(ms*1000));
 const last = n.size-1;
 const exact = "City "+String(last).padStart(6,"0");
 let peak=0;
 for (let i=-2;i<n.samples;i++){
   await frame();
   const before = now();
   const a=create();
   const mounted = now();
   const input=a.root.querySelector("input");
   input.focus();
   const list=a.root.querySelector("[role=listbox]");
   const state=()=>JSON.parse(a.root.dataset.gpuiState);
   function edit(text){
     input.value=text;
     input.dispatchEvent(new Event("input",{bubbles:true}));
   }
   function key(key){
     input.dispatchEvent(new KeyboardEvent("keydown",{key,bubbles:true,cancelable:true}));
   }
   async function measure(name,run,count,index){
     await frame();
     const start=now();
     run();
     const dispatched=now();
     const height=a.root.offsetHeight;
     const layout=now();
     await frame();
     const next=now();
     if(i>=0){
       add(name+".sync",dispatched-start);
       add(name+".layout",layout-start);
       add(name+".frame",next-start);
     }
     const row=document.getElementById(input.getAttribute("aria-activedescendant"));
     check(height>0 && document.activeElement===input && state().count===count &&
       list.childElementCount<=8 && (index==null ? !row :
       list.contains(row) && row.ariaPosInSet===String(index+1)));
     peak=Math.max(peak,list.childElementCount);
   }
   if(i>=0) add("mount",mounted-before);
   await measure("common",()=>edit("city"),n.size,0);
   await measure("arrow",()=>key("ArrowDown"),n.size,1);
   await measure("last",()=>key("End"),n.size,last);
   key("Enter");
   check(a.value==="k"+last && !state().expanded);
   await measure("miss",()=>edit("unmatched"),0,null);
   // Compare the same final query with a full scan or a ten-match prefix.
   for(const mode of i%2 ? ["cold","narrow"] : ["narrow","cold"]){
     edit(mode==="cold" ? "" : exact.slice(0,-1));
     check(state().count===(mode==="cold"?n.size:10));
     await measure(mode,()=>edit(exact),1,0);
     key("Enter");
     check(a.value==="k"+last);
   }
   a.destroy();
   check(!document.querySelector("#host").childElementCount);
 }
 return {metrics,peak};
}"""


def measure(browser, url, width, size, samples, workload=RUN):
    page = browser.new_page(viewport={"width":width,"height":900},reduced_motion="reduce")
    errors = []
    page.on("pageerror",lambda error:errors.append(error.name))
    page.goto(url+"package.json")
    page.set_content('<link rel="stylesheet" href="kit.css"><link rel="stylesheet" href="combobox.css">'
                     '<body class="gk"><div id="host"></div></body>')
    page.evaluate(SETUP,size)
    result = page.evaluate(workload,dict(size=size,samples=samples))
    cdp = page.context.new_cdp_session(page)

    def heap():
        cdp.send("HeapProfiler.collectGarbage")
        usage = cdp.send("Runtime.getHeapUsage")
        return usage["usedSize"] + usage.get("backingStorageSize",0)

    before = heap()
    page.evaluate("()=>{window.picker=create()}")
    result["mountedBytes"] = heap()-before
    page.evaluate("()=>{picker.destroy()}")
    result["afterDestroyBytes"] = heap()-before
    page.close()
    if errors:
        raise RuntimeError(errors)
    return result


def benchmark(site, smoke):
    rng = random.Random(SEED)
    n = 1 if smoke else 8
    trials = []
    groups = [(width,size) for width in (390,1440) for size in (100,10000,100000)]
    handler = partial(Handler,directory=str(site/"src"))
    with ThreadingHTTPServer(("127.0.0.1",0),handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        for session in range(1 if smoke else 3):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            version = browser.version
            for width,size in rng.sample(groups,len(groups)):
                result = measure(browser,f"http://127.0.0.1:{server.server_port}/",width,size,n)
                trials.append(dict(width=width,size=size,session=session,**result))
                print(session,width,size,file=sys.stderr,flush=True)
            browser.close()
        server.shutdown()
    summary = []
    for width,size in groups:
        rows = [r for r in trials if r["width"]==width and r["size"]==size]
        metrics = {}
        for key in rows[0]["metrics"]:
            values = sorted(t for r in rows for t in r["metrics"][key])
            metrics[key] = dict(median=statistics.median(values),p95=values[math.ceil(.95*len(values))-1])
        summary.append(dict(width=width,size=size,metrics=metrics,
                            mountedBytes=statistics.median(r["mountedBytes"] for r in rows)))
    names = json.loads((site/"src/registry.json").read_text())["groups"]["combobox"]
    files = {}
    for name in names:
        data = (site/"src"/name).read_bytes()
        files[name]=dict(bytes=len(data),gzip9=len(gzip.compress(data,mtime=0)))
    return dict(chromium=version,platform=platform.platform(),seed=SEED,warmup=2,samples=n,
                unit="us",files=files,zipBytes=(site/"combobox.zip").stat().st_size,
                trials=trials,summary=summary)


if __name__=="__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--site",type=Path,default=ROOT/"_site/ui")
    parser.add_argument("--smoke",action="store_true")
    args=parser.parse_args()
    print(json.dumps(benchmark(args.site,args.smoke),separators=(",",":")))
