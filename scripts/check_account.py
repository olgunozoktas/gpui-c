"""Exercise account forms in the offline gallery and with a host callback."""
import json
import re
from uuid import uuid4

from playwright.sync_api import expect


def check_account(page):
    check_lifetime(page)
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

    # Native reset must clear validation and visibility after browser defaults.
    page.evaluate("""async () => {
        const form = document.querySelector('#account form');
        const field = part => form.querySelector('[data-gpui-part="' + part + '"]');
        const tick = () => new Promise(ok => setTimeout(ok, 0));
        const state = node => JSON.parse(node.dataset.gpuiState);
        const check = (ok, step) => { if (!ok) throw Error(step); };
        field('reveal').click();
        form.addEventListener('reset', e => e.preventDefault(), {once:true});
        form.reset();
        await tick();
        check(field('password').type === 'text' && state(field('password')).filled, 'canceled reset');
        form.reset();
        await tick();
        check(!state(field('email')).filled && !state(field('password')).filled, 'native reset flags');
        check(field('password').type === 'password' && !state(field('reveal')).pressed, 'reset masks');
        form.requestSubmit();
        check(state(form).status === 'invalid', 'validation');
        form.reset();
        await tick();
        check(state(form).status === 'idle' && !state(field('email')).invalid &&
              [...form.querySelectorAll('[role=alert]')].every(e => !e.textContent), 'reset errors');
        form.reset();
        form.requestSubmit();
        await tick();
        check(state(form).status === 'invalid', 'reset must not erase later submission');
        form.reset();
        field('email').value = 'sample@example.invalid';
        field('email').dispatchEvent(new Event('input', {bubbles:true}));
        field('reveal').click();
        await tick();
        check(state(form).status === 'idle' && state(field('email')).filled &&
              field('email').value === 'sample@example.invalid' && state(field('reveal')).pressed &&
              !state(field('password')).invalid, 'new edit after reset');
        field('reveal').click();
    }""")
    assert controls("login") == ids
    email.fill(email_value)
    password.fill(sample)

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
        const calls = [], maskedAtEntry = [];
        let resolve, reject;
        function submit(data) {
            if ('password' in data) {
                const toggle = part('reveal');
                maskedAtEntry.push(part('password').type === 'password' && toggle.disabled &&
                                   state(toggle).disabled && state(toggle).pressed === false);
            }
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
            const reveal = part('reveal');
            const id = reveal.dataset.gpuiId;
            function visibility(shown, busy, step) {
                check(part('reveal') === reveal && reveal.dataset.gpuiId === id &&
                      part('password').type === (shown ? 'text' : 'password') &&
                      reveal.getAttribute('aria-pressed') === String(shown) &&
                      state(reveal).pressed === shown && reveal.disabled === busy &&
                      state(reveal).disabled === busy && !host.outerHTML.includes(sample), step);
            }
            part('password').value = sample;
            reveal.click();
            visibility(true, false, 'synchronous reveal');
            part('submit').click();
            visibility(false, false, 'invalid submission masks');
            check(state().status === 'invalid' && document.activeElement === part('email'),
                  'invalid sign-in focus');
            part('email').value = email;
            reveal.click();
            part('submit').focus();
            part('submit').click();
            check(maskedAtEntry[0], 'masked at callback entry');
            visibility(false, true, 'masked after callback returns');
            reveal.click();
            reveal.dispatchEvent(new MouseEvent('click', {bubbles:true}));
            form().reset();
            check(part('password').value === sample && state().busy, 'pending reset blocked');
            form().requestSubmit();
            await tick();
            visibility(false, true, 'pending activation ignored');
            check(calls.length === 3 && calls[2].email === email &&
                  calls[2].password === sample && !host.outerHTML.includes(sample), 'sign in');
            reject(Error(sample));
            await tick();
            visibility(false, false, 'masked after rejection');
            check(state().status === 'error' && document.activeElement === part('submit') &&
                  part('password').value === sample, 'sign in retry');
            part('email').dispatchEvent(new Event('input', {bubbles:true}));
            check(state().status === 'idle' && !part('error').textContent &&
                  [...form().querySelectorAll('[role=alert]')].every(e => !e.textContent),
                  'edit clears rejection');
            reveal.click();
            visibility(true, false, 'reveal after rejection');
            part('submit').click();
            visibility(false, true, 'masked on retry');
            part('recover').focus();
            resolve();
            await tick();
            check(document.activeElement === part('recover'), 'completion stole focus');
            visibility(false, false, 'masked after success');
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
                check(maskedAtEntry.length === 3 && maskedAtEntry.every(Boolean), 'masked each sign-in');
                check(calls.length === 5 && state().status === 'idle' &&
                      host.querySelectorAll("form").length === 1, 'remount');
            } finally { next.destroy(); }
        } finally { host.remove(); }
    }""", [email_value, sample])

    # Drive actual key events while the host holds a sign-in open.
    page.evaluate("""async () => {
        const {mountAccount} = await import('./account.js');
        const node = document.body.appendChild(document.createElement('div'));
        node.id = 'keyboard-account';
        node.className = 'gk';
        const app = mountAccount(node, {onSignIn: () => new Promise(resolve =>
            node.addEventListener('finish', () => resolve(), {once:true}))});
        node.addEventListener('dispose', () => { app.destroy(); node.remove(); }, {once:true});
    }""")
    keyboard = page.locator("#keyboard-account")
    try:
        keyboard.locator("input[type=email]").fill(email_value)
        field = keyboard.locator('[data-gpui-part="password"]')
        field.fill(sample)
        toggle = keyboard.locator('[data-gpui-part="reveal"]')
        toggle.press("Space")
        expect(field).to_have_attribute("type", "text")
        field.press("Enter")
        expect(toggle).to_be_disabled()
        assert keyboard.evaluate("host => document.activeElement === host.querySelector('form')"), "pending form focus"
        expect(field).to_have_attribute("type", "password")
        page.keyboard.press("Tab")
        expect(keyboard.locator('[data-gpui-part="recover"]')).to_be_focused()
        page.keyboard.press("Enter")
        expect(keyboard.locator("form")).to_have_attribute("data-gpui-scope", "forgot-password")
        keyboard.locator('[data-gpui-part="back"]').press("Enter")
        keyboard.dispatch_event("finish")
        expect(keyboard.locator("input[type=email]")).to_be_focused()
        expect(field).to_have_value("")
        expect(field).to_have_attribute("type", "password")
        assert state(keyboard.locator("form"))["status"] == "idle"
        assert not state(toggle)["pressed"] and not state(toggle)["disabled"]
    finally:
        keyboard.dispatch_event("dispose")


def check_lifetime(page):
    page.evaluate("""async () => {
        const {mountAccount} = await import('./account.js');
        const check = (value, step) => { if (!value) throw Error(step); };
        const host = document.body.appendChild(document.createElement("div"));
        const fill = form => {
            form.querySelector("input").value = "sample@example.invalid";
            const password = form.querySelector("input[type=password]");
            if (password) password.value = "offline sample";
        };
        const state = el => JSON.parse(el.dataset.gpuiState);
        for (const mode of ["login", "forgot-password"]) {
            const next = mode === "login" ? "forgot-password" : "login";
            for (const step of ["blur", "focus"]) {
                let calls = 0;
                const handler = () => { calls++; };
                const app = mountAccount(host, {mode, onSignIn:handler, onRecover:handler});
                const form = host.querySelector("form");
                fill(form);
                const field = form.querySelector("input");
                field.focus();
                (step === "focus" ? form : field).addEventListener(step, () => app.setMode(next), {once:true});
                form.requestSubmit();
                check(!calls && !form.isConnected, "callback after " + step + " navigation");
                app.destroy();
            }
            for (const destroy of [false, true]) {
                const app = mountAccount(host, {mode});
                const field = host.querySelector("input");
                field.focus();
                field.addEventListener("blur", () => destroy ? app.destroy() : app.setMode(next), {once:true});
                app.setMode(next);
                check(host.querySelectorAll("form").length === (destroy ? 0 : 1), "nested teardown");
                app.destroy();
            }
            const attempts = [];
            function submit(data, context) {
                return new Promise((resolve, reject) => attempts.push({context, resolve, reject}));
            }
            const app = mountAccount(host, {mode, onSignIn:submit, onRecover:submit});
            const form = host.querySelector("form");
            const fields = [...form.querySelectorAll("input")];
            let published = false;
            fields[0].addEventListener("focus", () => {
                published = state(form).status === "invalid" && fields.every(el =>
                    state(el).invalid && document.getElementById(el.getAttribute("aria-describedby")).textContent);
            }, {once:true});
            form.requestSubmit();
            check(published, "validation before focus");
            fill(form);
            for (const [i, field] of fields.entries()) {
                field.dispatchEvent(new Event("input", {bubbles:true}));
                check(!state(field).invalid && state(field).filled, "corrected field");
                check(state(form).status === (i + 1 === fields.length ? "idle" : "invalid"), "live errors");
            }
            let blurred = false;
            fields[0].focus();
            fields[0].addEventListener("blur", () => {
                blurred = true;
                fields[0].dispatchEvent(new Event("input", {bubbles:true}));
            }, {once:true});
            form.requestSubmit();
            check(blurred && state(form).status === "pending" && state(form).busy &&
                  fields.every(el => el.disabled && state(el).disabled), "blur edit while submitting");
            form.requestSubmit();
            check(attempts.length === 1, "duplicate pending request");
            const first = attempts[0].context.signal;
            check(first instanceof AbortSignal && !first.aborted, "fresh signal");
            attempts[0].reject(new Error("retry"));
            await Promise.resolve();
            form.requestSubmit();
            const second = attempts[1].context.signal;
            check(first !== second && !second.aborted, "retry signal");
            let cleared = false;
            second.addEventListener("abort", () => {
                cleared = !form.isConnected && fields.every(el => !el.value);
                app.setMode(mode);
            });
            app.setMode(mode);
            check(!second.aborted, "same view canceled");
            app.setMode(next);
            check(cleared && second.aborted && !first.aborted, "abort after cleanup");
            const replacement = host.querySelector("form");
            check(host.querySelectorAll("form").length === 1 && replacement !== form &&
                  replacement.dataset.gpuiComponent === mode, "reentrant mode switch");
            attempts[1].reject(new Error("late"));
            await Promise.resolve();
            check(state(replacement).status === "idle", "stale rejection");
            fill(replacement);
            replacement.requestSubmit();
            const third = attempts[2].context.signal;
            third.addEventListener("abort", () => app.destroy());
            app.destroy();
            app.destroy();
            check(third.aborted && !host.childElementCount, "destroy pending");
            attempts[2].resolve();
            await Promise.resolve();
            check(!host.childElementCount, "stale completion");
        }
        host.remove();
    }""")
