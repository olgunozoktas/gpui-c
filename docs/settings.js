import { mountSettings } from './modules/settings.js?v=f3ca3f5529c1f0e6d63d4ca9';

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
const field = pane.root.querySelector('[data-gpui-part="name"]');
const state = pane.inspect(field.dataset.gpuiId);
function nameError() {
  return pane.errors().find(issue => issue.id === field.dataset.gpuiId)?.code;
}