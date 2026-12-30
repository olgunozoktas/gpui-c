"""Check the optional kit with both WASM variants and measure semantic DOM work."""
import re
import json
import shutil
import statistics
import threading
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from playwright.sync_api import sync_playwright, expect

from check_choices import check_choices
from check_gallery_fields import check_gallery_fields
from check_code_input import check_code_input
from check_registry_gallery import check_registry_gallery
from verify_kit import KIT, PUBLIC
from check_scales import check_scales
from check_account import check_account
from check_account_errors import check_account_errors
from check_settings_errors import check_settings_errors
from check_account_inspect import check_account_inspect
from check_account_identity import check_account_identity
from check_account_edit import check_account_edit
from check_form_reset import check_form_reset
from check_agent_refresh import check_agent_refresh
from check_app_shell import check_app_shell
from check_settings import check_settings
from check_form_owner import check_form_owner
from check_invitation_rows import check_invitation_rows
from check_invitation_errors import check_invitation_errors
from check_invitation_prefix import check_invitation_prefix
from check_invitation_guards import check_invitation_guards
from check_invitation_dense import check_invitation_dense
from check_invitation_edits import check_invitation_edits
from check_invitation_recheck import check_invitation_recheck
from check_settings_inspect import check_settings_inspect
from check_invitation_inspect import check_invitation_inspect
from check_tasks import check_tasks
from check_task_inspect import check_task_inspect
from check_task_reveal import check_task_reveal
from check_task_mutation import check_task_mutation
from check_task_focus import check_task_focus
from check_task_errors import check_task_errors
from check_field_codes import check_field_codes
from check_task_keys import check_task_keys
from check_task_dense import check_task_dense
from check_project_inspect import check_project_inspect
from check_inbox import check_inbox
from check_inbox_inspect import check_inbox_inspect
from check_inbox_long import check_inbox_long
from check_inbox_cursor import check_inbox_cursor
from check_inbox_source import check_inbox_source
from check_task_pages import check_task_pages
from check_projects import check_projects
from check_project_pages import check_project_pages
from check_project_jump import check_project_jump
from check_project_reset import check_project_reset
from check_invitations import check_invitations
from check_period import check_period
from check_period_inspect import check_period_inspect
from check_steps import check_steps
from check_theme_web import check_theme_web

ROOT = Path(__file__).resolve().parents[1]


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def check(browser, url, width, variant):
    page = browser.new_page(viewport={"width":width, "height":950})
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.goto(url + "ui-kit/?variant=" + variant)
    page.set_default_timeout(6000)
    host = page.locator("#kit-demo")
    expect(host.locator("canvas")).to_have_attribute("data-gpui-component", "slider")
    host.locator('[data-gpui-key="value"]').press("End")
    expect(page.locator("#kit-state")).to_contain_text('"value": 100')
    host.locator('[data-gpui-action="reset"]').click()
    expect(page.locator("#kit-state")).to_contain_text('"value": 64')
    examples = page.locator("#kit-gallery [data-gpui-scope]")
    mapping = json.loads((ROOT / "docs/component-map.json").read_text())
    expected = set(mapping["browser_examples"]) - {"forgot-password"}  # alternate screen
    expect(examples).to_have_count(len(expected))
    assert sorted(expected) == sorted(examples.evaluate_all("els=>els.map(e=>e.dataset.gpuiScope)"))
    check_registry_gallery(page, page.request.get(url + "ui/src/registry.json").json())
    for entry in mapping["topics"]:
        if "#" in entry["route"]:
            assert page.locator("#"+entry["route"].split("#")[1]).count() == 1, entry
    assert examples.evaluate_all("""els => els.every(el=>JSON.parse((el.matches("[data-gpui-component]")?el:el.querySelector("[data-gpui-component]")).dataset.gpuiState))""")
    directory = page.locator("#example-directory")
    row = directory.locator('[data-gpui-part="select-row"]:enabled').first
    identity = row.get_attribute("data-gpui-id")
    assert identity and json.loads(row.get_attribute("data-gpui-actions"))
    row.press("Space")
    expect(row).to_be_checked()
    assert json.loads(row.get_attribute("data-gpui-state"))["checked"]
    expect(directory.locator('[data-gpui-part="select-page"]')).to_be_checked(indeterminate=True)
    directory.locator('[data-gpui-part="next"]').press("Enter")
    assert row.get_attribute("data-gpui-id") != identity
    directory.locator('[data-gpui-part="previous"]').press("Enter")
    expect(row).to_have_attribute("data-gpui-id", identity)
    expect(row).to_be_checked()
    directory.locator('[data-gpui-part="reset"]').click()
    expect(row).not_to_be_checked()
    assert not json.loads(row.get_attribute("data-gpui-state"))["checked"]
    assert directory.locator('[data-gpui-part="reset"]').evaluate("""async button => {
        window.scrollTo({top:0, behavior:"instant"});
        button.blur();
        button.focus();
        const {top, bottom} = button.getBoundingClientRect();
        await new Promise(done => requestAnimationFrame(() => requestAnimationFrame(done)));
        return top >= 0 && bottom <= innerHeight &&
            Math.abs(button.getBoundingClientRect().top - top) < 1;
    }""")
    combo = page.locator("#example-combobox")
    query = combo.get_by_role("combobox")
    query.fill("Portugal")
    expect(combo.get_by_role("option")).to_have_count(2)
    query.press("ArrowDown")
    query.press("Enter")
    expect(query).to_have_value("Porto")
    assert "Porto" not in query.get_attribute("data-gpui-state")
    combo.get_by_role("button", name="Reset").click()
    expect(query).to_have_value("Copenhagen")
    expect(page.locator("#example-datalist input")).to_have_attribute("list", re.compile("languages$"))
    check_gallery_fields(page)
    check_code_input(page)
    otp = page.locator('[data-gpui-scope="otp-input"]')
    otp.locator("input").fill("123456")
    for item in [otp, otp.locator("input")]:
        assert "123456" not in item.get_attribute("data-gpui-state")
    toggle = page.locator('[data-gpui-scope="toggle"] [aria-pressed]')
    toggle.click()
    assert json.loads(toggle.get_attribute("data-gpui-state"))["pressed"]
    expect(toggle).to_have_attribute("data-gpui-component", "toggle")
    nav = page.locator('[data-gpui-component="pagination"]')
    nav.locator('[data-gpui-action="next"]').click()
    assert json.loads(nav.get_attribute("data-gpui-state"))["page"] == 2
    assert page.evaluate("""async () => {
      const {loadGpuiWasmModule} = await import("../wasm/gpui-c.js");
      try {
        await loadGpuiWasmModule({baseDir:"../wasm", verifyManifest:false, forceScalar:true,
          trustedSha256:{scalar:"0".repeat(64)}});
      } catch (e) { return e.message.includes("pinned WASM digest mismatch"); }
      return false;
    }""")
    expect(page.locator(".release-stage")).to_have_text("Alpha")
    for check_module in (check_theme_web, check_choices, check_scales, check_steps, check_period, check_period_inspect, check_account, check_account_errors, check_settings_errors, check_account_inspect, check_account_identity, check_account_edit, check_form_reset, check_agent_refresh, check_app_shell, check_settings, check_form_owner, check_invitation_rows, check_invitation_errors, check_invitation_prefix, check_invitation_guards, check_invitation_dense, check_invitation_edits, check_invitation_recheck, check_settings_inspect, check_invitation_inspect, check_invitations, check_projects, check_project_pages, check_project_jump, check_project_reset, check_task_inspect, check_task_reveal, check_task_mutation, check_task_focus, check_task_errors, check_field_codes, check_task_keys, check_task_dense, check_project_inspect, check_tasks, check_task_pages, check_inbox, check_inbox_inspect, check_inbox_long, check_inbox_cursor, check_inbox_source):
        check_module(page)
    shell = page.locator("#example-app-shell")
    menu = shell.locator('[data-gpui-part="toggle"]')
    if menu.is_visible():
        menu.click()
    shell.get_by_role("button", name="Projects", exact=True).click()
    expect(shell.get_by_text("Atlas · Web")).to_be_visible()
    assert shell.evaluate("el => el.scrollWidth <= el.clientWidth")
    project = shell.locator("#example-projects")
    project.get_by_role("button", name="Next page").press("Enter")
    expect(project.locator('[data-project=p7] [data-gpui-action=open]')).to_be_focused()
    project.get_by_role("button", name="Previous page").press("Enter")
    project.locator('input[inputmode="numeric"]').fill("2")
    project.locator('input[inputmode="numeric"]').press("Enter")
    project.get_by_role("button", name="Previous projects").click()
    expect(project.locator('[data-project=p1] [data-gpui-action=open]')).to_be_focused()
    project.get_by_role("button", name="Atlas · Web", exact=True).press("Enter")
    expect(shell.get_by_role("dialog")).to_contain_text("checkout flow")
    page.keyboard.press("Escape")
    project.locator("input[type=search]").fill("orbit")
    page.locator('.kit-jumps [href="#example-app-shell"]').click()
    page.locator('.kit-jumps [href="#example-projects"]').click()
    expect(project.locator("input[type=search]")).to_have_value("orbit")
    project.locator("input[type=search]").fill("")
    task_link = page.locator('.kit-jumps [href="#example-tasks"]')
    task_link.click()
    tasks = shell.locator("#example-tasks")
    tasks.get_by_role("button", name="Check focus order").click()
    tasks.locator("input").fill("Local task draft")
    page.locator('.kit-jumps [href="#example-projects"]').click()
    expect(tasks).to_be_hidden()
    task_link.click()
    expect(tasks.locator("input")).to_have_value("Local task draft")
    tasks.locator("input").press("Escape")
    expect(tasks.get_by_role("button", name="Check focus order")).to_be_focused()
    lane = tasks.locator('[data-column="todo"]')
    lane.locator('[data-gpui-action="add"]').click()
    tasks.locator("input").fill("Prepare launch")
    tasks.locator("input").press("Enter")
    expect(lane).to_have_attribute("data-page", "2")
    expect(lane.get_by_role("button", name="Prepare launch")).to_be_focused()
    lane.locator('[data-gpui-action="previous"]').press("Enter")
    expect(lane.get_by_role("button", name="Plan interviews")).to_be_focused()
    expect(tasks.locator('[data-column="doing"]')).to_have_attribute("data-page", "1")
    assert shell.evaluate("el => el.scrollWidth <= el.clientWidth")
    jump = page.locator('.kit-jumps [href="#example-settings"]')
    jump.click()
    form = shell.locator("#example-settings")
    field = form.get_by_role("textbox")
    expect(field).to_be_visible()
    field.fill("Local draft")
    identity = field.get_attribute("data-gpui-id")
    if menu.is_visible():
        menu.click()
    shell.get_by_role("button", name="Overview", exact=True).click()
    expect(form).to_be_hidden()
    jump.click()
    expect(field).to_have_value("Local draft")
    assert field.get_attribute("data-gpui-id") == identity
    form.get_by_role("combobox").select_option("dark")
    form.get_by_role("button", name="Save changes").click()
    expect(form.get_by_role("status")).to_have_text("Changes saved")
    expect(shell).to_have_attribute("data-mode", "dark")
    assert form.evaluate("el => el.scrollWidth <= el.clientWidth")
    invite = page.locator('.kit-jumps [href="#example-invitations"]')
    invite.click()
    editor = shell.locator("#example-invitations")
    address = editor.get_by_role("textbox")
    address.fill("team@example.invalid")
    key = address.get_attribute("data-gpui-id")
    editor.get_by_role("combobox").select_option("editor")
    jump.click()
    expect(editor).to_be_hidden()
    invite.click()
    expect(address).to_have_value("team@example.invalid")
    expect(editor.get_by_role("combobox")).to_have_value("editor")
    assert address.get_attribute("data-gpui-id") == key
    editor.get_by_role("button", name="Preview", exact=True).click()
    expect(editor.get_by_role("status")).to_contain_text("1 recipient")
    assert editor.evaluate("el => el.scrollWidth <= el.clientWidth")
    buttons = page.locator("#buttons")
    expect(buttons.locator('[aria-busy=true]')).to_be_disabled()
    for button_kind in ("primary", "secondary", "quiet", "danger"):
        button = buttons.locator(f'[data-gpui-action="{button_kind}"]')
        button.press("Enter")
        expect(buttons.get_by_role("status")).to_contain_text(button_kind.capitalize())
    page.locator('.kit-jumps [href="#example-forgot-password"]').click()
    expect(page.locator("#account form")).to_have_attribute("data-gpui-scope", "forgot-password")
    page.locator('.kit-jumps [href="#example-login"]').click()
    expect(page.locator("#account form")).to_have_attribute("data-gpui-scope", "login")
    search = page.locator("#site-search")
    search.fill("range slider")
    expect(page.locator('#search-results a[href$="#example-range-slider"]')).to_have_count(1)
    search.fill("")
    missing = page.locator("#kit-gallery").evaluate("""host => [...host.querySelectorAll(
        'button,input,select,summary,textarea,[contenteditable]:not([contenteditable=false]),a[href]')].filter(el => {
          const d=el.dataset;
          return !(d.gpuiComponent && d.gpuiId && d.gpuiPart && d.gpuiAction && JSON.parse(d.gpuiState))
        }).map(el=>el.outerHTML.slice(0,100))""")
    assert not missing, missing
    host.screenshot(path=ROOT / f"build/visual/kit-{width}.png")
    for c in json.loads((ROOT/"docs/catalog.json").read_text())["components"]:
        if not c["browser_capable"]:
            continue
        page.select_option("#kit-scene", str(c["scene_id"]))
        canvas = host.locator("canvas")
        expect(canvas).to_have_attribute("data-gpui-component", c["id"])
        expect(page.locator("#kit-state")).to_contain_text('"id": "' + c["id"] + '"')
        expect(host.locator("[data-gpui-key]")).to_have_count(len(c["props"]))
        assert page.evaluate("document.documentElement.scrollWidth<=innerWidth"), c["id"]
        assert not errors, errors
    print(width, variant, "kit OK", flush=True)
    page.close()


def benchmark(browser, url):
    page = browser.new_page()
    page.goto(url + "ui-kit/")
    page.wait_for_selector("#kit-demo canvas")
    result = page.evaluate("""async () => {
      const {loadGpuiWasmModule} = await import('./../wasm/gpui-c.js');
      const runtime = await loadGpuiWasmModule({baseDir:'../wasm'});
      const root = document.createElement('div');
      document.body.append(root);
      const canvas = document.createElement('canvas');
      const instance = runtime.mountCanvas(canvas, {sceneId:101, width:760, height:320, a11yRoot:root});
      if (root.children.length !== 3) throw Error("checkbox node count");
      const node = root.children[1];
      if (!instance.activate(node.dataset.gpuiId)) throw Error("activation rejected");
      instance.stepNow(performance.now());
      if (root.children[1] !== node || node.getAttribute("aria-checked") === null) throw Error("lost identity");
      const expected = root.innerHTML;
      const values = {keyed:[], rebuild:[]};
      for (let r=-2;r<12;r++) {
        for (const mode of (r%2 ? ["keyed","rebuild"] : ["rebuild","keyed"])) {
          const start = performance.now();
          for (let n=0;n<500;n++) {
            if (mode==="rebuild") { root.replaceChildren(); instance._nodes.clear(); }
            instance._syncA11y();
          }
          const us = (performance.now()-start)*2;
          if (root.innerHTML !== expected) throw Error("unequal output");
          if (r>=0) values[mode].push(us);
        }
      }
      const old = root.children[0];
      instance.selectScene(108);
      old.click();
      instance.stepNow(performance.now());
      if (old.isConnected || instance.activate("99999")) throw Error("stale node");
      instance.destroy();
      if (root.children.length || canvas.hasAttribute("data-gpui-state")) throw Error("cleanup");
      return values;
    }""")
    print(json.dumps({"chromium": browser.version, "iterations":500, "scene":101, "samples_us":result,
                      "median_us":{k:statistics.median(v) for k,v in result.items()}}))
    page.close()


def check_built_kit(directory):
    for name in PUBLIC:
        target = directory / name
        if not target.is_file() or target.read_bytes() != (KIT / name).read_bytes():
            raise RuntimeError(f"Rebuild _site before browser tests. Stale UI kit file: {name}")


if __name__ == "__main__":
    check_built_kit(ROOT / "_site" / "ui-kit")
    handler = partial(Handler, directory=str(ROOT / "_site"))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        url = f"http://127.0.0.1:{server.server_port}/"
        check(browser, url, 390, "scalar")
        check(browser, url, 1360, "auto")
        benchmark(browser, url)
        browser.close()
        server.shutdown()
