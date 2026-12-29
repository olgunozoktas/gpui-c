"""Local scene 108. Retain numeric samples only, discard all CDP events."""
import argparse
from bisect import bisect_right
import json
import random
import shutil
import sys
import threading
import time
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright
from analyze_dialog_matrix import summary
from bench_tab_keys import Handler

RUN = """async ({count,trace}) => {
 const {instance:a,runtime}=window.__gpuiDocs;
 const frame=()=>new Promise(resolve=>requestAnimationFrame(resolve));
 const check=b=>{if(!b) throw Error("invalid dialog transition")};
 await frame(); await frame();
 check(crossOriginIsolated && runtime.meta.variant==="simd128" && !document.querySelector(".inspector").open);
 let record=false;
 if(trace){
   const sync=a._syncA11y;
   a._syncA11y=function(){
     if(record) console.timeStamp("mirror-start");
     sync.call(this);
     if(record) console.timeStamp("mirror-end");
   };
 }
 const times=[],hashes={};
 for(let j=-2;j<count;j++){
   record=trace && j>=0;
   let elapsed=0;
   for(let i=0;i<8;i++){
     const open=i%2===0, id=open?"1032":"1030";
     const start=performance.now();
     const ok=a.activate(open?"1030":"1032");
     const rc=a.stepNow(performance.now());
     elapsed+=performance.now()-start;
     check(ok && rc===1 && a.getProp("open")===open &&
       document.activeElement.dataset.gpuiId===id && a.inspect(id).state.focused &&
       !!document.querySelector("dialog:modal")===open);
     if(j===-1 && i<2) hashes[id]=a.ex.gpui_web_fb_hash_lo(a.handle)>>>0;
   }
   if(j>=0) times.push(Math.round(elapsed*1000));
   record=false;
   const skips=a.ex.gpui_web_idle_skips(a.handle);
   await frame();
   check(a.ex.gpui_web_idle_skips(a.handle)===skips+1 && a.stepNow(performance.now())===0);
 }
 return {times,hashes};
}"""


def extract(events, count):
    marks = []
    for e in events:
        if e["name"] == "TimeStamp":
            label = e["args"]["data"]["message"]
            if label in ("mirror-start","mirror-end"):
                marks.append((e["ts"],e["tts"],e["pid"],e["tid"],label))
    marks.sort()
    if len(marks) != count*16 or len({m[2:4] for m in marks}) != 1:
        raise ValueError("Missing or mixed thread marks")
    spans = []
    last = 0
    for start,end in zip(marks[::2],marks[1::2]):
        if (start[-1],end[-1]) != ("mirror-start","mirror-end") or not last <= start[1] <= end[1]:
            raise ValueError("Unpaired or nonmonotonic thread marks")
        last = end[1]
        spans.append([end[0]-start[0],end[1]-start[1],0,0,0])
    # Attribute fully enclosed synchronous events on this renderer thread.
    # Report counts only, since nested events may overlap.
    starts = [m[0] for m in marks[::2]]
    for e in events:
        if e["ph"] != "X" or (e["pid"],e["tid"]) != marks[0][2:4]:
            continue
        i = bisect_right(starts,e["ts"])-1
        if i < 0 or e["ts"]+e["dur"] > marks[2*i+1][0]:
            continue
        key = {"UpdateLayoutTree":2,"Layout":3,"MinorGC":4,"MajorGC":4}.get(e["name"])
        if key:
            spans[i][key] += 1
    return [[sum(column) for column in zip(*spans[i:i+8])] for i in range(0,len(spans),8)]


def visit(browser,url,width,n,trace):
    page = browser.new_page(viewport={"width":width,"height":900},reduced_motion="reduce")
    errors = []
    page.on("pageerror",lambda e: errors.append(str(e)))
    page.goto(url+"/components/dialog/?variant=auto")
    page.wait_for_function("()=>window.__gpuiDocs?.instance")
    if trace:
        cdp = page.context.new_cdp_session(page)
        events, done = [], []
        cdp.on("Tracing.dataCollected",lambda e: events.extend(e["value"]))
        cdp.on("Tracing.tracingComplete",lambda e: done.append(e))
        cdp.send("Tracing.start",dict(categories="-*,devtools.timeline,v8",transferMode="ReportEvents"))
    result = page.evaluate(RUN,dict(count=n,trace=trace))
    if trace:
        cdp.send("Tracing.end")
        deadline = time.monotonic()+20
        while not done and time.monotonic()<deadline:
            page.wait_for_timeout(10)
        if not done or done[0].get("dataLossOccurred"):
            raise ValueError("Incomplete trace")
        result["mirror"] = extract(events,n)
    page.close()
    if errors:
        raise ValueError(errors)
    return result


def compare(rows,sessions):
    rng = random.Random(7101)
    draws = [rng.choices(range(sessions),k=sessions) for _ in range(2000)]
    results = []
    for width in (390,1360):
        plain = [r for r in rows if r["width"] == width and not r["trace"]]
        lookup = {(r["site"],r["session"]):r["times"] for r in plain}
        if len(lookup) != sessions*2 or len(plain) != len(lookup):
            raise ValueError("Missing or repeated session")
        groups = [[lookup[site,i] for i in range(sessions)] for site in ("base","candidate")]
        old,new = map(summary,groups)
        estimates = []
        for draw in draws:
            a,b = [summary([g[i] for i in draw]) for g in groups]
            estimates.append([b[i]-a[i] for i in (0,1)])
        for i,key in enumerate(("median","p95")):
            vals = sorted(x[i] for x in estimates)
            results.append(dict(width=width,metric=key,base=old[i],candidate=new[i],
                                delta=new[i]-old[i],low=vals[49],high=vals[1949]))
    return results


def run(root,sessions,n):
    rows,hashes = [],{}
    rng = random.Random(7101)
    handler = partial(Handler,directory=str(root))
    with ThreadingHTTPServer(("127.0.0.1",0),handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}"
        for session in range(sessions):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            version = browser.version
            if session%2==0:
                order = [(w,t,s) for w in (390,1360) for t in (False,True) for s in ("base","candidate")]
                rng.shuffle(order)
            else:
                order.reverse()
            for width,trace,site in order:
                row = visit(browser,url+"/"+site,width,n,trace)
                if hashes.setdefault(width,row["hashes"]) != row["hashes"]:
                    raise ValueError("Different dialog frame")
                rows.append(dict(session=session,site=site,width=width,trace=trace,**row))
            browser.close()
            print("Completed",session+1,file=sys.stderr,flush=True)
        server.shutdown()
    sizes = {s:(root/s/"wasm/gpui-c.js").stat().st_size for s in ("base","candidate")}
    return dict(chromium=version,unit="us",seed=7101,sessions=sessions,samples=n,adapterBytes=sizes,
                mirrorKeys=["wall","thread","styleCount","layoutCount","gcCount"],
                trials=rows,plain=compare(rows,sessions) if sessions>=6 else [])


def repeat_plain(root):
    """Alternate adjacent short blocks in two independent contexts without CDP tracing."""
    rows, hashes = [], {}
    handler = partial(Handler,directory=str(root))
    with ThreadingHTTPServer(("127.0.0.1",0),handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}"
        for session in range(8):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            version = browser.version
            for width in ((390,1360) if session%2 else (1360,390)):
                pages, errors = {}, []
                order = ["base","candidate","candidate","base"]
                if (session//2 + int(width==390))%2:
                    order = order[2:]+order[:2]
                for site in order[:2]:
                    page = browser.new_page(viewport={"width":width,"height":900},reduced_motion="reduce")
                    page.on("pageerror",lambda e: errors.append(str(e)))
                    page.goto(f"{url}/{site}/components/dialog/?variant=auto")
                    page.wait_for_function("()=>window.__gpuiDocs?.instance")
                    pages[site] = page
                samples = {site:[] for site in pages}
                for site in order*2:
                    result = pages[site].evaluate(RUN,dict(count=3,trace=False))
                    if hashes.setdefault(width,result["hashes"]) != result["hashes"]:
                        raise ValueError("Different dialog frame")
                    samples[site].extend(result["times"])
                for site,page in pages.items():
                    page.close()
                    rows.append(dict(session=session,width=width,site=site,trace=False,
                                     times=samples[site],hashes=hashes[width]))
                if errors:
                    raise ValueError(errors)
            browser.close()
            print("Repeated",session+1,file=sys.stderr,flush=True)
        server.shutdown()
    return dict(chromium=version,unit="us",sessions=8,samples=12,trials=rows,plain=compare(rows,8))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("root",type=Path)
    parser.add_argument("--smoke",action="store_true")
    parser.add_argument("--repeat-plain",action="store_true")
    args = parser.parse_args()
    if args.repeat_plain:
        print(json.dumps(repeat_plain(args.root),separators=(",",":")))
        sys.exit(0)
    print(json.dumps(run(args.root,1 if args.smoke else 8,2 if args.smoke else 12),separators=(",",":")))
