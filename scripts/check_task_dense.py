"""Compare task IDs with a full history of exact public keys."""


def check_task_dense(page):
    page.evaluate(r"""async () => {
        const {mountTasks} = await import("./tasks.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        const local = n => "local-" + n;

        function run(size, gaps, pageSize, activateFirst = false) {
            const keys = Array.from({length:size}, (_, i) => local(i + 1))
                .filter(key => !gaps.some(n => key === local(n)));
            if (gaps.length) {
                keys.push("local-0", "local-031", "local-32a", "local-33-", "local--63",
                          "local-064", "local-65-0", "local-" + "9".repeat(42));
            }
            // Deterministic shuffle so a high suffix can precede a small one.
            let seed = 47;
            for (let i = keys.length - 1; i > 0; --i) {
                seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
                const j = seed % (i + 1);
                [keys[i], keys[j]] = [keys[j], keys[i]];
            }
            const tasks = keys.map(key => ({
                key, title:"Imported", status:["local-34", "local-66"].includes(key) ? "done" : "todo"
            }));
            const history = new Set(keys);
            const app = mountTasks(host, {id:"dense", tasks, pageSize});
            const control = id => app.root.querySelector('[data-gpui-id="dense:' + id + '"]');
            function focused(id) {
                if (control(id) !== document.activeElement || !app.inspect("dense:" + id)?.focused)
                    throw Error("Expected focus on " + id + " with size " + size +
                                ", got " + document.activeElement.dataset.gpuiId);
            }
            function add() {
                // Start from one every time. Deletion and Undo never change history.
                let n = 1;
                while (history.has(local(n))) ++n;
                const key = local(n);
                app.root.querySelector("[data-column=doing] [data-gpui-action=add]").click();
                app.root.querySelector("input").value = "Added";
                control("save").click();
                focused("edit:" + key);
                if (document.activeElement.closest("li").dataset.task !== key)
                    throw Error("Unexpected card ID for " + key);
                history.add(key);
                return key;
            }
            function remove(key) {
                const stale = control("delete:" + key).closest("li");
                control("delete:" + key).click();
                focused("undo");
                if (stale.isConnected || app.inspect("dense:edit:" + key))
                    throw Error("Still available after deletion " + key);
                return stale;
            }
            function restore(key, stale) {
                control("undo").click();
                focused("edit:" + key);
                const live = document.activeElement.closest("li");
                if (live === stale) throw Error("Reused deleted node " + key);
                live.after(stale);
                stale.querySelector("[data-gpui-action=delete]").click();
                stale.remove();
                focused("edit:" + key);
                if (!live.isConnected || !control("undo").disabled)
                    throw Error("Accepted stale deletion " + key);
            }
            try {
                if (gaps.length) {
                    if (activateFirst) add(); // Gap 33 installs the bitmap before deletion.
                    if (!control("delete:local-34")) control("next:done").click();
                    remove("local-34");
                    const stale = remove("local-66");
                    for (let i = activateFirst ? 1 : 0; i < gaps.length; i++) add();
                    add(); // Pass both deleted keys and all offscreen imports.
                    restore("local-66", stale);
                }
                const created = add();
                const stale = remove(created);
                add();
                restore(created, stale);
                add();
            } finally { app.destroy(); }
        }
        try {
            for (const size of [31, 32, 33, 63, 64, 65]) run(size, [], 2);
            run(4096, [], 2);
            const gaps = [31, 32, 33, 63, 64, 65];
            run(66, gaps, undefined);
            // 59 imported rows. Deleted local-66 must stay reserved beyond the bitmap.
            run(66, [1,2,3,4,5,6,7,8,9,...gaps], 1);
            run(4096, gaps, 1);
            // Start the index at suffix 33, with deleted IDs on both sides of the cut.
            run(129, [33,63,64,65,127,128,129], 1);
            run(66, [33,35,36,37,38,39,40,41,42,43,44,45,46], 1);
            run(66, [33,35,36,37,38,39,40,41,42,43,44,45,46], 1, true);
        } finally { host.remove(); }
    }""")
