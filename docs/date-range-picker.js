import { mountDateRangePicker } from './modules/period.js?v=c001c34ef658139006507722';

const picker = mountDateRangePicker(document.querySelector('#preview'), {
  month: '2026-06',
  value: { start: '2026-06-08', end: '2026-06-12' }
});