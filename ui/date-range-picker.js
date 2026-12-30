import { mountDateRangePicker } from './modules/period.js?v=26c9b74ba4a25ee7f7685fb7';

const picker = mountDateRangePicker(document.querySelector('#preview'), {
  month: '2026-06',
  value: { start: '2026-06-08', end: '2026-06-12' }
});