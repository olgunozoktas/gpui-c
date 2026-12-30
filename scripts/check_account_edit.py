"""Check account input state before and after mutation observers run."""


def check_account_edit(page):
    host = page.evaluate_handle("""async () => {
        const {mountAccount} = await import('./account.js');
        const host = document.body.appendChild(document.createElement('div'));
        host.className = 'gk';
        const app = mountAccount(host);
        host.addEventListener('dispose', () => { app.destroy(); host.remove(); }, {once:true});
        return host;
    }""")
    try:
        host.evaluate("""async host => {
            const state = node => JSON.parse(node.dataset.gpuiState);
            const email = 'synthetic-edit@example.invalid';
            const sample = 'synthetic-draft';
            for (const mode of ['login', 'forgot-password']) {
                if (mode === 'forgot-password') host.querySelector('[data-gpui-part=recover]').click();
                const form = host.querySelector('form');
                const part = name => form.querySelector('[data-gpui-part="' + name + '"]');
                const login = mode === 'login';
                const fields = login ? ['email', 'password'] : ['email'];
                const ids = fields.map(name => part(name).dataset.gpuiId);
                function check(ok, step) {
                    if (!ok) throw Error(mode + ' edit: ' + step);
                }
                function verify(status, invalid, focused) {
                    check(state(form).status === status && state(form).busy === false, 'status');
                    check(document.activeElement === part(focused), 'focus');
                    fields.forEach((name, i) => {
                        const input = part(name);
                        const metadata = state(input);
                        const error = document.getElementById(input.getAttribute('aria-describedby'));
                        const bad = invalid.includes(name);
                        check(ids[i] && input.dataset.gpuiId === ids[i], name + ' identity');
                        check(metadata.disabled === false && metadata.filled === !!input.value,
                              name + ' flags');
                        check(metadata.invalid === bad && input.ariaInvalid === String(bad),
                              name + ' validity');
                        check(error?.matches('[role=alert]') && !!error.textContent === bad,
                              name + ' alert');
                    });
                    check(!host.outerHTML.includes('synthetic-'), 'private data');
                }
                async function edit(name, value, invalid = [], quiet = false) {
                    const input = part(name);
                    input.focus();
                    let writes = 0;
                    const observer = new MutationObserver(records => writes += records.length);
                    if (quiet) observer.observe(form, {
                        attributes:true, childList:true, characterData:true, subtree:true
                    });
                    try {
                        input.value = value;
                        input.dispatchEvent(new InputEvent('input', {bubbles:true}));
                        const status = invalid.length ? 'invalid' : 'idle';
                        verify(status, invalid, name);
                        await new Promise(resolve => setTimeout(resolve, 0));
                        verify(status, invalid, name);
                        check(!writes, name + ' repeated input mutated the form');
                    } finally { observer.disconnect(); }
                }

                form.requestSubmit();
                verify('invalid', fields, 'email');
                const missing = part('error').textContent;
                await edit('email', 'synthetic-edit', fields);
                check(part('error').textContent !== missing, 'malformed address message');
                await edit('email', 'synthetic-other', fields, true);
                // Login remains invalid even though the corrected email must publish immediately.
                await edit('email', email, login ? ['password'] : []);
                if (login) {
                    // Regression while a sibling error remains must republish synchronously.
                    await edit('email', 'synthetic-broken', fields);
                    await edit('email', 'synthetic-still-broken', fields, true);
                    await edit('password', sample, ['email']);
                    await edit('password', '', fields);
                    await edit('email', email, ['password']);
                    await edit('password', sample);
                    await edit('password', sample + 'x', [], true);
                }
                await edit('email', email + 'x', [], true);
                await edit('email', '');
                await edit('email', email);
                form.requestSubmit();
                check(state(form).status === 'success' &&
                      fields.every(name => !part(name).value && !state(part(name)).filled),
                      'success clears inputs');
                await edit('email', email);
                check(!part('status').textContent, 'edit clears success notice');
                await edit('email', '');
                if (login) {
                    form.requestSubmit();
                    verify('invalid', fields, 'email');
                    await edit('password', sample, ['email']);
                    await edit('email', email);
                }
            }
        }""")

        # Real key presses should retain focus, including when the last alert clears.
        for login in (False, True):
            if login:
                host.eval_on_selector("[data-gpui-part=back]", "button => button.click()")
            host.eval_on_selector("form", "form => form.requestSubmit()")
            page.keyboard.type("synthetic-keys@example.invalid")
            if login:
                page.keyboard.press("Tab")
                page.keyboard.type("synthetic-keys")
            assert host.evaluate("""host => {
                const form = host.querySelector('form');
                return document.activeElement === [...form.querySelectorAll('input')].at(-1) &&
                    JSON.parse(form.dataset.gpuiState).status === 'idle' &&
                    !host.outerHTML.includes('synthetic-keys');
            }""")
    finally:
        host.dispatch_event("dispose")
        host.dispose()
