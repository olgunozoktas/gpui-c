"""Exercise the two UI Kit scale controls on a loaded gallery page."""
import json

from playwright.sync_api import expect


def state(node):
    return json.loads(node.get_attribute("data-gpui-state"))


def check_scales(page):
    slider = page.locator('[data-gpui-scope="range-slider"]')
    rating = page.locator('[data-gpui-scope="rating"]')
    low = slider.get_by_role("slider", name="Minimum")
    high = slider.get_by_role("slider", name="Maximum")
    expect(low).to_have_value("25")
    expect(high).to_have_value("75")
    low.press("End")
    expect(low).to_be_focused()
    assert state(slider)["lower"] == state(low)["value"] == 75
    high.press("Home")
    assert state(slider)["upper"] == state(high)["value"] == 75
    rail = slider.locator('[data-gpui-part="track"]')
    # Keep the drag origin clear of the sticky gallery toolbar after keyboard focus.
    rail.evaluate("el => el.scrollIntoView({block:'center', behavior:'instant'})")
    rail.hover(trial=True)
    box = rail.bounding_box()
    y = box["y"] + box["height"] / 2
    page.mouse.move(box["x"] + box["width"] * .75, y)
    assert rail.evaluate("""el => {
        const box = el.getBoundingClientRect();
        return el.contains(document.elementFromPoint(box.x + box.width * .75, box.y + box.height / 2));
    }"""), "Slider drag origin is covered"
    page.mouse.down()
    page.mouse.move(box["x"] + box["width"] * .25, y, steps=10)
    page.mouse.up()
    assert abs(state(slider)["lower"] - 25) <= 1, (box, rail.bounding_box(), state(slider))
    high.press("End")
    assert state(slider)["upper"] == 100
    high.fill("75")
    low.fill("25")

    choices = rating.get_by_role("radio")
    expect(choices).to_have_count(5)
    choices.nth(1).click()
    assert state(rating)["value"] == 2 and state(choices.nth(1))["checked"]
    choices.nth(1).press("ArrowRight")
    expect(choices.nth(2)).to_be_focused()
    assert state(rating)["value"] == 3 and not state(choices.nth(1))["checked"]
    assert state(rating.get_by_role("radiogroup"))["index"] == 2
    choices.nth(3).click()
    for node in (slider, rating):
        assert node.evaluate("el => el.scrollWidth <= el.clientWidth")

    assert page.evaluate("""async () => {
      const {mountRating, mountRangeSlider} = await import("./scales.js");
      const host = document.createElement("div");
      host.className = "gk";
      document.body.append(host);
      const events = [];
      const onChange = value => events.push(value);
      const create = () => mountRangeSlider(host, {
        scope:"test-price", min:-20, max:20, lower:-5, upper:10, onChange
      });
      const first = create();
      const input = first.root.querySelector("input");
      const id = input.dataset.gpuiId;
      input.value = -2;
      input.dispatchEvent(new Event("input", {bubbles:true}));
      first.destroy();
      input.dispatchEvent(new Event("input"));
      const second = create();
      const same = id && second.root.querySelector("input").dataset.gpuiId === id;
      const stars = mountRating(host, {scope:"test-rating", value:1, onChange});
      stars.root.querySelector("input[value='5']").click();
      stars.destroy();
      second.destroy();
      host.remove();
      return same && !host.childElementCount && events.length === 2 &&
        events[0].lower === -2 && events[0].upper === 10 && events[1].value === 5;
    }""")
