import { mountRating } from './modules/scales.js?v=a67e05de8b94a98fdfc7dc9a';

const form = document.createElement('form');
form.className = 'gk-review';
form.setAttribute('aria-label', 'Sample review');
document.querySelector('#preview').append(form);
const rating = mountRating(form, {
  label: 'Your rating', value: 4, scope: 'review', onChange: render
});

const summary = document.createElement('div');
summary.className = 'gk-review-summary';
const average = document.createElement('output');
Object.assign(average.dataset, {
  gpuiId: 'review-average', gpuiPart: 'average', gpuiComponent: 'status'
});
const bars = document.createElement('div');
bars.className = 'gk-review-bars';
summary.append(average, bars);
rating.root.prepend(summary);
const samples = [1, 1, 2, 5, 15];
const rows = samples.map((_, i) => {
  const row = document.createElement('div');
  const meter = document.createElement('meter');
  meter.max = 25;
  meter.setAttribute('aria-label', (i + 1) + (i ? ' stars' : ' star'));
  const count = document.createElement('span');
  row.append(String(i + 1), meter, count);
  bars.prepend(row);
  return { meter, count };
});
function render({ value }) {
  let sum = 0;
  rows.forEach(({ meter, count }, i) => {
    const n = samples[i] + Number(value === i + 1);
    meter.value = n;
    count.textContent = String(n);
    sum += (i + 1) * n;
  });
  const score = sum / 25;
  average.value = score.toFixed(2);
  average.setAttribute('aria-label', 'Average out of 5 from 25 ratings');
  average.dataset.gpuiState = JSON.stringify({ score, total: 25 });
}
const reset = document.createElement('button');
reset.type = 'reset';
reset.textContent = 'Reset';
reset.className = 'gk-control';
Object.assign(reset.dataset, {
  gpuiId: 'review-reset', gpuiPart: 'reset', gpuiComponent: 'button',
  gpuiAction: 'reset', gpuiActions: '["reset"]', gpuiState: '{"disabled":false}'
});
rating.root.append(reset);
const refresh = () => render(JSON.parse(rating.root.dataset.gpuiState));
form.addEventListener('reset', () => setTimeout(refresh, 0));
refresh();