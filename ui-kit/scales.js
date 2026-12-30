import { mountRangeSlider } from "./range-slider.js";
import { mountRating } from "./rating.js";

export { mountRangeSlider, mountRating };

export function mountScales(host) {
  const range = mountRangeSlider(host);
  const rating = mountRating(host);
  return {destroy() { range.destroy(); rating.destroy(); }};
}
