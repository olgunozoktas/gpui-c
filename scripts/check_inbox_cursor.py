"""Compare inbox navigation and updates with full filtering after every click."""


def check_inbox_cursor(page):
    page.evaluate("""async () => {
        const {mountInbox} = await import("./inbox.js");
        const host = document.body.appendChild(document.createElement("div"));
        function run(pageSize, gap) {
            // Six full unread pages and a singleton, with optional leading and trailing gaps.
            const model = Array.from({length:(6 * pageSize + 2) * gap - 1}, (_, i) => ({
                key:"item-" + i, title:"Title " + i, detail:"Detail " + i, time:"Time " + i,
                read:(i + 1) % gap !== 0
            }));
            const items = model.map(item => ({...item}));
            const app = mountInbox(host, {id:"cursor", items, pageSize});
            const {root} = app;
            const button = action => root.querySelector('[data-gpui-action="' + action + '"]');
            let filter = "all", index = 0, rows, controls, step = 0;

            function check(action) {
                const unread = model.filter(item => !item.read);
                const visible = filter === "all" ? model : unread;
                const pages = Math.ceil(visible.length / pageSize);
                index = Math.max(0, Math.min(index, pages - 1));
                rows = visible.slice(index * pageSize, (index + 1) * pageSize);
                const expected = {filter, total:model.length, unread:unread.length,
                                  page:pages ? index + 1 : 0, pages};
                const state = JSON.parse(root.dataset.gpuiState);
                const at = "size " + pageSize + ", gap " + gap + ", step " + step++ + " (" + action + ")";
                if (Object.keys(expected).some(key => state[key] !== expected[key]) ||
                    button("prev").disabled !== (index === 0) ||
                    button("next").disabled !== (index + 1 >= pages) ||
                    button("mark-all").disabled !== !unread.length)
                    throw Error(at + ": incorrect pagination or counts " + JSON.stringify(state));
                controls = root.querySelectorAll('button[data-gpui-action="toggle"]');
                if (controls.length !== rows.length || root.querySelectorAll("li").length !== rows.length)
                    throw Error(at + ": incorrect mounted row count");
                rows.forEach(({key, title, detail, time, read}, slot) => {
                    const el = controls[slot];
                    if (el.dataset.item !== key || el.dataset.gpuiId !== "cursor:toggle:" + key ||
                        el.getAttribute("aria-pressed") !== String(read) ||
                        JSON.parse(el.dataset.gpuiState).pressed !== read ||
                        el.textContent !== title + detail + time)
                        throw Error(at + ": expected " + key + " at slot " + slot);
                });
            }

            function click(action) {
                if (typeof action === "number") {
                    rows[action].read = !rows[action].read;
                    controls[action].click();
                } else {
                    if (action === "prev") index--;
                    else if (action === "next") index++;
                    else if (action === "mark-all") model.forEach(item => item.read = true);
                    else { filter = action; index = 0; }
                    button(action).click();
                }
                check(action);
            }

            try {
                // Change even off-page records before their first render.
                for (const item of items)
                    Object.assign(item, {key:"changed", title:"Changed", detail:"", time:"", read:!item.read});
                items.length = 0;
                check("mount");
                click("unread");
                for (let i = 0; i < 6; i++) click("next");
                click(0); // Drop the singleton and clamp to the preceding full page.
                for (let i = 0; i < 4; i++) click("prev");
                for (const slot of [0, Math.floor(pageSize / 2), pageSize - 1]) {
                    click(slot);
                    click("next");
                    click("prev");
                    click("prev");
                    click("next");
                }
                click("unread"); // Re-selecting the filter returns to page one.
                click("next");
                click("mark-all");
                click("all");
                // Reactivate in reverse order within each page, then verify source order.
                for (let i = 0; i < 3; i++) {
                    if (i) click("next");
                    for (let slot = pageSize - 1; slot >= 0; slot--) click(slot);
                }
                click("unread");
                click("next");
                for (let i = 0; i < 3 * pageSize; i++) click(0);
                click("all");
                click(0);
                click("next");
                click("mark-all");
                click("unread");
            } finally {
                app.destroy();
            }
        }
        try {
            run(1, 1);
            run(5, 1);
            run(3, 4096);
        } finally {
            host.remove();
        }
    }""")
