"""Paired synchronous mount and first interaction against a pinned Pages export."""
import argparse
import json
from pathlib import Path

from paired_kit import GROUPS, SIDES, ROOT, run_pair
from bench_combobox import measure

BASE = "a2b9e49c17c4661e5b1e5c1ba39afe778d8c0177"
SEED = 7601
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
    return run_pair(site,"combobox",BASE,SEED,measure,RUN,n,sessions)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--site",type=Path,default=ROOT/"_site/ui")
    parser.add_argument("--smoke",action="store_true")
    args = parser.parse_args()
    print(json.dumps(run(args.site,args.smoke),separators=(",",":")))
