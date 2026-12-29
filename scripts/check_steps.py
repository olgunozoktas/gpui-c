"""Interaction checks for the optional DOM layout switch and stepper."""
import json

from playwright.sync_api import expect


def check_steps(page):
    def state(node):
        return json.loads(node.get_attribute("data-gpui-state"))

    def action(root, key):
        return root.locator(f'[data-gpui-action="{key}"]')

    layout = page.locator('[data-gpui-scope="segmented-control"]')
    stepper = page.locator('[data-gpui-scope="stepper"]')
    expect(layout).to_have_attribute("data-gpui-component", "segmented-control")
    expect(stepper).to_have_attribute("data-gpui-component", "stepper")
    buttons = layout.get_by_role("radio")
    ids = buttons.evaluate_all("els => els.map(el => el.dataset.gpuiId)")
    assert len(set(ids)) == 3 and all(ids)
    grid = action(layout, "select-grid")
    grid.click()
    expect(grid).to_be_checked()
    assert state(grid)["checked"] and state(layout)["index"] == 1
    grid.press("ArrowRight")
    board = action(layout, "select-board")
    expect(board).to_be_focused()
    expect(layout.locator('[data-gpui-part="preview"]')).to_have_attribute("data-layout", "board")
    board.press("Home")
    expect(action(layout, "select-list")).to_be_checked()
    assert state(layout)["layout"] == "list"
    assert ids == buttons.evaluate_all("els => els.map(el => el.dataset.gpuiId)")

    back, forward = action(stepper, "back"), action(stepper, "next")
    expect(back).to_be_disabled()
    forward.click()
    assert state(stepper)["index"] == 1
    expect(action(stepper, "step-1")).to_have_attribute("aria-current", "step")
    forward.press("Enter")
    expect(forward).to_be_disabled()
    assert state(forward)["disabled"] and not state(stepper)["canNext"]
    last = action(stepper, "step-2")
    expect(last).to_be_focused()
    last.press("ArrowLeft")
    expect(action(stepper, "step-1")).to_be_focused()
    back.click()
    expect(back).to_be_disabled()
    action(stepper, "step-2").click()
    assert state(stepper)["index"] == 2
    action(stepper, "step-0").click()
    assert state(stepper)["index"] == 0
    for card in [layout, stepper]:
        assert card.evaluate("el => el.scrollWidth <= el.clientWidth && !el.querySelector('[data-gpui-scope]')")

    assert page.evaluate("""async () => {
      const {mountStepper, mountSegmentedControl} = await import("./steps.js");
      const host = document.createElement("div");
      document.body.append(host);
      try {
        const updates = [];
        const options = {index:1, onChange:i => updates.push(i)};
        const a = mountSegmentedControl(host, options);
        const b = mountSegmentedControl(host);
        const c = mountStepper(host, options);
        const ids = [...host.querySelectorAll("[data-gpui-id]")].map(n => n.dataset.gpuiId);
        a.setIndex(2);
        c.setIndex(0);
        a.reset();
        c.reset();
        const independent = a.index === 1 && b.index === 0 && c.index === 1 &&
          b.root.querySelector("input").checked && new Set(ids).size === ids.length;
        const stale = c.root.querySelector('[data-gpui-action="next"]');
        a.destroy(); b.destroy(); c.destroy();
        stale.click();
        return independent && !host.childElementCount && updates.join() === "2,0,1,1";
      } finally { host.remove(); }
    }""")
