import { mountAccount } from './modules/account.js?v=c001d29cf88ccdc928a33798';

const account = mountAccount(document.querySelector('#preview'), {
  mode: 'login'
});
const submit = account.root.querySelector('[data-gpui-part="submit"]');
const state = account.inspect(submit.dataset.gpuiId);
function firstError() {
  const [issue] = account.errors();
  return issue && account.inspect(issue.id);
}