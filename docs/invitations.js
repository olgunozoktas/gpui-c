import { mountInvitations } from './modules/invitations.js?v=03649bf21cd88df97d714d46';

const host = document.querySelector('#preview');
const editor = mountInvitations(host);
const field = editor.root.querySelector('[data-gpui-part="email"]');
const state = editor.inspect(field.dataset.gpuiId);
editor.root.addEventListener('submit', () => {
  const first = editor.errors()[0];
  if (first) editor.inspect(first.id, {bounds:true});
});