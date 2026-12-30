"""Check the binding between each native guide card and its catalog entry."""
from html.parser import HTMLParser

HOSTS = {"android", "ios", "linux", "macos", "windows"}


class Gallery(HTMLParser):
    def __init__(self):
        super().__init__()
        self.cards = {}
        self.zoom = {}
        self.filters = {}
        self.filter_group = None
        self.viewer = False
        self.stack = []
        self.wrapper = None
        self.ids = set()
        self.card = None
        self.fallback = False
        self.scope = None

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        gallery_start = tag == "section" and a.get("id") == "components"
        if gallery_start:
            if self.scope is not None:
                raise ValueError("duplicate gallery")
            self.scope = a
        if "data-gpui-id" in a:
            key = a["data-gpui-id"]
            if not key or key in self.ids:
                raise ValueError(f"empty or duplicate agent ID {key}")
            self.ids.add(key)
        if a.get("id") == "native-viewer":
            if self.stack or self.viewer or tag != "dialog":
                raise ValueError("invalid preview dialog")
            self.viewer = True
        if not self.stack and not gallery_start:
            bindings = {"data-native-id", "data-native-zoom", "data-native-source", "data-native-source-filter"}
            if bindings & a.keys() or any(
                    (a.get(key) or "").startswith("../previews/") for key in ("src", "data-light", "data-dark")):
                raise ValueError("gallery content outside #components")
            return
        if tag != "img" and ("data-light" in a or "data-dark" in a):
            raise ValueError("unexpected theme binding on gallery element")
        if len(attrs) != len(a):
            raise ValueError(f"duplicate attribute on {tag}")
        if "data-native-zoom" in a and tag != "button":
            raise ValueError("preview action must be a button")
        if "data-native-source" in a and tag != "a":
            raise ValueError("source must be on a card link")
        parent_is_card = bool(self.stack) and self.stack[-1][1]
        is_card = tag == "div" and "native-card" in (a.get("class") or "").split()
        if "data-native-source-filter" in a:
            source = a["data-native-source-filter"]
            if (tag != "button" or "data-native-zoom" in a or source in self.filters
                    or len(self.stack) < 2 or self.stack[-2][0] != "header"):
                raise ValueError(f"invalid source filter {source}")
            parent, _, group = self.stack[-1]
            if parent != "div" or group.get("role") != "group" or not group.get("aria-label"):
                raise ValueError("missing named source filter group")
            if self.filter_group is not None and group is not self.filter_group:
                raise ValueError("split source filter group")
            self.filter_group = group
            self.filters[source] = a
        elif is_card:
            if self.wrapper is not None:
                raise ValueError("nested gallery card")
            self.wrapper = ""
        elif tag == "a":
            key = a.get("data-native-id")
            if not key or key in self.cards or self.wrapper != "" or not parent_is_card:
                raise ValueError(f"missing, nested or duplicate card {key}")
            self.card = self.wrapper = key
            self.cards[key] = (a, [])
        elif tag == "button":
            key = a.get("data-native-zoom")
            if not key or key != self.wrapper or not parent_is_card or key in self.zoom:
                raise ValueError(f"missing, misplaced or duplicate preview action {key}")
            self.zoom[key] = a
        elif tag == "noscript":
            self.fallback = True
        elif tag == "img":
            if not self.card:
                raise ValueError("preview outside a card")
            self.cards[self.card][1].append((self.fallback, a))
        if tag not in ("img", "input", "br", "hr", "wbr"):
            self.stack.append((tag, is_card, a))

    def handle_endtag(self, tag):
        if not self.stack:
            return
        opening, is_card, _ = self.stack.pop()
        if opening != tag:
            raise ValueError(f"unexpected closing tag {tag}")
        if is_card:
            if not self.wrapper:
                raise ValueError("empty gallery card")
            self.wrapper = None
        elif tag == "a":
            self.card = None
        elif tag == "noscript":
            self.fallback = False


def check_guide(html, slug, components, versions):
    gallery = Gallery()
    gallery.feed(html)
    gallery.close()
    if (gallery.stack or gallery.card or gallery.fallback or not gallery.scope or not gallery.viewer
            or gallery.scope.get("data-gpui-scope") != f"native-{slug}"
            or gallery.scope.get("data-gpui-component") != "catalog"):
        raise ValueError("missing or malformed gallery")
    if gallery.filters.keys() != {"all", "wasm", "native"}:
        raise ValueError("source filter inventory mismatch")
    for source, button in gallery.filters.items():
        if (button.get("data-gpui-id") != f"native-{slug}-source-{source}"
                or button.get("aria-pressed") != ("true" if source == "all" else "false")
                or "disabled" in button or "hidden" in button):
            raise ValueError(f"invalid source filter {source}")
    keys = [item["id"] for item in components]
    if not keys or len(set(keys)) != len(keys) or set(keys) != gallery.cards.keys():
        raise ValueError("component inventory mismatch")
    for item in components:
        key = item["id"]
        attrs, images = gallery.cards[key]
        if attrs.get("data-native-source") != ("wasm" if item["browser_capable"] else "native"):
            raise ValueError(f"{key} source mismatch")
        fragment = f"#field-{slug}" if key == "field" else ""
        if (attrs.get("href") != "../../" + item["route"] + fragment
                or attrs.get("data-gpui-id") != f"native-{slug}-{key}"
                or attrs.get("data-symbols") != " ".join(item["symbols"])):
            raise ValueError(f"{key} route, agent ID or search symbols mismatch")
        zoom = gallery.zoom.get(key)
        if not item["browser_capable"]:
            if images or zoom:
                raise ValueError(f"{key} unexpected browser preview")
            continue
        if (not zoom or "hidden" not in zoom or "disabled" in zoom
                or zoom.get("data-gpui-id") != f"native-{slug}-zoom-{key}"
                or zoom.get("aria-label") != f'Enlarge {item["name"]} preview'
                or zoom.get("aria-haspopup") != "dialog" or zoom.get("aria-controls") != "native-viewer"):
            raise ValueError(f"{key} invalid preview action")
        if [fallback for fallback, _ in images] != [False, True]:
            raise ValueError(f"{key} expected one preview and one noscript fallback")
        dark = f"../previews/{key}.png?v={versions[key + '.png']}"
        light = f"../previews/light/{key}.png?v={versions['light/' + key + '.png']}"
        main, fallback = [a for _, a in images]
        for image in (main, fallback):
            if (image.get("width"), image.get("height"), image.get("loading")) != ("760", "320", "lazy"):
                raise ValueError(f"{key} invalid preview dimensions or loading mode")
            if "srcset" in image:
                raise ValueError(f"{key} unexpected alternate image")
        if ("src" in main or main.get("data-dark") != dark or main.get("data-light") != light
                or fallback.get("src") != dark or "data-dark" in fallback or "data-light" in fallback):
            raise ValueError(f"{key} incorrect themed preview or fallback")
