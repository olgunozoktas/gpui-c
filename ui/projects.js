import { mountProjects } from './modules/projects.js?v=9f32f32d9ae6110aa261b109';

const host = document.querySelector('#preview');
const selection = document.createElement('output');
const projects = [
  { key: 'p1', name: 'Atlas', status: 'active', pinned: true },
  { key: 'p2', name: 'Beacon', status: 'paused' },
  { key: 'p3', name: 'Cascade', status: 'complete' },
  { key: 'p4', name: 'Delta', status: 'active' }
];
const browser = mountProjects(host, {
  id: 'studio',
  projects,
  pageSize: 3,
  onOpen(key) {
    const project = projects.find(item => item.key === key);
    selection.textContent = project.name + ' · ' + project.status;
  }
});
host.append(selection);