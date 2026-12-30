import { mountSplitLayout, createButton } from './modules/shell.js?v=695b2aca1dfd0325ee8e4879';

const layout = mountSplitLayout(document.querySelector('#preview'), {
  title: 'Design review',
  description: 'A short checklist for your next release.'
});
const steps = [
  'Check text contrast in both themes.',
  'Navigate the page with the keyboard.',
  'Try the layout on a narrow screen.'
];
const panel = document.createElement('div');
panel.className = 'gk-stack gk-gap-4';
const tip = document.createElement('output');
const next = createButton({ label: 'Next tip' });
let index = 0;
tip.textContent = steps[index];
next.addEventListener('click', () => {
  index = (index + 1) % steps.length;
  tip.textContent = steps[index];
});
panel.append(tip, next);
layout.main.append(panel);