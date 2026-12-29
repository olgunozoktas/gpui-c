"""Measure the exported portable team directory in Chromium."""
import argparse
import gzip
import hashlib
import json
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

from analyze_dialog_matrix import summary
from bench_tab_keys import Handler

ROOT = Path(__file__).resolve().parents[1]
SEED = 7701
SETUP = """async size=>{
 const {mountDirectory} = await import("./directory.js");
 if (!crossOriginIsolated) throw Error("Clock isolation missing");
 const members = Array.from({length:size},(_,i)=>({
   key:"k"+i, name:"Member "+String((i*7919)%Math.floor(size/2)).padStart(6,"0"),
   email:"u"+i+"@studio.example", role:i%2?"Engineer":"Designer",
   status:["active","away","invited"][i%3], disabled:i%7===0
 }));
 window.create=()=>mountDirectory(document.querySelector("main"),{members});
}"""

RUN = """async ({size,n})=>{
 const now=()=>performance.now();
 const metrics={};
 let peak=0;
 function check(ok){if(!ok)throw Error("Unexpected directory state")}
 const part=key=>document.querySelector('[data-gpui-part="'+key+'"]');
 const email=i=>"u"+i+"@studio.example";
 for(let j=-2;j<n;j++){
   await new Promise(resolve=>requestAnimationFrame(resolve));
   function measure(name,action){
     const start=now();
     action();
     const end=now();
     const height=app.root.offsetHeight;
     const layout=now();
     check(height>0);
     if(j>=0){
       (metrics[name+".sync"]??=[]).push(Math.round((end-start)*1000));
       (metrics[name+".layout"]??=[]).push(Math.round((layout-start)*1000));
     }
   }
   let app;
   const state=()=>JSON.parse(app.root.dataset.gpuiState);
   function verify(count,first){
     const rows=app.root.querySelectorAll("tbody tr");
     peak=Math.max(peak,rows.length);
     check(rows.length===Math.min(count,6) && state().count===count);
     if(count)check(rows[0].querySelector("small").textContent===email(first));
   }
   measure("mount",()=>{app=create()});
   verify(size,0);
   const bulk=part("select-page"),next=part("next"),search=part("search"),sort=part("sort-name");
   const edit=value=>{
     search.value=value;
     search.dispatchEvent(new Event("input",{bubbles:true}));
   };
   measure("bulk",()=>bulk.click());
   check(app.selected.join()==="k1,k2,k3,k4,k5" && bulk.checked);
   measure("page",()=>next.click());
   verify(size,6);
   check(state().page===2 && !bulk.checked);
   measure("sort",()=>sort.click());
   verify(size,0);
   check(sort.parentElement.getAttribute("aria-sort")==="ascending" &&
         app.root.querySelectorAll("tbody small")[1].textContent===email(size/2));
   search.focus();
   measure("search",()=>edit(email(size-1)));
   verify(1,size-1);
   measure("miss",()=>edit("unmatched"));
   verify(0);
   check(app.selected.length===5 && document.activeElement===search);
   app.destroy();
   check(!document.querySelector("main").childElementCount && !app.selected.length);
 }
 return {metrics,peak};
}"""


def measure(browser,url,width,size,n,workload=RUN):
    page = browser.new_page(viewport=dict(width=width,height=900),reduced_motion="reduce")
    errors = []
    page.on("pageerror",lambda err:errors.append(err.name))
    page.goto(url+"package.json")
    page.set_content('<link rel="stylesheet" href="kit.css"><link rel="stylesheet" href="directory.css">'
                     '<body class="gk"><main></main></body>')
    page.evaluate(SETUP,size)
    result = page.evaluate(workload,dict(size=size,n=n))
    cdp = page.context.new_cdp_session(page)

    def heap():
        cdp.send("HeapProfiler.collectGarbage")
        usage = cdp.send("Runtime.getHeapUsage")
        return usage["usedSize"]+usage.get("backingStorageSize",0)

    before = heap()
    page.evaluate("()=>{window.app=create()}")
    result["mountedBytes"] = heap()-before
    page.evaluate("()=>{document.querySelector('[data-gpui-part=sort-name]').click()}")
    result["sortedBytes"] = heap()-before
    page.evaluate("()=>app.destroy()")
    result["afterDestroyBytes"] = heap()-before
    page.close()
    if errors:
        raise ValueError(errors)
    return result


def run(site,smoke):
    groups = [(w,s) for w in (390,1440) for s in (100,10000,100000)]
    rng = random.Random(SEED)
    trials = []
    n = 1 if smoke else 8
    with ThreadingHTTPServer(("127.0.0.1",0),partial(Handler,directory=str(site/"src"))) as server, sync_playwright() as pw:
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
    report = []
    for width,size in groups:
        rows = [r for r in trials if (r["width"],r["size"])==(width,size)]
        item = dict(width=width,size=size,metrics={})
        for k in rows[0]["metrics"]:
            median,p95 = summary([r["metrics"][k] for r in rows])
            item["metrics"][k] = dict(median=median,p95=p95)
        for k in ("mountedBytes","sortedBytes","afterDestroyBytes"):
            item[k] = statistics.median(r[k] for r in rows)
        report.append(item)
    files = {}
    for name in json.loads((site/"src/registry.json").read_text())["groups"]["directory"]:
        data = (site/"src"/name).read_bytes()
        files[name] = dict(bytes=len(data),gzip9=len(gzip.compress(data,mtime=0)),sha256=hashlib.sha256(data).hexdigest())
    return dict(chromium=version,platform=platform.platform(),unit="us",seed=SEED,warmup=2,samples=n,
                trials=trials,summary=report,files=files,zipBytes=(site/"directory.zip").stat().st_size)


if __name__=="__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--site",type=Path,default=ROOT/"_site/ui")
    parser.add_argument("--smoke",action="store_true")
    args = parser.parse_args()
    print(json.dumps(run(args.site,args.smoke),separators=(",",":")))
