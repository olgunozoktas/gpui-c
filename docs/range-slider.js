import { mountRangeSlider } from './modules/range-slider.js?v=b30882311a3a26bc7f8b45e2';

const counts = [1,2,3,5,4,7,9,11,8,13,12,9,11,14,12,9,8,6,7,5,4,6,3,4,3,2,1,3,2,1,1];
const form = document.createElement('form');
form.className = 'gk-price-filter';
form.setAttribute('aria-label', 'Filter sample stays');
document.querySelector('#preview').append(form);
const price = mountRangeSlider(form, {
  scope: 'nightly', label: 'Price per night',
  min: 50, max: 350, lower: 100, upper: 240,
  onChange: render
});

const card = price.root;
const track = card.querySelector('[data-gpui-part="track"]');
const chart = document.createElement('div');
chart.className = 'gk-price-chart';
chart.setAttribute('aria-hidden', 'true');
track.before(chart);
const bars = counts.map(count => {
  const bar = document.createElement('span');
  bar.style.height = (100 * count / Math.max(...counts)) + '%';
  chart.append(bar);
  return bar;
});
const footer = document.createElement('div');
footer.className = 'gk-row gk-between gk-gap-2';
const matches = document.createElement('output');
Object.assign(matches.dataset, {
  gpuiId: 'nightly-matches', gpuiPart: 'matches', gpuiComponent: 'status'
});
const reset = document.createElement('button');
reset.type = 'reset';
reset.className = 'gk-control';
reset.textContent = 'Reset';
Object.assign(reset.dataset, {
  gpuiId: 'nightly-reset', gpuiPart: 'reset', gpuiComponent: 'button',
  gpuiAction: 'reset', gpuiActions: '["reset"]', gpuiState: '{"disabled":false}'
});
footer.append(matches, reset);
card.append(footer);

function render({ lower, upper }) {
  let total = 0;
  bars.forEach((bar, i) => {
    const rate = 50 + i * 10;
    const included = rate >= lower && rate <= upper;
    bar.classList.toggle('included', included);
    if (included) total += counts[i];
  });
  for (const input of track.querySelectorAll('input')) {
    input.setAttribute('aria-valuetext', '$' + input.value + ' per night');
  }
  matches.value = total === 0 ? 'No stays in range' :
    total + (total === 1 ? ' stay' : ' stays') + ' in range';
  matches.dataset.gpuiState = JSON.stringify({ total });
}
const refresh = () => render(JSON.parse(card.dataset.gpuiState));
form.addEventListener('reset', () => setTimeout(refresh, 0));
refresh();