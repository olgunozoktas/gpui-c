import { mountInbox } from './src/inbox.js';

const inbox = mountInbox(document.querySelector('#preview'), {
  id: 'updates',
  pageSize: 3,
  items: [
    { key: 'review', kind: 'review', time: '5 min', title: 'Design approved',
      detail: 'Mia approved the new checkout flow.' },
    { key: 'comment', time: '24 min', title: 'New comment on Atlas',
      detail: 'Leo asked about the mobile layout.' },
    { key: 'release', kind: 'update', time: '1 hr', title: 'Release ready',
      detail: 'Version 2.4 is ready for testing.', read: true },
    { key: 'notes', time: 'Yesterday', title: 'Meeting notes',
      detail: 'Nora shared the project brief.' }
  ]
});