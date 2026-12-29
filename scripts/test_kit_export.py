"""Exercise only the copyable source groups without WASM or the docs shell."""
import hashlib
import json
import shutil
import tempfile
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright
from export_kit import export
from test_ui_kit import Handler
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


def check(tmp):
    source = tmp / "source"
    export(source)
    export(tmp / "repeat")
    assert {f.relative_to(source):f.read_bytes() for f in source.rglob("*") if f.is_file()} == {
        f.relative_to(tmp / "repeat"):f.read_bytes() for f in (tmp / "repeat").rglob("*") if f.is_file()}
    registry = json.loads((source / "registry.json").read_text())
    for name, digest in registry["files"].items():
        assert hashlib.sha256((source / name).read_bytes()).hexdigest() == digest
    site = tmp / "demo"
    site.mkdir()
    files = set().union(*registry["groups"].values())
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
            page.goto(f"http://127.0.0.1:{server.server_port}/")
            check_inbox(page)
            check_inbox_inspect(page)
            check_inbox_long(page)
            check_inbox_cursor(page)
            check_inbox_source(page)
            check_task_inspect(page)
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
            print("Standalone groups passed", {name:sum((site/f).stat().st_size for f in group)
                  for name,group in registry["groups"].items()})
            browser.close()
        finally:
            server.shutdown()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        check(Path(directory))
