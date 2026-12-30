import { mountInvitations } from './modules/invitations.js?v=1d340f69951ae8bd071bb0f4';

const host = document.querySelector('#preview');
const editor = mountInvitations(host);
const field = editor.root.querySelector('[data-gpui-part="email"]');
const state = editor.inspect(field.dataset.gpuiId);
editor.root.addEventListener('submit', () => {
  const first = editor.errors()[0];
  if (first) editor.inspect(first.id, {bounds:true});
});