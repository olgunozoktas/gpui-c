# GPUI-C UI Kit · Alpha

[Component documentation](https://olgunozoktas.github.io/gpui-c/ui/) · [Interactive gallery](https://olgunozoktas.github.io/gpui-c/ui-kit/#example-login) · [Source updates](https://github.com/olgunozoktas/gpui-c/tree/main/ui-kit)

The standalone repository also includes a portable docs/ site with previews,
usage and runnable downloads. Serve it locally from that repository with
`python3 -m http.server 8000 --bind 127.0.0.1 --directory docs`.

## Take only the files you need

Clone the standalone UI Kit repository and pin a reviewed commit. Run
`sha256sum -c SHA256SUMS` in that checkout. Compare against a trusted commit
before accepting updates. A checksum alone cannot authenticate the publisher.
Use the groups in registry.json to copy the selected files together, keeping
the LICENSE. No package manager, build step or network loader is required.

```sh
git clone https://github.com/olgunozoktas/gpui-c-ui.git
cd gpui-c-ui
sha256sum -c SHA256SUMS
```

## Discover agent capabilities

Read [registry.json](https://olgunozoktas.github.io/gpui-c/ui/src/registry.json)
or use the copy in the full source archive. Every component docs page
links to it with `rel="describedby"`. Read the file as data. Check it
against a trusted release manifest before using the listed local modules.
No example code or dynamic import is required to discover capabilities.

```js
const {agents, groups} = JSON.parse(registryText)
if (agents?.version !== 1) throw new Error("Unsupported agent registry")
const account = agents.components.account
const codes = account.views.login.errors.email
const files = groups.account
```

Each group declares module, mount export, requiredOptions, unconditional
methods, conditionalMethods and views. For example inbox.reload requires
the source option. The view key matches data-gpui-component on a scoped
root. Account uses the current nested form. Each errors map associates a
field part with supported codes. Empty maps mean no declared field errors.
Repeated controls share parts. Use the actual data-gpui-id to distinguish
instances. Read attributes and inspectOptions from agents. Discover actions
and state from the mounted control. A method declaration does not grant
permission or imply every control can be inspected. The registry covers
the portable browser groups only and contains no live state.

## [Responsive application shell](https://olgunozoktas.github.io/gpui-c/ui-kit/#example-app-shell)

Copy the app-shell group. Load kit.css and app-shell.css in that order.
Create an empty div with class gk and use a local module.

```js
import {mountAppShell} from "./app-shell.js";
const shell = mountAppShell(document.querySelector(".gk"), {
  title: "Studio", menuLabel: "Menu",
  items: [
    {key:"overview", label:"Overview", icon:"grid"},
    {key:"projects", label:"Projects", icon:"layers"},
    {key:"archive", label:"Archive", disabled:true}
  ],
  onChange: render
});
function render(key) {
  shell.main.textContent = key === "projects" ? "Project list" : "Welcome";
}
render("overview");
```

Keys must be unique public application slugs matching `^[a-z][a-z0-9-]{0,63}$`.
Never use personal data as keys. Destinations are copied at mount.
Use page (default), grid, list, people, layers or menu icons. Set active to an
enabled key or omit it to start at the first enabled item. Invalid options
throw before mounting. The callback runs on changes only. Calling
`shell.select("projects")` returns false for missing or disabled keys or
after destruction. There is no built-in routing or network access.

Below 600 CSS pixels of shell border-box width the sidebar becomes an
inline disclosure. Escape within navigation restores the menu button.
Activating a destination focuses the heading on compact layouts and
the current button on wide ones. Buttons persist across resizes. Read
active, compact and expanded on shell.root via data-gpui-state. Discover
the live control IDs on each mount. Only use visible enabled actions.
Mount child components with their own agent bindings inside shell.main.
The shell does not inspect slot fields. Destroy child bindings before
replacing content or calling shell.destroy(). This HTML module requires
ResizeObserver and modern browsers. Native GPUI-C uses a separate renderer.

## [Workspace settings](https://olgunozoktas.github.io/gpui-c/ui-kit/#example-settings)

Copy the settings group. Load kit.css, shell.css and settings.css in order.
Mount inside a gk container outside any other form. For example, in a
module with an existing shell and a local host callback:

```js
import {mountSettings} from "./settings.js";
let preferences = {name:"Studio", appearance:"system", notifications:true};
const pane = mountSettings(shell.main, {
  value:preferences,
  onSave(next, {signal}) {
    if (!signal.aborted) preferences = next;
  }
});
// When permanently removing the view, call pane.destroy() before shell.destroy().
```

Omit both options for an in-memory preview. Appearance is system, light
or dark. Notifications is a boolean preference. The host applies these
choices. The gallery previews the selected scheme in the studio at save
time. It sends no email and reload clears changes.

Use a single-line name of 1 to 80 UTF-16 code units with nonblank content.
Saving trims outer whitespace. Return false, throw or reject to keep the
exact draft for retry. Other fulfilled results commit the submitted
snapshot. The callback receives a copy and a signal aborted on destroy.
Handle cancellation in the host for any external work. Pending forms
disable edits and duplicate submits. Discard restores the last accepted
snapshot. Hide the pane when changing views to retain unsaved drafts.

Inspect pane.root.dataset.gpuiState for phase and dirty. Each owned
control has a per-mount ID and actions. Phases are clean, dirty, invalid,
saving, rejected and saved. Metadata excludes typed names and callback
errors. This does not restrict scripts that can read the input itself.

## [Team invitations](https://olgunozoktas.github.io/gpui-c/ui-kit/#example-invitations)

Copy the invitations group. Load kit.css, shell.css and invitations.css in
order. Mount in a gk container outside other forms. In a local module:

```js
import {mountInvitations} from "./invitations.js";
const editor = mountInvitations(document.querySelector(".gk"));
// Hide the containing view to preserve a draft.
// Call editor.destroy() before permanently removing the view.
```

This editor previews a **count**. It has no delivery, storage or network
API. Viewer and Editor choices do not grant permissions. Each recipient
requires a single address using the browser email input syntax. This
does not check whether a mailbox exists. The preview compares trimmed,
lowercased strings including the local part and flags later occurrences.
It intentionally treats case variants as duplicates. Plus aliases and
different dot spellings stay distinct. The first error receives focus.

The initial row cannot be removed until another is added. Add focuses
the new address. Remove focuses the next address or the previous one at
the end. Reset starts a fresh row. Editing revokes a successful preview.
There is no fixed row cap. This is an interactive form with one DOM row
per recipient, not a virtualized bulk importer.

Read phase (editing, invalid or preview) and count from the form's
data-gpui-state. Query email, role, remove, add, preview and reset parts
on the live form. IDs are stable while a row survives. A row number is
only a display label. Use enabled controls on a visible form, dispatch
input or change for each programmatic edit, and rediscover IDs after reset
or remount. Controls expose filled state and selection index. Never log
addresses. Scripts with DOM access can still read input values.

During invalid feedback the editor keeps normalized valid addresses in
private memory for duplicate checks. An edit can promote the next matching
row or mark a later row as a duplicate. Silent assignments can leave live
feedback stale until Preview, which checks every field. Adding or removing
rows while invalid rebuilds the index. Clearing the final error, resetting
or destroying the editor releases it. No address is used as a control ID.

Preview checks the form owner and exact order of the original controls.
A missing, moved, disabled or hidden field blocks the entire preview.
Unchanged invalid retries reuse duplicate groups after rereading the
fields. A different normalized address or a change between blank and
malformed input rebuilds the groups using the verified prefix, then
checks the remaining fields. The first error receives focus.

Call `editor.errors()` for a fresh array of `{id, code}` objects in row
order. The ID belongs to the email control. Reasons are `required`,
`malformed` and `duplicate`. The call reads published feedback without
running validation or returning text. It walks the rows and checks each
error with inspect, so prefer inspect for a known control. Hidden, stale
and modal-blocked controls are omitted. Disabled controls can still be
inspected. Check the form phase for preview success. An empty array can
also mean editing, unavailable controls or a destroyed editor.

## Reading form errors

For a known live input, read `field.getAttribute(agents.attributes.error)`
with the published registry. The attribute is `data-gpui-error`. It holds
one of the codes declared for the current view and field part, never a
message or typed value. The field loses the attribute when the error
clears. Its absence alone does not indicate success. A hidden field can
still have an error. Recheck control availability before acting.

Use `errors()` on the handle returned by mountAccount, mountSettings,
mountInvitations, mountTasks or mountCombobox. Each call returns fresh `{id, code}` pairs in field
order. Pass the ID to the same handle’s inspect method. The codes describe
published field validation. The query does not read current input values,
run validation, change focus or include server responses.

| View | Field | Codes |
| --- | --- | --- |
| Settings | Workspace name | required, too-long |
| Login and recovery | Email | required, malformed |
| Login | Password | required |
| Invitations | Email | required, malformed, duplicate |
| Tasks | Title | required, too-long |
| Combobox | Input | required |

An empty list can mean no validation has run, fields are hidden, the
view was replaced, or an operation failed without field errors. Check
phase for operation outcomes. An assignment without an input event can
leave published feedback unchanged. Read again after submission or reset.

## Login and password recovery

Copy kit.css, agent.js, shell.css, shell.js, account.css and account.js.
Serve the following HTML and app.js alongside them over HTTP.

```html
<link rel="stylesheet" href="./kit.css">
<link rel="stylesheet" href="./shell.css">
<link rel="stylesheet" href="./account.css">
<main class="gk"></main>
<script type="module" src="./app.js"></script>
```

```js
import { mountAccount } from "./account.js"
const app = mountAccount(document.querySelector("main"))
const submit = app.root.querySelector('[data-gpui-part="submit"]')
const state = app.inspect(submit.dataset.gpuiId)
// app.setMode("forgot-password")
// app.destroy() before removing the host
```

Inspect only controls in the active view. The phase is idle, invalid,
pending, error or success. The reveal button reports pressed. No field
value, length, filled flag or callback message is returned. IDs identify
slots within the mount. Switching back to login reuses its IDs with fresh
controls. Rediscover the current elements after every mode change.

After an invalid submission, every input event rechecks the edited field
while any error remains. A corrected field can become invalid again.
When the last issue clears, editing is quiet until the next submission.
On validation and keyboard focus the form scrolls the invalid field group
into view using nearest alignment. Allow space for its label and alert,
and set scroll-padding on containers with sticky headers.

The account form follows the root font size with a 16px floor for
input text and a 44px minimum input height. Let fields and messages
grow vertically. If your host pins navigation above the form, check
reverse Tab and invalid-field focus at large text sizes. The gallery
lets its header scroll away on short screens.

Default forms demonstrate validation locally. Only use sample values.
For real authentication supply async onSignIn({email,password}, {signal})
and onRecover({email}, {signal}) in the options. Existing handlers may
ignore the second argument. Each attempt receives a fresh AbortSignal.
Forward it to your host request to stop pending work on mode change or
destroy. The form ignores late results. Cancellation cannot undo an
operation already accepted by a server. The host owns the secure backend
and sessions. Resolve only on success and reject on failure.
During a deferred callback, the form takes focus if disabling a focused
control left focus on the document. Tab can still reach recovery or back.
Settlement restores the prior control only if focus stayed on the form.
Input events publish filled state immediately. Correcting one error
updates that field even if another error keeps the form invalid.

Submission masks a revealed password before validation. While a sign-in
is pending, the reveal button is disabled. Rejection retains the value
masked for retry. Success and teardown clear inputs. The reveal button's
data-gpui-state reports pressed and disabled synchronously. Read these
flags before activating it and rediscover controls after switching modes.
A native reset clears validation and masks the field in a later task.
A newer submission takes precedence. During a pending request, the
account form cancels resets to preserve the draft for retry.
Masking is a display feature. Scripts with DOM access can read the value.
Errors are generic. Agent state
includes invalid, filled and busy flags and never copies the input values.

For a custom page, use mountSplitLayout(host,{title,description}) from shell.js.
Append controls to its main, e.g. createButton({label:"Save",variant:"primary"}).
Available variants are primary, secondary, quiet and danger. Set both disabled
and aria-busy while waiting. Destroy nested mounts before the layout.

## Date range

Use kit.css, agent.js, period.css and period.js in a .gk host.
mountDateRangePicker(host,{month:"2024-02",onChange}) accepts an optional
ordered value pair {start,end} of YYYY-MM-DD strings (years 1000–9999).
Read the current pair via .value. Missing endpoints are null. Dates are
inclusive and ordered even if the second date precedes the first.
Arrow keys move days or weeks, Home and End move within a Monday-first
week. PageUp and PageDown follow the focused day, clamped to the
target month’s last day if needed. Paging preserves selection. Enter selects. Call reset() to
clear the range and destroy() to unmount.

Read a button’s `data-gpui-id`, then call `picker.inspect(id)`. The
snapshot includes action, disabled, focused and phase (start, end or
complete). Days also expose pressed for inclusive selection. Pass
`{bounds:true, colors:true}` for geometry and computed colors. Off-month,
hidden, inert and detached controls return null. Returning to a month
reuses its day IDs within this mount. Resolve the new node before acting.
Use the visible day’s data-date for calendar lookup. Never carry IDs
across mounts.

## Optional WASM panel

Serve the verified GPUI-C web package at /wasm/ and include kit.css.

```js
import { loadGpuiWasmModule } from "/wasm/gpui-c.js"
import { mountPanel } from "./kit.js"

const runtime = await loadGpuiWasmModule({baseDir: "/wasm"})
const panel = mountPanel(document.querySelector("main"), runtime, 103)
panel.setTheme(false) // Use light mode now and on the next Reset.
panel.instance.setPropF32(5, 72)
console.log(panel.instance.describe())
// Call panel.destroy() when leaving the page.
```

Use gk as the token scope, gk-stack, gk-row or gk-grid for layout,
gk-gap-2 or gk-gap-4 for spacing, and gk-panel, gk-rounded and gk-p-5
for surfaces. Set data-mode to light or dark. Override --gk-unit,
--gk-radius and --gk-accent for host controls. Canvas pixels use C themes.

The panel reads the component schema from the runtime. For automation,
scope selectors to one panel, read data-gpui-state on its canvas and
use the labeled inputs with data-gpui-key or buttons with data-gpui-action.
The Canvas controls disclosure mirrors C roles and IDs. Use the IDs as
decimal strings to preserve all 64 bits. Wait for a new frame before
checking the result. The state is a public subset of properties.

### Browser modules

The included fields, navigation, overlays, workspace, documents and media
modules mount local examples inside a dedicated host under .gk. Import
mountFields, mountNavigation, mountOverlays, mountWorkspace, mountDocuments
or mountMedia from the corresponding JS file. Load kit.css, layout.css
and the CSS matching the module where present. No package installation
scripts, remote modules or runtime dependencies are required.

Each mount attaches the agent contract to the actual controls. Read the
control's own data-gpui-component, data-gpui-part, data-gpui-id,
data-gpui-action and data-gpui-state. Use native events for inputs.
For repeated controls the generated IDs are scoped to the mount and the
creation order. Supply a persistent data-gpui-id for reordered data.
Do not store credentials, arbitrary text or file paths in metadata.
For custom markup call connectControls(host) from agent.js and destroy
the binding on unmount. Call refresh() after programmatic changes that
do not emit DOM events. The module never sends telemetry.

Native HTML resets publish current input, textarea and select state in
a timer task after the default action. Wait for the expected state or
a subsequent timer task before reading it. A microtask can run too soon.
Canceled resets leave publication to the controller. Detached controls
and disposed bindings are skipped. Bind within the same document or
shadow root as the form, and rebind if moving across roots. For immediate
reads after a programmatic reset, call refresh() on your own binding
after form.reset() returns. Account-specific feedback settles separately.

### Reusable browser components

Use a dedicated host inside a themed `.gk` container. Load `kit.css` and
the stylesheet matching the module. The following mounts create HTML
controls and require no WASM runtime.

| Module | Mount | Configuration |
|---|---|---|
| choices.js | mountTagInput | label, initial value array, onChange |
| choices.js | mountMultiSelect | label, options, selected value array, onChange |
| range-slider.js | mountRangeSlider | min, max, lower, upper, scope, onChange |
| rating.js | mountRating | value from 1 to 5, scope, onChange |
| steps.js | mountSegmentedControl | title, labels, index, onChange |
| steps.js | mountStepper | title, steps, index, onChange |

Full installs still expose both mounts and mountScales through scales.js.
Keep both entry modules and scale-base.js next to that compatibility file.

The rating and range controls set `autocomplete="off"` on each input so a
fresh document uses the supplied initial values. Otherwise history navigation
can change native values without notifying the app. A restored live document
can retain edits. To carry edits across new mounts, store them in app state
and pass them back when mounting. Theme preferences are independent.

```js
import { mountRangeSlider } from "./range-slider.js"
const price = mountRangeSlider(host, {
  scope: "price", min: 10, max: 500, lower: 50, upper: 180,
  onChange: ({lower, upper}) => filterProducts(lower, upper)
})
// Call price.destroy() before replacing the host.
```

Read `JSON.parse(price.root.dataset.gpuiState)` for the public interval.
Find each thumb by its own `data-gpui-key`, use native keyboard or input
events and read the root again. Individual mounts return a root and a
destroy function. Callbacks receive current values for choices, a state
object for scales or a zero-based index for steps. Scope agent queries
to the mounted root. Keep user text out of automation logs.

For a range slider, tap to set the nearest handle. Horizontal touch
motion of at least 8 CSS pixels starts a drag. A vertical pan leaves
both values unchanged. Drag away from overlapping handles to separate
them. Keyboard edits take over from pointer input. Disabling a handle
blocks updates to it. Repeating an accepted value emits no onChange.
When mounted in a form, a native reset restores the configured values
without notifying onChange. Read the refreshed metadata in the next
task. A canceled reset leaves the range intact.

## Default theme and overrides

The 21 color, radius and typography values in each mode come from the
GPUI-C theme constructors. Use `.gk` on a container for light mode, or add
`data-mode="dark"` on that same container. No JavaScript is needed to
resolve theme values. Example overrides loaded after kit.css:

```css
.gk.brand, .gk.brand[data-mode=dark] {
  --gk-accent-primary: #5341be;
  --gk-accent-primary-fg: #ffffff;
  --gk-radius-md: 8px;
}
```

Use --gk-accent-primary with --gk-accent-primary-fg for solid primary
buttons. The short --gk-accent alias is for emphasis and is deliberately
lighter on dark surfaces. To customize solid buttons, set the pair above
instead of relying on the old accent shorthand. Set --gk-radius-md for
buttons and account inputs. Set --gk-radius for outer panels. The default
panel radius is now 12px. Keep input text at least 16px to limit mobile zoom.
Theme equality does not imply identical system fonts, browser styling,
touch handling, native widget layouts or pixel rendering on every device.

## [Project browser](https://olgunozoktas.github.io/gpui-c/ui-kit/#example-projects)

Copy the projects group. Load kit.css and projects.css, and give an empty
host the class gk. This is a local HTML module with no WASM requirement.

```js
import {mountProjects} from "./projects.js";
const browser = mountProjects(document.querySelector("#portfolio"), {
  id:"team-a",
  projects:[
    {key:"p1", name:"Atlas", status:"active", pinned:true},
    {key:"p2", name:"Orbit", status:"paused"}
  ],
  onOpen(key) { document.querySelector("#selection").textContent = key; }
});
// Read current public state. Optional bounds are viewport CSS pixels.
const pin = browser.inspect("team-a:pin:p1", {bounds:true});
// Call browser.destroy() before removing the host.
```

Account, settings, invitations, the project browser, task board and inbox share `inspect(fullId, options)`.
Use the actual data-gpui-id. Each call returns a fresh object with id,
action, disabled and focused. Toggle buttons include pressed. Selects
include their zero-based index. Pass `{bounds:true, colors:true}` for
viewport x, y, width, height and computed color and backgroundColor.
The default skips both reads. Names, titles and draft values are omitted.
Hidden, expired and off-page targets return null. Reacquire controls
after editing, filtering, paging or undo. A snapshot grants no authority.
Applications still own access control and custom modal policy.

For account, settings and invitation controls, inspect checks the native
form owner. An input, select or button redirected to another or missing
form returns null until its original association is restored. The status
span in settings remains readable. Inspection does not prevent the host
from changing form behavior. Use the component buttons to add, remove
and reset recipients. Direct DOM reordering is unsupported.

Settings and invitations report the current form phase and each control’s
published invalid flag. Read checked for the weekly digest checkbox.
An invalid form can have valid controls. Read the field after validation
to distinguish them. Invitation row IDs survive renumbering. Discard
removed IDs and rediscover fields on reset. No email, name, option text
or save error is returned. Host scripts can still read the DOM.

Provide a separate #selection output for this example. Supply a unique
public id per instance (default projects) and unique public project keys.
Both match `^[a-z][a-z0-9-]{0,47}$`. Use opaque keys, never private data.
Pass a nonblank name, active / paused / complete status and an optional
boolean pinned flag. Names are public text and accessible labels. Supply
an onOpen callback and validate access in the host. Recent uses input order.
Name uses the browser locale. Pins lead both orders. Search matches a
trimmed, lowercased substring. Reset clears search and status only.
Pins, view and filters live until destroy or remount. Input data is copied.
By default all cards stay mounted when filtered.

Agents can use data-gpui-id (for example team-a:pin:p1, team-a:open:p1,
team-a:search, team-a:status, team-a:sort, team-a:grid, team-a:list and
team-a:reset), data-gpui-action and data-gpui-state. Inspect data-status
on the parent list item. Respect visibility, modal boundaries and disabled
state before native click, input or change. Never log query text.

### Optional paging

Pass `pageSize:12` alongside `projects` to mount at most twelve cards.
Use a positive safe integer. The gallery shows six cards per page.
Filtering and sorting span all records and return to the first page.
Previous and Next focus the first project. A pin or unpin follows the
same button to its new page. Pins remain ahead of other results.
Only displayed cards have actionable elements. On return, look up the
control by stable ID again. Never cache detached element references.

Read `data-page` and `data-pages` on the root or navigation buttons.
They are one-based with 0 / 0 for no results. The buttons have IDs
`team-a:previous` and `team-a:next` in the example above. Check their
disabled state before clicking. Page navigation replaces off-page DOM
while retaining the local record array. Search and sort still process
the dataset in memory. This API does not fetch records from a server.

### Jump to a project page

In paged mode, enter a one-based page number and press Enter or Go.
Use ASCII digits. Escape restores the current page. Invalid input stays
in the field with a linked range error. Editing clears the error.
Previous and Next also appear below the cards when multiple pages exist.
A successful jump focuses the first project's Open button. Filtering,
sorting and pinning replace any draft with the new page position.

The field is a text input with a numeric keyboard hint. The example's
agent IDs are `team-a:page` (set), `team-a:jump` (jump),
`team-a:previous-end` and `team-a:next-end`. Use native input and click
events and check the resulting data-page, data-pages and aria-invalid.
Only committed page numbers appear in metadata. Never export the draft.
The new controls use a fixed number of elements for any result count.

When mounted inside a form, a native reset reconciles the list on the
next task after the default action. It uses the current search, status
and sort, returns to page one and preserves pins and grid/list choice.
A cancelled reset leaves the current view alone. Call destroy before
moving a component between forms, then mount it inside the new owner.

## [Task board](https://olgunozoktas.github.io/gpui-c/ui-kit/#example-tasks)

Copy the tasks group and load kit.css and tasks.css. Mount inside an
empty element with class gk. This local HTML module requires no WASM.

```js
import {mountTasks} from "./tasks.js";
const board = mountTasks(document.querySelector("#sprint"), {
  id:"sprint",
  tasks:[
    {key:"t1", title:"Review keyboard order", status:"todo"},
    {key:"t2", title:"Check contrast", status:"doing"},
    {key:"t3", title:"Publish tokens", status:"done"}
  ]
});
const laneIndex = board.inspect("sprint:move:t1")?.index;
// Call board.destroy() before removing the host.
```

Pass unique public board IDs and task keys matching `^[a-z][a-z0-9-]{0,47}$`.
The defaults are id tasks and an empty list. Each title is a single line
with 1–120 UTF-16 units after trimming. Initial records are copied.
Edits are local to the mount. No storage, submissions or network sync.
Committed titles are visible plain text. Never put secrets in task data.
Use a unique ID per mounted board. A valid remount replaces the previous
instance and clears its draft.

After a rejected Save, `board.errors()` returns a fresh array with
`{id:"sprint:set", code:"required"}` for a blank title or `too-long`
above 120 UTF-16 units after trimming. The title input publishes
`data-gpui-part="title"` and `board.inspect("sprint:set").invalid`. While invalid, the field also exposes
its code directly in `data-gpui-error`.
Each input event updates the error until correction. Cancel and save
clear it. A silent value change does not trigger validation. Hidden or
unmounted editors return an empty list. Neither API returns the draft.

Use Add task in any column or select a title to edit. Enter saves, Escape
cancels. Other tasks are disabled while editing. Move via the native
status selector. Browsers with Element.moveBefore keep the focused selector
active across columns. Older browsers can emit blur and focus as the card
moves. Read the final lane and focus after the change event returns.
Undo restores the latest deletion to its previous column,
before its former successor when available, otherwise at the end.
Other edits and moves preserve Undo. A new deletion replaces it.
During one mount, new cards receive increasing local-N keys. They skip
all originally supplied keys, even when deleted or on another page.
Undo restores the original key. The exact slug local-01 is distinct
from local-1. A remount starts a new allocation history.

After 32 consecutive collisions during a single addition, the board can
index suffixes 1 through min(initial record count, 16777216) in a bitset.
It skips indexing when the counter has already reached that limit.
It uses one bit per indexed suffix rounded up to 32 bits, at most 2 MiB.
A deleted imported ID stays reserved. Keys beyond that range use the
live map and deletion history, so a long consecutive run outside the
index can still slow down a later addition. The cap only limits the
optimization. It does not cap task count, paging or public IDs.

Agents can inspect data-task on each card and data-column on its section.
The example's controls use IDs sprint:add:todo, sprint:edit:t1,
sprint:move:t1, sprint:delete:t1, sprint:set, sprint:save, sprint:cancel
and sprint:undo. Check data-gpui-action and data-gpui-state on each control,
including disabled and invalid flags. The native select order is todo,
doing, done. Respect hidden and inert ancestors and dispatch native events.
Resolve a restored card again by ID. Draft text stays out of metadata.

By default all cards remain mounted. Columns above 96 tasks use content-visibility
where supported. Prefer small boards, especially when editing frequently.

### Column paging

Add `pageSize:6` to the mountTasks options to display at most six cards
per column. Omit it to render all cards. Supply a positive safe integer.
The gallery uses two cards per column. Add a third to try navigation.

Columns maintain independent positions. Totals and progress include every
record. Next and Previous focus the first title on the new page. Saving a
new task or moving a task reveals it at the end of its destination. The
source page stays put unless it no longer exists. Undo reveals the restored
task even after navigation. Editing locks all pagers until save or cancel.

Read data-page and data-pages on each data-column section or its buttons.
Positions start at one. Empty columns report zero for both. For the sprint
example, use sprint:previous:todo and sprint:next:todo with the previous
and next actions. Check visibility and disabled flags before activation.
Only current cards have controls. Resolve by ID again after paging or undo.
Records remain local in memory. Paging bounds DOM size, not input size.

Use `board.reveal("t1")` with a public task key to page its column and
focus its title without editing. The result is true only when focus is
confirmed. An unknown or deleted key, active draft or unavailable board
returns false. Focus callbacks can change the page or unmount the board.
Resolve controls again with `board.inspect("sprint:move:t1")` after success.
Inspection alone never changes pages. A saved row position is checked
against the live record. Moves, deletions, undo and direct jumps
also check adjacent rows before scanning. Multiple changes can still
require a column scan. Inserting or removing a card can shift the remaining
rows even when lookup is fast. Only the target page needs rendering for a jump.

## [Notification inbox](https://olgunozoktas.github.io/gpui-c/ui/inbox.html)

Copy the inbox group and load kit.css then inbox.css inside a page with
a .gk host. Use public slugs starting with a lowercase letter, followed
by up to 47 lowercase letters, digits or hyphens. Give simultaneous inboxes
distinct IDs. Omitted IDs are generated per host. Item keys must be unique within their inbox.

```js
import {mountInbox} from "./inbox.js";
const inbox = mountInbox(document.querySelector(".gk"), {
  id: "team", pageSize: 5,
  items: [{key:"launch", title:"Release ready", kind:"update", time:"Today"}]
});
```

For long pages, pass `deferOffscreen:true` to let supported browsers skip
offscreen row layout after the first ten rows on screen. Focusing any inbox control
restores full layout so estimated heights cannot obscure keyboard focus.
The root exposes `data-gpui-layout="deferred"` when requested. All rows
remain addressable. A 6em height estimate can shift the scrollbar as
wrapped messages enter view. Measuring every row can force extra layout.
Leave the option off (default) for exact initial scroll geometry. Printing
and browsers without the required CSS use normal layout.

The component takes a local snapshot. It never fetches or persists messages.
Optional fields are detail, time, read and kind (comment, review, update).
Titles and details display as plain text. Keep sensitive data out of public
keys. Only the current page is mounted. Unread searches a compact flag array
until the page is full. Sparse matches can still require a long scan.
Returning to All resets the unread page history. Each filter starts on
page one when it has results.
Mark all read affects every page. Select a row again in All to mark it unread.
Use inbox.destroy() to unmount. Remounting on the same host replaces its inbox.

Inspect a single current button using its full public ID.

```js
const info = inbox.inspect("team:toggle:launch", {bounds:true, colors:true});
if (info && !info.disabled) console.log(info.bounds.width, info.colors.color);
```

The synchronous result is a fresh object with id, action, disabled,
focused and (for toggles and filters) pressed. Bounds are viewport CSS
pixels (x, y, width, height). Colors are computed color and backgroundColor,
before compositing. Both options default to false. Asking for geometry
can force layout. No message content or DOM references are included.

Missing, unmounted, off-page and semantically hidden controls return null.
An explicit hidden, inert or aria-hidden ancestor excludes its descendants.
A focused native modal outside the inbox blocks background controls.
This is a semantic lookup, not a pixel visibility test. CSS occlusion,
closed sibling shadow trees and application-specific modal policies need
host checks. Reacquire IDs after every page change. Inspecting does not
scroll, fetch data, perform an action or grant permission.

Read filter, total, unread, page and pages in the root data-gpui-state.
Page numbers start at one, or zero for no results. Button actions are all,
unread, mark-all, toggle, prev and next. A toggle has ID team:toggle:launch
in this example. Its pressed flag means read. Reacquire controls by ID
after paging or switching filters. The inbox is an HTML module.

### Host-supplied inbox pages

Pass source instead of items to let the host own storage. The
[offline example](https://olgunozoktas.github.io/gpui-c/ui/inbox.html)
simulates that host. The component makes no network requests on its own.

- source receives {filter, page, pageSize, signal, change}. Pages start
  at one. Filter is all or unread. A read has change set to null.
- For writes, apply {key, read} before reading. A null key marks all
  records read across all pages. Use stable public keys and source order.
- Return {total, unread, items} or a promise of that object. Return the
  global counts and exactly one page of matching rows. Clamp to the last
  page if results shrink. For no matches return an empty array. Duplicate
  page keys, inconsistent counts and incomplete pages trigger an error.
- Forward signal to your transport. Switching filters or calling
  inbox.reload() supersedes pending reads. Saving locks actions. Destroy
  aborts pending work. Cancellation cannot undo accepted server changes.
  Retry fetches fresh data without repeating a possibly committed write.
- The root reports phase loading, saving, ready or error. Read counts
  and current page only in ready. During other phases totals are null,
  page is zero and requested identifies the target page. Read errors
  through the status message and activate retry on failure. Never put
  private data in item keys or agent metadata.

## Choose a target before mounting

In registry.json, check `platforms.version === 1`. Resolve routes against
`platforms.siteBase` only when you want the hosted GPUI-C documentation.
A gallery entry identifies a browser example and its source file. A null
`group` means no standalone recipe. For login and forgot-password use the
same account group and select one mode. For responsive-layout see the
[layout example](https://olgunozoktas.github.io/gpui-c/ui-kit/#example-responsive-layout)
for markup alongside layout.css.

Use `platforms.wasm.scenes` for playground scene IDs, properties and actions.
Use `platforms.native.components` for C symbol-to-header mappings and build
flags. The C headers live in GPUI-C. For native controls query
`gpui_window_agent_actions` on a live window before dispatch. Keep uint64_t
IDs lossless, for example as decimal strings across JSON bridges. Always
recheck instance state. A catalog entry alone cannot establish OS support,
a running backend, permission to act or visual equivalence.

## [Team directory](https://olgunozoktas.github.io/gpui-c/ui/directory.html)

Copy the directory group and LICENSE. Load kit.css then directory.css,
keep agent.js beside directory.js and place the host inside a .gk container.
This HTML module runs locally and is independent of the C/WASM data table.

```js
import { mountDirectory } from "./directory.js"

const directory = mountDirectory(document.querySelector("#team"), {
  members: [
    {key:"m1", name:"Lee Fox", email:"lee@example.test", role:"Editor", status:"active"},
    {key:"m2", name:"Lee Fox", email:"fox@example.test", role:"Viewer", status:"invited", disabled:true}
  ],
  onChange(keys) {
    document.querySelector("#count").textContent = keys.length
  }
})
```

Use unique stable keys even when names repeat. Status can be active,
invited or away. Omit members to try 15 sample records. Pass an empty array
for an empty directory. The table mounts up to six records per page.
Activate a column header to sort ascending, then activate it again to reverse
the order. Selection follows each member across pages, filters and sorts.

The page checkbox selects or deselects the enabled rows on the current
page. A mixed checkbox indicates a partial selection. Clear removes all
selections, including hidden rows. Read `directory.selected` for keys in
selection order. User changes call `onChange(keys)`. Call `directory.reset()`
to restore the initial view and clear selection silently.

Scope queries to `directory.root`. Pass a control's full data-gpui-id to
`directory.inspect(id, {bounds:true, colors:true})` or omit the options
to skip layout reads. Reacquire the visible controls after each page change.
Keep names, addresses, keys and queries out of agent logs. Call
`directory.destroy()` to remove the component.

## [Searchable combobox](https://olgunozoktas.github.io/gpui-c/ui/combobox.html)

Copy the combobox group with its license. Load kit.css and combobox.css
and mount on a dedicated element inside a .gk container. For validation,
place it inside the owning form before mounting.

```js
import { mountCombobox } from "./combobox.js"

const picker = mountCombobox(document.querySelector("#destination"), {
  label: "Destination",
  required: true,
  value: "pdx",
  options: [
    {key: "pdx", label: "Portland", detail: "Oregon"},
    {key: "pwm", label: "Portland", detail: "Maine"},
    {key: "sea", label: "Seattle", detail: "Washington", disabled: true}
  ],
  onChange: key => updateItinerary(key)
})
```

Read picker.value in the host submit handler. It is a key or null.
The input has no name, so it never submits draft text. Supply unique,
nonempty string keys and distinguish duplicate labels with detail. The
mount snapshots its options. Destroy before replacing the list or moving
to another form. User selection changes call onChange after the DOM
update. Editing a selection or clearing it reports null. Reset restores
the initial selection silently. Use picker.reset() for an immediate
reset. Native form reset respects cancellation and reconciles after its
default action. errors() returns fresh {id, code} pairs for invalid fields.

Search is a case-insensitive substring match over label and detail.
Arrow keys skip disabled choices. Home and End jump to the first and
last enabled match. Page Up, Page Down and the footer buttons move by
eight. Enter accepts the active row. Escape and Tab dismiss the list.
Composition input defers filtering until compositionend.

Use picker.root to discover actual controls and inspect their
data-gpui-id with picker.inspect(id, {bounds:true, colors:true}).
IDs are stable by original option index for this mount. Reacquire
nodes after filtering or paging. Options outside the mounted window
cannot be inspected. Use input events and native clicks, respecting
disabled controls. The agent snapshot never publishes labels, query
text or host keys. Destroy an unused picker with picker.destroy().
This HTML module runs without WASM. The language datalist remains
a separate gallery example.

### Modal focus and inspection

When multiple document dialogs are modal and focus falls back to the
body, the agent cannot infer their stacking order from DOM order. Shared
availability checks return null until the host restores focus inside the
active dialog or closes the extra dialogs. Recheck the control before
acting. This fallback covers document dialogs visible to the DOM collection.

## Gallery fields

Import `mountFields` from `./fields.js` and pass a dedicated host inside
a themed `.gk` element. Use `kit.css` and keep `agent.js` beside the module.
The 14 HTML examples include a quantity, date, time, file name and masked
one-time code. Use sample values only. Required authentication and server
checks belong to the application.

Read `data-gpui-error` on the input for the stable `malformed` code and
follow `aria-describedby` for the human message. Empty fields are optional.
Partial codes show feedback on blur or change. A formatted paste inserts
up to six digits while respecting the selected range. Reset one card with
its button or call `reset()` on the mount to restore all defaults. Call
`destroy()` before replacing the host. A disposed mount ignores resets.

The code field converts ASCII, fullwidth, Arabic-Indic and extended
Arabic-Indic digits to ASCII. For formatted paste and cancelable text
insertion, only available slots are filled. Unselected digits survive.
Text with no accepted digits leaves the selection unchanged. Use the
bubbling `input` event to observe changes. Plain digit edits use the
browser's editing behavior. Transformed edits use `setRangeText`, so
native undo and change events are browser dependent. The example keeps
autocomplete off and never requests a code from an external service.

## [One-time code](https://olgunozoktas.github.io/gpui-c/ui/otp-input.html)

Copy the otp-input group with its license. Load kit.css and otp-input.css
and keep code-edit.js and agent.js beside otp-input.js. Mount inside a .gk
element, optionally within a form.

```js
import {mountOtpInput} from "./otp-input.js"
const field = mountOtpInput(host, {required:true})
```

Call field.validate() to check format. This component never authenticates
or sends the digits. The password input is unnamed by default. Listen for
input in your application if you need the value. Keep it out of logs.
Use field.inspect(id) for public state, field.errors() for published
reasons, field.reset() to clear and field.destroy() before replacing the host.

### Adjustable split layout

Pass `resizable:true` to mountSplitLayout to opt in. The first panel starts
at 44 percent. Drag its divider, use Left or Right for one percentage point
or hold Shift for five. Home and End choose 30 and 60 percent. Double-click
to restore the default. Arrow directions follow the screen in RTL layouts.

Call `layout.setRatio(percent)` with a finite number or `layout.reset()`.
Both return false for unavailable dividers. Widths round to whole percentages
and clamp to the same keyboard limits. Hosts under 42rem stack the panels
and keep the last ratio until the divider is visible again. No preferences
are persisted across mounts. Fixed layouts keep their original API.

Look up the separator with its resize action. Use `layout.inspect(id)`
for focus, availability and ratio. Pass `{bounds:true, colors:true}` as
a second argument for geometry and style. Unavailable IDs return null.
Destroy nested controls before calling `layout.destroy()`.

The divider has a 44 CSS pixel hit area. For touch, a horizontal move of
at least 8 CSS pixels starts resizing. A vertical gesture leaves scrolling
to the browser. Pinch zoom stays enabled. Canceling an active drag keeps
the last published ratio. The grip uses system colors in forced colors mode.

If the focused divider disappears when the panels stack, focus moves to
the named layout region without scrolling. The region stays outside normal
Tab order. Expanding the layout never forces focus back to the divider.

## [Range slider](https://olgunozoktas.github.io/gpui-c/ui/range-slider.html)

Copy the range-slider group with its license. Load kit.css then scales.css
and keep agent.js and scale-base.js beside range-slider.js. The example filters sample stays by
nightly price. Assign each mounted range a unique scope.

```js
const low = price.root.querySelector('[data-gpui-key="lower"]')
const id = low.dataset.gpuiId
const current = price.inspect(id, {bounds:true, colors:true})
if (current && !current.disabled) price.setValue(id, current.min)
```

Inspect returns effective min, max and value for a live handle. Bounds
and colors describe the native input. setValue accepts safe integers
within the effective limits. It returns false for disabled, unavailable
or invalid targets. No callback fires on a repeated value. Move the two
handles together between forms in the same document or shadow root.
A native reset uses the owner at reset time. Reconcile derived UI after
the default action, as shown in the downloadable example.

## [Star rating](https://olgunozoktas.github.io/gpui-c/ui/rating.html)

The rating group uses kit.css, scales.css, agent.js, scale-base.js and rating.js.
Keep the license with those files. Mount with a unique scope per group.
Read the selected score from the root and address individual radio IDs.

```js
import { mountRating } from "./rating.js"
const review = mountRating(host, {scope:"delivery", label:"Delivery", value:4})
const id = review.root.querySelector('[data-gpui-key="star-5"]').dataset.gpuiId
if (review.select(id)) console.log(review.inspect(id).checked)
```

Repeated selections succeed silently. Disabled, hidden or stale choices
are rejected. Optional bounds and colors refer to the radio input. Move
the choices as a group within the same document or shadow tree. Native
form reset restores the original score without a change callback. Refresh
derived UI after the default action and call destroy before removing the host.

The rating binding reads the live radio group on every click, input and
change so target listeners see the current checked state. The root score
is committed on change. A canceled click restores the native choice and
refreshes the mirrored group in the next task. Keep radio membership
intact. Adding sibling controls invalidates the cached list. Use
`connectControls(review.root).refresh()` from agent.js after changing roles
without inserting or removing elements.
