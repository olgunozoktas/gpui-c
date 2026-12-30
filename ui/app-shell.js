import { mountAppShell } from './modules/app-shell.js?v=dc9b37360be33c628d643ea4';

const views = {
  overview: ['3 active projects', '2 reviews scheduled'],
  projects: ['Atlas', 'Beacon', 'Cascade'],
  team: ['Design · 4 members', 'Engineering · 6 members']
};
const shell = mountAppShell(document.querySelector('#preview'), {
  title: 'Orbit Studio',
  items: [
    { key: 'overview', label: 'Overview', icon: 'grid' },
    { key: 'projects', label: 'Projects', icon: 'layers' },
    { key: 'team', label: 'Team', icon: 'people' }
  ],
  onChange: render
});
function render(key) {
  shell.main.replaceChildren(...views[key].map(text => {
    const row = document.createElement('div');
    row.className = 'gk-panel gk-rounded gk-p-3';
    row.textContent = text;
    return row;
  }));
}
shell.main.classList.add('gk-stack', 'gk-gap-2');
render('overview');