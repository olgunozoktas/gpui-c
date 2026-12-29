"""Load matched, isolated portable component fixtures and reverse visit order every session."""
import gzip
import hashlib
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

from bench_tab_keys import Handler

ROOT = Path(__file__).resolve().parents[1]
GROUPS = [(w,s) for w in (390,1440) for s in (100,10000,100000)]
SIDES = ("base","candidate")


def run_pair(site, component, base, seed, measure, workload, n, sessions):
    rng = random.Random(seed)
    trials,files = [],{}
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        for side in SIDES:
            folder = root/side
            folder.mkdir()
            for name in ("agent.js",f"{component}.js",f"{component}.css","kit.css","package.json",f"{component}.zip"):
                file = name if name.endswith(".zip") else "src/"+name
                data = (subprocess.check_output(["git","show",f"{base}:ui/{file}"],cwd=ROOT)
                        if side=="base" else (site/file).read_bytes())
                if name not in (f"{component}.zip",f"{component}.js","package.json") and side=="candidate":
                    if data != (root/"base"/name).read_bytes():
                        raise ValueError(f"Unmatched fixture {name}")
                (folder/name).write_bytes(data)
            js = (folder/f"{component}.js").read_bytes()
            files[side] = dict(bytes=len(js),gzip9=len(gzip.compress(js,mtime=0)),
                               sha256=hashlib.sha256(js).hexdigest(),zipBytes=(folder/f"{component}.zip").stat().st_size)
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
                        result = measure(browser,url,width,size,n,workload)
                        trials.append(dict(width=width,size=size,side=side,session=session,**result))
                print("session",session+1,file=sys.stderr,flush=True)
                browser.close()
            server.shutdown()
    return dict(chromium=version,platform=platform.platform(),base=base,seed=seed,unit="us",
                sessions=sessions,samples=n,warmup=2,files=files,trials=trials)
