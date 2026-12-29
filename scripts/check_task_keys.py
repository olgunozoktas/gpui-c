"""Check task key allocation across deletions and one-level undo."""


def check_task_keys(page):
    page.evaluate(r"""async () => {
        const {mountTasks} = await import("./tasks.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        const title = "😀".repeat(60);
        const keys = ["local-1", "local-3", "local-05", "local-5a", "local-5-",
                      "local-" + "9".repeat(42), "local-6"];
        const tasks = keys.map(key => ({key, title:"  " + title + "  ", status:"todo"}));
        try {
            for (const pageSize of [undefined, 1]) {
                const mount = tasks => mountTasks(host, {id:"keys", tasks, pageSize});
                const app = mount(tasks);
                try {
                    for (const invalid of [" ", title + "x", "a\nb", "\ra", null]) {
                        try { mount([...tasks, {key:"bad", title:invalid, status:"todo"}]); }
                        catch (error) {
                            if (error instanceof RangeError && host.firstChild === app.root) continue;
                            throw error;
                        }
                        throw Error("Invalid title accepted");
                    }
                    const control = id => app.root.querySelector('[data-gpui-id="keys:' + id + '"]');
                    function remove(n) {
                        const key = "local-" + n;
                        control("delete:" + key).click();
                        if (app.inspect("keys:edit:" + key)) throw Error("Deleted task still available");
                    }
                    function focused(n) {
                        const id = "edit:local-" + n;
                        if (control(id) !== document.activeElement || !app.inspect("keys:" + id)?.focused ||
                            control(id).textContent !== title) throw Error("Expected focused " + id);
                    }
                    function add(n) {
                        app.root.querySelector("[data-column=doing] [data-gpui-action=add]").click();
                        app.root.querySelector("input").value = title;
                        control("save").click();
                        focused(n);
                    }
                    // A maximal public decimal suffix must survive deletion
                    // and Undo without rounding or reserving adjacent IDs.
                    const huge = "9".repeat(42);
                    if (pageSize) {
                        for (let i = 0; i < keys.indexOf("local-" + huge); i++)
                            control("next:todo").click();
                    }
                    remove(huge);
                    control("undo").click();
                    focused(huge);
                    if (pageSize) {
                        for (let i = 0; i < keys.indexOf("local-" + huge); i++)
                            control("previous:todo").click();
                    }
                    remove(1);
                    remove(3); // Undo no longer covers 1. Both keys remain reserved.
                    add(2);
                    control("undo").click();
                    focused(3);
                    remove(3);
                    remove(2);
                    add(4);
                    control("undo").click();
                    focused(2);
                    remove(2);
                    remove(4);
                    add(5); // Similar slugs do not reserve 5.
                    add(7); // 6 is still live, offscreen when paged.
                } finally { app.destroy(); }
            }
        } finally { host.remove(); }
    }""")
