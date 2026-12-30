"""Runnable HTML module examples for the copy groups in export_kit.py."""

EXAMPLES = {
    "inbox": {
        "title": "Notification inbox",
        "category": "Workspace",
        "description": "Review updates, filter unread messages and mark one or all as read.",
        "code": """import { mountInbox } from './src/inbox.js';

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
});""",
        "api": [
            ("id", "Use a distinct lowercase public slug for each inbox. A new mount on the same host replaces the old view."),
            ("items", "Provide a unique key and a title. Optional fields are detail, time, read and kind (comment, review or update). Data stays local."),
            ("source(query)", "Use instead of items. Return {total, unread, items} for the requested one-based page, clamped to the last page. The offline example uses four local messages. Your host can load just one page."),
            ("query.change", "Null for a read. For updates apply {key, read} first. A null key marks the entire collection read. Forward query.signal for cancellation."),
            ("inbox.reload()", "Refresh the current page in source mode. New reads supersede old ones. Writes lock navigation. Retry reloads without repeating a write."),
            ("pageSize", "Positive integer, default 5. Only the current page is mounted. Mark all read applies to every page."),
            ("deferOffscreen", "Optional boolean, default false. On screens with supported CSS, rows after the first ten may defer layout until the inbox receives focus. Height estimates can change on scroll. Keep off for full geometry scans."),
            ("inbox.inspect(id, options)", "Pass the complete button ID, e.g. updates:toggle:review. Returns id, action, disabled, focused and applicable pressed state or null when unavailable. Request bounds and colors explicitly."),
            ("inbox.destroy()", "Remove the view and release its event handlers.")
        ],
        "agents": "Read filter, unread, total, page and pages from the root. Use inbox.inspect(id, {bounds:true, colors:true}) for a single current button. A pressed toggle means read. Locate a notification by data-item and reacquire its control after paging. In source mode wait for phase ready before checking totals. Page zero then means no matches. Use retry after an error."
    },
    "tasks": {
        "title": "Task board",
        "category": "Workspace",
        "description": "Add, edit and move tasks across three columns. Undo the last deletion.",
        "code": """import { mountTasks } from './src/tasks.js';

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
});""",
        "api": [
            ("id", "Give each board a unique public slug."),
            ("tasks", "Pass unique keys, single-line titles up to 120 characters and a status of todo, doing or done."),
            ("pageSize", "Limit the visible cards in each column. Omit to show all tasks."),
            ("board.errors()", "After a failed Save, read {id, code} for the title. A blank title reports required. More than 120 UTF-16 units after trimming reports too-long. Editing updates the error until corrected."),
            ("board.reveal(key)", "Call board.reveal('t3') to focus the third title on page two. Only its column changes. Returns false if unavailable or editing."),
            ("board.inspect(id, options)", "Use sprint:move:t1 to read the current lane index. Request bounds or colors with true. Hidden or off-page controls return null. Draft text is excluded."),
            ("board.destroy()", "Remove the board and discard its local changes."),
        ],
        "agents": "Find cards by data-task and controls by data-gpui-id. Editing locks other tasks. Inspect sprint:set for invalid, or read data-gpui-error on the title field for the code. Neither returns the draft. Look up controls again after paging or undo. New local-N keys skip occupied ranges and never reuse deleted IDs within the mount.",
    },
    "projects": {
        "title": "Project browser",
        "category": "Workspace",
        "description": "Search projects, filter by status and pin favorites in a grid or list.",
        "code": """import { mountProjects } from './src/projects.js';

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
host.append(selection);""",
        "api": [
            ("projects", "Supply unique public keys, names and active, paused or complete status. Set pinned to place a project first."),
            ("pageSize", "Limit visible cards. Search and sort apply to the full collection."),
            ("onOpen(key)", "Handle the selected project key. This callback is required."),
            ("browser.inspect(id, options)", "Use studio:pin:p1 to read pressed state. Request bounds or colors with true. Filtered or off-page targets return null. Search text is excluded."),
            ("browser.destroy()", "Remove the browser. The host owns the separate output element."),
        ],
        "agents": "Use scoped IDs such as studio:pin:p1. Read data-page and data-pages after navigation. Pages start at one, with zero for empty results. Keep searches private.",
    },
    "directory": {
        "title": "Team directory",
        "category": "Workspace",
        "description": "Search a team, filter by status and sort the table. Select people across pages and clear the selection in one step.",
        "code": """import { mountDirectory } from './src/directory.js';

// Omit members to explore 15 sample records across three pages.
const directory = mountDirectory(document.querySelector('#preview'));""",
        "api": [
            ("members", "Pass an array of records with a unique key, name, email, role and status. Use active, invited or away. Names can repeat. Set disabled to prevent selection."),
            ("directory.selected", "Read selected keys in selection order, including members hidden by a filter or on another page."),
            ("onChange(keys)", "Receive the selected keys when the user changes the selection."),
            ("directory.inspect(id, options)", "Look up a live control by its full ID. Set bounds or colors to true for geometry or style details."),
            ("directory.reset()", "Clear selection, search, filter and sorting and return to the first page without calling onChange."),
            ("directory.destroy()", "Remove the table and release its listeners."),
        ],
        "agents": "Read data-gpui-id on each control. Activate a column button and check aria-sort on its header. Rediscover rows after sorting, filtering or paging. The page checkbox affects only enabled rows on the current page and shows a mixed state for partial selection. Clear removes selections across all pages. Keep member details and search text out of logs.",
    },
    "invitations": {
        "title": "Team invitations",
        "category": "Forms",
        "description": "Add recipients, choose roles and check for duplicate addresses before previewing the count.",
        "code": """import { mountInvitations } from './src/invitations.js';

const host = document.querySelector('#preview');
const editor = mountInvitations(host);
const field = editor.root.querySelector('[data-gpui-part="email"]');
const state = editor.inspect(field.dataset.gpuiId);
editor.root.addEventListener('submit', () => {
  const first = editor.errors()[0];
  if (first) editor.inspect(first.id, {bounds:true});
});""",
        "api": [
            ("mountInvitations(host)", "Mount outside any other form. Preview validates addresses locally without sending invitations or granting access."),
            ("editor.root", "Access the form. Hide its host to retain a draft or use Reset to start with one empty row."),
            ("editor.inspect(id, options)", "Read phase, invalid, disabled and focus by control ID. The control must belong to this form. Selects include index and checkboxes include checked. Request bounds or colors with true. Stale IDs return null. Typed text is omitted."),
            ("editor.errors()", "Read published errors in row order as {id, code} pairs. Codes are required, malformed and duplicate. Unavailable fields are omitted. This call does not run validation."),
            ("editor.destroy()", "Clear the fields and remove the form."),
        ],
        "agents": "Read phase and count from the form’s data-gpui-state. Identify rows by ID and rediscover them after reset. Use Add and Remove to preserve numbering. A control assigned to another form returns null on inspection. Use errors() to find affected controls by ID. An empty list alone cannot confirm a successful preview. Dispatch input for each address changed in code. A silent edit can leave feedback stale until Preview checks every field. Keep all fields in order and enabled. A blocked field prevents the whole preview. Changing a role keeps existing address errors. Never log email addresses.",
    },
    "settings": {
        "title": "Workspace settings",
        "category": "Forms",
        "description": "Edit a workspace name, appearance and notifications. Save locally or discard the draft.",
        "code": """import { mountSettings } from './src/settings.js';

const host = document.querySelector('#preview');
const pane = mountSettings(host, {
  value: {
    name: 'Orbit Studio',
    appearance: 'system',
    notifications: true
  },
  onSave({ appearance }) {
    const dark = matchMedia('(prefers-color-scheme: dark)').matches;
    const system = dark ? 'dark' : 'light';
    host.dataset.mode = appearance === 'system' ? system : appearance;
  }
});
const field = pane.root.querySelector('[data-gpui-part="name"]');
const state = pane.inspect(field.dataset.gpuiId);
function nameError() {
  return pane.errors().find(issue => issue.id === field.dataset.gpuiId)?.code;
}""",
        "api": [
            ("value", "Set a nonblank name up to 80 characters, system, light or dark appearance and a notifications boolean."),
            ("onSave(next, { signal })", "Return false or reject to keep the exact draft. Accept to save the trimmed name. The host applies preferences."),
            ("pane.errors()", "Read published workspace name errors in fresh {id, code} pairs. Codes are required and too-long. Save failures are reported by phase, never as field messages."),
            ("pane.inspect(id, options)", "Read phase, invalid, disabled and focus by control ID. The control must belong to this form. Selects include index and checkboxes include checked. Request bounds or colors with true. Stale IDs return null. Typed text is omitted."),
            ("pane.destroy()", "Abort the save signal and remove the form."),
        ],
        "agents": "Read phase and dirty from the form’s data-gpui-state. Wait for saving to finish before retrying and keep the workspace name private.",
    },
    "app-shell": {
        "title": "Application shell",
        "category": "Layout",
        "description": "Switch workspace views from a sidebar that folds into a menu below 600 pixels.",
        "code": """import { mountAppShell } from './src/app-shell.js';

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
render('overview');""",
        "api": [
            ("items", "Give each destination a unique public key and label. Set active to an enabled key or start at the first enabled item."),
            ("onChange(key)", "Update shell.main when the selection changes. Render the initial view separately."),
            ("shell.select(key)", "Select a destination. Missing or disabled keys return false."),
            ("shell.destroy()", "Destroy child components first, then remove the shell."),
        ],
        "agents": "Check active, compact and expanded on the root’s data-gpui-state. Open the menu before targeting hidden destinations. Bind controls in shell.main separately.",
    },
    "account": {
        "title": "Sign-in and recovery",
        "category": "Forms",
        "description": "Submit empty fields to see errors. Correct the email, then change it again while the password is missing. Use sample details only.",
        "code": """import { mountAccount } from './src/account.js';

const account = mountAccount(document.querySelector('#preview'), {
  mode: 'login'
});
const submit = account.root.querySelector('[data-gpui-part="submit"]');
const state = account.inspect(submit.dataset.gpuiId);
function firstError() {
  const [issue] = account.errors();
  return issue && account.inspect(issue.id);
}""",
        "api": [
            ("mode", "Start in login or forgot-password mode. Without callbacks, both forms only validate locally."),
            ("onSignIn / onRecover", "Handlers receive (data, {signal}). Forward the signal to your request to cancel pending work on mode change or destroy. Reject on failure. The host manages sessions."),
            ("account.errors()", "While any error remains, editing rechecks that field even after a correction. Find published invalid fields in the current view. Each result has id and code (required or malformed). Hidden controls and callback failures are omitted. Check phase separately."),
            ("account.inspect(id, options)", "Read phase, invalid, disabled and focused. Only the reveal button includes pressed. Request bounds or colors with true. Inactive IDs return null. Returning to a mode reuses its IDs for new controls."),
            ("account.setMode(mode)", "Switch forms and ignore late results from the prior view."),
            ("account.destroy()", "Clear input values and remove the layout."),
        ],
        "agents": "Use sample data only. Check busy and status on the current form and invalid on each field. Rediscover controls after switching modes. Never record credentials.",
    },
    "split-layout": {
        "title": "Split layout",
        "category": "Layout",
        "description": "Drag sideways to resize or use the arrow keys. Swipe vertically to scroll. Double-click to reset. On narrow screens the panels stack automatically.",
        "code": """import { mountSplitLayout, createButton } from './src/shell.js';

const layout = mountSplitLayout(document.querySelector('#preview'), {
  resizable: true,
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
layout.main.append(panel);""",
        "api": [
            ("title / description", "Set the heading and supporting text. Pass an empty description to omit it."),
            ("resizable", "Set true to enable the divider in hosts with at least 42rem of content width. The default layout stays fixed."),
            ("layout.setRatio(percent)", "Set the first panel width as a percentage. Values round to whole numbers between 30 and 60. Returns false when unavailable."),
            ("layout.reset()", "Restore the original 44 percent width. Narrow hosts remember the last setting while stacked."),
            ("layout.inspect(id, options)", "Read the ratio and focus state. Request bounds or colors with true. A hidden divider returns null."),
            ("layout.main", "Append content to the panel opposite layout.aside."),
            ("createButton(options)", "Set a label and choose a primary, secondary, quiet or danger variant."),
            ("layout.destroy()", "Remove the layout after tearing down any nested components."),
        ],
        "agents": "Find the separator by its resize action. Read aria-valuenow or inspect its ID. Use Left or Right to move one point, Shift for five, Home for 30 and End for 60. Arrow direction follows the screen in right-to-left layouts.",
    },
    "rating": {
        "title": "Star rating",
        "category": "Forms",
        "description": "Choose a star to see how your rating changes the average. Use the arrow keys to adjust your score. The other 24 ratings are sample data.",
        "code": """import { mountRating } from './src/rating.js';

const form = document.createElement('form');
form.className = 'gk-review';
form.setAttribute('aria-label', 'Sample review');
document.querySelector('#preview').append(form);
const rating = mountRating(form, {
  label: 'Your rating', value: 4, scope: 'review', onChange: render
});

const summary = document.createElement('div');
summary.className = 'gk-review-summary';
const average = document.createElement('output');
Object.assign(average.dataset, {
  gpuiId: 'review-average', gpuiPart: 'average', gpuiComponent: 'status'
});
const bars = document.createElement('div');
bars.className = 'gk-review-bars';
summary.append(average, bars);
rating.root.prepend(summary);
const samples = [1, 1, 2, 5, 15];
const rows = samples.map((_, i) => {
  const row = document.createElement('div');
  const meter = document.createElement('meter');
  meter.max = 25;
  meter.setAttribute('aria-label', (i + 1) + (i ? ' stars' : ' star'));
  const count = document.createElement('span');
  row.append(String(i + 1), meter, count);
  bars.prepend(row);
  return { meter, count };
});
function render({ value }) {
  let sum = 0;
  rows.forEach(({ meter, count }, i) => {
    const n = samples[i] + Number(value === i + 1);
    meter.value = n;
    count.textContent = String(n);
    sum += (i + 1) * n;
  });
  const score = sum / 25;
  average.value = score.toFixed(2);
  average.setAttribute('aria-label', 'Average out of 5 from 25 ratings');
  average.dataset.gpuiState = JSON.stringify({ score, total: 25 });
}
const reset = document.createElement('button');
reset.type = 'reset';
reset.textContent = 'Reset';
reset.className = 'gk-control';
Object.assign(reset.dataset, {
  gpuiId: 'review-reset', gpuiPart: 'reset', gpuiComponent: 'button',
  gpuiAction: 'reset', gpuiActions: '["reset"]', gpuiState: '{"disabled":false}'
});
rating.root.append(reset);
const refresh = () => render(JSON.parse(rating.root.dataset.gpuiState));
form.addEventListener('reset', () => setTimeout(refresh, 0));
refresh();""",
        "api": [
            ("label, scope", "Give the radio group a visible name and a distinct stable scope."),
            ("value", "Set an initial whole number from 1 to 5. The default is 4."),
            ("onChange", "Receive the new value once per selection change. A form reset returns to the initial score without calling onChange."),
            ("rating.inspect(id, options)", "Read a choice’s score, checked state, focus and availability. Set bounds or colors to true for input geometry or computed colors."),
            ("rating.select(id)", "Select a live choice by ID. Returns false for disabled, hidden or stale choices."),
            ("rating.destroy()", "Remove the rating and release its listeners."),
        ],
        "agents": "Find radios with the select action inside the mounted group. Use each radio’s data-gpui-id for inspect and select. The score is one-based. The group index starts at zero.",
    },
    "range-slider": {
        "title": "Range slider",
        "category": "Forms",
        "description": "Filter sample stays by nightly price. Drag either handle or focus it and use the arrow keys. Each bar counts stays at one price.",
        "code": """import { mountRangeSlider } from './src/range-slider.js';

const counts = [1,2,3,5,4,7,9,11,8,13,12,9,11,14,12,9,8,6,7,5,4,6,3,4,3,2,1,3,2,1,1];
const form = document.createElement('form');
form.className = 'gk-price-filter';
form.setAttribute('aria-label', 'Filter sample stays');
document.querySelector('#preview').append(form);
const price = mountRangeSlider(form, {
  scope: 'nightly', label: 'Price per night',
  min: 50, max: 350, lower: 100, upper: 240,
  onChange: render
});

const card = price.root;
const track = card.querySelector('[data-gpui-part="track"]');
const chart = document.createElement('div');
chart.className = 'gk-price-chart';
chart.setAttribute('aria-hidden', 'true');
track.before(chart);
const bars = counts.map(count => {
  const bar = document.createElement('span');
  bar.style.height = (100 * count / Math.max(...counts)) + '%';
  chart.append(bar);
  return bar;
});
const footer = document.createElement('div');
footer.className = 'gk-row gk-between gk-gap-2';
const matches = document.createElement('output');
Object.assign(matches.dataset, {
  gpuiId: 'nightly-matches', gpuiPart: 'matches', gpuiComponent: 'status'
});
const reset = document.createElement('button');
reset.type = 'reset';
reset.className = 'gk-control';
reset.textContent = 'Reset';
Object.assign(reset.dataset, {
  gpuiId: 'nightly-reset', gpuiPart: 'reset', gpuiComponent: 'button',
  gpuiAction: 'reset', gpuiActions: '["reset"]', gpuiState: '{"disabled":false}'
});
footer.append(matches, reset);
card.append(footer);

function render({ lower, upper }) {
  let total = 0;
  bars.forEach((bar, i) => {
    const rate = 50 + i * 10;
    const included = rate >= lower && rate <= upper;
    bar.classList.toggle('included', included);
    if (included) total += counts[i];
  });
  for (const input of track.querySelectorAll('input')) {
    input.setAttribute('aria-valuetext', '$' + input.value + ' per night');
  }
  matches.value = total === 0 ? 'No stays in range' :
    total + (total === 1 ? ' stay' : ' stays') + ' in range';
  matches.dataset.gpuiState = JSON.stringify({ total });
}
const refresh = () => render(JSON.parse(card.dataset.gpuiState));
form.addEventListener('reset', () => setTimeout(refresh, 0));
refresh();""",
        "api": [
            ("min, max", "Inclusive integer limits. The minimum must be smaller than the maximum."),
            ("lower, upper", "Initial values, in order and within the limits. Equal values are allowed."),
            ("label, scope", "Provide a visible title and a unique stable scope for each mounted slider."),
            ("onChange", "Receives min, max, lower and upper when the interval changes. Native form reset restores defaults without calling this function."),
            ("price.inspect(id, options)", "Read one handle’s value, effective limits, focus and disabled state. Set bounds or colors to true for the input’s geometry or computed colors."),
            ("price.setValue(id, value)", "Set a whole number within the effective limits. Returns false for unavailable handles or invalid values."),
            ("price.destroy()", "Remove the card and release listeners."),
        ],
        "agents": "Find the Minimum and Maximum inputs by their lower and upper data-gpui-key attributes. Pass the corresponding data-gpui-id to inspect or setValue. Read total on nightly-matches after each change.",
    },
    "otp-input": {
        "title": "One-time code",
        "category": "Forms",
        "description": "Enter six sample digits and press Enter to check the format. This offline example never sends or verifies a code.",
        "code": """import { mountOtpInput } from './src/otp-input.js';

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
form.addEventListener('input', () => showResult(false));""",
        "api": [
            ("label", "Use a nonempty visible label. The default is Verification code."),
            ("required", "Set true to reject an empty field. A nonempty code always needs six digits."),
            ("code.validate()", "Check the format and focus an invalid field. Returns a boolean. Verify the code separately in your application."),
            ("code.errors()", "Read the published field ID and error code. The two reasons are required and malformed."),
            ("code.inspect(id, options)", "Read live focus, availability and completion. Request bounds or colors with true. No digits are returned."),
            ("code.reset()", "Clear the value and validation state. The field also follows its enclosing form’s reset."),
            ("code.destroy()", "Clear the input, release listeners and remove the component."),
        ],
        "agents": "Use sample data only. Identify the input by its set action. Read complete and invalid through inspect. The Clear button has action reset. Never log the field value or include it in a snapshot.",
    },
    "combobox": {
        "title": "Searchable combobox",
        "category": "Forms",
        "description": "Find a destination by typing, then use the arrow keys and Enter to choose a city.",
        "code": """import { mountCombobox } from './src/combobox.js';

const picker = mountCombobox(document.querySelector('#preview'), {
  label: 'Destination',
  hint: 'Choose one city for your next trip.',
  placeholder: 'Search cities',
  required: true,
  value: 'lis',
  options: [
    { key: 'ams', label: 'Amsterdam', detail: 'Netherlands' },
    { key: 'cph', label: 'Copenhagen', detail: 'Denmark' },
    { key: 'lis', label: 'Lisbon', detail: 'Portugal' },
    { key: 'lon', label: 'London', detail: 'United Kingdom' },
    { key: 'mad', label: 'Madrid', detail: 'Spain', disabled: true },
    { key: 'mil', label: 'Milan', detail: 'Italy' },
    { key: 'par', label: 'Paris', detail: 'France' },
    { key: 'opo', label: 'Porto', detail: 'Portugal' },
    { key: 'vie', label: 'Vienna', detail: 'Austria' }
  ]
});""",
        "api": [
            ("options", "Supply a list of choices with unique, stable keys and visible labels. Labels can repeat. Add detail to distinguish choices or set disabled to prevent selection."),
            ("label / hint / placeholder", "Give the field a visible name, add instructions and suggest what to type when the field is empty."),
            ("value / picker.value", "Pass a key for the initial selection. Read picker.value for the committed key or null. Editing the field clears the selection until you choose another option."),
            ("onChange(key)", "Receive the selected key or null when the selection is cleared."),
            ("required", "Mount inside your own form to require a choice on submission. Read picker.value in your submit handler."),
            ("picker.errors()", "Read published errors as {id, code} pairs. A missing required choice has code required."),
            ("picker.inspect(id, options)", "Read control state by live ID. Request bounds or colors with true. Unavailable controls return null."),
            ("picker.reset()", "Restore the initial selection and dismiss the list. The owning form can also reset the field."),
            ("picker.destroy()", "Remove the picker and release its event listeners."),
        ],
        "agents": "Focus the input and dispatch input after editing it in code. Use Arrow Down and Arrow Up to move through matches, including those outside the current view. Follow aria-activedescendant while the list is open. Enter selects the active choice and Escape closes the list. Rediscover visible options after filtering. Keep search text and labels out of logs.",
    },
    "date-range-picker": {
        "title": "Date range picker",
        "category": "Forms",
        "description": "Select an inclusive range by keyboard or pointer, or choose a full month in one step.",
        "code": """import { mountDateRangePicker } from './src/period.js';

const picker = mountDateRangePicker(document.querySelector('#preview'), {
  month: '2026-06',
  value: { start: '2026-06-08', end: '2026-06-12' }
});""",
        "api": [
            ("month", "Open a month in YYYY-MM format. Supported years run from 1000 through 9999."),
            ("value", "Provide an ordered pair of YYYY-MM-DD strings. Read picker.value for the current dates. Unselected endpoints are null."),
            ("onChange({ start, end })", "Receive the updated dates after each selection or clear."),
            ("picker.inspect(id, options)", "Read a live button by data-gpui-id. Returns action, disabled, focused and phase. Day buttons include pressed. Pass {bounds:true, colors:true} to measure the control. Off-month IDs return null."),
            ("picker.reset()", "Clear both dates. Call picker.destroy() to unmount."),
        ],
        "agents": "Find a day by data-date. Resolve its button again after a month change, even when the date ID is reused. Check aria-pressed and the root phase after selection. Arrow keys move by day or week. Page Up and Page Down keep the focused day number when possible. January 31 moves to February 28 or 29. Paging leaves the selection unchanged.",
    },
}
