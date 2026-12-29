"""Direct-import Chromium tests for the portable team directory."""
import re
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import expect, sync_playwright

from test_tab_keys import Handler

KIT = Path(__file__).resolve().parents[1] / "ui-kit"


def fixture(page, url, mode):
    page.goto(url + "package.json")
    page.set_content(f"""
        <link rel="stylesheet" href="./kit.css">
        <link rel="stylesheet" href="./directory.css">
        <body class="gk" data-mode="{mode}">
        <div id="host"></div><div id="sibling"></div>
        <dialog><button>Close</button></dialog>
    """)
    page.evaluate("""async () => {
        const {mountDirectory} = await import('./directory.js');
        window.mountDirectory = mountDirectory;
        window.records = [..."GZBDAFKCHAEJI"].map((letter, i) => ({
            key:"opaque-"+i, name:"Fixture "+letter, email:"unit"+i+"@example.invalid",
            role:i%2 ? "Writer" : "Reader", status:["invited","active","away"][i%3],
            disabled:i === 1 || i === 12
        }));
        window.changes = [];
        const source = structuredClone(records);
        window.directory = mountDirectory(host, {members:source, onChange:keys => changes.push(keys)});
        window.peer = mountDirectory(sibling);
        for (const member of source) Object.assign(member, {key:"changed", name:"Changed", disabled:true});
        source.reverse();
        source.pop();
        window.part = (name, root=host) => root.querySelector('[data-gpui-part="'+name+'"]');
        window.boxes = () => [...host.querySelectorAll('[data-gpui-part=select-row]')];
        window.ids = new Map();
        window.verifyRows = expected => {
            if (boxes().length !== expected.length) return false;
            return boxes().every((box, i) => {
                const index = expected[i], member = records[index], id = box.dataset.gpuiId;
                if (!ids.has(index)) ids.set(index, id);
                const row = box.closest("tbody tr");
                return row && row.textContent.includes(member.email) && row.textContent.includes(member.name)
                    && row.textContent.includes(member.role) && row.textContent.toLowerCase().includes(member.status)
                    && box.disabled === member.disabled && box.checked === directory.selected.includes(member.key)
                    && id && ids.get(index) === id && directory.inspect(id)?.checked === box.checked;
            }) && new Set(ids.values()).size === ids.size;
        };
    }""")
    host = page.locator("#host")
    expect(host.get_by_role("table")).to_have_accessible_name(re.compile(r"\S"))
    expect(host.get_by_role("columnheader")).to_have_count(4)
    expect(host.get_by_role("checkbox")).to_have_count(7)
    for control in host.locator("button:visible, input, select").all():
        expect(control).to_have_accessible_name(re.compile(r"\S"))
    assert page.evaluate("""() => {
        const controls = [...host.querySelectorAll("button, input, select")].filter(n => !n.hidden);
        const dom = [...document.querySelectorAll("[id]")];
        return host.contains(directory.root) && directory.inspect("missing") === null &&
            new Set(dom.map(n => n.id)).size === dom.length &&
            new Set(controls.map(n => n.dataset.gpuiId)).size === controls.length &&
            controls.every(n => {
                const d = n.dataset, summary = directory.inspect(d.gpuiId);
                return d.gpuiComponent && d.gpuiPart && d.gpuiAction && d.gpuiId &&
                    summary?.id === d.gpuiId && summary.action === d.gpuiAction &&
                    summary.disabled === n.disabled && JSON.parse(d.gpuiState).disabled === n.disabled;
            });
    }""")
    assert page.evaluate("verifyRows([0,1,2,3,4,5])")


def part(page, name):
    return page.locator(f"#host [data-gpui-part={name}]")


def selection(page, indexes, count):
    assert page.evaluate("""([indexes, count]) => {
        const expected = indexes.map(i => records[i].key);
        const matches = values => values.length === expected.length && expected.every(k => values.includes(k));
        return changes.length === count && (!count || matches(changes.at(-1))) &&
            matches(directory.selected) && !peer.selected.length;
    }""", [indexes, count]), (indexes, count)


def paging(page):
    bulk = part(page, "select-page")
    rows = part(page, "select-row")
    previous, following = part(page, "previous"), part(page, "next")
    expect(previous).to_be_disabled()
    rows.first.press("Space")
    expect(rows.first).to_be_focused()
    expect(bulk).to_have_js_property("indeterminate", True)
    assert page.evaluate("directory.inspect(part('select-page').dataset.gpuiId).mixed")
    selection(page, [0], 1)
    page.evaluate("directory.selected.length = changes[0].length = 0")
    assert page.evaluate("directory.selected.length === 1")
    page.keyboard.press("Tab")
    expect(rows.nth(2)).to_be_focused()
    bulk.press("Space")
    expect(bulk).to_be_checked()
    expect(bulk).to_have_js_property("indeterminate", False)
    selection(page, [0, 2, 3, 4, 5], 2)
    assert page.evaluate("verifyRows([0,1,2,3,4,5])")
    page.evaluate("window.oldBox = boxes()[0]")
    following.press("Enter")
    assert page.evaluate("""verifyRows([6,7,8,9,10,11]) && !oldBox.isConnected &&
        directory.inspect(oldBox.dataset.gpuiId) === null""")
    expect(bulk).not_to_be_checked()
    bulk.click()
    selection(page, [0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11], 3)
    bulk.click()
    selection(page, [0, 2, 3, 4, 5], 4)
    rows.nth(3).click()
    selection(page, [0, 2, 3, 4, 5, 9], 5)
    following.press("Enter")
    assert page.evaluate("verifyRows([12])")
    expect(following).to_be_disabled()
    expect(bulk).to_be_disabled()
    expect(previous).to_be_focused()
    previous.press("Enter")
    assert page.evaluate("verifyRows([6,7,8,9,10,11])")
    expect(bulk).to_have_js_property("indeterminate", True)
    previous.press("Enter")
    expect(following).to_be_focused()
    assert page.evaluate("verifyRows([0,1,2,3,4,5]) && ids.size === 13")
    assert page.evaluate("""() => {
        const live = boxes()[0], id = live.dataset.gpuiId;
        const stale = oldBox === live ? live.cloneNode(true) : oldBox;
        live.replaceWith(stale);
        stale.click();
        const blocked = directory.inspect(id) === null;
        stale.replaceWith(live);
        return blocked && verifyRows([0,1,2,3,4,5]);
    }""")
    selection(page, [0, 2, 3, 4, 5, 9], 5)


def sort_and_filter(page):
    for field in ("name", "role", "status"):
        button = part(page, "sort-" + field)
        for direction in ("ascending", "descending"):
            button.press("Enter")
            expect(button).to_be_focused()
            expect(page.locator("#host th[aria-sort=" + direction + "] button")).to_have_attribute(
                "data-gpui-part", "sort-" + field)
            assert page.evaluate("""([field, direction]) => {
                const order = records.map((_,i) => i).sort((a,b) =>
                    (direction === "ascending" ? 1 : -1) * records[a][field].localeCompare(records[b][field]));
                return verifyRows(order.slice(0,6));
            }""", [field, direction]), (field, direction)
    selection(page, [0, 2, 3, 4, 5, 9], 5)
    part(page, "next").click()
    search = part(page, "search")
    search.fill("uNiT9@x")
    assert page.evaluate("verifyRows([])")
    search.press("Backspace")
    expect(search).to_be_focused()
    assert page.evaluate("verifyRows([9])")
    expect(part(page, "select-page")).to_be_checked()
    status = part(page, "status")
    status.select_option("away")
    assert page.evaluate("verifyRows([])")
    for name in ("next", "previous", "select-page"):
        expect(part(page, name)).to_be_disabled()
    selection(page, [0, 2, 3, 4, 5, 9], 5)
    part(page, "clear").press("Enter")
    expect(search).to_be_focused()
    selection(page, [], 6)
    search.fill("")
    assert page.evaluate("verifyRows([2,5,8,11])")
    part(page, "select-page").click()
    selection(page, [2, 5, 8, 11], 7)
    search.fill("Fixture B")
    assert page.evaluate("verifyRows([2])")
    part(page, "reset").click()
    expect(search).to_have_value("")
    expect(status).to_have_value("all")
    assert page.evaluate("""verifyRows([0,1,2,3,4,5]) && !directory.selected.length &&
        changes.length === 7 && !host.querySelector('th:is([aria-sort=ascending],[aria-sort=descending])')""")


def reference_search(page):
    page.evaluate("""() => {
        const long = "É".repeat(4096);
        records = Array.from({length:31}, (_, i) => ({
            key:"k"+i, name:["Zoe","İpek","東京","zoe","Åsa"][i%5],
            email:"u"+i+"@example.invalid", role:i===30 ? long+"尾" : i%2 ? "Reader" : "Writer",
            status:["active","away","invited"][i%3], disabled:i%7===0
        }));
        ids.clear();
        changes.length = 0;
        directory = mountDirectory(host, {members:records, onChange:keys=>changes.push(keys)});
        const field = part("search"), filter = part("status");
        let step = 0;
        function check(query, key="", direction=1) {
            step++;
            const needle = query.trim().toLowerCase();
            const order = records.map((_,i)=>i).filter(i=>{
                const r = records[i];
                return (filter.value==="all" || r.status===filter.value) &&
                    [r.name,r.email,r.role].join(" ").toLowerCase().includes(needle);
            });
            // Stable sort of the filtered source keeps ties in input order in either direction.
            if (key) order.sort((a,b)=>{
                const x = records[a][key].toLowerCase(), y = records[b][key].toLowerCase();
                return direction * (Number(x>y)-Number(x<y));
            });
            const pages = Math.max(1, Math.ceil(order.length/6));
            for (let p=0; p<pages; p++) {
                if (p) part("next").click();
                const state = JSON.parse(directory.root.dataset.gpuiState);
                if (state.count!==order.length || state.pages!==pages || state.page!==p+1 ||
                    part("next").disabled!==(p+1===pages) || part("previous").disabled!==(p===0) ||
                    !verifyRows(order.slice(p*6,p*6+6)))
                    throw Error("Reference mismatch at step "+step+", page "+(p+1));
            }
        }
        function edit(value, key, direction) {
            field.value = value;
            field.dispatchEvent(new InputEvent("input", {bubbles:true}));
            check(value, key, direction);
        }
        boxes()[1].click();
        check("");
        boxes()[0].click();
        for (const key of ["name","role","status","name"]) {
            for (const direction of [1,-1]) {
                part("sort-"+key).click();
                check(field.value, key, direction);
                for (const value of ["  @EXAMPLE  ", "u1", "u19@", "u19@x", "u19@", "u1", "u1"])
                    edit(value, key, direction);
            }
        }
        for (const status of ["away","invited","all"]) {
            filter.value = status;
            filter.dispatchEvent(new Event("change", {bubbles:true}));
            check("u1", "name", -1);
        }
        for (const value of ["", "i\u0307PEK", "invalid Wr", long+"尾", long+"X"])
            edit(value, "name", -1);
        field.focus();
        field.dispatchEvent(new CompositionEvent("compositionstart", {bubbles:true}));
        field.value = "東京";
        field.dispatchEvent(new InputEvent("input", {bubbles:true, isComposing:true}));
        check(long+"X", "name", -1);
        field.dispatchEvent(new CompositionEvent("compositionend", {bubbles:true}));
        check("東京", "name", -1);
        if (document.activeElement!==field) throw Error("Composition lost focus");
        edit("", "name", -1);
    }""")
    selection(page, [1, 30], 2)
    page.evaluate("directory.destroy()")


def inspection(page):
    part(page, "search").fill("DraftToken")
    assert page.evaluate("""() => {
        const field = part("search"), id = field.dataset.gpuiId;
        field.dataset.extra = "DraftToken";
        Object.defineProperty(field, "value", {configurable:true, get(){throw Error("Read draft")}});
        try {
            const base = directory.inspect(id), full = directory.inspect(id, {bounds:true, colors:true});
            return base.focused && base !== full && !("bounds" in base) && !("colors" in base) &&
                full.bounds.width > 0 && full.colors.color && !JSON.stringify([base, full]).includes("DraftToken");
        } finally {
            delete field.value;
            delete field.dataset.extra;
        }
    }""")
    assert page.evaluate("""() => {
        const privateData = /opaque-|Fixture |@example|DraftToken|Writer|Reader/i;
        const clean = () => [...host.querySelectorAll("*")].every(n =>
            !privateData.test(JSON.stringify([n.dataset, n.dataset.gpuiId && directory.inspect(n.dataset.gpuiId)])));
        if (!clean()) return false;
        directory.reset();
        if (!clean()) return false;
        const [box, disabled] = boxes(), id = box.dataset.gpuiId;
        disabled.dispatchEvent(new MouseEvent("click", {bubbles:true}));
        if (!directory.inspect(disabled.dataset.gpuiId).disabled) return false;
        for (const prop of ["hidden", "inert"]) {
            host[prop] = true;
            box.click();
            const blocked = directory.inspect(id) === null;
            host[prop] = false;
            if (!blocked) return false;
        }
        const modal = document.querySelector("dialog");
        modal.showModal();
        box.click();
        const covered = directory.inspect(id) === null;
        modal.close();
        return covered && !directory.selected.length && changes.length === 7 && verifyRows([0,1,2,3,4,5]);
    }""")


def lifecycle(page):
    page.evaluate("""() => {
        const stale = boxes()[0], id = stale.dataset.gpuiId;
        directory.destroy();
        if (host.childElementCount || directory.inspect(id) !== null) throw Error("Disposed inspection");
        const good = records[0];
        const marker = host.appendChild(document.createElement("span"));
        for (const bad of [{key:good.key}, {key:""}, {key:3}, {name:" "}, {role:null}, {email:3},
                           {status:"unknown"}, {disabled:1}]) {
            let rejected = false;
            try { mountDirectory(host, {members:[good, {...records[1], ...bad}]}); }
            catch (error) { rejected = error instanceof TypeError || error instanceof RangeError; }
            if (!rejected || host.childNodes.length !== 1 || host.firstChild !== marker)
                throw Error("Invalid record must fail before mount");
        }
        marker.remove();
        const empty = mountDirectory(host, {members:[]});
        if (boxes().length || !part("select-page").disabled || !part("next").disabled)
            throw Error("Empty directory");
        empty.destroy();
        let calls = 0;
        const next = mountDirectory(host, {members:records, onChange() {
            calls++;
            next.destroy();
        }});
        stale.click();
        directory.reset();
        directory.destroy();
        if (!next.root.isConnected || next.selected.length || calls || changes.length !== 7)
            throw Error("Stale action after remount");
        boxes()[0].click();
        if (calls !== 1 || host.childElementCount || !peer.root.isConnected)
            throw Error("Callback teardown");
        part("next", sibling).click();
        part("next", sibling).click();
        if (sibling.querySelectorAll('[data-gpui-part="select-row"]').length !== 3 ||
            !part("next", sibling).disabled) throw Error("Default directory");
        peer.destroy();
        if (sibling.childElementCount) throw Error("Sibling teardown");
    }""")


def reset_and_blur(page):
    page.evaluate("""async () => {
        const form = document.createElement("form");
        document.body.append(form);
        form.append(host);
        const picker = mountDirectory(host);
        const tick = () => new Promise(resolve=>setTimeout(resolve,5));
        boxes()[0].click();
        form.addEventListener("reset",e=>e.preventDefault(),{once:true});
        form.reset();
        await tick();
        if (picker.selected.length!==1) throw Error("Canceled reset");
        form.reset();
        const field = part("search");
        field.value = "no-such-person";
        field.dispatchEvent(new Event("input",{bubbles:true}));
        await tick();
        if (field.value!=="no-such-person" || boxes().length || picker.selected.length)
            throw Error("Late reset");
        picker.reset();
        const box = boxes()[0];
        box.focus();
        box.addEventListener("blur",()=>picker.destroy(),{once:true});
        picker.reset();
        if (host.childElementCount) throw Error("Disposed during blur");
        const fresh = mountDirectory(host);
        form.reset();
        fresh.destroy();
        const replacement = mountDirectory(host);
        boxes()[0].click();
        await tick();
        if (replacement.selected.length!==1) throw Error("Stale reset");
        replacement.destroy();
    }""")


def check(browser, url, width, mode):
    page = browser.new_page(viewport={"width": width, "height": 850}, has_touch=width < 768)
    errors = []
    page.on("pageerror", lambda error: errors.append(error.name))
    fixture(page, url, mode)
    paging(page)
    sort_and_filter(page)
    inspection(page)
    page.evaluate("document.documentElement.style.fontSize = '150%'; document.documentElement.dir = 'rtl'")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth && verifyRows([0,1,2,3,4,5])")
    lifecycle(page)
    reset_and_blur(page)
    reference_search(page)
    assert not errors, errors
    page.close()
    print(width, mode, "directory checks passed")


if __name__ == "__main__":
    handler = partial(Handler, directory=str(KIT))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        for width in (1360, 390):
            for mode in ("light", "dark"):
                check(browser, f"http://127.0.0.1:{server.server_port}/", width, mode)
        browser.close()
        server.shutdown()
