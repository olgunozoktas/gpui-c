"""Exercise only the copyable source groups without WASM or the docs shell."""
from copy import deepcopy
import hashlib
import json
import shutil
import tempfile
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path
from zipfile import ZipFile

from playwright.sync_api import sync_playwright
from export_kit import export, GROUPS
from kit_registry import COMPONENTS, agent_registry
from test_ui_kit import Handler
from check_split import check_split
from check_scale_modules import check_scale_modules
from check_rating import check_rating
from check_rating_delivery import check_rating_delivery
from check_range_owner import check_range_owner
from check_range_agent import check_range_agent
from playwright.sync_api import expect
from check_otp import check_otp
from check_otp_form import check_otp_form
from check_registry_forms import check_registry_forms
from check_registry_platforms import check_platforms
from check_registry_mounts import check_registry_mounts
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


def check_registry(source, registry):
    check_platforms(registry)
    agents = registry["agents"]
    assert set(agents) == {"version", "components", "attributes", "inspectOptions"}
    assert agents["version"] == 1 and agents["inspectOptions"] == ["bounds", "colors"]
    assert agents["attributes"] == {k:"data-gpui-" + k for k in
                                    ("component", "scope", "id", "part", "actions", "state", "error")}
    expected = {**registry["files"], "registry.json":hashlib.sha256((source / "registry.json").read_bytes()).hexdigest()}
    assert (source / "SHA256SUMS").read_text() == "".join(f"{digest}  {name}\n" for name,digest in expected.items())
    for mutate in (
        lambda c: c.pop("tasks"),
        lambda c: c["projects"].update(module="../projects.js"),
        lambda c: c["account"].update(extra="discard"),
        lambda c: c["account"]["views"]["login"].update(extra="discard"),
        lambda c: c["tasks"].update(methods=["destroy", "destroy"]),
        lambda c: c["settings"]["views"]["settings"]["errors"].update(name=["other"]),
        lambda c: c["account"]["views"].update(settings={"errors":{}}),
    ):
        changed = deepcopy(COMPONENTS)
        mutate(changed)
        try:
            agent_registry(GROUPS, changed)
        except ValueError:
            continue
        raise AssertionError("Invalid declaration accepted")


def check(tmp):
    source = tmp / "source"
    export(source)
    export(tmp / "repeat")
    assert {f.relative_to(source):f.read_bytes() for f in source.rglob("*") if f.is_file()} == {
        f.relative_to(tmp / "repeat"):f.read_bytes() for f in (tmp / "repeat").rglob("*") if f.is_file()}
    registry = json.loads((source / "registry.json").read_text())
    check_registry(source, registry)
    for name, digest in registry["files"].items():
        assert hashlib.sha256((source / name).read_bytes()).hexdigest() == digest
    site = tmp / "demo"
    site.mkdir()
    with ZipFile(source / "docs/rating.zip") as example:
        assert set(example.namelist()) == {"index.html", "example.js", "LICENSE", "src/agent.js",
                                           "src/kit.css", "src/rating.js", "src/scale-base.js", "src/scales.css"}
        example.extractall(site / "rating")
    with ZipFile(source / "docs/range-slider.zip") as example:
        assert set(example.namelist()) == {"index.html", "example.js", "LICENSE", "src/agent.js",
                                           "src/kit.css", "src/range-slider.js", "src/scale-base.js", "src/scales.css"}
        example.extractall(site / "range")
    with ZipFile(source / "docs/otp-input.zip") as example:
        assert set(example.namelist()) == {"index.html", "example.js", "LICENSE", "src/agent.js",
                                           "src/kit.css", "src/otp-input.js", "src/otp-input.css", "src/code-edit.js"}
        example.extractall(site / "otp")
    with ZipFile(source / "docs/combobox.zip") as example:
        assert set(example.namelist()) == {"index.html", "example.js", "LICENSE", "src/agent.js",
                                           "src/kit.css", "src/combobox.js", "src/combobox.css"}
        example.extractall(site / "destination")
    with ZipFile(source / "docs/directory.zip") as example:
        assert set(example.namelist()) == {"index.html", "example.js", "LICENSE", "src/agent.js",
                                           "src/kit.css", "src/directory.js", "src/directory.css"}
        example.extractall(site / "directory")
    files = {"scales.js"}.union(*registry["groups"].values())
    for name in files:
        shutil.copyfile(source / name, site / name)
    css = "".join(f'<link rel="stylesheet" href="{name}">' for name in sorted(files) if name.endswith(".css"))
    (site / "index.html").write_text(css + """<main class="gk"><div id="account"></div>
      <div id="period"></div></main><script type="module">
      import {mountAccount} from './account.js';
      import {mountDateRangePicker} from './period.js';
      mountAccount(document.querySelector('#account'));
      mountDateRangePicker(document.querySelector('#period'), {
        month:'2024-02',value:{start:'2024-02-12', end:'2024-02-16'}
      });</script>""")
    with ThreadingHTTPServer(("127.0.0.1",0),partial(Handler,directory=str(site))) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        try:
            browser = p.chromium.launch(executable_path=shutil.which('chromium'))
            page = browser.new_page(viewport={"width":390,"height":900}, timezone_id="America/New_York")
            page.set_default_timeout(4000)
            base = f"http://127.0.0.1:{server.server_port}/"
            page.goto(base + "rating/")
            average = page.locator('[data-gpui-part="average"]')
            expect(average).to_have_text("4.32")
            page.get_by_role("radio", name="1 of 5, Poor").click()
            expect(average).to_have_text("4.20")
            page.get_by_role("button", name="Reset").click()
            expect(average).to_have_text("4.32")
            page.goto(base + "range/")
            matches = page.locator('[data-gpui-part="matches"]')
            expect(matches).to_have_text("141 stays in range")
            low = page.get_by_role("slider", name="Minimum")
            low.press("End")
            expect(matches).to_have_text("5 stays in range")
            page.get_by_role("button", name="Reset").click()
            expect(matches).to_have_text("141 stays in range")
            page.goto(base + "otp/")
            code = page.locator(".gk-otp input")
            code.focus()
            page.keyboard.insert_text("１２３ 456")
            assert code.evaluate("el => el.value === '123456'")
            code.press("Enter")
            assert page.locator("output").inner_text() == "Format correct. Nothing was sent."
            page.locator(".gk-otp button").click()
            assert not page.locator("output").inner_text()
            assert code.evaluate("el => !el.value && document.activeElement === el")
            page.goto(base + "destination/")
            field = page.get_by_role("combobox")
            assert field.evaluate("(el, label) => el.value === label", "Lisbon")
            field.fill("Ams")
            page.get_by_role("option").click()
            assert field.evaluate("(el, label) => el.value === label", "Amsterdam")
            page.goto(base + "directory/")
            rows = page.locator('[data-gpui-part="select-row"]')
            assert rows.count() == 6
            page.locator('[data-gpui-part="select-page"]').press("Space")
            assert rows.evaluate_all("els => els.some(el => el.checked) && els.every(el => el.checked !== el.disabled)")
            page.locator('[data-gpui-part="next"]').press("Enter")
            assert rows.evaluate_all("els => els.length === 6 && els.every(el => !el.checked)")
            page.locator('[data-gpui-part="clear"]').press("Enter")
            page.locator('[data-gpui-part="previous"]').press("Enter")
            assert rows.evaluate_all("els => els.length === 6 && els.every(el => !el.checked)")
            page.goto(base)
            check_scale_modules(page)
            check_rating(page)
            check_rating_delivery(page)
            check_range_agent(page)
            check_range_owner(page)
            check_split(page)
            check_otp(page)
            check_otp_form(page)
            check_registry_forms(page, registry)
            check_registry_mounts(page, registry)
            check_inbox(page)
            check_inbox_inspect(page)
            check_inbox_long(page)
            check_inbox_cursor(page)
            check_inbox_source(page)
            check_task_inspect(page)
            check_task_reveal(page)
            check_task_mutation(page)
            check_task_focus(page)
            check_task_errors(page)
            check_field_codes(page)
            check_task_keys(page)
            check_task_dense(page)
            check_project_inspect(page)
            check_tasks(page)
            check_task_pages(page)
            check_projects(page)
            check_project_pages(page)
            check_project_jump(page)
            check_project_reset(page)
            check_invitations(page)
            check_settings(page)
            check_form_owner(page)
            check_invitation_rows(page)
            check_invitation_errors(page)
            check_invitation_prefix(page)
            check_invitation_guards(page)
            check_invitation_dense(page)
            check_invitation_edits(page)
            check_invitation_recheck(page)
            check_settings_inspect(page)
            check_invitation_inspect(page)
            check_app_shell(page)
            check_account(page)
            check_account_errors(page)
            check_settings_errors(page)
            check_account_inspect(page)
            check_account_identity(page)
            check_account_edit(page)
            check_form_reset(page)
            check_agent_refresh(page)
            check_period(page)
            check_period_inspect(page)
            print("Standalone groups passed", {name:sum((site/f).stat().st_size for f in group)
                  for name,group in registry["groups"].items()})
            browser.close()
        finally:
            server.shutdown()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        check(Path(directory))
