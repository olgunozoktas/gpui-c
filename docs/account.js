import { mountAccount } from './src/account.js';

const account = mountAccount(document.querySelector('#preview'), {
  mode: 'login'
});
const submit = account.root.querySelector('[data-gpui-part="submit"]');
const state = account.inspect(submit.dataset.gpuiId);
function firstError() {
  const [issue] = account.errors();
  return issue && account.inspect(issue.id);
}