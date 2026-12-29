"""Exercise account forms in the offline gallery and with a host callback."""
import json
import re
from uuid import uuid4

from playwright.sync_api import expect


def check_account(page):
    host = page.locator("#account")
    form = host.locator("form[data-gpui-scope]")
    email_value = f"{uuid4().hex}@example.invalid"
    sample = uuid4().hex

    def part(name):
        return form.locator(f'[data-gpui-part="{name}"]')

    def state(node):
        return json.loads(node.get_attribute("data-gpui-state"))

    def controls(mode):
        expect(form).to_have_attribute("data-gpui-component", mode)
        expect(form).to_have_attribute("data-gpui-scope", mode)
        assert host.evaluate("el => el.scrollWidth <= el.clientWidth")
        nodes = form.locator("input,button")
        for node in nodes.all():
            expect(node).to_have_accessible_name(re.compile(r"\S"))
            expect(node).to_have_attribute("data-gpui-component", mode)
            action = node.get_attribute("data-gpui-action")
            assert action and action in json.loads(node.get_attribute("data-gpui-actions"))
            assert state(node)["disabled"] == node.is_disabled()
        ids = nodes.evaluate_all("els => els.map(el => el.dataset.gpuiId)")
        assert all(ids) and len(set(ids)) == len(ids)
        return ids

    def private():
        # Values belong only to input properties, never markup or metadata.
        assert host.evaluate("(el, samples) => samples.every(s => !el.outerHTML.includes(s))",
                             [email_value.split("@")[0], sample])

    def invalid(node):
        expect(node).to_be_focused()
        expect(node).to_have_attribute("aria-invalid", "true")
        assert node.evaluate(r"""el => (el.getAttribute('aria-describedby') || '').split(/\s+/)
            .some(id => {
                const error = document.getElementById(id);
                return error && error.matches('[role=alert]') && error.innerText.trim();
            })""")
        assert state(form)["status"] == "invalid"

    email, password = part("email"), part("password")
    submit, reveal = part("submit"), part("reveal")
    ids = controls("login")
    expect(password).to_have_attribute("type", "password")
    email.fill("invalid")
    email.press("Enter")
    invalid(email)
    email.fill(email_value)
    submit.click()
    invalid(password)
    password.fill(sample)
    reveal.press("Space")
    expect(password).to_have_attribute("type", "text")
    assert state(reveal)["pressed"] and state(password)["filled"]
    private()
    reveal.press("Space")
    expect(password).to_have_attribute("type", "password")
    assert controls("login") == ids

    requests = []

    def observe(request):
        if request.resource_type in ("fetch", "xhr", "ping", "document"):
            requests.append(request.resource_type)

    page.on("request", observe)
    try:
        password.press("Enter")
        expect(form.get_by_role("status")).to_be_visible()
        expect(form).to_have_attribute("data-gpui-state", re.compile("success"))
        assert not state(password)["filled"] and not state(email)["filled"]
        private()
        part("recover").press("Enter")
        controls("forgot-password")
        expect(password).to_have_count(0)
        expect(email).to_be_focused()
        email.fill("")
        submit.click()
        invalid(email)
        email.fill(email_value)
        email.press("Enter")
        expect(form).to_have_attribute("data-gpui-state", re.compile("success"))
        expect(form.get_by_role("status")).to_be_visible()
        private()
        part("back").press("Enter")
        expect(email).to_be_focused()
        expect(password).to_have_value("")
        assert controls("login") == ids
        assert not requests
    finally:
        page.remove_listener("request", observe)

    page.evaluate("""async ([email, sample]) => {
        const {mountAccount} = await import('./account.js');
        const host = document.body.appendChild(document.createElement('div'));
        host.className = 'gk';
        host.dataset.mode = 'dark';
        const calls = [];
        let resolve, reject;
        function submit(data) {
            calls.push(data);
            return new Promise((ok, fail) => { resolve = ok; reject = fail; });
        }
        const app = mountAccount(host, {mode:'forgot-password', onSignIn:submit, onRecover:submit});
        const part = name => host.querySelector('[data-gpui-part="' + name + '"]');
        const form = () => host.querySelector("form");
        const state = (el = form()) => JSON.parse(el.dataset.gpuiState);
        const tick = () => new Promise(ok => setTimeout(ok, 0));
        const check = (ok, step) => { if (!ok) throw Error(step); };
        try {
            check(host.scrollWidth <= host.clientWidth &&
                  getComputedStyle(part('email')).colorScheme === 'dark', 'dark layout');
            part('email').value = email;
            part('submit').focus();
            part('submit').click();
            await tick();
            check(calls.length === 1 && calls[0].email === email &&
                  Object.keys(calls[0]).length === 1, 'recovery callback');
            check(state().busy && state(part('submit')).disabled &&
                  part('submit').disabled, 'pending state');
            form().dispatchEvent(new Event('submit', {bubbles:true, cancelable:true}));
            await tick();
            check(calls.length === 1, 'duplicate submission');
            reject(Error(sample));
            await tick();
            check(document.activeElement === part('submit'), 'focus on retry');
            check(state().status === 'error' && !state().busy && !part('submit').disabled &&
                  [...host.querySelectorAll('[role=alert]')].some(el => el.innerText.trim()) &&
                  !host.outerHTML.includes(sample), 'generic error and retry');
            part('submit').click();
            await tick();
            check(calls.length === 2, 'retry');
            app.setMode('login');
            resolve();
            await tick();
            check(state().status === 'idle' && part('password'), 'stale recovery completion');
            part('email').value = email;
            part('password').value = sample;
            part('submit').click();
            await tick();
            check(calls.length === 3 && calls[2].email === email &&
                  calls[2].password === sample && !host.outerHTML.includes(sample), 'sign in');
            resolve();
            await tick();
            check(state().status === 'success' && !part('password').value &&
                  !part('email').value && !state(part('submit')).disabled, 'completed sign in');
            part('email').value = email;
            part('password').value = sample;
            part('submit').click();
            await tick();
            const stale = form();
            app.destroy();
            check(!host.childElementCount && !stale.querySelector('input[type=password]').value,
                  'teardown');
            const next = mountAccount(host);
            try {
                stale.dispatchEvent(new Event('submit', {bubbles:true, cancelable:true}));
                resolve();
                await tick();
                check(calls.length === 4 && state().status === 'idle' &&
                      host.querySelectorAll("form").length === 1, 'remount');
            } finally { next.destroy(); }
        } finally { host.remove(); }
    }""", [email_value, sample])
