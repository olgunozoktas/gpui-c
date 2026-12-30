import { mountInbox } from './modules/inbox.js?v=d7bfa1ea39afb2eb9b827cda';

// Offline host. Only the requested page crosses into the inbox.
const messages = [
    { key: 'review', kind: 'review', time: '5 min', title: 'Design approved',
      detail: 'Mia approved the new checkout flow.' },
    { key: 'comment', time: '24 min', title: 'New comment on Atlas',
      detail: 'Leo asked about the mobile layout.' },
    { key: 'release', kind: 'update', time: '1 hr', title: 'Release ready',
      detail: 'Version 2.4 is ready for testing.', read: true },
    { key: 'notes', time: 'Yesterday', title: 'Meeting notes',
      detail: 'Nora shared the project brief.' }
];

const inbox = mountInbox(document.querySelector('#preview'), {
  id: 'updates',
  pageSize: 3,
  async source({filter, page, pageSize, signal, change}) {
    signal.throwIfAborted();
    if (change) {
      for (const item of messages) {
        if (change.key === null || item.key === change.key)
          item.read = change.read;
      }
    }
    const unread = messages.filter(item => !item.read);
    const rows = filter === 'all' ? messages : unread;
    const last = Math.ceil(rows.length / pageSize);
    const start = Math.max(0, Math.min(page, last) - 1) * pageSize;
    return {total: messages.length, unread: unread.length,
      items: rows.slice(start, start + pageSize)};
  }
});