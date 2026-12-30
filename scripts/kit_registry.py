"""Static discovery for exported web groups. Never serialize a mounted control."""
import re


def component(slug, mount, *methods, module=None, views=None, conditional=None, required=()):
    return {
        "module": module or slug + ".js",
        "mount": mount,
        "requiredOptions": list(required),
        "methods": [*methods, "destroy"],
        "conditionalMethods": conditional or {},
        "views": {view: {"errors": errors} for view, errors in (views or {slug: {}}).items()},
    }


COMPONENTS = {
    "rating": component("rating", "mountRating", "inspect", "select", module="rating.js"),
    "range-slider": component("range-slider", "mountRangeSlider", "inspect", "setValue", module="range-slider.js"),
    "otp-input": component("otp-input", "mountOtpInput", "inspect", "errors", "reset", "validate", views={
        "otp-input": {"input": ["required", "malformed"]},
    }),
    "inbox": component("inbox", "mountInbox", "inspect", conditional={"reload": "source"}),
    "tasks": component("tasks", "mountTasks", "inspect", "reveal", "errors", views={
        "tasks": {"title": ["required", "too-long"]},
    }),
    "projects": component("projects", "mountProjects", "inspect", required=("onOpen",)),
    "directory": component("directory", "mountDirectory", "inspect", "reset"),
    "invitations": component("invitations", "mountInvitations", "inspect", "errors", views={
        "invitations": {"email": ["required", "malformed", "duplicate"]},
    }),
    "settings": component("settings", "mountSettings", "inspect", "errors", views={
        "settings": {"name": ["required", "too-long"]},
    }),
    "app-shell": component("app-shell", "mountAppShell", "select", required=("items",)),
    "account": component("account", "mountAccount", "inspect", "errors", "setMode", views={
        "login": {"email": ["required", "malformed"], "password": ["required"]},
        "forgot-password": {"email": ["required", "malformed"]},
    }),
    "split-layout": component("split-layout", "mountSplitLayout", module="shell.js",
        conditional={"inspect":"resizable", "setRatio":"resizable", "reset":"resizable"}),
    "combobox": component("combobox", "mountCombobox", "inspect", "errors", "reset", required=("options",), views={
        "combobox": {"input": ["required"]},
    }),
    "date-range-picker": component("date-range-picker", "mountDateRangePicker", "inspect", "reset", module="period.js"),
}


def agent_registry(groups, components=COMPONENTS):
    if groups.keys() != components.keys():
        raise ValueError("Declare agent capabilities for each exported component group")
    def names(values, pattern="[a-z][a-zA-Z]*"):
        return (isinstance(values, list) and all(isinstance(v, str) and re.fullmatch(pattern, v)
                                                  for v in values) and len(values) == len(set(values)))

    seen = set()
    for slug, spec in components.items():
        if not isinstance(spec, dict) or set(spec) != {
            "module", "mount", "methods", "requiredOptions", "conditionalMethods", "views"
        }:
            raise ValueError(f"Unexpected agent metadata for {slug}")
        module = spec["module"]
        methods = spec["methods"]
        optional = spec["conditionalMethods"]
        views = spec["views"]
        if (module not in groups[slug] or not re.fullmatch(r"[a-z-]+[.]js", module)
                or not isinstance(spec["mount"], str) or not re.fullmatch(r"mount[A-Z][a-zA-Z]*", spec["mount"])):
            raise ValueError(f"Invalid local mount for {slug}")
        if (not names(methods) or "destroy" not in methods or not names(spec["requiredOptions"])
                or not isinstance(optional, dict) or not names([*methods, *optional])
                or not all(names([option]) for option in optional.values()) or not isinstance(views, dict)
                or not views or not names(list(views), "[a-z][a-z-]*")):
            raise ValueError(f"Invalid handle declaration for {slug}")
        for view, contract in views.items():
            if view in seen or not isinstance(contract, dict) or set(contract) != {"errors"}:
                raise ValueError(f"Invalid agent view for {slug}")
            seen.add(view)
            fields = contract["errors"]
            if (not isinstance(fields, dict) or not names(list(fields), "[a-z][a-z-]*")
                    or bool(fields) != ("errors" in methods)):
                raise ValueError(f"Invalid error declaration for {slug}")
            for codes in fields.values():
                if (not codes or not names(codes, "[a-z][a-z-]*")
                        or not set(codes) <= {"required", "malformed", "too-long", "duplicate"}):
                    raise ValueError(f"Invalid field contract for {slug}")
    return {
        "version": 1,
        "attributes": {key: "data-gpui-" + key for key in
                       ("component", "scope", "id", "part", "actions", "state", "error")},
        "inspectOptions": ["bounds", "colors"],
        "components": components,
    }
