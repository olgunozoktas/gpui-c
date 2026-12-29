"""Measure the eight-link docs finder, including synchronous layout."""
import json
import shutil
import statistics
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright
from test_ui_kit import Handler

root = Path(__file__).resolve().parents[1]
with ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=str(root / "_site/ui"))) as server, sync_playwright() as pw:
    threading.Thread(target=server.serve_forever, daemon=True).start()
    browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
    page = browser.new_page(viewport={"width": 1360, "height": 900})
    page.goto(f"http://127.0.0.1:{server.server_port}/")
    page.locator("#search").click()
    samples = page.evaluate("""async () => {
      const field = document.querySelector("#finder input");
      const nav = document.querySelector("#finder nav");
      const values = ["workspace", "task", "missing", "forms", ""];
      const out = [];
      for (let block = 0; block < 33; block++) {
        const start = performance.now();
        for (let i = 0; i < 50; i++) {
          field.value = values[i % values.length];
          field.dispatchEvent(new Event("input", {bubbles:true}));
          void nav.offsetHeight;
          await Promise.resolve();
        }
        if (block >= 3) out.push((performance.now() - start) / 50);
      }
      return out;
    }""")
    print(json.dumps(dict(chromium=browser.version, block_ms_per_query=samples,
                          median_ms=statistics.median(samples), p95_ms=sorted(samples)[28]), indent=2))
    browser.close()
    server.shutdown()
