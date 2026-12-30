"""Check task order and identity when offscreen positions become stale."""


def check_task_mutation(page):
    page.evaluate("""async () => {
        const {mountTasks} = await import("./tasks.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        try {
            for (const pageSize of [1, 4]) {
                const todo = Array.from({length:30}, (_, i) => "t" + i);
                const doing = [];
                const tasks = todo.map(key => ({key, title:"Task " + key, status:"todo"}));
                const app = mountTasks(host, {id:"mutation", tasks, pageSize});
                const control = name => host.querySelector('[data-gpui-id="mutation:' + name + '"]');
                function check(condition, message) {
                    if (!condition) throw Error("Page size " + pageSize + ": " + message);
                }
                function verify(focus) {
                    check(document.activeElement === control(focus) &&
                        app.inspect("mutation:" + focus)?.focused, "Expected focus on " + focus);
                    const state = JSON.parse(app.root.dataset.gpuiState);
                    check(state.total === todo.length + doing.length && state.done === 0, "Wrong totals");
                    for (const [status, keys] of Object.entries({todo, doing})) {
                        const lane = host.querySelector('[data-column="' + status + '"]');
                        const number = Number(lane.dataset.page);
                        const pages = Math.ceil(keys.length / pageSize);
                        check(Number(lane.dataset.pages) === pages && number <= pages &&
                            number >= Math.min(1, pages) &&
                            lane.querySelector(":scope > div span").textContent === String(keys.length),
                            "Wrong counts in " + status);
                        const start = Math.max(0, number - 1) * pageSize;
                        const expected = keys.slice(start, start + pageSize);
                        const rows = Array.from(lane.querySelectorAll("li"), row => row.dataset.task);
                        check(rows.join() === expected.join(), status + " expected " + expected + " got " + rows);
                        for (const key of expected) {
                            check(control("edit:" + key).textContent === "Task " + key &&
                                control("move:" + key).value === status, "Wrong card for " + key);
                            for (const action of ["edit", "move", "delete"]) {
                                const id = "mutation:" + action + ":" + key;
                                check(app.inspect(id)?.id === id, "Missing control " + id);
                            }
                        }
                    }
                }
                function reveal(key) {
                    check(app.reveal(key), "Cannot reveal " + key);
                    verify("edit:" + key);
                }
                function move(key) {
                    reveal(key);
                    const select = control("move:" + key);
                    select.value = "doing";
                    select.dispatchEvent(new Event("change", {bubbles:true}));
                    todo.splice(todo.indexOf(key), 1);
                    doing.push(key);
                    verify("move:" + key);
                    check(control("move:" + key) === select, "Replaced moving control " + key);
                }
                function remove(key) {
                    reveal(key);
                    const title = control("edit:" + key);
                    const index = todo.indexOf(key);
                    const next = todo[index + 1];
                    control("delete:" + key).click();
                    todo.splice(index, 1);
                    verify("undo");
                    check(!title.isConnected && !app.inspect("mutation:edit:" + key) &&
                        !app.reveal(key), "Deleted key still available " + key);
                    return () => {
                        control("undo").click();
                        todo.splice(todo.includes(next) ? todo.indexOf(next) : todo.length, 0, key);
                        verify("edit:" + key);
                        check(control("edit:" + key) !== title, "Reused deleted control " + key);
                    };
                }

                // Cross a page boundary in both directions with a one-slot shift.
                const restoreFirst = remove("t1");
                reveal("t20");
                restoreFirst();
                reveal("t20");

                // Shift the unseen successor and a later reveal target by several pages.
                const restoreMiddle = remove("t16");
                for (let i = 0; i < 9; i++) move("t" + i);
                reveal("t28");
                restoreMiddle();
                reveal("t28");

                // A successor in a different lane must not anchor the insertion.
                const restoreLast = remove("t24");
                move("t25");
                restoreLast();
                for (const key of [...todo, ...doing]) reveal(key);
                app.destroy();
            }
        } finally {
            host.remove();
        }
    }""")
