"""Drive host-paged inbox requests to completion in a controlled order."""


def check_inbox_source(page):
    page.evaluate("""async () => {
        const {mountInbox} = await import("./inbox.js");
        const host = document.body.appendChild(document.createElement("div"));
        const requests = [];
        const source = query => new Promise((resolve, reject) => {
            requests.push({...query, resolve, reject});
        });
        const mount = () => mountInbox(host, {id:"team", pageSize:2, source});
        const tick = () => new Promise(resolve => setTimeout(resolve, 0));
        const result = (unread, keys, read = "") => ({
            total:1000000, unread,
            items:Array.from(keys, key => ({
                key, title:"PrivateTitle " + key, detail:"PrivateDetail",
                time:"PrivateTime", read:read.includes(key)
            }))
        });
        let app = mount();
        const action = name => app.root.querySelector('[data-gpui-action="' + name + '"]');
        const state = el => JSON.parse(el.dataset.gpuiState);
        function check(phase) {
            const root = app.root;
            if (state(root).phase !== phase) throw Error("Expected inbox phase " + phase);
            if (root.textContent.includes("PrivateError")) throw Error("Exposed source error");
            for (const el of [root, ...root.querySelectorAll("*")]) {
                if (Object.values(el.dataset).some(value => value.includes("Private")))
                    throw Error("Exposed source data in metadata");
                if (!el.matches("button")) continue;
                const d = el.dataset;
                if (!d.gpuiId || !JSON.parse(d.gpuiActions).includes(d.gpuiAction) ||
                    state(el).disabled !== el.disabled ||
                    (phase === "saving" && !el.disabled && !el.closest("[hidden]")))
                    throw Error("Incorrect " + d.gpuiAction + " metadata during " + phase);
            }
            if (phase !== "ready" && ["a","c","z"].some(key => app.inspect("team:toggle:" + key)))
                throw Error("Inspection returned a stale source record");
            const retry = action("retry");
            if ((app.inspect("team:retry") !== null) !== (phase === "error") ||
                app.inspect("team:all")?.disabled !== (phase === "saving"))
                throw Error("Inspection lost live source controls");
            if (!!(retry && !retry.disabled && !retry.closest("[hidden]")) !== (phase === "error") ||
                [action("all"), action("unread")].some(el => el.disabled !== (phase === "saving")))
                throw Error("Incorrect filter or retry availability during " + phase);
        }
        async function request(filter, page, change = null) {
            await tick();
            check(change ? "saving" : "loading");
            const q = requests.shift();
            if (!q || requests.length || q.filter !== filter || q.page !== page || q.pageSize !== 2 ||
                !(q.signal instanceof AbortSignal) || q.signal.aborted ||
                (change ? q.change?.key !== change.key || q.change?.read !== change.read : q.change !== null))
                throw Error("Incorrect source request for " + filter + " page " + page);
            return q;
        }
        async function ready(q, data, number) {
            q.resolve(data);
            await tick();
            check("ready");
            const {total, unread, items} = data;
            const pages = Math.ceil((q.filter === "all" ? total : unread) / 2);
            const expected = {filter:q.filter, total, unread, page:number, pages};
            const actual = state(app.root);
            const rows = app.root.querySelectorAll("button[data-gpui-action=toggle]");
            if (Object.keys(expected).some(key => expected[key] !== actual[key]) ||
                action("prev").disabled !== (number <= 1) || action("next").disabled !== (number >= pages) ||
                action("mark-all").disabled !== !unread || rows.length !== items.length ||
                app.root.querySelectorAll("li").length !== items.length)
                throw Error("Incorrect host page or counts");
            items.forEach(({key, title, detail, time, read}, i) => {
                const row = rows[i];
                if (app.inspect("team:toggle:" + key)?.pressed !== read)
                    throw Error("Inspection disagreed with the resolved record");
                if (row.dataset.gpuiId !== "team:toggle:" + key || row.disabled ||
                    state(row).pressed !== read || row.textContent !== title + detail + time)
                    throw Error("Incorrect source row or control metadata");
            });
        }
        try {
            const first = await request("all", 1);
            action("unread").click();
            const newer = await request("unread", 1);
            if (!first.signal.aborted) throw Error("Superseded read still active");
            await ready(newer, result(3, "ac"), 1);
            const stale = action("toggle");
            first.resolve(result(3, "ab", "b"));
            await tick();
            if (state(app.root).filter !== "unread" || action("toggle") !== stale)
                throw Error("Late read replaced the current page");

            action("next").click();
            await ready(await request("unread", 2), result(3, "z"), 2);
            action("toggle").focus();
            action("toggle").click();
            const save = await request("unread", 2, {key:"z", read:true});
            app.reload();
            for (const button of app.root.querySelectorAll("button")) button.click();
            await tick();
            if (save.signal.aborted || requests.length) throw Error("Write lock bypassed");
            await ready(save, result(2, "ac"), 1);
            if (document.activeElement !== action("toggle")) throw Error("Lost focus after page clamp");
            app.root.append(stale);
            stale.click();
            stale.remove();
            action("mark-all").focus();
            action("mark-all").click();
            const bulk = await request("unread", 1, {key:null, read:true});
            bulk.reject(Error("PrivateError"));
            await tick();
            check("error");
            if (document.activeElement !== action("retry")) throw Error("Missing retry focus");
            action("retry").click();
            action("all").focus();
            // A failed transport may already have committed the write.
            await ready(await request("unread", 1), result(0, ""), 0);
            if (document.activeElement !== action("all")) throw Error("Read completion stole focus");

            action("all").click();
            const failed = await request("all", 1);
            failed.reject(Error("PrivateError"));
            await tick();
            check("error");
            action("retry").click();
            await ready(await request("all", 1), result(0, "ab", "ab"), 1);
            action("toggle").click();
            await ready(await request("all", 1, {key:"a", read:false}), result(1, "ab", "b"), 1);

            action("toggle").focus();
            app.reload();
            await ready(await request("all", 1), result(1, "ab", "b"), 1);
            if (document.activeElement !== action("toggle")) throw Error("Reload lost row focus");
            app.reload();
            const refresh = await request("all", 1);
            refresh.resolve(result(0, "ab")); // Visible unread flags contradict global counts.
            await tick();
            check("error");
            action("unread").click();
            for (const invalid of [
                null, {...result(1, "a"), total:Number.MAX_SAFE_INTEGER + 1},
                {...result(1, "a"), total:0}, result(-1, ""), result(1.5, "a"),
                result(2, "aa"), result(2, "a"), result(3, "abc"), result(1, "a", "a"),
                result(1, "?"), {...result(1, "a"), items:[{key:"a", title:" "}]}
            ]) {
                const q = await request("unread", 1);
                q.resolve(invalid);
                await tick();
                check("error");
                action("retry").click();
            }
            const pending = await request("unread", 1);
            const old = app;
            app = mount();
            if (!pending.signal.aborted || old.root.isConnected) throw Error("Remount left active read");
            pending.reject(Error("PrivateError"));
            old.reload();
            await ready(await request("all", 1), result(1, "ab", "b"), 1);
            action("toggle").click();
            const last = await request("all", 1, {key:"a", read:true});
            app.destroy();
            last.resolve(result(0, "ab", "ab"));
            app.reload();
            await tick();
            if (!last.signal.aborted || host.childElementCount || requests.length)
                throw Error("Destroyed inbox still active");
            app = mount();
            const oldRequest = await request("all", 1);
            let winner;
            oldRequest.signal.addEventListener("abort", () => {
                winner = mountInbox(host, {id:"winner", items:[]});
            });
            const interrupted = mount();
            interrupted.destroy();
            if (!winner || host.childElementCount !== 1 || host.firstElementChild !== winner.root ||
                requests.length) throw Error("Abort listener left an orphan mount");
            winner.destroy();
            if (host.childElementCount) throw Error("Nested mount lost ownership");
        } finally {
            app.destroy();
            host.remove();
        }
    }""")
