"""Check task reveal, lane paging and focus through board changes."""


def check_task_reveal(page):
    page.evaluate("""async () => {
        const {mountTasks} = await import("./tasks.js");
        const host = document.body.appendChild(document.createElement("fieldset"));
        host.className = "gk";
        const tasks = Array.from("abcdefghi", (key, i) => ({
            key, title:"Private title " + key, status:i < 5 ? "todo" : i < 8 ? "doing" : "done"
        }));
        const mount = pageSize => mountTasks(host, {id:"sprint", tasks, pageSize});
        let app = mount(2);
        const control = id => app.root.querySelector('[data-gpui-id="sprint:' + id + '"]');
        const pages = () => Array.from(app.root.querySelectorAll("[data-column]"),
            lane => lane.dataset.page).join(",");
        function reveal(key, expectedPages) {
            const state = app.root.dataset.gpuiState;
            if (app.reveal(key) !== true || document.activeElement !== control("edit:" + key) ||
                !app.inspect("sprint:edit:" + key)?.focused || app.inspect("sprint:set") !== null ||
                app.root.dataset.gpuiState !== state || pages() !== expectedPages)
                throw Error("Incorrect task reveal focus, editor, state or lane pages");
        }
        function reject(...keys) {
            const focus = document.activeElement;
            const before = pages();
            for (const key of keys) {
                if (app.reveal(key) !== false || document.activeElement !== focus || pages() !== before)
                    throw Error("Unavailable task reveal succeeded or changed focus or pages");
            }
        }
        try {
            reject(null, undefined, 0, {}, ["e"], "", "missing", "sprint:edit:e", "e]");
            const first = control("edit:a");
            const done = control("edit:i");
            reveal("h", "1,2,1");
            const other = control("edit:h");
            reveal("e", "3,2,1");
            reveal("d", "2,2,1");
            const title = control("edit:d");
            reveal("c", "2,2,1");
            if (first.isConnected || title !== control("edit:d") ||
                other !== control("edit:h") || done !== control("edit:i"))
                throw Error("Unexpected row retention or replacement during task reveal");

            title.click();
            const input = control("set");
            input.value = "Private draft";
            input.dispatchEvent(new Event("input", {bubbles:true}));
            reject("a", "d");
            if (document.activeElement !== input || input.value !== "Private draft")
                throw Error("Task reveal disturbed the active draft");
            control("cancel").click();

            const row = title.closest("li");
            const list = row.parentNode;
            list.prepend(row);
            reject("d");
            list.append(row);
            list.inert = true;
            reject("a", "d");
            list.inert = false;
            title.disabled = true;
            reject("d");
            title.disabled = false;
            for (const property of ["disabled", "inert", "hidden"]) {
                host[property] = true;
                reject("a", "d");
                host[property] = false;
            }
            const modal = document.body.appendChild(document.createElement("dialog"));
            try {
                modal.showModal();
                reject("a", "d");
            } finally { modal.remove(); }

            // Moving the first task changes both the page of e and the destination of a.
            reveal("a", "1,2,1");
            const move = control("move:a");
            move.value = "doing";
            move.dispatchEvent(new Event("change", {bubbles:true}));
            reveal("f", "1,1,1");
            reveal("e", "2,1,1");
            reveal("a", "2,2,1");
            if (control("move:a").value !== "doing") throw Error("Revealed task in wrong lane");
            control("delete:a").click();
            reject("a");
            reveal("f", "2,1,1");
            control("undo").click();
            reveal("f", "2,1,1");
            reveal("a", "2,2,1");

            const old = app;
            app = mount();
            if (old.reveal("a") !== false) throw Error("Expired board revealed a task");
            reveal("e", ",,");
            // A focus handler can synchronously invalidate the board during reveal.
            const replacing = app;
            control("edit:a").addEventListener("focus", () => { app = mount(2); }, {once:true});
            if (replacing.reveal("a") !== false || app === replacing)
                throw Error("Task reveal did not revalidate ownership after focus");
            reveal("e", "3,1,1");
            host.remove();
            reject("a", "e");
            document.body.append(host);
            app.destroy();
            reject("a", "e");
        } finally {
            app.destroy();
            host.remove();
        }
    }""")
