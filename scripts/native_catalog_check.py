"""Check the binding between each native guide card and its catalog entry."""
from html.parser import HTMLParser

HOSTS = {"android", "ios", "linux", "macos", "windows"}


class Gallery(HTMLParser):
    def __init__(self):
        super().__init__()
        self.cards = {}
        self.ids = set()
        self.depth = 0
        self.card = None
        self.fallback = False
        self.scope = None

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag == "section" and a.get("id") == "components":
            if self.scope is not None:
                raise ValueError("duplicate gallery")
            self.scope = a
            self.depth = 1
        elif self.depth and tag == "section":
            self.depth += 1
        if "data-gpui-id" in a:
            key = a["data-gpui-id"]
            if not key or key in self.ids:
                raise ValueError(f"empty or duplicate agent ID {key}")
            self.ids.add(key)
        if not self.depth:
            if "data-native-id" in a or any((a.get(key) or "").startswith("../previews/")
                                            for key in ("src", "data-light", "data-dark")):
                raise ValueError("gallery content outside #components")
            return
        if tag != "img" and ("data-light" in a or "data-dark" in a):
            raise ValueError("unexpected theme binding on gallery element")
        if len(attrs) != len(a):
            raise ValueError(f"duplicate attribute on {tag}")
        if tag == "a":
            key = a.get("data-native-id")
            if not key or self.card or key in self.cards:
                raise ValueError(f"missing, nested or duplicate card {key}")
            self.card = key
            self.cards[key] = (a, [])
        elif tag == "noscript":
            self.fallback = True
        elif tag == "img":
            if not self.card:
                raise ValueError("preview outside a card")
            self.cards[self.card][1].append((self.fallback, a))

    def handle_endtag(self, tag):
        if not self.depth:
            return
        if tag == "section":
            self.depth -= 1
        elif tag == "a":
            self.card = None
        elif tag == "noscript":
            self.fallback = False


def check_guide(html, slug, components, versions):
    gallery = Gallery()
    gallery.feed(html)
    gallery.close()
    if (gallery.depth or gallery.card or gallery.fallback or not gallery.scope
            or gallery.scope.get("data-gpui-scope") != f"native-{slug}"
            or gallery.scope.get("data-gpui-component") != "catalog"):
        raise ValueError("missing or malformed gallery")
    keys = [item["id"] for item in components]
    if not keys or len(set(keys)) != len(keys) or set(keys) != gallery.cards.keys():
        raise ValueError("component inventory mismatch")
    for item in components:
        key = item["id"]
        attrs, images = gallery.cards[key]
        if (attrs.get("href") != "../../" + item["route"]
                or attrs.get("data-gpui-id") != f"native-{slug}-{key}"
                or attrs.get("data-symbols") != " ".join(item["symbols"])):
            raise ValueError(f"{key} route, agent ID or search symbols mismatch")
        if not item["browser_capable"]:
            if images:
                raise ValueError(f"{key} unexpected browser preview")
            continue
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
