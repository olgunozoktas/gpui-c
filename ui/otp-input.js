import { mountOtpInput } from './modules/otp-input.js?v=03302e78f66d7fcc80046077';

const form = document.createElement('form');
form.className = 'gk-code-example';
form.noValidate = true;
form.setAttribute('aria-label', 'Check a sample code');
document.querySelector('#preview').append(form);
const code = mountOtpInput(form, { required: true });

const submit = document.createElement('button');
submit.type = 'submit';
submit.textContent = 'Check format';
Object.assign(submit.dataset, {
  gpuiId: 'sample-code-check', gpuiComponent: 'button',
  gpuiPart: 'submit', gpuiAction: 'submit',
  gpuiActions: '["submit"]', gpuiState: '{"disabled":false}'
});
const feedback = document.createElement('output');
feedback.dataset.gpuiId = 'sample-code-result';
feedback.dataset.gpuiComponent = 'status';
feedback.dataset.gpuiPart = 'result';
form.append(submit, feedback);

function showResult(valid) {
  feedback.textContent = valid ? 'Format correct. Nothing was sent.' : '';
  feedback.dataset.gpuiState = JSON.stringify({ valid });
}
showResult(false);
form.addEventListener('submit', event => {
  event.preventDefault();
  showResult(code.validate());
});
form.addEventListener('input', () => showResult(false));