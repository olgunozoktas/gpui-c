import { mountDateRangePicker } from './modules/period.js?v=4dfa0b47978bbb5b4e33b31b';

const picker = mountDateRangePicker(document.querySelector('#preview'), {
  month: '2026-06',
  value: { start: '2026-06-08', end: '2026-06-12' }
});