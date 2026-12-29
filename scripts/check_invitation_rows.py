"""Check keyed invitation rows synchronously through repeated edits and deletions."""


def check_invitation_rows(page):
    page.evaluate("""async () => {
        const {mountInvitations} = await import("./invitations.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        const {root, inspect, destroy} = mountInvitations(host);
        const part = (key, parent = root) => parent.querySelector('[data-gpui-part="' + key + '"]');
        const list = part("list"), rows = [], seen = new Set();
        const state = el => JSON.parse(el.dataset.gpuiState);
        const id = el => el.dataset.gpuiId;
        function remember() {
            const row = list.lastElementChild;
            const nodes = [row, ...["email", "role", "remove"].map(key => part(key, row))];
            const ids = nodes.map(id);
            for (const key of ids) {
                if (!key || seen.has(key)) throw Error("Missing or reused invitation ID");
                seen.add(key);
            }
            const [, email, role, remove] = nodes;
            rows.push({row, email, role, remove, nodes, ids});
        }
        function check(focus) {
            const count = rows.length, disabled = count === 1;
            if (list.childElementCount !== count || state(root).count !== count ||
                state(root).phase !== "editing") throw Error("Wrong invitation count or phase");
            if (document.activeElement !== focus || !inspect(id(focus))?.focused)
                throw Error("Wrong invitation focus");
            rows.forEach(({row, remove, nodes, ids}, i) => {
                if (row !== list.children[i] || nodes.some((el, j) => !row.contains(el) || id(el) !== ids[j]))
                    throw Error("Invitation identity changed at " + i);
                if (row.getAttribute("aria-label") !== "Recipient " + (i + 1) ||
                    remove.getAttribute("aria-label") !== "Remove recipient " + (i + 1))
                    throw Error("Wrong invitation numbering at " + i);
                if (remove.disabled !== disabled || state(remove).disabled !== disabled ||
                    inspect(id(remove))?.disabled !== disabled)
                    throw Error("Wrong invitation removal state at " + i);
            });
        }
        function retired({email, ids}) {
            if (email.value || ids.slice(1).some(key => inspect(key) !== null))
                throw Error("Discarded invitation still available");
        }
        function edit(email, value) {
            email.value = value;
            email.dispatchEvent(new Event("input", {bubbles:true}));
        }
        try {
            remember();
            for (const size of [32, 24]) {
                while (rows.length < size) {
                    part("add").click();
                    remember();
                    check(rows.at(-1).email);
                }
                const last = rows.at(-1);
                last.row.remove();
                rows[0].remove.click();
                if (list.childElementCount !== size - 1 || state(root).count !== size)
                    throw Error("Incomplete list accepted a removal");
                list.append(last.row);
                last.email.focus();
                check(last.email);
                rows.forEach(({email}, i) => edit(email, i + "@example.invalid"));
                while (rows.length > (size === 32 ? 1 : 20)) {
                    const n = rows.length;
                    const i = [0, n >> 1, n - 2, n - 1][n % 4];
                    const duplicate = rows[i || 1].email;
                    edit(duplicate, rows[0].email.value);
                    part("preview").click();
                    if (document.activeElement !== duplicate || !inspect(id(duplicate))?.invalid)
                        throw Error("Duplicate invitation missed before removal");
                    const [removed] = rows.splice(i, 1);
                    removed.remove.click();
                    retired(removed);
                    check(rows[Math.min(i, rows.length - 1)].email);
                    if (i === 0 && (state(duplicate).invalid || inspect(id(duplicate))?.invalid))
                        throw Error("Promoted invitation still invalid");
                }
            }
            part("reset").click();
            rows.splice(0).forEach(retired);
            remember();
            check(rows[0].email);
        } finally {
            destroy();
            host.remove();
        }
    }""")
