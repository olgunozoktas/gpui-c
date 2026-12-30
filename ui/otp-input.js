import { mountOtpInput } from './modules/otp-input.js?v=cda8ab1a2f7184522279d3cd';

const code = mountOtpInput(document.querySelector('#preview'), {
  label: 'Verification code',
  required: true
});