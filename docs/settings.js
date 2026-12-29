import { mountSettings } from './src/settings.js';

const host = document.querySelector('#preview');
const pane = mountSettings(host, {
  value: {
    name: 'Orbit Studio',
    appearance: 'system',
    notifications: true
  },
  onSave({ appearance }) {
    const dark = matchMedia('(prefers-color-scheme: dark)').matches;
    const system = dark ? 'dark' : 'light';
    host.dataset.mode = appearance === 'system' ? system : appearance;
  }
});