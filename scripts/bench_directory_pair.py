"""Compare directory exports under the same sorted and unsorted edits."""
import argparse
import json
from pathlib import Path

from analyze_kit_pair import analyze_pair
from bench_directory import measure
from paired_kit import ROOT, run_pair

BASE = "8d630e2f265b724aa45b19aa6e605ccf677fe4af"
STAGES = ("mount","sort","search","combined","extend","backspace","miss","all","status",
          "reverse","page","bulk","unsorted")
RUN = """async ({size,n})=>{
 const now=()=>performance.now(), metrics={};
 const check=ok=>{if(!ok)throw Error("Directory result mismatch")};
 const part=key=>document.querySelector('[data-gpui-part="'+key+'"]');
 const email=i=>"u"+i+"@studio.example";
 let peak=0;
 for(let j=-2;j<n;j++){
   await new Promise(resolve=>requestAnimationFrame(resolve));
   let app;
   function record(name,elapsed){
     if(j>=0)(metrics[name]??=[]).push(Math.round(elapsed*1000));
   }
   function measure(name,action){
     const start=now();
     action();
     const height=app.root.offsetHeight;
     const end=now();
     check(height>0);
     record(name,end-start);
     return end;
   }
   function verify(count,first){
     const rows=app.root.querySelectorAll("tbody tr");
     peak=Math.max(peak,rows.length);
     check(rows.length===Math.min(count,6) && JSON.parse(app.root.dataset.gpuiState).count===count);
     if(first!=null)check(rows[0].querySelector("small").textContent===email(first));
   }
   const start=now();
   measure("mount",()=>{app=create()});
   const sort=part("sort-name"),search=part("search"),status=part("status");
   function edit(value){
     search.value=value;
     search.dispatchEvent(new Event("input",{bubbles:true}));
   }
   measure("sort",()=>sort.click());
   verify(size,0);
   check(sort.parentElement.getAttribute("aria-sort")==="ascending" &&
     app.root.querySelectorAll("tbody small")[1].textContent===email(size/2));
   search.focus();
   const last=email(size-1);
   const end=measure("search",()=>edit(last));
   record("combined",end-start);
   verify(1,size-1);
   measure("extend",()=>edit(last+"x"));
   verify(0);
   measure("backspace",()=>edit(last));
   verify(1,size-1);
   measure("miss",()=>edit("unmatched"));
   verify(0);
   measure("all",()=>edit("member"));
   verify(size,0);
   check(document.activeElement===search);
   measure("status",()=>{
     status.value="active";
     status.dispatchEvent(new Event("change",{bubbles:true}));
   });
   verify(Math.ceil(size/3),0);
   status.value="all";
   status.dispatchEvent(new Event("change",{bubbles:true}));
   edit("");
   measure("reverse",()=>sort.click());
   const top=[...app.root.querySelectorAll("tbody small")].map(el=>Number(el.textContent.slice(1).split("@")[0]));
   check(sort.parentElement.getAttribute("aria-sort")==="descending" && top[1]===top[0]+size/2 &&
         (top[0]*7919)%(size/2)===size/2-1);
   const next=part("next"),bulk=part("select-page");
   measure("page",()=>next.click());
   check(JSON.parse(app.root.dataset.gpuiState).page===2);
   const eligible=[...app.root.querySelectorAll("tbody input:enabled")].length;
   measure("bulk",()=>bulk.click());
   check(bulk.checked && app.selected.length===eligible);
   app.reset();
   measure("unsorted",()=>edit(last));
   verify(1,size-1);
   app.destroy();
   check(!document.querySelector("main").childElementCount && !app.selected.length);
 }
 return {metrics,peak};
}"""


def analyze(data):
    return analyze_pair(data,STAGES,6,("mountedBytes","sortedBytes","afterDestroyBytes"),
                        ("mount","sort","search"))


if __name__=="__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--site",type=Path,default=ROOT/"_site/ui")
    parser.add_argument("--smoke",action="store_true")
    args = parser.parse_args()
    samples,sessions = (1,2) if args.smoke else (4,6)
    data = run_pair(args.site,"directory",BASE,7801,measure,RUN,samples,sessions)
    if not args.smoke:
        data["summary"] = analyze(data)
    print(json.dumps(data,separators=(",",":")))
