import { mountDateRangePicker } from './modules/period.js?v=222688a9e86e451716cb3517';

const picker = mountDateRangePicker(document.querySelector('#preview'), {
  month: '2026-06',
  value: { start: '2026-06-08', end: '2026-06-12' }
});