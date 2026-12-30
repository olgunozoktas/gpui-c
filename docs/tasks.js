import { mountTasks } from './modules/tasks.js?v=40d410c20d0755274477f702';

const board = mountTasks(document.querySelector('#preview'), {
  id: 'sprint',
  pageSize: 2,
  tasks: [
    { key: 't1', title: 'Test the mobile menu', status: 'todo' },
    { key: 't2', title: 'Write release notes', status: 'todo' },
    { key: 't3', title: 'Publish the guide', status: 'todo' },
    { key: 't4', title: 'Check keyboard order', status: 'doing' },
    { key: 't5', title: 'Review color contrast', status: 'done' }
  ]
});