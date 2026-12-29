import { mountAccount } from './src/account.js';

const account = mountAccount(document.querySelector('#preview'), {
  mode: 'login'
});