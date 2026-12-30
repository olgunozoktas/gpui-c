"""Ordinary Accordion commands only. See prepare_accordion_matrix and BENCHMARKS.md."""
import argparse
import hashlib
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

from bench_tab_keys import Handler

SITES = ("j0w0","j0w1","j1w0","j1w1","base","candidate")
SEED = 7201
# #72 deliberately measures the original JS adapter before its focus fix.
OLD_ADAPTER = "7b8360d1cccf7e34d2dce86aff67f35946d05ee0fe8b7e9aa45f4b275d1b8147"


def expected_redirect(site, digest):
    historical = site in ("j0w0", "j0w1") and digest == OLD_ADAPTER
    return [True, not historical]

RUN = """async ({trace,n,position}) => {
 const {instance:a,runtime:r} = window.__gpuiDocs;
 const [one,two] = a.a11yRoot.querySelectorAll("button"), x="1020", y="1021";
 const check=(ok,msg)=>{if(!ok) throw Error(msg)};
 const frame=()=>new Promise(resolve=>requestAnimationFrame(resolve));
 const now=()=>performance.now();
 await frame();
 check(!a.measureHash && crossOriginIsolated && !document.querySelector(".inspector").open,"fixture");
 const heading=document.querySelectorAll(".accordion-layer button")[1];
 const scroll=scrollY;
 const stable=()=>check(scrollY===scroll && heading.matches(":hover")===(position==="heading"),"pointer or scroll");
 stable();
 const seq=[x,y,x,y,x,y,x,y];
 const times=[], dispatch=[], probes=[];
 const cb=a.onFrame;
 let paints=0,hash,probe;
 a.onFrame=function(t){if(t.rendered) paints++; cb.call(a,t);};
 const native=a.ex, member=a._isGroupControl;
 const present=a._present, sync=a._syncA11y;
 function timed(key,fn){
   return function(...args){
     if(!probe) return fn.apply(this,args);
     const start=now();
     const result=fn.apply(this,args);
     probe[key]+=now()-start;
     return result;
   };
 }
 const events=[];
 const onFocus=e=>{if(probe) events.push(e.target.dataset.gpuiId)};
 const menu=document.querySelector("#menu-toggle");
 const observer=new MutationObserver(()=>{});
 if(trace){
   a._present=timed("present",present);
   a._syncA11y=timed("sync",sync);
   a.ex=Object.create(native,{gpui_web_step:{value:timed("draw",native.gpui_web_step)},gpui_web_focus:{value:(...args)=>{
     if(probe) probe.calls++;
     return native.gpui_web_focus(...args);
   }}});
   a._isGroupControl=function(node){
     const t=now(),ok=member.call(a,node);
     if(probe) probe.membership+=now()-t;
     return ok;
   };
   a.a11yRoot.addEventListener("focusin",onFocus);
   observer.observe(menu,{attributes:true,attributeFilter:["aria-expanded"]});
 }
 for(let j=-2;j<n;j++){
   check(a.focus(x),"initial focus");
   a.stepNow(now());
   await frame();
   check(document.activeElement===one,"first");
   const before=paints;
   const record=trace && j>=0;
   if(record){
     observer.takeRecords();
     probe={calls:0,membership:0,draw:0,present:0,sync:0};
     console.timeStamp("acc-start");
   }
   const start=now();
   let ok=true;
   for(const id of seq) if(!a.activate(id)) ok=false;
   const committed=now();
   const rc=a.stepNow(committed);
   const end=now();
   if(record){
     console.timeStamp("acc-end");
     check(events.join()===seq.slice(1).join(),"focus order");
     events.length=0;
     probes.push([probe.calls,Math.round(probe.membership*1000),observer.takeRecords().length,
       ...[probe.draw,probe.present,probe.sync].map(t=>Math.round(t*1000))]);
     probe=null;
   }
   await frame();
   stable();
   check(ok && rc===1 && a.stepNow(now())===0 && paints===before+1,"extra paint");
   check(document.activeElement===two && a.inspect(y).state.focused && !a.inspect(x).state.focused &&
     a.getProp("expanded") && !a.getProp("undo_expanded") &&
     one.ariaExpanded==="true" && two.ariaExpanded==="false","state");
   const h=native.gpui_web_fb_hash_lo(a.handle)>>>0;
   hash??=h;
   check(hash===h,"hash");
   if(j>=0){
     times.push(Math.round((end-start)*1000));
     dispatch.push(Math.round((committed-start)*1000));
   }
 }
 a.onFrame=cb;
 if(trace){
   a.ex=native;
   a._present=present;
   a._syncA11y=sync;
   a._isGroupControl=member;
   a.a11yRoot.removeEventListener("focusin",onFocus);
   observer.disconnect();
 }
 return {times,dispatch,probes,hash,variant:r.meta.variant};
}"""

REDIRECT = """async () => {
 const a=window.__gpuiDocs.instance;
 const [one,two]=a.a11yRoot.querySelectorAll("button");
 one.addEventListener("focusin",()=>two.focus(),{once:true});
 if(!a.activate("1020")) throw Error("redirect rejected");
 if(a.stepNow(performance.now())!==1) throw Error("redirect paint failed");
 const focused=a.inspect("1021").state.focused;
 if(a.inspect("1020").state.focused===focused) throw Error("ambiguous focus");
 return [document.activeElement===two,focused];
}"""


def cpu_samples(events,n):
    marks = []
    for e in events:
        if e["name"] == "TimeStamp":
            label = e["args"]["data"]["message"]
            if label in ("acc-start","acc-end"):
                marks.append((e["ts"],e["tts"],label,e["pid"],e["tid"]))
    marks.sort()
    if len(marks) != 2*n or len({m[3:] for m in marks}) != 1:
        raise ValueError("Missing or mixed renderer timestamps")
    result = []
    last = 0
    for start,end in zip(marks[::2],marks[1::2]):
        if (start[2],end[2]) != ("acc-start","acc-end") or not last <= start[1] <= end[1]:
            raise ValueError("Invalid trace order")
        result.append([end[0]-start[0],end[1]-start[1]])
        last = end[1]
    return result


def visit(browser,url,width,trace,n,positions):
    variant = "scalar" if width==390 else "simd128"
    page = browser.new_page(viewport=dict(width=width,height=900),reduced_motion="reduce")
    errors = []
    page.on("pageerror",lambda e:errors.append(str(e)))
    page.goto(f"{url}/components/accordion/?variant={variant}")
    page.wait_for_function("()=>window.__gpuiDocs?.instance || document.querySelector('.canvas-error')?.textContent")
    problem = page.locator(".canvas-error").text_content()
    if problem:
        raise ValueError((url,problem))
    if trace:
        cdp = page.context.new_cdp_session(page)
        events,done = [],[]
        cdp.on("Tracing.dataCollected",lambda e:events.extend(e["value"]))
        cdp.on("Tracing.tracingComplete",lambda e:done.append(e))
        cdp.send("Tracing.start",dict(categories="-*,devtools.timeline",transferMode="ReportEvents"))
    rows = []
    for position in positions:
        page.locator(".accordion-layer button").last.evaluate("el=>el.scrollIntoView({block:'center',behavior:'instant'})")
        if position=="heading":
            page.locator(".accordion-layer button").last.hover()
        else:
            page.mouse.move(1,1)
        row = page.evaluate(RUN,dict(n=n,trace=trace,position=position))
        if row["variant"] != variant:
            raise ValueError("Unexpected variant")
        rows.append(dict(pointer=position,**row))
    if trace:
        cdp.send("Tracing.end")
        deadline = time.monotonic()+20
        while not done and time.monotonic()<deadline:
            page.wait_for_timeout(10)
        if not done or done[0].get("dataLossOccurred"):
            raise ValueError("Incomplete trace")
        spans = cpu_samples(events,n*2)
        for i,row in enumerate(rows):
            row["cpu"] = spans[i*n:(i+1)*n]
    redirect = page.evaluate(REDIRECT)
    page.close()
    if errors:
        raise ValueError(errors)
    return dict(redirect=redirect,rows=rows)


def run(root,smoke,sites=SITES):
    rng = random.Random(SEED)
    trials,hashes = [],{}
    expected = {s: expected_redirect(s, hashlib.sha256((root/s/"wasm/gpui-c.js").read_bytes()).hexdigest())
                for s in sites}
    sessions = 1 if smoke else 8
    n = 2 if smoke else 10
    handler = partial(Handler,directory=str(root))
    with ThreadingHTTPServer(("127.0.0.1",0),handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}"
        for trace in (False,True):
            for session in range((1 if smoke else 2) if trace else sessions):
                browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
                version = browser.version
                if session%2==0:
                    widths = [390,1360]
                    rng.shuffle(widths)
                    order = []
                    for w in widths:
                        blocks = [list(sites[i:i+2]) for i in range(0,len(sites),2)]
                        rng.shuffle(blocks)
                        for block in blocks:
                            rng.shuffle(block)
                            order.extend((s,w) for s in block)
                else:
                    order.reverse()
                positions = ["heading","parked"] if session%2 else ["parked","heading"]
                for site,width in order:
                    trial = visit(browser,url+"/"+site,width,trace,n,positions)
                    for row in trial["rows"]:
                        key = (width,row["pointer"])
                        if hashes.setdefault(key,row["hash"]) != row["hash"]:
                            raise ValueError("Frame mismatch")
                    if trial["redirect"] != expected[site]:
                        raise ValueError(f"Unexpected redirect for {site}: {trial['redirect']}")
                    trials.append(dict(site=site,width=width,session=session,trace=trace,**trial))
                browser.close()
                print("trace" if trace else "plain",session+1,file=sys.stderr,flush=True)
        server.shutdown()
    sizes = {s:{f:(root/s/f).stat().st_size for f in ("assets/docs-app.js","wasm/gpui-c.js",
             "wasm/gpui-c-scalar.wasm","wasm/gpui-c-simd128.wasm")} for s in sites}
    return dict(chromium=version,unit="us",sizes=sizes,seed=SEED,sessions=sessions,samples=n,
                probeKeys=["focusCalls","membershipUs","menuWrites","wasmStepUs","presentUs","syncUs"],cpuKeys=["wall","thread"],
                redirectKeys=["dom","painted"],trials=trials)


if __name__=="__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("root",type=Path)
    parser.add_argument("--smoke",action="store_true")
    parser.add_argument("--pair",action="store_true",help="Use only base and candidate sites")
    args = parser.parse_args()
    print(json.dumps(run(args.root,args.smoke,SITES[-2:] if args.pair else SITES),separators=(",",":")))
