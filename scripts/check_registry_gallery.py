"""Check registry fragments against the live gallery, including alternate views."""

from playwright.sync_api import expect


def check_registry_gallery(page, registry):
    gallery = registry["platforms"]["gallery"]
    scopes = page.locator("#kit-gallery [data-gpui-scope]")
    mounted = scopes.evaluate_all("els => els.map(el => el.dataset.gpuiScope)")
    assert sorted(mounted + ["forgot-password"]) == sorted(gallery), mounted
    original = page.url
    account = page.locator("#account")
    for part, mode in (("recover", "forgot-password"), ("back", "login")):
        account.locator(f'[data-gpui-part="{part}"]').press("Enter")
        expect(account.locator("form")).to_have_id("example-" + mode)
    try:
        # Visit recovery before login so both routes must switch the live form.
        for slug in ["forgot-password", *sorted(gallery.keys() - {"forgot-password"})]:
            route = gallery[slug]["route"]
            assert route == "ui-kit/#example-" + slug, route
            page.goto(original + "#" + route.split("#")[1])
            target = page.locator("#example-" + slug)
            expect(target).to_have_count(1)
            expect(target).to_be_visible()
            expect(target).to_be_in_viewport()
            # Some examples already have a stable root ID and anchor a child.
            owner = target.evaluate("""el =>
                el.closest('#kit-gallery [data-gpui-scope]')?.dataset.gpuiScope
            """)
            assert owner == slug, (route, owner)
    finally:
        # Removing a fragment alone leaves the last studio panel selected.
        page.goto(original + "#example-app-shell")
        page.goto(original + "#example-login")
        page.evaluate("""url => {
            history.replaceState(history.state, '', url);
            document.activeElement.blur();
            scrollTo({top: 0, behavior: 'instant'});
        }""", original)
