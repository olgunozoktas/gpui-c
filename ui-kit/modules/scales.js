import { mountRangeSlider } from "./range-slider.js?v=25bf94daf420eb9453819ccf";
import { mountRating } from "./rating.js?v=da51dac4bd883ff50141d34b";

export { mountRangeSlider, mountRating };

export function mountScales(host) {
  const range = mountRangeSlider(host);
  const rating = mountRating(host);
  return {destroy() { range.destroy(); rating.destroy(); }};
}
