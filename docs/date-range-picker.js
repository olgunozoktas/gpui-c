import { mountDateRangePicker } from './modules/period.js?v=b6e094b33deb7cabf159ae60';

const picker = mountDateRangePicker(document.querySelector('#preview'), {
  month: '2026-06',
  value: { start: '2026-06-08', end: '2026-06-12' }
});