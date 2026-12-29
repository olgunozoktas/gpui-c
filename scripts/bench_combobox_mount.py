"""Paired synchronous mount and first interaction against a pinned Pages export."""
import argparse
import gzip
import hashlib
import json
import platform
import random
import shutil
import subprocess
import sys
import tempfile
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright

from bench_combobox import Handler, ROOT, measure

BASE = "a2b9e49c17c4661e5b1e5c1ba39afe778d8c0177"
SEED = 7601
GROUPS = [(w,s) for w in (390,1440) for s in (100,10000,100000)]
SIDES = ("base","candidate")
RUN = """async ({size,samples})=>{
 const metrics={};
 const now=()=>performance.now();
 const host=document.querySelector("#host");
 const last="City "+String(size-1).padStart(6,"0");
 const check=ok=>{if(!ok)throw Error("Picker state mismatch")};
 check(crossOriginIsolated);
 let peak=0;
 for(let i=-2;i<samples;i++){
   await new Promise(resolve=>requestAnimationFrame(resolve));
   const t=now();
   const picker=create();
   const mounted=now();
   const input=picker.root.querySelector("input");
   input.focus();
   function edit(text){
     input.value=text;
     input.dispatchEvent(new Event("input",{bubbles:true}));
     return picker.root.offsetHeight;
   }
   function verify(height,count,index){
     const active=document.getElementById(input.getAttribute("aria-activedescendant"));
     const rows=picker.root.querySelectorAll("[role=option]");
     peak=Math.max(peak,rows.length);
     check(height>0 && document.activeElement===input &&
       JSON.parse(picker.root.dataset.gpuiState).count===count &&
       rows.length===Math.min(count,8) &&
       (count ? active===rows[0] && active.id.endsWith("-option-"+index) : !active));
   }
   const ready=now();
   const height=edit("city");
   const first=now();
   verify(height,size,0);
   const startMiss=now();
   const missHeight=edit("unmatched");
   const missed=now();
   verify(missHeight,0);
   const startLast=now();
   const lastHeight=edit(last);
   const found=now();
   verify(lastHeight,1,size-1);
   input.dispatchEvent(new KeyboardEvent("keydown",{key:"Enter",bubbles:true,cancelable:true}));
   check(picker.value==="k"+(size-1));
   picker.destroy();
   check(!host.childElementCount && picker.value===null);
   if(i>=0){
     const values={mount:mounted-t,first:first-ready,combined:first-t,miss:missed-startMiss,last:found-startLast};
     for(const [k,v] of Object.entries(values)) (metrics[k]??=[]).push(Math.round(v*1000));
   }
 }
 return {metrics,peak};
}"""


def run(site, smoke):
    n, sessions = (1,2) if smoke else (8,8)
    rng = random.Random(SEED)
    trials,files = [],{}
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        for side in SIDES:
            folder = root/side
            folder.mkdir()
            for name in ("agent.js","combobox.js","combobox.css","kit.css","package.json","combobox.zip"):
                file = name if name.endswith(".zip") else "src/"+name
                data = (subprocess.check_output(["git","show",f"{BASE}:ui/{file}"],cwd=ROOT)
                        if side=="base" else (site/file).read_bytes())
                if name not in ("combobox.zip","combobox.js") and side=="candidate":
                    if data != (root/"base"/name).read_bytes():
                        raise ValueError(f"Unmatched fixture {name}")
                (folder/name).write_bytes(data)
            js = (folder/"combobox.js").read_bytes()
            files[side] = dict(bytes=len(js),gzip9=len(gzip.compress(js,mtime=0)),
                               sha256=hashlib.sha256(js).hexdigest(),zipBytes=(folder/"combobox.zip").stat().st_size)
        handler = partial(Handler,directory=temp)
        with ThreadingHTTPServer(("127.0.0.1",0),handler) as server, sync_playwright() as pw:
            threading.Thread(target=server.serve_forever,daemon=True).start()
            for session in range(sessions):
                browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
                version = browser.version
                if session%2==0:
                    order = [(w,s,rng.sample(SIDES,2)) for w,s in rng.sample(GROUPS,len(GROUPS))]
                else:
                    order = [(w,s,sides[::-1]) for w,s,sides in reversed(order)]
                for width,size,sides in order:
                    for side in sides:
                        url = f"http://127.0.0.1:{server.server_port}/{side}/"
                        result = measure(browser,url,width,size,n,RUN)
                        trials.append(dict(width=width,size=size,side=side,session=session,**result))
                print("session",session+1,file=sys.stderr,flush=True)
                browser.close()
            server.shutdown()
    return dict(chromium=version,platform=platform.platform(),base=BASE,seed=SEED,unit="us",
                sessions=sessions,samples=n,warmup=2,files=files,trials=trials)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--site",type=Path,default=ROOT/"_site/ui")
    parser.add_argument("--smoke",action="store_true")
    args = parser.parse_args()
    print(json.dumps(run(args.site,args.smoke),separators=(",",":")))
