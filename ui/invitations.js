import { mountInvitations } from './modules/invitations.js?v=3be44ff007909002260d830f';

const host = document.querySelector('#preview');
const editor = mountInvitations(host);
const field = editor.root.querySelector('[data-gpui-part="email"]');
const state = editor.inspect(field.dataset.gpuiId);
editor.root.addEventListener('submit', () => {
  const first = editor.errors()[0];
  if (first) editor.inspect(first.id, {bounds:true});
});