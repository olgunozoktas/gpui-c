"""Exercise continuous focus and the compatibility path for task moves."""


def check_task_focus(page):
    page.evaluate("""async () => {
        const {mountTasks} = await import("./tasks.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        host.style.cssText = "position:fixed;inset:0 auto auto 0;width:300px;height:320px;overflow:auto";
        const tasks = ["a", "b", "c", "d", "e"].map((key, i) => ({
            key, title:"Task " + key, status:i < 3 ? "todo" : "doing"
        }));
        function exercise(pageSize, fallback) {
            const app = mountTasks(host, {id:"focus-board", tasks, pageSize});
            const id = "focus-board:move:a";
            const move = host.querySelector('[data-gpui-id="' + id + '"]');
            const card = move.closest("li");
            const lane = status => host.querySelector('[data-column="' + status + '"]');
            const lists = host.querySelectorAll("[data-column] ul");
            if (fallback) for (const list of lists) list.moveBefore = undefined;
            const continuous = typeof lists[0].moveBefore === "function";
            function check(ok, message) {
                if (!ok) throw Error("Tasks pageSize=" + pageSize + " fallback=" + fallback + ": " + message);
            }
            function visible() {
                const box = move.getBoundingClientRect();
                const frame = host.getBoundingClientRect();
                return box.height > 0 && box.width > 0 && box.top >= frame.top &&
                    box.bottom <= frame.bottom && box.left >= frame.left && box.right <= frame.right;
            }
            function current() {
                const info = app.inspect(id);
                const state = JSON.parse(move.dataset.gpuiState);
                return document.activeElement === move && info?.focused && !info.disabled &&
                    info.action === "move" && info.index === move.selectedIndex &&
                    state.index === move.selectedIndex && !state.disabled &&
                    lane(move.value).contains(card) && move.closest("li") === card;
            }
            try {
                host.scrollTop = 0;
                check(lane("doing").getBoundingClientRect().top > host.getBoundingClientRect().bottom,
                    "Expected a stacked destination below the scroller");
                move.focus();
                check(current() && visible(), "Initial select unavailable");
                const events = [];
                move.addEventListener("blur", () => events.push("blur"));
                move.addEventListener("focus", () => events.push(current() ? "focus" : "stale focus"));
                function transfer(status, todo, doing, done) {
                    events.length = 0;
                    move.value = status;
                    move.dispatchEvent(new Event("change", {bubbles:true}));
                    check(events.join() === (continuous ? "" : "blur,focus"),
                        "Unexpected events moving to " + status + ": " + events);
                    check(current() && move.value === status, "Lost select identity or metadata in " + status);
                    check(visible(), "Focused select outside scroller in " + status);
                    for (const [name, keys] of Object.entries({todo, doing, done})) {
                        const column = lane(name);
                        const rows = Array.from(column.querySelectorAll("li"), row => row.dataset.task);
                        const offset = pageSize ? Math.max(0, Number(column.dataset.page) - 1) * pageSize : 0;
                        const expected = pageSize ? keys.slice(offset, offset + pageSize) : keys;
                        check(rows.join("") === expected &&
                            column.querySelector(":scope > div span").textContent === String(keys.length),
                            "Wrong order or count in " + name);
                    }
                    const summary = JSON.parse(app.root.dataset.gpuiState);
                    check(summary.total === tasks.length && summary.done === done.length, "Stale summary");
                }
                const list = lane("doing").querySelector("ul");
                const sibling = list.nextSibling;
                for (const blocked of ["detached", "inert"]) {
                    if (blocked === "detached") list.remove();
                    else list.inert = true;
                    move.value = "doing";
                    move.dispatchEvent(new Event("change", {bubbles:true}));
                    check(move.value === "todo" && current() && !events.length,
                        "Move into unavailable lane " + blocked);
                    if (blocked === "detached") lane("doing").insertBefore(list, sibling);
                    else list.inert = false;
                }
                transfer("doing", "bc", "dea", "");
                transfer("done", "bc", "de", "a");
                transfer("todo", "bca", "de", "");
            } finally {
                app.destroy();
            }
        }
        try {
            for (const size of [undefined, 2]) {
                exercise(size, true);
                exercise(size, false);
            }
            const app = mountTasks(host, {id:"lifetime", pageSize:2,
                tasks:tasks.slice(0,2).map(task => ({...task, status:"done"}))});
            host.querySelector('[data-gpui-action="delete"]').click();
            const progress = host.querySelector("progress");
            if (progress.getAttribute("max") !== "1" || progress.getAttribute("value") !== "1")
                throw Error("Stale progress attributes after removing a completed task");
            for (const list of host.querySelectorAll("ul")) list.moveBefore = undefined;
            const move = host.querySelector("select");
            move.focus();
            const errors = [];
            const capture = event => errors.push(event.message);
            window.addEventListener("error", capture);
            try {
                move.addEventListener("blur", () => app.destroy(), {once:true});
                move.value = "doing";
                move.dispatchEvent(new Event("change", {bubbles:true}));
                if (errors.length || host.childElementCount)
                    throw Error("Board used after blur teardown: " + errors.join());
            } finally {
                window.removeEventListener("error", capture);
            }
        } finally {
            host.remove();
        }
    }""")
