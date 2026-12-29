"""Check native form ownership synchronously without moving any controls."""


def check_form_owner(page):
    page.evaluate("""async () => {
        const {mountSettings} = await import("./settings.js");
        const {mountInvitations} = await import("./invitations.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        const settings = mountSettings(host), invitations = mountInvitations(host);
        settings.root.id = "owner-test-settings";
        invitations.root.id = "owner-test-invitations";
        const status = settings.root.querySelector('[data-gpui-part="status"]');
        function check(app, other) {
            for (const el of app.root.querySelectorAll("input, select, button")) {
                const id = el.dataset.gpuiId;
                function verify(owner) {
                    if (el.form !== owner) throw Error("Unexpected native form owner");
                    for (const options of [undefined, {bounds:true, colors:true}]) {
                        const snapshot = app.inspect(id, options);
                        if (owner === app.root ? snapshot?.id !== id : snapshot !== null)
                            throw Error("Wrong inspection after form reassignment for " + id);
                        if (settings.inspect(status.dataset.gpuiId, options)?.action !== "focus")
                            throw Error("Settings status became unreadable");
                    }
                }
                verify(app.root);
                el.setAttribute("form", other.root.id);
                verify(other.root);
                el.setAttribute("form", "owner-test-missing");
                verify(null);
                el.setAttribute("form", app.root.id);
                verify(app.root);
                el.removeAttribute("form");
                verify(app.root);
            }
        }
        try {
            check(settings, invitations);
            invitations.root.querySelector('[data-gpui-part="add"]').click();
            if (invitations.root.querySelectorAll('[data-gpui-part="row"]').length !== 2)
                throw Error("Missing added invitation row");
            check(invitations, settings);
            invitations.root.reset();
            check(invitations, settings);
        } finally {
            invitations.destroy();
            settings.destroy();
            host.remove();
        }
    }""")
