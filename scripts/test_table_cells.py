"""Check the rendered C tree, agent inspection and Chromium accessibility tree."""
import shutil
import threading
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright
from serve_static import make_handler


def tree(page, cdp):
    # The reference also contains a static documentation table.
    nodes = {n["nodeId"]: n for n in cdp.send("Accessibility.getFullAXTree")["nodes"]}
    table, = [n for n in nodes.values() if n["role"]["value"] == "table" and
              n.get("name", {}).get("value") == "System inventory"]
    rows = [nodes[i] for i in table["childIds"]]
    assert all(r["role"]["value"] == "row" for r in rows)
    actual = []
    for i, row in enumerate(rows):
        cells = [nodes[j] for j in row["childIds"]]
        assert all(c["role"]["value"] == ("cell" if i else "columnheader") for c in cells)
        actual.append([c["name"]["value"] for c in cells])
    expected = page.locator('[data-gpui-mirror][role=row]').evaluate_all(
        "rows => rows.map(row => [...row.children].map(cell => cell.textContent))")
    assert actual == expected and len(actual) >= 2
    return actual


CHECK = """offset => {
  const api = window.__gpuiDocs.instance, root = api.canvas;
  const assert = (ok, what) => { if (!ok) throw Error(what); };
  const table = root.querySelector('[role=table]');
  const before = new Map();
  if (offset != null) {
    for (const el of table.querySelectorAll('[data-gpui-id]'))
      before.set(el.dataset.gpuiId, el);
    api.setPropF32(23, offset);
    api.stepNow(performance.now());
  }
  const state = JSON.parse(root.dataset.gpuiState), rows = [...table.children];
  const fields = ["record", "subsystem", "algorithm", "status"];
  for (const field of fields) {
    for (const index of [state.firstRow - 1, state.endRow])
      assert(api.inspectTableCell(index, field) === null, "offscreen cell " + index + "/" + field);
  }
  const count = rows[0].children.length;
  assert(table.ariaRowCount === "100001" && table.ariaColCount === String(count), "counts");
  assert(rows.length === state.endRow - state.firstRow + 1, "visible row count");
  const all = [...root.querySelectorAll('[data-gpui-mirror]')];
  assert(all.length === api.ex.gpui_web_a11y_count(api.handle) && all.length <= 331, "capacity");
  assert(new Set(all.map(n => n.dataset.gpuiId)).size === all.length, "IDs");
  for (const el of all) {
    const d = el.dataset, info = api.inspect(d.gpuiId);
    const name = el.role === "cell" ? el.textContent : el.ariaLabel;
    assert(info && info.role === el.role && info.label === name, "inspection");
    if (el.role === "cell") assert(!el.hasAttribute("aria-label"), "cell name overridden");
    assert(JSON.stringify(info.state) === d.gpuiState, "state");
    assert(!info.actions.length && d.gpuiActions === "[]" && !api.activate(info.id) &&
      !api.focus(info.id) && !api.setValue(info.id, 0), "unexpected action");
    if (el !== table) assert(info.parentId === el.parentElement.dataset.gpuiId &&
      info.parentId === d.gpuiParentId, "parent");
    const {x,y,w,h} = info.bounds;
    assert(w>0 && h>0 && x>=0 && y>=0 && x+w<=root.width+0.01 && y+h<=root.height+0.01, "bounds");
  }
  const bodyTop = api.sceneId === 3 ? 47 : 99;
  const bodyHeight = root.height - (api.sceneId === 3 ? 64 : 134);
  if (offset != null) {
    assert(state.scroll === offset && state.firstRow === Math.floor(offset / 24) &&
      state.endRow === Math.ceil((offset + bodyHeight) / 24), "range at " + offset + JSON.stringify(state));
    const current = new Map(all.map(el => [el.dataset.gpuiId, el]));
    for (const [id, el] of before) {
      if (current.has(id)) assert(current.get(id) === el, "lost overlapping node " + id);
      else {
        assert(!api.inspect(id), "stale ID " + id);
        if (el.isConnected) assert(current.get(el.dataset.gpuiId) === el &&
          el.dataset.gpuiId !== id, "invalid recycled slot " + id);
      }
    }
  }
  const names = ["Layout", "Virtual list", "Editor", "Rendering", "Text", "Storage"];
  const algorithms = ["Flexbox", "Fenwick tree", "Piece table", "Scanline fill", "Glyph atlas", "Hash map"];
  let previous = bodyTop;
  rows.forEach((row,i) => {
    const index = i ? state.firstRow+i-1 : -1;
    assert(row.ariaRowIndex === String(index+2) && row.children.length === count, "row index");
    const meta = api.inspect(row.dataset.gpuiId);
    const rowId = (BigInt(api.sceneId) << 32n) | (BigInt(index + 2) << 3n);
    const labels = i ? ["Row #" + index, names[index % 6], algorithms[index % 6],
                        index % 7 === 3 ? "In review" : "Verified"]
                     : ["Record", "Subsystem", "Algorithm", "Status"];
    assert(meta.id === String(rowId) && meta.state.index === index &&
      meta.label === (i ? labels[0] : "Column headings"), "row state " + index);
    if (i) {
      assert(row.firstChild.textContent === "Row #"+index && Math.abs(meta.bounds.y - previous) < 0.0001, "row geometry");
      previous += meta.bounds.h;
    }
    [...row.children].forEach((el,j) => {
      const cell = api.inspect(el.dataset.gpuiId);
      if (i) assert(JSON.stringify(api.inspectTableCell(index, fields[j])) === JSON.stringify(cell),
        "field lookup " + index + "/" + fields[j]);
      assert(cell.id === String(rowId + BigInt(j+1)) && cell.label === labels[j] &&
        el.textContent === labels[j], "cell " + index + "/" + j);
      assert(cell.state.column === j && el.ariaColIndex === String(j+1), "column");
      assert(cell.bounds.y === meta.bounds.y && cell.bounds.h === meta.bounds.h, "cell clip");
    });
  });
  assert(Math.abs(previous - bodyTop - bodyHeight) < 0.0001, "missing bottom");
  return all.length;
}"""


CHECK_JUMPS = """() => {
  const main = window.__gpuiDocs.instance;
  const canvas = document.body.appendChild(document.createElement("canvas"));
  const other = main.rt.mountCanvas(canvas, {sceneId: main.sceneId, width: 800, height: 500});
  const bodyHeight = canvas.height - (main.sceneId === 3 ? 64 : 134);
  const original = main.inspectTableCell(0, "status");
  const fields = ["record", "subsystem", "algorithm", "status"];
  // The two instances share logical IDs but have independent ranges and columns.
  for (const width of [499, 500, 499, 680, 679, 390]) {
    other.resize(width, 500);
    const compact = width < 500 && main.sceneId === 3;
    const columns = compact ? [0, 1, 3] : width < 500 ? [0, 1] :
                    width < 680 ? [0, 1, 2] : [0, 1, 2, 3];
    for (const first of [90000, 0, 1000, 90000, 0]) {
      if (first === 1000) {
        // Exercise recovery if an extension cleared a text node.
        canvas.querySelector('[role=cell]').textContent = "";
      }
      const ex = other.ex;
      let ids = 0, labels = 0;
      other.ex = {...ex,
        gpui_web_a11y_id(h,i) { ++ids; return ex.gpui_web_a11y_id(h,i); },
        gpui_web_a11y_label_ptr(h,i) { ++labels; return ex.gpui_web_a11y_label_ptr(h,i); }
      };
      other.setPropF32(23, first * 24 + 1);
      other.stepNow(performance.now());
      other.ex = ex;
      const rows = [...canvas.querySelectorAll('[role=row]')].slice(1);
      const context = main.sceneId + "/" + width + "/" + first;
      if (first === 1000 && (ids !== rows.length || labels !== rows.length * columns.length))
        throw Error("redundant C reads " + context);
      if (rows.length !== Math.ceil((bodyHeight + 1) / 24))
        throw Error("jump row count " + context);
      rows.forEach((row, i) => {
        const index = first + i;
        if (row.children.length !== columns.length || row.firstChild.textContent !== "Row #" + index)
          throw Error("jump row " + context + "/" + index);
        fields.forEach((field, j) => {
          const col = columns.indexOf(j), cell = other.inspectTableCell(index, field);
          if (col < 0) {
            if (cell !== null) throw Error("hidden field " + context + "/" + field);
            return;
          }
          const el = row.children[col];
          if (!cell || cell.id !== el.dataset.gpuiId || cell.parentId !== row.dataset.gpuiId ||
              cell.state.column !== col || cell.label !== el.textContent ||
              JSON.stringify(cell) !== JSON.stringify(other.inspect(el.dataset.gpuiId)))
            throw Error("jump field " + context + "/" + index + "/" + field);
          if (compact && field === "status" && cell.label !== (index % 7 === 3 ? "Check" : "OK"))
            throw Error("compact status " + context + "/" + index);
        });
      });
      if (other.inspectTableCell(first ? 0 : 90000, "record") !== null ||
          main.inspectTableCell(90000, "record") !== null ||
          JSON.stringify(main.inspectTableCell(0, "status")) !== JSON.stringify(original))
        throw Error("stale or shared lookup " + context);
    }
  }
  other.destroy();
  canvas.remove();
  if (other.inspectTableCell(0, "record") !== null || !main.inspect(original.id))
    throw Error("instance teardown");
}"""


def test(browser, base, variant):
    page = browser.new_page(viewport={"width":1360, "height":900})
    cdp = page.context.new_cdp_session(page)
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    for path in ("showcase/?variant=" + variant + "#scene=table", "components/data-table/?variant=" + variant):
        page.goto(base + path)
        page.wait_for_function("()=>document.querySelector('canvas [role=cell]')", timeout=8000)
        assert not page.locator("details[open] [id=demo-telemetry]").count()
        page.evaluate(CHECK)
        if path.startswith("components"):
            sample = page.locator("#cell-inspection + p + pre code").inner_text()
            assert page.evaluate("() => {" + sample + "\nreturn cell.label; }") == "Row #0"
        rows = tree(page, cdp)
        assert rows[0] == ["Record","Subsystem","Algorithm","Status"]
        assert rows[1] == ["Row #0","Layout","Flexbox","Verified"]
        page.evaluate("""() => {
          const api = window.__gpuiDocs.instance;
          for (const index of [-1, 0.5, 100000, 2**32, NaN, Infinity, "0", 0n, false, null,
                               undefined, [0], Symbol(), {valueOf() { throw Error("index coercion"); }}])
            if (api.inspectTableCell(index, "record") !== null) throw Error("invalid row accepted");
          for (const field of ["", "Record", "record ", "state", "constructor", "__proto__", 0, 1,
                               false, null, undefined, ["record"], Symbol(), new String("record")])
            if (api.inspectTableCell(0, field) !== null) throw Error("invalid field accepted");
          const cells = api.canvas.querySelectorAll('[role=cell]');
          window.old = cells[0]; window.keep = cells[4];
          const ex = api.ex;
          let reads = 0;
          api.ex = {...ex, gpui_web_a11y_id(h,i) {
            reads++;
            return ex.gpui_web_a11y_id(h,i);
          }};
          api.setPropF32(23, 25);
          api.stepNow(performance.now());
          api.ex = ex;
          // Table, header group and just the entering row group.
          if (reads !== 11) throw Error("unexpected ID reads: " + reads);
          if (old.isConnected || api.inspect(old.dataset.gpuiId) || !keep.isConnected ||
              api.inspect(keep.dataset.gpuiId).bounds.h !== 23) throw Error("stale or lost cell");
        }""")
        page.evaluate(CHECK)
        page.locator("canvas").press("Home")
        page.wait_for_function("()=>document.querySelector('canvas [role=cell]').textContent === 'Row #0'")
        page.evaluate(CHECK)
        assert page.evaluate("keep.isConnected && !old.isConnected")
        page.locator("canvas").press("End")
        page.wait_for_function("()=>document.querySelector('canvas [role=table]').textContent.includes('Row #99999')")
        assert tree(page, cdp)[-1][0] == "Row #99999"
        page.evaluate(CHECK)
        # Distant jumps, sub-row shifts, forward/backward overlap and revisited IDs.
        for offset in (6 + 2**-21, 24 - 2**-19, 24, 24 + 2**-19, 2400, 4800, 731219, 731220, 731244, 731199, 2193781, 12347, 731219, 0):
            page.evaluate(CHECK, offset)
            tree(page, cdp)
        page.evaluate(CHECK_JUMPS)
        if path.startswith("showcase"):
            page.evaluate("""() => {
              const api = window.__gpuiDocs.instance;
              // Exercise the host with exact sizes independent of responsive docs.
              window.extra = document.createElement("canvas");
              document.body.append(extra);
              window.testApi = api.rt.mountCanvas(extra,{sceneId:3,width:800,height:1600});
              testApi.setPropF32(23,1);
              testApi.stepNow(performance.now());
              const cells = extra.querySelectorAll('[role=cell]');
              if (cells.length !== 260 || extra.querySelectorAll('[data-gpui-mirror]').length !== 331)
                throw Error("maximum viewport truncated");
              const status = cells[3], algorithm = cells[2];
              for (const w of [390, 600, 800]) {
                testApi.resize(w,500);
                testApi.stepNow(performance.now());
                const s = testApi.inspect(status.dataset.gpuiId), a = testApi.inspect(algorithm.dataset.gpuiId);
                if (JSON.stringify(testApi.inspectTableCell(0, "status")) !== JSON.stringify(s) ||
                    JSON.stringify(testApi.inspectTableCell(0, "algorithm")) !== JSON.stringify(a))
                  throw Error("logical field mapping at " + w);
                if (w === 390 && (a || s.label !== "OK" || s.state.column !== 2 || !status.isConnected))
                  throw Error("compact mapping");
                if (w === 600 && (s || a.label !== "Flexbox")) throw Error("middle mapping");
                if (w === 800 && (s.label !== "Verified" || s.state.column !== 3)) throw Error("wide mapping");
              }
              for (const w of [390,600,800]) {
                testApi.resize(w,500);
                testApi.setPropF32(23,0);
                testApi.stepNow(performance.now());
                const row = extra.querySelectorAll('[role=row]')[1], first = row.firstChild;
                const oldId = first.dataset.gpuiId;
                testApi.setPropF32(23,2400);
                testApi.stepNow(performance.now());
                const last = testApi.inspect(row.lastChild.dataset.gpuiId);
                const field = w === 600 ? "algorithm" : "status";
                if (testApi.inspectTableCell(0, field) !== null ||
                    JSON.stringify(testApi.inspectTableCell(100, field)) !== JSON.stringify(last))
                  throw Error("rebound field lookup at " + w);
                if (!first.isConnected || testApi.inspect(oldId) || first.textContent !== "Row #100" ||
                    last.parentId !== row.dataset.gpuiId ||
                    last.label !== (w === 390 ? "OK" : w === 600 ? "Glyph atlas" : "Verified"))
                  throw Error("stale rebound row at " + w);
              }
              testApi.destroy();
              if (testApi.inspectTableCell(100, "status") !== null) throw Error("destroyed cell lookup");
              if (extra.querySelector('[data-gpui-mirror]')) throw Error("destroy");
              extra.remove();
            }""")
            page.locator("#scene-gallery").click()
            assert not page.locator("canvas [role=table]").count()
            assert page.evaluate("window.__gpuiDocs.instance.inspectTableCell(0, 'record') === null")
    assert not errors, errors
    page.close()
    print(variant, "table cells and AX tree OK", flush=True)


if __name__ == "__main__":
    class Handler(make_handler(str(Path(__file__).resolve().parents[1] / "_site"), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        for variant in ("scalar","auto"):
            test(browser, f"http://127.0.0.1:{server.server_port}/gpui-c/", variant)
        browser.close()
        server.shutdown()
