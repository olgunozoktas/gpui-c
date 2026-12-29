"""Measure synchronous work only. Build the docs first."""
import json
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import sync_playwright
from test_ui_kit import Handler, ROOT

WORK = """() => {
  const host = document.querySelector('#account');
  const form = host.querySelector('form');
  const email = form.querySelector('input[type=email]');
  const submit = form.querySelector('[type=submit]');
  const period = document.querySelector('#period');
  const full = period.querySelector('[data-gpui-part=month]');
  const clear = period.querySelector('[data-gpui-part=reset]');
  const measure = fn => {
    const blocks = [];
    for (let block=0;block<22;++block) {
      const begin = performance.now();
      for (let i=0;i<50;i++) fn();
      if (block>=2) blocks.push(1000*(performance.now()-begin)/50);
    }
    return blocks;
  };
  const invalid = measure(() => form.requestSubmit(submit));
  if (email.ariaInvalid !== 'true' || document.activeElement !== email) throw Error('validation');
  const range = measure(() => {full.click(); clear.click();});
  if (!clear.disabled || period.querySelector('[aria-pressed=true]')) throw Error('range');
  return {invalid, range};
}"""

if __name__ == "__main__":
    with ThreadingHTTPServer(("127.0.0.1",0),partial(Handler,directory=str(ROOT/"_site"))) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        page = browser.new_page(viewport={"width":1360,"height":900})
        page.goto(f"http://127.0.0.1:{server.server_port}/ui-kit/")
        page.wait_for_selector("#account form")
        print(json.dumps({"chromium":browser.version,"warmup_blocks":2,"iterations_per_block":50,
              "scope":"Synchronous JS and DOM including agent refresh, excluding presentation and deferred observers. Invalid resubmission and full-month select plus clear.",
              "block_means_us":page.evaluate(WORK)}, indent=2))
        browser.close()
        server.shutdown()
