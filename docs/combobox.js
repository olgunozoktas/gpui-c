import { mountCombobox } from './modules/combobox.js?v=67e097dfae362b4dd69adb36';

const picker = mountCombobox(document.querySelector('#preview'), {
  label: 'Destination',
  hint: 'Choose one city for your next trip.',
  placeholder: 'Search cities',
  required: true,
  value: 'lis',
  options: [
    { key: 'ams', label: 'Amsterdam', detail: 'Netherlands' },
    { key: 'cph', label: 'Copenhagen', detail: 'Denmark' },
    { key: 'lis', label: 'Lisbon', detail: 'Portugal' },
    { key: 'lon', label: 'London', detail: 'United Kingdom' },
    { key: 'mad', label: 'Madrid', detail: 'Spain', disabled: true },
    { key: 'mil', label: 'Milan', detail: 'Italy' },
    { key: 'par', label: 'Paris', detail: 'France' },
    { key: 'opo', label: 'Porto', detail: 'Portugal' },
    { key: 'vie', label: 'Vienna', detail: 'Austria' }
  ]
});