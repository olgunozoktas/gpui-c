import { mountRangeSlider } from "./range-slider.js?v=b30882311a3a26bc7f8b45e2";
import { mountRating } from "./rating.js?v=0f186b812663a7f3ad838070";

export { mountRangeSlider, mountRating };

export function mountScales(host) {
  const range = mountRangeSlider(host);
  const rating = mountRating(host);
  return {destroy() { range.destroy(); rating.destroy(); }};
}
