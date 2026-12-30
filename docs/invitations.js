import { mountInvitations } from './modules/invitations.js?v=edd6ece7085533880c0b2a4f';

const host = document.querySelector('#preview');
const editor = mountInvitations(host);
const field = editor.root.querySelector('[data-gpui-part="email"]');
const state = editor.inspect(field.dataset.gpuiId);
editor.root.addEventListener('submit', () => {
  const first = editor.errors()[0];
  if (first) editor.inspect(first.id, {bounds:true});
});