"""Compare local inbox operations with b6b926b in one Chromium page."""
import hashlib
import json
import platform
import shutil
import statistics
import subprocess

from playwright.sync_api import sync_playwright

from bench_app_shell import KIT, VIEWPORT
from verify_kit import verify

BASE = "b6b926b"
WARMUPS = 3
ROUNDS = 16
PAGE_SIZE = 10
WORK = """async ({size, pattern, warmups, rounds, pageSize}) => {
  const modules = {
    baseline:await import("./baseline.js"),
    candidate:await import("./inbox.js")
  };
  const host = document.querySelector(".gk");
  const items = Array.from({length:size}, (_, i) => ({
    key:"item-" + i, title:"Review " + i, detail:"Project activity",
    read:pattern === "regular" ? i % 3 === 1 : i % 5000 !== 0
  }));
  const unread = items.filter(item => !item.read);
  const firstPage = items.slice(0, pageSize);
  const afterToggle = unread.slice(1, pageSize + 1);
  const afterRemoval = unread.slice(2, pageSize + 2);
  const result = {size, pattern, initial_unread:unread.length};
  for (const variant of Object.keys(modules))
    result[variant] = {samples_ms:{mount:[], toggle:[], filter:[], remove:[], markAll:[]}};

  async function run(variant, round) {
    const {mountInbox} = modules[variant];
    let app;
    function measure(name, action) {
      const start = performance.now();
      action();
      if (host.offsetHeight <= 0) throw Error("Missing layout");
      const elapsed = performance.now() - start;
      if (round >= 0) result[variant].samples_ms[name].push(elapsed);
    }
    void host.offsetHeight;
    measure("mount", () => { app = mountInbox(host, {id:"bench", items, pageSize}); });
    const {root} = app;
    const button = action => root.querySelector('[data-gpui-action="' + action + '"]');
    const mark = button("mark-all"), only = button("unread");
    function check(step, filter, count, expected) {
      const state = JSON.parse(root.dataset.gpuiState);
      const pages = Math.ceil((filter === "all" ? size : count) / pageSize);
      const rows = [...root.querySelectorAll("li button")];
      if (state.total !== size || state.unread !== count || state.filter !== filter ||
          state.page !== (pages ? 1 : 0) || state.pages !== pages ||
          mark.disabled !== !count || rows.length !== expected.length ||
          rows.some((row, i) => {
            const {key, read} = expected[i];
            const pressed = read || (step === "toggle" && i === 0);
            return row.dataset.item !== key || row.dataset.gpuiId !== "bench:toggle:" + key ||
              row.getAttribute("aria-pressed") !== String(pressed) ||
              JSON.parse(row.dataset.gpuiState).pressed !== pressed;
          })) throw Error(variant + " " + step + " " + JSON.stringify(state));
    }
    check("mount", "all", unread.length, firstPage);
    const first = button("toggle");
    await Promise.resolve();
    measure("toggle", () => first.click());
    check("toggle", "all", unread.length - 1, firstPage);
    if (first !== button("toggle")) throw Error("Lost toggle");
    await Promise.resolve();
    measure("filter", () => only.click());
    check("filter", "unread", unread.length - 1, afterToggle);
    const remove = button("toggle");
    await Promise.resolve();
    measure("remove", () => remove.click());
    check("remove", "unread", unread.length - 2, afterRemoval);
    if (document.activeElement !== button("toggle")) throw Error("Removal focus");
    await Promise.resolve();
    measure("markAll", () => mark.click());
    check("markAll", "unread", 0, []);
    if (document.activeElement !== only) throw Error("Mark all focus");
    app.destroy();
    if (host.firstChild) throw Error("Teardown");
  }

  for (let round = -warmups; round < rounds; ++round) {
    const order = round % 2 ? ["candidate", "baseline"] : ["baseline", "candidate"];
    for (const variant of order) await run(variant, round);
  }
  return result;
}"""


def main():
    verify()
    files = {name: (KIT / name).read_bytes()
             for name in ("agent.js", "inbox.js", "kit.css", "inbox.css")}
    files["baseline.js"] = subprocess.check_output(
        ["git", "show", BASE + ":ui-kit/inbox.js"], cwd=KIT)
    origin = "https://inbox.test/"
    html = ('<!doctype html><link rel="stylesheet" href="kit.css">'
            '<link rel="stylesheet" href="inbox.css"><main class="gk" style="width:760px"></main>')

    def serve(route):
        name = route.request.url.removeprefix(origin)
        if not name:
            route.fulfill(body=html, content_type="text/html", headers={
                "Cross-Origin-Opener-Policy": "same-origin",
                "Cross-Origin-Embedder-Policy": "require-corp",
            })
        elif name in files:
            mime = "text/css" if name.endswith(".css") else "text/javascript"
            route.fulfill(body=files[name], content_type=mime)
        else:
            route.abort()

    with sync_playwright() as pw:
        inputs = [(10, "regular"), (1000, "regular"), (100000, "regular"), (100000, "sparse")]
        results = {}
        for trial in range(3):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            version = browser.version
            page = browser.new_page(viewport=VIEWPORT)
            errors = []
            page.on("pageerror", lambda error: errors.append(error))
            page.route("**/*", serve)
            page.goto(origin)
            for size, pattern in inputs[trial:] + inputs[:trial]:
                case = page.evaluate(WORK, dict(size=size, pattern=pattern, warmups=WARMUPS,
                                                rounds=ROUNDS, pageSize=PAGE_SIZE))
                if errors:
                    raise errors[0]
                key = (size, pattern)
                if key not in results:
                    results[key] = case
                else:
                    for variant in ("baseline", "candidate"):
                        for name, samples in case[variant]["samples_ms"].items():
                            results[key][variant]["samples_ms"][name].extend(samples)
            browser.close()
        cases = list(results.values())
        for case in cases:
            for variant in ("baseline", "candidate"):
                data = case[variant]
                data["median_ms"] = {name: statistics.median(values)
                                     for name, values in data["samples_ms"].items()}
        print(json.dumps(dict(
            baseline=BASE + ":ui-kit/inbox.js", candidate="working tree ui-kit/inbox.js",
            sha256={name: hashlib.sha256(body).hexdigest() for name, body in files.items()},
            launches=3, chromium=version, platform=platform.platform(), viewport=VIEWPORT,
            page_size=PAGE_SIZE, warmups=WARMUPS, rounds=ROUNDS,
            scope="Paired fresh mounts, baseline first on even rounds. Regular starts read at "
                  "indices 1 mod 3, sparse starts unread at multiples of 5000. Toggle first, "
                  "filter unread, remove first unread, mark all in filter. Synchronous JS "
                  "and forced layout only. Excludes fixtures, checks, deferred observers, "
                  "teardown and presentation.",
            cases=cases), indent=2))


if __name__ == "__main__":
    main()
