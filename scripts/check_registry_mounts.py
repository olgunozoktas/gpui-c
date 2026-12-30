"""Compare portable registry declarations with the handles of real browser mounts."""


# Import only these local modules, independently of the registry under test.
MOUNTS = {
    "rating": ("rating.js", "mountRating"),
    "range-slider": ("range-slider.js", "mountRangeSlider"),
    "account": ("account.js", "mountAccount"),
    "app-shell": ("app-shell.js", "mountAppShell"),
    "combobox": ("combobox.js", "mountCombobox"),
    "date-range-picker": ("period.js", "mountDateRangePicker"),
    "directory": ("directory.js", "mountDirectory"),
    "inbox": ("inbox.js", "mountInbox"),
    "invitations": ("invitations.js", "mountInvitations"),
    "otp-input": ("otp-input.js", "mountOtpInput"),
    "projects": ("projects.js", "mountProjects"),
    "settings": ("settings.js", "mountSettings"),
    "split-layout": ("shell.js", "mountSplitLayout"),
    "tasks": ("tasks.js", "mountTasks"),
}


def check_registry_mounts(page, registry):
    components = registry["agents"]["components"]
    assert components.keys() == MOUNTS.keys(), components.keys()
    for slug, (module, mount) in MOUNTS.items():
        entry = components[slug]
        assert (entry["module"], entry["mount"]) == (module, mount), slug
        conditional = {"reload": "source"} if slug == "inbox" else {}
        if slug == "split-layout":
            conditional = {"inspect":"resizable", "setRatio":"resizable", "reset":"resizable"}
        assert entry.get("conditionalMethods", {}) == conditional, slug
        required = {"app-shell":["items"], "combobox":["options"], "projects":["onOpen"]}.get(slug, [])
        assert entry["requiredOptions"] == required, slug
        actual = page.evaluate("""async ([slug, module, mount]) => {
            const create = (await import("./" + module))[mount];
            function probe(options) {
                const host = document.body.appendChild(document.createElement("div"));
                let handle;
                try {
                    handle = create(host, options);
                    const methods = Object.keys(handle).filter(key => typeof handle[key] === "function");
                    const {root} = handle;
                    if (!host.contains(root)) throw Error(slug + " missing mounted root");
                    if (!root.dataset.gpuiScope || !root.dataset.gpuiId || root.dataset.gpuiPart !== "root")
                        throw Error(slug + " lacks root identity");
                    const state = () => JSON.parse(root.dataset.gpuiState);
                    if (slug === "tasks") {
                        if (state().total !== 1 || state().done !== 0) throw Error("Task counts");
                        const move = root.querySelector('[data-gpui-action="move"]');
                        move.value = "done";
                        move.dispatchEvent(new Event("change", {bubbles:true}));
                        if (state().done !== 1) throw Error("Task counts after move");
                    } else if (slug === "projects") {
                        if (state().total !== 1 || state().matches !== 1) throw Error("Project counts");
                        const search = root.querySelector("input");
                        search.value = "unmatched";
                        search.dispatchEvent(new Event("input", {bubbles:true}));
                        if (state().total !== 1 || state().matches !== 0) throw Error("Filtered counts");
                    } else if (!state()) throw Error("Missing root state");
                    // Account owns a form inside a split-layout root.
                    if (slug === "account") {
                        const view = () => root.querySelector("form").dataset.gpuiComponent;
                        const login = view();
                        handle.setMode("forgot-password");
                        return {methods, views:[login, view()]};
                    }
                    return {methods, views:[root.dataset.gpuiComponent]};
                } finally {
                    handle?.destroy();
                    host.remove();
                }
            }
            const options = {
                "app-shell":{items:[{key:"home", label:"Home"}]},
                combobox:{options:[{key:"one", label:"First"}]},
                projects:{projects:[{key:"one", name:"Demo", status:"active"}], onOpen() {}},
                tasks:{tasks:[{key:"one", title:"Demo", status:"todo"}]}
            };
            const local = probe(options[slug] || {});
            if (slug === "inbox")
                local.remote = probe({source:async () => ({total:0, unread:0, items:[]})});
            if (slug === "split-layout") local.remote = probe({resizable:true});
            return local;
        }""", [slug, module, mount])
        views = ["login", "forgot-password"] if slug == "account" else [slug]
        assert actual["views"] == views and entry["views"].keys() == set(views), slug
        assert sorted(actual["methods"]) == sorted(entry["methods"]), (slug, actual["methods"])
        if slug == "otp-input":
            assert sorted(actual["methods"]) == ["destroy", "errors", "inspect", "reset", "validate"]
        if conditional:
            remote = actual["remote"]
            assert remote["views"] == views, slug
            assert sorted(remote["methods"]) == sorted([*entry["methods"], *conditional]), remote
