# GPUI-C component contract

Every new browser component must work through the agent surface by default.
Define its stable component ID, unique scene, typed properties, defaults,
labels and available actions in docs/catalog.json. Give each interactive
control a unique, persistent C accessibility ID and its actual role, label,
value, disabled and selection state. Never encode user content into IDs.
Implement property getters alongside setters. Keep editable content, secrets
and credentials out of the public state. Keep read-only parts non-actionable.

Run `python3 scripts/component_contract.py` after catalog changes. Never edit
the generated section by hand. Package both WASM variants and run docs_verify.
Test the rendered state and actions through scripts/test_component_previews.py
and scripts/test_ui_kit.py. Check keyboard access and focus retention, reset,
remount, both themes, mobile and desktop. Record benchmark changes with
their workloads and limitations. The optional ui-kit package may depend on
the public host API. The runtime must remain usable without ui-kit.

The agent contract belongs on each control itself. A wrapper, catalog or
demo page alone is insufficient. UI kit modules must call connectControls
at mount and keep IDs, actions and non-sensitive live state on the actual
interactive elements. Declare persistent IDs for data-driven controls.
Register web examples in docs/component-map.json and verify individual
elements after interaction in scripts/test_ui_kit.py. Review UI kit file
changes before explicitly refreshing deps/ui-kit.sha256.json using
python3 scripts/verify_kit.py --update. Never auto-refresh it during builds.

For native controls emit a public role, stable numeric ID, bounds, focus
and current state in paint through gpui_window_agent_emit or a built-in
widget. Reserve the highest 2^32 IDs for anonymous items. Verify discovery
without a caller-supplied tree, modal exclusion, removal, duplicate ID
handling and unchanged-frame behavior. Send 64-bit IDs as strings to JS.
Never treat a numeric ID as a permission or expose editable contents.

## Required workflow for every task and upgrade

1. Read AGENTS.md, docs/HANDOFF.md, the relevant issues, recent commits and local changes first. Search open and closed issues. Open or resume one issue per independently verifiable outcome before implementation. Link related issues across repositories. While this code lives on a branch, use the parent repository tracker. If access fails, keep a local draft and record the blocker instead of claiming publication.
2. Fill in .github/ISSUE_TEMPLATE/upgrade.md. Give autonomous contributors enough detail to work without chat history. Record the baseline commit, environment, reproducer, acceptance tests, constraints, decision rationale, exclusions, dependencies, file ownership and risk. Split large efforts into linked issues. Assign non-overlapping changes. Ask independent reviewers to test observable behavior without telling them the desired benchmark winner.
3. Profile the real workload before optimizing. Compare algorithms, layouts, memory lifetime, language idioms and compiler settings using the same inputs and correctness checks. Prefer portable code with a measured fast path and tested fallback. Document latency distributions, throughput, peak and retained memory, build time and artifact size where relevant. Record toolchain, flags, hardware, warmup, sample count, misses and raw results. Explain regressions, noise and non-comparable runs. Require evidence before adding dependencies, changing languages or building a compiler.
4. Review ownership, overflow, allocation failure, invalid input, thread affinity, ABI and teardown. Test optimized and sanitized builds. Check supported platform variants, accessibility and public API examples. Use bounded TLA+/TLC models and AnTT Polyglot for applicable state transitions and verified kernels. Record their exact scope. Review dependency sources, licenses and hashes. Keep secrets, editable content and user data out of metadata, fixtures, logs and tickets.
5. Each component must expose stable IDs, roles, geometry, non-sensitive state and supported operations by default on the actual control. Use decimal strings for 64-bit IDs on JS boundaries. Respect disabled, modal, private and read-only states. Revalidate before dispatch and verify the resulting state. Test missing and stale targets. Document unsupported operations per platform.
6. Update the issue and docs/HANDOFF.md at each milestone and in every upgrade. Keep rationale, references, findings, rejected options, changed files, reproduction steps, failures, release status and the next concrete action current. Update API docs, examples, benchmarks and public pages when affected. Check the published revision. Close only after acceptance checks pass and evidence is linked. Leave unresolved items open with owner or required access, last known good revision and a precise restart command. Reopen on regression. Never mark pending work complete.

Keep the Alpha badge visible on GitHub and Pages until a release decision
changes the project stage. For browser additions, state whether a component
is an HTML module or a C/WASM scene. Register gallery IDs in
docs/component-map.json and include each module and stylesheet in the
reviewed package exports. Test direct imports, teardown, keyboard operation
and metadata on the individual controls. For virtualized collections expose
only visible rows, preserve stable IDs across scrolling, document index
bases and test boundaries, resizing, fractional positions and scene changes.

Start with reusable app layouts, navigation, buttons and complete user flows
when expanding the kit. Form errors must be linked to fields, focus the
first invalid field, and support retry. Check empty, invalid, pending,
rejected, resolved, switched and unmounted states. Never include credentials
in DOM attributes or agent payloads. Offline demos must not submit data.
Keep the independent ui-kit branch generated from reviewed files with
scripts/export_kit.py. Run scripts/test_kit_export.py and verify the branch
against the generated tree before closing a distribution issue.

Use src/kit/theme.c and gpui_theme_t for shared default tokens. Regenerate
with python3 scripts/theme_tokens.py --write. Review the diff and contrast
before updating the kit lock. Run scripts/test_theme_tokens.py,
scripts/check_theme_native.py with a host C23 compiler, and the browser
suite. Test text, fills and focus in both modes, including pressed states.
Keep native parity claims limited to the fields and controls actually tested.

After palette changes, check the emitted default controls with
test_control_contrast and scripts/check_widget_pixels.py. Report changes
against adjacent surfaces as well as inside controls. Preserve custom
theme inputs, validate both actual WASM variants and record any intentional
hash changes and the exact builds used for timing comparisons.

When optimizing idle paths, compare framebuffer and semantic state at
every step on equivalent traces. Retain always-redraw and no-savings
workloads. New hover-only scenes require proof that enabled semantic
bounds cover every pointer-dependent pixel and interaction. Preserve
pending actions, release, animation and dirty-state handling.

For composable HTML layouts bind agent observers to the controls the layout
owns. Leave user-provided slots to their own components. Test two simultaneous
mounts with private slot fields, a removed control before teardown and a
destroyed instance. Use public developer-defined keys only. Preserve IDs
through resize and transfer focus before leaving a control hidden. Exercise
container boundaries independently of the browser viewport and check RTL.

For asynchronous forms preserve the exact rejected draft, including outer
whitespace. Commit normalized values only after acceptance. Ignore late
completions after teardown, abort host work where supported and never
move focus away from another view on completion. Test rejection when the
normalized value equals the saved value, retry, duplicate submission,
discard to the latest accepted snapshot, and destruction during a save.

Editable lists must preserve surviving controls and agent IDs through
middle deletion. Never use email addresses or mutable positions as keys.
Publish row counts on structural changes even if the phase is unchanged.
Initialize newly inserted control metadata before moving focus. Verify
hidden and inert actions, reset with fresh IDs, duplicate correction,
preview invalidation and stale references. Clear private values when
discarding owned input nodes.

Native snapshot truncation relies on insertion-ordered linear probing.
When changing slot placement, reserve or rehash, recheck reverse suffix
removal with wrapped clusters and the IdMapTruncate TLC model. Preserve
the previous view and delta through paint. For contiguous removal, test both
reset and reverse undo in IdMapRemoveRange. Compare exact deltas with
full emission, including zero count and an empty result. Retain only
unchanged custom records with surviving parents. Use full emission
for reflow, middle insertion, widget and modal cases. Report process peaks and the next
frame as well as the structural frame in performance comparisons.

For native custom snapshot appends, reserve the final size before paint.
Check both payload capacity and spare ID workspace. Validate the complete
batch before publication. Never change the published lookup map, prefix
or previous delta while staging. Exercise discarded-frame retry with
overlapping keys and guard the static-only test hook in shared builds.
Benchmark reused IDs and fresh IDs separately, including the following
frame and caller batch storage.

Keep asynchronous renderer startup independent of gallery navigation.
Run scripts/check_gallery_startup.py on the generated site after changing
the gallery, deep links or renderer panel. Check fixed-coordinate input
while loading and after failure. Waiting for the canvas before every
interaction can hide a layout regression.

When editing form typography or page navigation, check forward and
reverse keyboard traversal, invalid submission and direct links. A
focused control can still be hidden by sticky navigation. Run
scripts/check_account_scale.py with normal and enlarged root text.
Keep fixed dimensions as minimums when text needs room to grow.

For account controls, keep visibility, enabled state and agent metadata
consistent before an action returns. Test native keyboard activation,
deferred host callbacks, rejected requests, retries and late completion
after switching views. Do not rely on MutationObserver delivery for a
synchronous state guarantee. Never serialize typed values in test reports.

Native HTML reset runs default actions after dispatch. Test method,
pointer and keyboard resets. A microtask can run before defaults.
Read live state at delivery, respect cancellation and recheck binding
identity, ownership and connection. Include nested radio groups, external
form-associated controls, same-turn edits, pending work and disposal.
Never synthesize input or change events just to update metadata.

Optimize form edits separately from submit, reset and callback transitions.
An unchanged form status can hide an individual validity change. Check
per-control flags immediately after dispatch, including partial correction
in both orders. Measure repeated edits separately from real transitions.

For keyed collections keep the same control nodes, IDs and keyboard focus
when pinning or sorting. Test both directions, large text, hidden and inert
ancestors, stale nodes, empty results and multiple instances. Measure full
mount and filter costs with forced layout. Document retained hidden rows.

For paged collections, test focus on boundary transitions, page counts,
stale actions and identity after return. Keep only the current page mounted
and avoid per-page listeners on long-lived controllers. Compare the same
visible action in both modes. Report deferred work and the cost of paging.

For direct navigation separate draft text from the committed position.
Expose only committed bounds and position on the controls. Link range
errors, restore on Escape, and check the same destination and focus for
all routes. Include compact and large-text layouts. If a browser control
lives inside a form, verify that reset reconciles both the visible data
and agent state. Test cancellation, immediate new edits and remount.

For editable boards test native keyboard moves, per-column counts, lock
state during editing and recovery of the last deletion. Never reuse a
deleted key for a new record in the same mount. Undo must preserve IDs
while rejecting stale DOM references. Test offscreen focus and large
text in both directions when deferring layout.

When paging independent lanes, keep totals global and only update the
affected lanes. Test a move to a full destination, deletion from a partial
page, and undo after the saved successor changes lanes. For nested gallery
links check the entire shell and toolbar after native fragment alignment
with scripts/check_studio_links.py, including a repeated same-hash visit.

Keep the GPUI-C guide and search focused on C23, WASM, platform support
and rendering. Preserve existing gallery URLs and benchmark fragments.
For every standalone group supply a live example, initialization code,
required files, API and agent behavior in scripts/kit_examples.py.
Build from verified inputs with scripts/export_kit.py. Test both the
export and nested site with scripts/test_kit_export.py and
scripts/test_kit_docs.py. Verify docs/SHA256SUMS from the exported docs
directory. Keep all local URLs portable and never load remote assets.

Use public semantic keys for documentation links. Never derive agent IDs
from URLs, user queries or paths. Mark downloads with the download action.
Keep visual result order, arrow navigation, Tab order and active page state
in sync. Test clearing search and restoring focus on mobile.

For forms, test agent validation state inside focus handlers and before
input dispatch returns. Include sibling errors affected by duplicate
values. Playwright assertions after observer delivery alone can hide
a stale state. Dispatch input after editing a field programmatically.

Treat focus, blur and abort subscribers as synchronous host callbacks.
For cancellable account operations, check view lifetime after moving focus
and before invoking the host. Use a fresh signal per attempt. Clear and
detach old forms before notifying cancellation listeners. Test navigation
during blur, pending focus and abort, plus destruction inside teardown.

A full refresh may consume only its own queued observer records, before
scanning the complete host and all nested component roots. Keep mutations
raised during the scan queued. Partial refresh must leave sibling records
intact. Ignore calls through disposed bindings, including after remount.
When a component owns all slots in a bound layout, reuse that binding and
let its original owner tear it down. Test with check_agent_refresh.py.

For filtered inboxes keep per-item IDs stable across page boundaries,
publish global counts, and distinguish no results from page one.
Use live button identity as well as the item key when accepting actions.
Cover a reinserted stale button, same-host remount, focus after removing
the final unread item and bulk actions on later pages. Exclude message
text and timestamps from agent metadata.

When changing inbox pagination, compare each visible page against
independent full filtering. Cover sparse gaps, backtracking, empty last
pages, bulk-read reset and reactivating keys in reverse order.
The saved unread page offsets are only valid while edits cannot affect
earlier pages. Invalidate or rebuild them before accepting external edits.

## Asynchronous component data

For paged host APIs, retain only the requested page, validate the complete response before display and expose busy/error/ready states to agents. Cancel superseded reads and reject late results even if cancellation is ignored. Serialize writes. Retry uncertain writes by refreshing authoritative data without replaying the mutation. Test reentrant mounts from abort listeners, delayed keyboard focus recovery (including disabled triggers still holding focus), and user focus moving elsewhere.

When optimizing agent publication, preserve explicit roles, action defaults,
generated ID ordering and the browser's effective disabled state. Test
fieldset toggles with controls inside and outside its first legend. Rebuild
the site before browser suites. Compare both metadata refresh and the
complete interaction against the same baseline in alternating order.

For deferred layout, keep DOM controls and metadata available. Expose the
requested layout on the component and preserve exact layout by default.
Check actual computed CSS at the threshold, on print and while focused.
Test keyboard visibility in a scrolling RTL host with wrapped messages.
Report visible and full geometry times alongside identical-code controls.
Treat a programmatic unfocused click separately from keyboard navigation.

When a component exposes ID inspection, return fresh allowlisted data
only. Resolve the live owner, control and current slot. Reject stale or
unavailable rows, and keep disabled state readable. Make geometry and
computed styles opt-in. Cover focus, blocked background actions, hidden
ancestors across open shadow boundaries, cancellation, remount and
missing IDs. Benchmark a direct selector as well as a complete scan.

For keyed HTML controls resolve the component-owned element before calling
inspectControl in agent.js. Check its live parent and the current card slot
after moves, pinning, filtering, deletion and undo. Share controlAvailability
for guarded actions. Check the focused dialog at every open shadow boundary.
Test stale nodes with the correct public ID and never include titles, search
strings, input values or generic dataset contents in snapshots.

For task allocation, separate the set of live keys from the small set of
deleted keys that could still collide. Preserve the entire mount history
even after Undo changes. Check exact public slugs, leading zeros, supplied
keys on other pages and maximal decimal suffixes. Run TaskKeys and
check_task_keys.py after changing the allocator. For setup costs compare
a same-code control and report forced layout and post-GC heap separately.

When skipping occupied task IDs, preserve the first free canonical suffix.
Measure mount, first save, subsequent saves and creation after Undo with
dense, sparse, leading-zero and ordinary imports. An index may be discarded
only after its entire range is behind the cursor. Verify word boundaries,
partial final words, retired IDs on both sides of the limit, and dynamically
installed indexes against an independent full history.

## Form inspection (#48)

Bind public control IDs to the original element, mount and owning row.
Retire them synchronously on removal, reset or destroy when the associated
element is discarded. Allowlist state per control and test exact keys.
Keep draft text, addresses, validation messages and callback data out of
snapshots, traces and test failures. Exercise duplicate validation, deferred
saves, reattached rows and optional layout reads in both browser suites.

## Account controls (#49)

Check native form ownership as well as DOM ancestry. The form attribute
can redirect a control while leaving its parent intact. Treat a returned
mode's public IDs as slots in its new view. Test mode changes from abort
listeners and inspect during validation focus and callback entry. Only
the reveal button may report pressed. Check exact response fields and
block input value getters during inspection even for visible passwords.

## Dynamic form rows (#50)

Build each recipient off-tree and attach the complete row once. Preserve
public IDs. Keep native owner checks in inspectFormControl, including a
test for targets without a form property. Exercise first, middle,
penultimate and last removals. Validate focus, numbering, stale IDs and
duplicate promotion. Run InvitationLabels after editing the numbering
pass. Benchmark editing separately from invalid-list revalidation.

## Incremental invitation validation (#51)

Keep address grouping private and limited to invalid feedback. Key row
identity by its owned control. Use browser email validity and the existing
trimmed lowercase comparison. Rebuild on structural change while invalid.
Release the index on final correction, reset and teardown.
Require an input or change event per programmatic edit. Test synchronous
field state against a full scan, including first-occurrence changes in
both affected groups. Run InvitationEdits and benchmark preview separately.

## Invitation preview (#52)

Check the full owned control path, native association, availability and
role before reading any email. Always reread addresses on preview.
Reuse invalid feedback only for identical ordered normalized keys and
unchanged blank or malformed classifications. Test silent assignments,
first-error focus, dense duplicates, unrelated hidden helpers and late
blockers. Report first-correction cost separately from retry timing.

## Ordered invitation errors (#53)

Keep errors() read-only and limited to fresh {id, code} pairs for
inspectable invalid fields in form order. Never return input or error
text. An empty array does not establish success. Check the phase.
Reuse only the verified prefix before a changed address. Include that
prefix in duplicate grouping. Run InvitationPrefix, verify a single
validation read of untouched fields, and separate focus from total
submission duration in visible benchmarks.

## Form errors across views (#54)

Each validated form should expose errors() in field order. Store a
stable code during validation. Avoid parsing translated labels or
rereading drafts during queries. Return fresh {id, code} pairs filtered
through the same ownership and availability checks as inspect(). Clear
the published code with its error on reset or replacement. Keep service
failures in phase. Test silent edits, reset ordering, mode changes,
blocked getters and callbacks in both browser suites. Run FormErrors.

## Portable discovery (#55)

Add every copyable group to scripts/kit_registry.py and independently
exercise its real mount in check_registry_mounts.py. Declare required
options, methods, conditional methods and scoped view names. For forms,
cover every field and error code in check_registry_forms.py. Keep all
examples and live data out of the JSON. Unknown contract fields must fail
export. Preserve files and groups. Change agents.version for incompatible
schema changes. Check the exported registry digest, offline archive,
nested documentation paths and public Pages copy. Measure size with
bench_kit_registry.py. Never import a module just because JSON names it.

### Platform discovery (#56)

Keep platforms.version in the exported registry separate from agents.version.
Add every gallery scope to docs/component-map.json and exercise its unique
fragment in check_registry_gallery.py, including user-driven mode changes.
Map portable views only to verified source groups. For C and WASM extend
docs/catalog.json and check_registry_platforms.py. Verify declared headers,
conditional build flags, scene IDs, action masks and live availability
independently. Never infer device support from a matching name or symbol.
Recompute the size report and verify checksums before publication.

### Native focus and display evidence (#57)

When a built-in control gains focus during paint, check both the automatic
index and the optional accessibility tree for stale focus. Verify the entire
rendered frame against a forced repaint with the same state. Include clipped
outlines, disabled controls and active and inactive tabs. Do not replay
application callbacks to fix decoration. Use a mapped window, explicit
backend assertion and independent readback for X11 claims. Run
test_agent_controls and test_agent_x11 and document any absent target.
Keep Xvfb, software Vulkan and real device results separate.

### Native modal input (#58)

Declare the topmost nonzero overlay ID through gpui_window_agent_set_modal
at each host transition and before drawing controls. Use zero after the last
blocking frame. Match the pointer policy throughout both animation directions.
Use distinct IDs for unrelated controls, restore focus in the host and clear
any caller-owned accessibility mirror if opening after partial emission.
Test cancellation before dispatch, valid openers, repeated declarations,
reused IDs, replacement, closure, absent overlays and legacy dialogs.
Maintain NativeAgentQueue and the registry when the public contract changes.

### X11 presentation (#59)

Compare server readback with the complete software framebuffer after sparse
and dense updates, image resize and exposure of an idle window. Preserve
the first full upload and the cached image. Exercise odd strides, repeated
frames and distant changes. Profile a matching baseline with the same
benchmark harness. Report direct dense presentation and unchanged frames
alongside checkbox timings, including any regression. Keep Xlib wrappers
out of production binaries. Server pixel observation excludes scanout.

### Full-motion measurement (#60)

Measure consecutive changes separately from alternating changes and repeats.
Use identical harnesses, rotate build order and keep readback outside timed
bursts. Sync the sender before independent final-frame verification. Report
preparation, Xlib, total submission and drain boundaries explicitly. Check
sparse transfers and exposure whenever modifying pixel conversion. Include
raw samples and regressions even when the primary workload improves.

### Native scope ownership (#61)

Treat the raw host focus ID and visible focus as separate state. Declare the
layer before assigning focus. Test reused IDs across nested and replacement
overlays, compare the opening frame against a clean repaint and check both
semantic trees. Gate custom pointer paths too. Validate saved targets against
the current layout and enabled state at dismissal. Honor deliberate host
changes and blur. On a snap close, clear caller-owned mirrors and consume
the follow-up frame. Check that idle rendering then stops. Keep ModalFocus
and the dashboard acceptance tests aligned with any policy changes.

### Keyboard identity and tabs (#62)

Register enabled visible stops in keyboard order, using unique stable
nonzero IDs within each ring. Treat unused slots as private. Test rebuilds
with high bits, reversal, removal, reappearance, intervening traversal and
a full final slot. Preserve ABI and count focus hits alongside CPU timings.
Keep FocusRing in sync with pending-ID storage. For tabs, test activation
of the selected tab, selection without a second change, DOM focus, the
painted C snapshot, overflow rejection and stale focus after scene changes.
Test both WASM variants and package from a clean source revision.

### WASM keyboard groups (#63)

Expose keyboard controls directly in the preview with the inspector closed.
Match actual C bounds on resize and use one C source for painted and
accessible content. Give each instance its own DOM relationships while
preserving local agent IDs. Keep the selected tab as the sole sequential
stop, including between keydown and presentation. Respect modifiers,
composition, canceled events, Tab and Shift+Tab. Test keyboard, canvas,
agent actions, rapid repeats, blur, same-scene refresh, replacement and
teardown in scripts/test_tab_keys.py. Separate key dispatch, explicit
refresh and forced-frame comparisons in scripts/bench_tab_keys.py.
Check the catalog version on every generated branded page.

### WASM accordion (#64)

Keep each independent answer in dedicated C state. Use one data source
for drawn and accessible answers. A real button belongs inside a heading
with a linked, named region. Test with the inspector closed. When one
answer changes, realign all later hit targets before the next interaction.
Route commands against live state. Repeating setExpanded with the current
value must preserve focus and avoid a new paint. Never forward a rejected
group hit or a miss as a deferred coordinate click. Verify two instances,
disabled and inert states, scene reuse, reset, resize and cleanup with
scripts/test_accordion_keys.py and scripts/test_tab_keys.py.
Count follow-up paints separately in scripts/bench_accordion_keys.py.

### WASM confirmation dialogs (#65)

Keep the opener, modal, explanation and action IDs in sync with the C
snapshot and catalog. Default to the safe action. Verify forward and
reverse Tab, Escape, backdrop clicks, opener restoration, reused IDs,
batched transitions and cleanup in two live mounts. Test the default
canvas and a separate mirror. A native dialog inside the canvas fallback
has no visible box in Chromium. Use scripts/test_dialog_keys.py and
scripts/bench_dialog_keys.py. Count synchronous and later paints separately.

### Matched browser benchmarks (#66)

Use two trusted generated sites with the same visible controls, inspector
state and viewport. Run scripts/bench_accordion_visible.py with a parent
directory containing base/ and candidate/. Retain the ABBA order, samples,
idle probes and drain counts. Separate native pointer focus from click
handler timing. Verify both typed checkboxes and their agent metadata
synchronously in scripts/test_accordion_keys.py. If the C layout starts
moving more than the second heading, update the geometry path and tests.

### Dialog stage profiling and shadow spans (#67)

Run scripts/bench_dialog_stages.py with verified base/ and candidate/
sites under one directory. Use all four width and WASM combinations
without competing test jobs. Keep per-pass p95 and pooled raw samples.
Treat showModal and overlay geometry reads as nested measurements.
Preserve object identity checks after browser calls that move focus
synchronously. Exercise scene replacement and teardown from callbacks.
For flat shadow spans verify both endpoint pixel centres, preserve
partial cover accounting, and rerun the independent per-pixel fixture
in tests/test_scene_renderer.c as well as the browser hash comparison.

### Pointer and paint attribution (#68)

In scene 107 retain the two half-open header hitboxes, clean tree check,
click, press and release paths. Suppress only unchanged passive hover.
The answer text is passive. Revisit same_control_hover if that changes.
Keep scheduling the browser callback for pending work. Exercise both
overlaid CSS hover and direct canvas header transitions after a layout
change. To attribute follow-ups, run scripts/bench_accordion_visible.py
with DIRECTORY --trace using the same visible controls. Keep pointer
placement, event order, parked controls and frame hashes in the report.

### First-focus alignment and dialog experiments (#69)

For scene 108, position the overlay before showModal and before
restoring the opener. Verify coordinates inside a capture-phase focus
listener. Preserve the default mirror and canvas fallback, native
modality, shadow-root focus and reentrant teardown guards. Use
scripts/test_dialog_keys.py and scripts/test_shadow_parity.py.
Keep the historical matrix local. Pin host and renderer revisions,
verify both variant digests and generate fresh SRI for each pairing.
Keep the current base and candidate separate from historical cells.
Pair whole sessions across builds when estimating intervals. Do not
attribute long tails to a component solely from aggregate percentiles.

### Multi-target component commands (#70)

Keep batch operations explicit and discoverable in the component catalog,
typed description, live canvas and applicable controls, and exported registry.
Never fold separate calls automatically. Define observable focus order,
cancellation, pending versus painted state and callback timing. Validate
every target including pairs whose effects cancel before committing. Cover
remounts, redirected focus, blocked controls, invalid tails and idle paints.
Compare ordinary calls against the previous build separately from opt-in
batches and report dispatch, synchronous paint and next-frame timings.

### Dialog timing and redirects (#71)

Read the canvas rectangle and document scroll offsets together before
writing any overlay DOM. Preserve a host redirect to another live action
during native autofocus and check C state after paint. Test both the
ordinary DOM and overlay paths. Keep tracing off during plain runs.
Collect traces only from trusted local fixtures in fresh browser contexts.
Discard raw events and publish numeric summaries only. Pair marks on one
renderer thread, reject incomplete input, and avoid attributing elapsed
time minus thread time to any particular cause. Run
scripts/test_dialog_cpu.py before updating the trace report.

### Standalone registry parity (#73)

When platform discovery changes, include the generated ui-kit branch in
release verification even if no portable module changed. Build a clean
export with scripts/export_kit.py. Compare its staged tree using
`python3 scripts/check_kit_release.py --revision TREE --pages _site/ui`.
Fetch ui-kit after publication and repeat without arguments. Review the
list of changed paths first. Preserve unrelated commits, use a fast-forward
and verify the public registry and source archive against the same export.

### Ordinary Accordion focus (#72)

Keep focus changes synchronous and validate final focus from the live
root after native focus returns. A blur handler outside the group can
prevent every group focus event. Never carry focus across remounts.
Skip only a redundant C notification during an already committed move.
Keep DOM listeners, user focus, blur and nested redirects intact. Cover
these cases and menu writes in test_accordion_batch and test_accordion_keys.
Do not substitute activateMany when measuring individual calls.

Build local historical fixtures with prepare_accordion_matrix.py. Preserve
the host logic, replace both trusted digest literals for a swapped renderer,
and regenerate script SRI. Never publish mixed fixtures. Preserve the
matched-session structure for both widths and pointer positions and
keep CPU probes separate from plain timings.

## Searchable choices (#74)

Keep the portable combobox independent of the native datalist. Validate
unique keys before mounting. Keep selection, draft, highlight and visible
window separate. IDs follow the source index within one mount, never the
filtered rank. Recheck the actual owned node before dispatch. Retire stale
rows and their active descendant, and release the search index even when
the caller retains the destroyed handle. Keep keys and text out of agent
metadata. Exercise native and canceled reset, IME, disabled pages,
focus redirects and callback teardown in scripts/test_combobox.py and
keep specs/tla/Combobox in sync with the modeled transitions.

For search changes run scripts/bench_combobox.py against the verified
export without concurrent builds. Compare identical final results, report
prefix preparation separately if measured and keep mount, dispatch,
layout, frame callbacks and heap estimates distinct. Never infer display
latency or native parity from the portable browser example.

## Accordion release comparisons (#75)

For the merge repeat, pass --merged to both prepare_accordion_matrix.py
and analyze_accordion_matrix.py. Use a new directory outside the checkout.
Compare the four adapter/renderer combinations on the frozen host separately
from the original Pages endpoints. Never republish the crossed packages.
Verify pointer placement, scroll, inspector and idle paints. Keep neighboring
pairs and reverse the whole order next session. Derive step time by subtracting
dispatch for each burst before pooling. Trace probes and thread clocks affect
execution. Keep these out of plain timings and never describe step completion
as proof that a physical display updated. Check matrix completeness and
redirected focus before interpreting intervals. Retain previous measurements.

## Combobox performance changes (#76)

Check the entire path through the first edit, including focus and forced
layout. Keep the #74 search scenarios and run bench_combobox_mount.py
against the built export, then analyze_combobox_mount.py on its raw JSON.
Use the pinned Pages package for comparison. Keep session order balanced
and run without builds or unrelated test suites. Never mix a pilot with
release measurements. Preserve the full iterator contract, including
sparse entries, early errors and a different yield count from array length.
The declared length is only an allocation hint. Preserve copied scalar
values and source order. Validate disabled entries and clear all storage
on destruction even if the application retains a picker handle. Recheck
failure paths with test_combobox.py and the pairing logic with
test_combobox_mount.py.

## Portable directory (#77)

Keep the portable team directory distinct from the C data table scene.
Key identity by source index within a mount, never by sorted or filtered
rank. Preserve the selection across query changes. Select-page acts on
eligible visible rows only, while Clear affects every page. Verify stable
ties in both sort directions, accessible names, aria-sort, mixed states,
IME, reset order, implicit form ownership, reentrant teardown and stale
controls. Keep all member data out of agent metadata, including host keys.
Test with scripts/test_directory.py and the standalone archive and gallery.
Maintain specs/tla/TeamDirectory, the reviewed export hashes and registry.
After building the site run scripts/bench_directory.py with no concurrent
tests. Keep the six-row DOM check, the duplicate-name ordering check and
the original input plus destroyed handle in memory probes.

## Sorted directory measurements (#78)

Compare a pinned previous Pages module with the verified export using
scripts/bench_directory_pair.py. Run without concurrent builds or other
timings. Keep the immediate mount, first sort and exact search together,
and publish individual measurements too. Include unsorted search, misses,
backspace, dense queries, direction changes with ties, status and paging.
Preserve the stable source index in each filter projection. Reuse a small
result only for a normalized text extension with unchanged status and
order. Backspace and broader filters must be able to restore excluded
members. Keep the reference browser traversal and DirectoryFilter.tla.
Shared fixture or statistics edits require checking both the directory
and the combobox measurements. Do not ship baseline fixtures.

## Animation dependency trials (#79)

Keep historical adapter comparisons pinned to full revisions in isolated
trees. Verify source archives before compilation. Check dashboard animation
activity, changed pixels, focus, activation and agent snapshots before timing.
Publish the private adapter cost separately from any standalone host result.
Include requested memory, module sizes, paired visit counts and batch units.

### Animation cache comparisons (#80)

Check both sides of every optimized property-count boundary. Rebuild each
archive with matching headers. Use a fresh process per revision order and
report full animated redraws separately from step costs. Select the scene
explicitly, require rendered frames and verify changed output. Keep the
historical data immutable and test incomplete or divergent input.

### Private animation engine (#81)

GPUI uses the pinned private GSAP profile by default. Keep all three unused
plugin registries private. Revisit the profile before exposing custom curves,
motion paths or morph registration. Preserve the stock fallback. Never patch
the extracted tree. Regenerate the header digest only after reviewing the
archive, registry bounds and symbol map. Apply the same preinclude to every
engine unit and adapter. Check both static link orders and reject mixed
package profiles. Keep the 256 MiB shipping cap distinct from experimental
memory limits. Record live handles, allocation failures, retained memory and
the actual number of simultaneous mounts.

### Standalone distribution and interning (#10, #82)

After kit edits publish the same reviewed export to gpui-c/ui-kit and
gpui-c-ui/main. Verify both with scripts/check_kit_release.py. Reject
divergent history until reconciled. Keep the Pages activation status
separate from the repository status. Distinguish native C, browser WASM
and HTML modules. Record device and simulator evidence independently.

Test the interner at entry and bucket growth boundaries under allocation
failure. Check duplicate lookup, stable addresses, full pool and rollback
in native and direct WASM fixtures. Report peak mounts and remounts
separately. Preserve the default WASM ceiling and the previous raw trial.

For native input, route text separately from physical key codes. Verify
keyboard, pointer cancellation, focus changes during paint, stale targets,
close and teardown on each enabled host. Test a narrow frame and HiDPI.
Use only sample input in offline demos. Never send raw passwords to the
text renderer or publish editable values through agent metadata.

For freestanding allocator changes run scripts/test_allocator_wasm.py,
scripts/test_mount_cycles.py and scripts/test_canvas_growth.py. Require
both GSAP profiles and both WASM targets at the shipping ceiling. Keep
--observe for historical baselines only. Check partial teardown, failed
creation, stale handles and post-growth pixels. Report capacity, retained
pages and frame cost separately. Update WasmHeap for policy changes.

### Uniform lists (#88)
Preserve both eager and implicit storage. Use the Fenwick accessors even for nonempty lists.
Keep exact prefix boundaries, agent row IDs and scroll offsets stable. Test same-height no-ops,
both allocation failures and retry on the first different height. Benchmark the first edit and
jump batch alongside construction. Include a same-binary timing control before attributing small
dashboard changes to an optimization. Preserve historical trial files and add new series separately.

### Dashboard animation mirrors (#89, #90)

On the web, initialize dashboard fields and their GSAP bindings to the same value.
Every later change to a mirrored value must pass through a dirty tween step or
explicitly keep both values synchronized. Direct writes and seeks can bypass the
step flag. Retain native and lab reads unless those callers are audited separately.
Check both themes and variants with scripts/test_dashboard_idle.py OLD NEW.
Distinguish forced idle call costs from real browser scheduling and active redraw.

### Software tile rendering (#91, #92)

Preserve exact premultiplied pixels and shaded counts. A complete clear always
overwrites. A quad may overwrite only when its source is opaque. Partial rows
must respect clipping. Assume no vector alignment for odd framebuffer strides.
Run scripts/test_tile_pixels.py OLD NEW after building both web GSAP targets.
Measure real active frames and the same-binary control before keeping a shortcut.

### Wayland input (#93)

Keep X11 available and test the no-xkbcommon build. Preserve raw evdev
codes and apply the offset once inside XKB. Never deliver buffered edits
after input loss. On focus loss reset repeat and composition. Exercise
test_wayland_keys, the WaylandInput and AccountForm models and the isolated
scripts/test_account_wayland.py fixture. Never direct synthetic input at a
user session or collect field contents. Report desktop, mobile, IME and
physical display evidence separately.

### Win32 account input and typography (#94, #95)

Keep control bytes on keydown separate from WM_CHAR text. Test surrogate
boundaries, focus reset, capture loss, resize bursts, overflow and close
in test_account_win32. Use messages on the test thread's own window only.
Keep the Win32Text model aligned with the decoder. Confirm font glyphs
and advance widths, package the OFL notice and check both MinGW presets.
Keep Wine coverage separate from native Windows, IME and DPI sign-off.

### Embedded typography (#96)

Keep the same reviewed font masks on every host without a loaded face.
Distribute ui_font.OFL.txt and check installed resources per ports/README.md.
Run test_text with and without system packages. Compare the optimized
and scalar atlas hashes, scaled pixels including chunk tails, Turkish
letters, missing glyphs and cache reset across face changes. Run
FontFallback in TLC. Report simulation separately from device evidence.

### Native account input (#97)

Use the generated ui_codepoints.h repertoire for portable edits. Regenerate
both headers with scripts/generate_ui_font.py if it changes. Keep the
email byte limit separate from the password scalar count. Reject an
invalid event before mutating any state. Never store the password or expose
field contents in agent nodes. Test whole-character deletion and bounded
edits with AccountEdits, AccountForm and test_account. Run test_account_x11
only through its isolated Xvfb CTest fixture, which remaps test keys.

### Native account viewport (#98)

Preserve 44 logical units for controls when 320 × 240 or 560 × 160 fits.
Keep agent bounds and feedback aligned with rendered geometry across scale
changes. Cancel stale presses on resize and ignore old hit targets until
paint. Run test_account, AccountViewport TLC and the paired viewport
benchmark in BENCHMARKS.md. Record slow frames as well as medians.
A headless resize cannot establish physical keyboard or touch support.

### AppKit host (#86)

Keep macOS input and window ownership on the main thread. Preserve native
key codes. Test translated controls separately from printable input,
including Option, raw key collisions and a full event queue. Keep the last
resize and a single close request across backpressure. Run test_macos_keys,
test_macos_events and AppKitClose. On a logged-in Mac, run the opt-in
test_appkit fixture from docs/HANDOFF.md. Portable test success alone does
not qualify the interactive account app or establish Retina and IME support.

### Android account host (#99)

Preserve the default dashboard and the explicit account launch flag. Gate
touch, keys and virtual actions on a successfully presented snapshot after
every attach, resize and resume. Keep field contents out of accessibility
nodes, event queues and traces. Use synthetic samples only. Verify the C
adapter with test_android_account, the JNI bridge with tests/android_host/check.sh
and the lifecycle with AndroidAccount TLC. Run ports/android/build_local.sh
with a local SDK and confirm 16 KB alignment for both ABIs. Never commit
signing material. Record actual device, IME and TalkBack results separately.

Exercise both launcher entries and the legacy account extra after Android
changes. Invalidate stale input connections on focus and lifecycle changes.
Test composition replacement, deletion, unsupported input and failed edits
with AndroidIme TLC, the JVM harness and native tests. Never log field values.

Keep host-specific instructions in scripts/platform_guides.py. Preserve older
field anchors, sidebar discovery, search and sitemap entries. Label every
preview with its capture environment. Never describe a simulated viewport
as device evidence. Run scripts/test_platform_guides.py after building _site.

For Pages releases derive entry URL versions and SRI from the same final bytes.
Keep the independent ui/ export byte-identical. Run scripts/test_docs_cache.py
under Chromium to exercise stale assets at the /gpui-c/ project prefix.

Check missing routes with scripts/test_docs_recovery.py. Serve the actual
404 response at nested paths with the configured project prefix. Verify
noindex, search, shell assets and a JavaScript-free path back home.

Keep sidebar reference groups compact on guide pages. Every catalog route
must select its own link within exactly one open group. Keep group IDs
stable, use native details/summary and connectControls, and exercise keyboard,
mobile menu reopening and search in scripts/test_platform_guides.py.

Preserve old performance fragments and raw sample links. Source new bars
from measured values, state units and comparison scope and retain visible
text for each value. Run scripts/test_performance_tabs.py and
scripts/test_docs_search.py after changing the performance or search UI.

Preserve gk-docs-theme across same-origin documentation and UI Kit pages.
Read the saved choice before paint with a versioned, integrity-pinned asset.
Only persist an explicit global theme choice. Keep per-example overrides
local and keep controls usable if storage fails. Run scripts/test_docs_theme.py.

Keep local lab results in memory and export only on explicit user action.
Do not combine incompatible frame hashes or count failed samples. Run
scripts/test_live_benchmarks.py and BenchSeries TLC after series changes.
Keep the median, retained sample count, units and measurement limits visible.

Keep the virtual-list benchmark's 4,000-offset trace and 64 passes in sync
with the live export and SeekBatch model. Count zero-duration attempts in
clock comparisons. When loader assets change, test the preceding site with
scripts/test_docs_cache.py and run scripts/check_gallery_startup.py with
both delayed and failed WASM requests. Match URL paths independently of
cache query parameters.

For #113–114, use the same pre-paint docs/kit-site/theme.js in both
documentation builds and the same dark default when no choice exists.
Synchronize a saved choice on storage events and restored pages. Include
the UI Kit preview and theme button state. Initialize demo agent metadata
after restoring global and shared URL control values. Recheck DOM, WASM
and agent agreement after a variant switch, sharing, reload and reset.

Keep the paired dashboard worker opt-in, same-origin and versioned with
pinned module hashes. Use fresh modules, one excluded warmup per variant
and four alternating measured pairs. Reject incomplete or unequal traces,
invalid intervals and mismatched profiles. Keep manual and worker results
separate. Test cancellation, failure, release pins and JSON with
scripts/test_dashboard_pairs.py. Run DashboardPairs and BenchSeries TLC.

On recorded reports and static guides, keep navigation and theme code
independent of the WASM host. Preload the versioned loader only for
immediately mounted canvases. Keep live.js in its integrity-pinned template
and wait for both the runtime and controls before the readiness event.
Run scripts/test_docs_on_demand.py and scripts/test_performance_tabs.py
after loading changes. Measure cold JS bytes separately from WASM,
compression and timing with scripts/bench_docs_scripts.py.

While the account phase is invalid, revalidate every dispatched edit of
the edited field, including a corrected field that regresses. Publish
changes to alert, ARIA, inspect(), errors() and data-gpui-state together.
Keep idle and pending edits quiet. Cover reentrant blur, repeated account
links, nested scrollers and reverse Tab. Run scripts/bench_account_alerts.py
on the generated site and the AccountEdit and FormErrors TLC models.

### Hosted kit module updates (#121)

Keep offline imports and downloadable sources intact. Pass every hosted
controller through scripts/kit_modules.py and register its runtime root in
verify_docs_site.py. Use named, single-line local imports. A child change
must change importer URLs and each document must share one agent module.
Run test_kit_modules.py, test_kit_docs.py and test_kit_cache.py with
--previous pointing to the d7eaa84 site. Exercise both a real warm cache
and a fresh context when changing the release graph. URL versions control
cache reuse. They do not authenticate imported scripts.

For #122–123 keep the shared blocking theme script small. Test both
controllers with their modules unavailable, deletion, clear, unexpected
storage values and restored pages. Use panel.setTheme(boolean) to change
the Reset default. Never run the destructive parity trace on a displayed
handle. Run scripts/test_docs_theme.py and scripts/test_theme_scenes.py
including variant remounts, exhaustion and cleanup.

For Showcase changes (#124) keep scripts/showcase.py scene and action IDs
aligned with wasm/gpui_wasm_exports.c. The six named tabs need stable agent
IDs, ARIA selection, one tab stop and a matching rendered canvas after a
remount. Test history, failed and delayed loads, retry and repeated clicks
with scripts/test_showcase.py and test_theme_scenes.py. Verify the versioned
Showcase module separately. Keep scene-specific code off unrelated routes.

### Fixed-height table demo (#125)

Scenes 3 and 111 share one paint-only table. Do not pass this borrowed
view to an owning table destructor or sorter. Keep row height (24), record
count (100000), body trim (64 or 134) and property 23 aligned across C,
the generated catalog and wasm/gpui-c.js. Maintain zero-based half-open
visible ranges, including partially visible rows. Test seek and resize
before paint, keyboard, touch and disabled boundaries with test_table_seek.py
and bench_table.py. Verify both variants, the 10-cycle mount suite and the
unchanged inventory frame hashes. Measure linear memory separately from
process memory. Keep raw latency regressions in reports.

Expose only visible inventory rows and cells. Preserve logical field IDs
across column changes, read bounds from the current C frame and retire
offscreen IDs. Keep the row and cell mirror read-only. Recalculate
WEB_A11Y_CAPACITY when changing viewport limits, row height or columns.
If inventory data becomes mutable, invalidate _tableRange on data changes.
Run scripts/test_table_cells.py with inspectors closed and measure both
DOM churn and latency with scripts/bench_table_cells.py OLD_SITE _site.

Treat inventory DOM nodes as reusable display slots. Save the ID string
before scrolling, then call inspect again. Never infer record identity from
an element reference. Limit in-place rebinding to disjoint windows of equal
size at unchanged width with read-only cells. Test float neighbors of row
boundaries in both scenes. Time scrolls without a MutationObserver, then
replay to count structural, text and attribute changes separately.

For overlapping inventory windows at fixed width, keep the group order
(table, header row with cells, data rows with cells) aligned with C.
Refresh the index and epoch for every surviving slot. Validate both axes
of inspectTableCell against inspect(id) including compact hidden fields.
The numeric ID formula is exact only within the two small inventory scene
namespaces. Use BigInt for general 64-bit IDs. Run bench_table_lookup.py
and execute the published example in test_table_cells.py.

For equal-size disjoint inventory jumps, rebuild each cell ID from the
current C row ID and the three logical field bits captured from C. Keep
the heap view local to the read-only pass. Record labels must equal row
labels. Check accessible cell names from actual browser text and the AX
tree, including compact State at the 499/500 boundary. Run
scripts/bench_table_cells.py --profile-jump OLD_SITE _site and report both
ordinary timing and the separate instrumented replay. Keep slower runs.

### Performance report navigation (#130)

Give each recorded report a stable h2 ID. Preserve existing fragments,
topic selectors and static access without JavaScript. Keep the finder
local to the performance page. Connect controls with stable agent IDs,
store no query text in metadata or history and mount the live suite only
on explicit navigation. Check the clipboard fallback, focus, browser
history, narrow tables and the existing docs search. Run test_report_finder.py,
test_performance_tabs.py, test_docs_on_demand.py and test_docs_cache.py
against the previous site. Verify finder assets and versioned kit imports.

Resolve Copy link against the active report at click time. Keep report
headings in document order outside collapsed details. Cover the sticky
toolbar offset, clamped final headings, introduction, query filtering
and clipboard denial. Do not record scroll events or mutate browser
history on copy. Run test_report_share.py, bench_report_share.py OLD_SITE
_site and the bounded ReportShare model after changing this behavior.

For #132 preserve same-tab navigation on failed persistent theme writes.
Accept only light or dark with the optional #148 baseline in sessionStorage.
Clear on successful persistence or a changed readable baseline. Recheck
on navigation, storage delivery and persisted pageshow. Never trust queued
payloads over the current value. Keep a memory choice for the document
when both writes fail. Block background activation behind modal dialogs. Test quota,
blocked stores and recovery with scripts/test_docs_theme.py on both sites.

For #133 keep task inspection read-only. A reveal must resolve a public
key against live lane membership, validate any cached position by identity,
honor editing and unavailable controls, and check ownership after focus.
Test shifted offsets, deletion, undo and remount via check_task_reveal.py.
Report retained heap and mount costs separately from navigation latency.

For #134 task mutations check identity before reusing any slot or neighbor.
Preserve a complete fallback after arbitrary earlier edits. Never pass a
missing index to splice. Test both shift directions, page boundaries and
the exact order after undo. Alternate browser launch order when comparing
builds and record tail latency alongside medians.

For #135 keep a focused task selector mounted across columns when
moveBefore is available. Test fallback teardown during blur, disconnected
and inert destinations, explicit progress attributes and keyboard scrolling
on stacked lanes. Check both immediate agent metadata and actual focus.

For #136 task drafts, keep validation quiet until Save rejects a title.
Publish the same error through the alert, ARIA, data-gpui-error, inspect
and errors before focus returns. Refresh filled state on a repeated Save
even for silent edits. Keep draft contents and lengths out of metadata.
Exercise the registry contract and check_task_errors.py on both exports.

For #137 every UI Kit field declared in agents.components.*.views.*.errors
must publish the matching data-gpui-error on the actual invalid control.
Use publishFieldError with a registry code. Clear it on correction, reset
and removal. Never copy host messages or input contents. Check the field,
ARIA, state and errors() before focus and after edits. Test changes to the
code even when invalid stays true. Update the allowlist and registry tests
together. Build the site before running test_kit_docs.py.

For calendar changes, keep one explicit day tab stop. Use the mounted
button identity and original date for selection and inspection. Retire
old month slots, reject unavailable controls and handle teardown during
blur. Run check_period_inspect.py through both kit suites and PeriodCursor
through TLC. Measure DOM writes separately from forced layout timing.

For PageUp and PageDown use the source day of the keyboard event, even
when the stored tab stop differs. Clamp only at the target month end.
Never use DOM order to choose between multiple unfocused modal dialogs.
Test ambiguity and focus restoration during month replacement together.
Do not cache or reuse a day node that a host could have modified.

For #141 and #142 test both generated headers with test_theme_loading.py
and test_docs_theme.py. Accept a click before the full HTML arrives.
Do not replace a partial label during parsing or overwrite the current
choice at interactive. Avoid unchanged writes to the preview, label and
agent metadata on persisted pageshow. Check mobile Tab exit and modal
exclusion with test_kit_docs.py before publishing both sites.

For #143 keep the CSS and matchMedia drawer breakpoint aligned. Use a
real, agent-addressable dismissal control behind the mobile navigation.
Check taps over underlying interactive content, current link focus, Tab
exit, Escape, breakpoint changes and short landscape search with
scripts/test_kit_drawer.py and scripts/test_kit_docs.py. Run KitDrawer
in TLC. A synthetic dispatch benchmark cannot validate hit testing.

For #144 keep the core docs breakpoint at 900 CSS px in sync between
the menu handler, layout and tests. Measure wrapped header height and
share it with navigation, search and the report finder. Verify agent
state, outside dismissal above a real preview, current-link visibility,
125% and 200% text, and resize with scripts/test_core_drawer.py.
The desktop toggle stays hidden and must ignore scripted activation.
Keep the compact focus-exit assertions in test_accordion_keys.py.

Check both test_component_previews.py and test_table_cells.py after
changes to table names. Cells take their accessible name from their text.
Keep the inspected label equal to that text without an aria-label override.

For #146 keep the native docs searchbox and navigable links. Read the
expanded flag on docs-search from data-gpui-state. Keep raw queries out
of metadata and URLs. Initialize hit actions before dispatch returns,
cancel clicks on detached links and preserve unchanged results. Run
test_docs_search.py and test_search_updates.py against both generated
indexes. Run DocsSearch in TLC and measure with and without forced layout
before reporting speed changes.

### Report search updates (#147)

Reuse links by report identity only. Keep exact IDs first, preserve scroll
for unchanged results and expose the first result when the order changes.
Ignore detached clicks. Publish live agent actions before input dispatch
returns. Keep Home and End available for text editing in the field.
Run scripts/test_report_updates.py and scripts/test_report_viewport.py
alongside the #130 checks. Include a resize with the last hit focused.
Benchmark the two built scripts against one unchanged report corpus.

### Gallery field validation and reset (#149)

Use publishFieldError for stable input error codes and keep visible guidance
linked with aria-describedby. Never copy masked codes or filenames into
metadata. Check formatted paste, correction, invalid drafts, keyboard reset,
native cancellation and stale handles with check_gallery_fields.py through
test_ui_kit.py. Reconcile one card on button reset and batch the whole mount
on reset(). Verify all 14 defaults and immediate agent state before timing.

### Formatted code insertion (#150)

Keep ordinary digit typing and deletion native. Check formatted text
before maxlength truncates separators. Preserve unselected digits and
reject empty replacements without moving the selection. Never log or
publish code contents. Check keyboard, paste and composition in
scripts/check_code_input.py through test_ui_kit.py. Run CodeInsertion
with TLC and compare built sites with bench_code_paste.py. Keep synthetic
dispatch measurements separate from device and system clipboard latency.

### Portable masked code field (#151)

Share code-edit.js between the gallery and otp-input.js. Never include
drafts in inspect, errors, serialized attributes, telemetry or thrown
messages. Keep the offline preview unnamed and masked. Test validation
before focus, read-only clearing, native reset cancellation, validation
after reset, replacement nodes, multiple mounts and stale handles through
check_otp.py in test_kit_export.py. Recheck the extracted archive and
generated reference. Keep geometry and color reads opt-in.

### Code input in forms (#152)

Test the two-field Enter path with check_otp_form.py in test_kit_export.py.
Keep the format demo offline. Test both the hosted UI and extracted example.
Do not submit masked drafts or advertise format acceptance as authentication.
Check native reset callbacks before and after the default action, disabled
fieldsets, read-only blur, reassignment and disposal during Clear focus.
Preserve synchronous metadata after a validity transition or normalization.

For #153 keep split resizing opt-in. Verify the static account layout,
RTL, scaled pointer motion, keyboard takeover, stacking and disposal via
scripts/test_kit_export.py. Check immediate agent state alongside ARIA.
Rebuild the site before recording scripts/bench_split.py and again after
updating the report. Keep forced layout timings separate from paint.

For #154 and #155 run scripts/test_split_touch.py on both _site/ui
and the standalone export with --site <export>/docs. Use trusted input.
Check vertical scrolling, pinch zoom, jitter, release, cancellation,
forced colors, and agent state. Keep scripts/check_split.py in the export
suite to catch focus loss on stacking and interference between instances.
Run SplitResize.tla with both temporal properties. Record benchmarks
without simultaneous browser suites and distinguish touch emulation
from measurements on physical devices.

For #156 preserve native range semantics and immediate agent metadata
after clamping, keyboard takeover and repeated input. Run check_scales.py
through test_ui_kit.py, then test_range_touch.py and the RangeGesture TLC
model. Include canceled resets and edits before the next task. Compare
with the pinned 990462d fixture via bench_range_input.py. Report separate
changed and repeated workloads, not a device latency estimate.

For #157 keep range-slider in the portable registry and its example ZIP.
Check each handle's captured identity after initial publication, live
availability and effective limits. Use check_range_owner.py and
check_range_agent.py via test_kit_export.py. Keep the owner tests for
detached initialization, immediate edits and a canceled reset following
a successful reset in another form. Run RangeOwner.tla with its cfg.
Rebuild the performance chart and report from the same measurement.

For #158 keep rating in the portable groups. Exercise check_rating.py
through test_kit_export.py and the touch and forced color checks in
test_kit_docs.py. Verify checked radios, captions, group index and agent
state after canceled click, form reset and ownership changes. Run the
Rating TLC model. Use the pinned 55d16f9 scales.js baseline for
bench_rating.py and publish the raw event samples with the chart.

For #159 keep radio group tracking opt-in. A structural change invalidates
the sibling list. Never skip synchronous capture on a repeated choice.
Run check_rating_delivery.py via test_kit_export.py and RatingDelivery
with TLC. Measure both trusted input paths against pinned 17dd4b2 files,
including the pilot when discussing tail variability. Changes to agent.js
require checking all module hashes, portable ZIPs and cached site updates.

For #160 keep scales.js as the full package compatibility entry. The
rating and range ZIPs each use only their own entry and scale-base.js.
Keep agent.js independent of star state and keep the shared reset listener
single per tree. Check transitive module hashes, standalone imports,
legacy export identity and group sizes whenever moving a dependency.
Run historical #159 measurements at a8bb94a. The latest delivery harness
uses a8bb94a as its baseline.

For #161 keep controlled star and price inputs out of silent form
restoration. Set autocomplete on each native input, never on the host
form. Test both traversal directions after edits. Verify native values,
visible summaries, ARIA and agent state together. Theme persistence is
independent. Keep HTTP cache tests separate from history traversal.

For #162 compare a memory-only theme with the session record observed
when both writes failed. A later change to the record supersedes memory.
An unchanged readable value, unreadable storage or recovery to an empty
store after a blocked read must not discard the newer in-page choice.
Use test_theme_bfcache.py to prove actual Chromium restoration. Run
test_docs_theme.py and test_scale_history.py with each available engine.
Record skipped engines explicitly and distinguish Linux WebKit from Safari.

For #163 preserve the same-tab fallback revision when comparing a frozen
page with a newer selection. Read legacy and current records and never
store user data in the record. Keep both header controls usable without
the main module. A matching root theme does not imply correct disabled
metadata, label or pressed state. Run test_theme_repair.py, the actual
cache return suite and all three restore benchmark paths before release.

For #164 keep Saved inside the existing performance finder. Allow only
known report or recorded topic IDs, in order, at most 12. Never persist
the search, full URL, benchmark output or a live test. Keep the displayed
selection stable while the panel is open and resolve it again on reopen.
Do not add a scroll listener. Keep hidden and removed actions inert.
Run test_saved_reports.py, the report navigation and on-demand tests,
TLC SavedReports and bench_saved_reports.py after changing the panel.

### Keep platform documentation current with every change (#167)

Every new or changed GPUI-C entry belongs in docs/catalog.json. Generate
every platform guide from that single inventory, including partial or
host-specific facilities. Do not infer device support from the catalog.
Preserve an individual C reference, searchable name and symbols, stable
agent link and explicit host limitations. Record actual host evidence
separately. After rendering inputs change, rebuild the GSAP-C web package,
run python3 scripts/render_catalog.py and review the PNGs and manifest
before committing them. Never refresh checksums just to silence the gate.
Run docs verification and test_platform_guides.py on every docs release.
Track the issue, measurements, proof, limitations and next steps in the
handoff and close the issue only after deployment verification.

Topic measurement menus (#166) must remain searchable by title and ID.
Keep the plain select fallback, common fragment navigation and keyboard,
touch, IME and agent semantics. Never persist a query. Test any new topic
alongside existing topics with test_report_combo.py and rerun its benchmark.

For #165 preserve saved report rows by ID until an observed removal,
including across hidden panel updates. Reinsertions must get fresh controls.
Reorder around the focused row and check the nearest replacement of the
same kind on deletion. After a storage error keep edits page-local for
the rest of the document. Never write the private snapshot back on retry.
Run test_saved_edits.py in all three engines, TLC SavedRows and SavedReports,
and bench_saved_edits.py against a verified earlier site. Report first
opening separately from edits and record both row churn and tail times.

For #168 avoid speculative creation of saved rows. Publish agent metadata
before the first click returns and preserve zero scroll on every reopen.
When changing first-open work, compare matched empty and twelve-row sites
in alternating orders using bench_saved_open.py. Preserve unfavorable
outcomes and distinguish layout cost from handler duration. Keep profiling
probes out of the shipped module and repeat saved edit tests and TLC.

## Mobile account hosts (#169)

Keep the shared form in examples/account.c and mobile snapshot checks in
examples/mobile_account.h. Exercise Android and iOS after changes to either.
Invalidate stale input across focus, geometry and lifecycle changes. Publish
stable field IDs and state without typed values. Never log keyboard input.
Use synthetic data in tests. Distinguish portable headless, SDK compile,
Simulator and physical device evidence in guides and issue updates.

## Apple evidence (#170)

Run the offline iOS launcher tests before changing the simulator scripts.
Verify the two families separately on disposable runners. Report Xcode,
runtime, CPU and revision for successful callbacks. Keep archive creation,
linking, Simulator execution and hardware evidence distinct. Check privacy
on a populated frame before submission clears the password count. A stale
or malformed marker must fail. Never print form input or marker contents.

## Native documentation images (#172)

Keep capture and input test bundles separate. Use disposable simulators
and serialize launches per device. Publish only reviewed app views with
empty fields. Record device, runtime, revision, dimensions and theme.
Verify PNG decoding, nonblank content, theme switching, agent IDs and
full-size destinations in the generated guide. Never describe app-view
renders as physical screenshots or as measurements of device sharpness.

### Native guide images (#173)

Generate and inspect both themes for every browser-capable catalog entry.
Keep the dark no-script fallback, version both PNGs and bind each card's
data-gpui-theme to the shared theme event. Never fetch both themes on
startup. Preserve link destinations, focus and filter state. Check a
cold saved light load with the docs module blocked, then change themes
from another tab. Record the initial and full gallery costs separately.

### Native catalog CI (#174)

Run `python3 -BS scripts/test_native_catalog.py` before publishing. Keep
the Native catalog workflow usable with only Git and system Python in
a public checkout. Preserve empty workflow permissions, exact revision
checks and read-only validation. Extend the per-card fixtures when
changing gallery markup or adding a platform. Never fix a stale preview
by regenerating it in CI. Run the full release and browser checks as well.

### Mapped Linux account views (#175)

Use only the private Xvfb test for account captures. Never set its keymap
opt-in on a shared desktop. Keep both themes and all states empty. Check
agent focus, the focus outline and the full X11 server RGB readback before
saving the software frame. Review the six PNGs in a new directory before
publishing. Keep server verification time separate from display latency.

### Linux backend parity (#176)

When the six X11 reference frames change, rerun the private Wayland test
with --parity and review its results before replacing the report. Preserve
the focused PID and size check, private sockets and single headless output.
Never send test input to an existing desktop. Keep only empty-form RGB
hashes and counts. Never label readback tool time as input latency.
The offline job checks published evidence. Run the live test separately.

### Win32 capture and Linux font selection (#177, #178)

Use test_account_win32 --capture only in a fresh output directory in
an isolated, unobscured desktop. Read only the fixture's client DC.
Compare all RGB pixels before saving the empty renderer frame. Keep Wine
and hardware claims separate. Preserve system text by default on Linux.
When changing the embedded atlas or either reference set, test the
default and embedded builds and regenerate the comparison from a fresh
successful run. A stale PNG hash must fail CI. Preserve the font notice.

### Win32 presentation (#179)

Keep the BGRA cache valid only after a successful blit. Compare all channels,
reuse rows only at 1:1 with matching dimensions and restore idle exposure from
the last successful frame. Rerun the private desktop repaint test, six captures,
Win32Paint and paired timings after changes. Separate CPU conversion, Wine GDI
submission and physical display results.

### Saved toolbar ownership and feedback (#180, #181)

Validate the whole connected finder → panel → list path before accepting a
Saved action. A valid row and its original parent can both be detached.
Exercise retained links, removals and the selection button after movement.
Keep copied-link feedback clear of the sticky controls. Check its actual
viewport bounds, including landscape. When comparing renderer CPU and
elapsed time use a separate profile_saved_thread.py trace and keep normal
first-click samples available. Do not compare trace and ordinary timings
as if they came from the same run.

### Web package revisions (#182)

Keep revision sampling on the build path. A configure or stamp update alone
must never change a linked module's metadata. Exercise both GSAP profiles
across two commits in reused build trees and ensure unchanged builds skip
relinking. Reject two equally stale modules as well as mixed pairs before
staging. Verify historical distributions against their own records. Keep
archive identity explicit and run WebRevision, test_wasm_package.py and
the offline supply-chain checks after changing packaging.

### Historical WebAssembly matrices (#183)

Build crossed Dialog and Accordion sites only outside the checkout, using
the pinned historical builder. Check its SHA-256 before loading it and
verify all seven artifacts. Never invent a missing GSAP profile or relax
the production package verifier for a historical experiment. Keep the
fixture revision labels. Limit the DOM-only redirect expectation to the
two old j0 cells with the exact archived adapter digest. Every other cell
must maintain matching browser and C focus. Keep short replays separate
from timing claims. See TESTING.md for both original and merged runs.

### Platform preview viewer and copy feedback (#184, #185)

Keep one ordinary reference link per entry and a separate, initially hidden
expand button for every browser-capable card. Preserve native-only links
without fake captures. Match each stable host and component ID to its
own image and docs route. Keep filtered order, theme, keyboard navigation,
mobile panning and return focus intact. Never publish typed filter text
or clipboard content as agent state. Use only the latest copy attempt for
feedback and restore the original label after both outcomes.

Run the offline catalog checks, PreviewViewer model, platform browser
suite and both preview benchmarks when changing this interaction. Verify
all light and dark frames against both packaged WASM variants before
publishing a renderer upgrade. Keep measured transfer and decode costs
separate from host rendering or display latency.

### Viewer rotation and focus (#186)

Include short landscape heights in layout checks. Keep both toolbars on
screen while the image alone pans. Preserve focus on a size control that
would otherwise disappear after resizing. A queued close event must not
undo a newer explicit focus choice. Center actual size on both axes after
a resize or image change. Keep ordinary fit mode free of geometry reads
for centering. Exercise keyboard panning followed immediately by Next.
Run scripts/test_viewer_resize.py and PreviewViewer alongside the guide
checks when editing dialog, toolbar, frame or focus behavior.

### Viewer timing comparisons (#187)

Run alternating AB and BA pairs with a fresh context for every arm and
the same decoded pixels. Preserve the first open and all repeats for
each session. Check agent state, cleanup, returned focus and extra image
requests. Report the median of paired changes separately from the two
arm medians. Keep synchronous close time distinct from time through the
queued event. Preserve raw runs, order and asset hashes. Avoid attributing
a tail change to layout without replication and a controlled comparison.

### Native catalog arrival (#189)

Keep filter setup ahead of zoom activation, reserve the final aspect
ratio of lazy account captures and let native guides resolve their
fragment independently of the main docs module. Preserve script integrity
pins and ordinary navigation when JavaScript is unavailable. Test both
default motion and reduced motion. Run scripts/test_catalog_startup.py
with the current build. Record the pointer target and click target
separately. Never substitute a programmatic click for the first touch.

### Viewer decode controls (#188)

Keep the modal open and layout work identical across decode targets.
Verify the exact published assets, restore focus and check image requests
before accepting samples. Alternate targets and build order. Keep fresh
browser launches separate from fresh contexts. Report the first pair
separately or exclude it as a declared warm-up. Never pool task probes
with primary timings. Use only relative numeric durations, fixed labels
and artifact hashes in diagnostic output. No paths, URLs, profiles or
input data. A decode promise measures elapsed wait, including scheduling.

### Native field views (#190)

Keep the five Text field cards linked to their matching `#field-{host}`.
Keep each tab, guide and full-size link addressable by stable agent ID.
Selection must track the visible panel and stay separate from keyboard focus.
Preserve fragments, theme-aware full-size links, readable no-script views
and direct links if the script is blocked. Identify every reference by its
actual renderer and capture environment. Replace portable references only
with reviewed host evidence. Regenerate the gallery request report after
capture changes and run both field and platform suites before publishing.

### Field navigation and catalog replay (#191, #192)

Remember the selected platform per section history entry. Keep fresh
section links independent of earlier visits. Exercise Home under a sticky
toolbar, traversal in both directions and reload. Retain a non-color
selection cue and 44 px fallback links when the tab script is unavailable.

When a renderer input changes, check out the exact source revision for
packaging and verify the SBOM and provenance for both profiles. Replay
the same shared catalog frames against both scalar and SIMD128 in each
profile. Only the GSAP-C build supplies the animation adapter and generates
the checked-in catalog. Keep module digest and runtime profile checks on.

### WASM dashboard comparisons (#193)

Verify both release manifests, pin module hashes and record the browser
version before comparing builds. Run comparison and identical-module
controls sequentially, without concurrent browser tests. Alternate both
module load and block execution order. Report paired ratios by visit and
pooled block percentiles separately. Always identify the timed operation
and units. Investigate order reversals before claiming a gain. Retain
reference frames, agent traces, allocation and idle/wake checks. Bind
report controls with stable IDs and verify expanded state with the keyboard.

### Dashboard lifecycle (#194)

Keep one resident dashboard per module. Separate untraced block totals
from stage probes in fresh browser processes. Count create’s default
gallery paint and group scene selection with the first requested step.
Guard the initial frame hash, accessibility trace and first-step allocation
count before and after timing. Record timer granularity and report signed
clock discrepancies. Never convert a trace gap into an attribution to
scheduling, garbage collection or a particular stage without independent
evidence. Preserve identical-build controls and failed assumptions in the
handoff. Verify both archived packages before running a comparison.

### Explicit scene mount (#195)

Keep ABI 2 create immediately readable. The optional create_scene path
must advance the time-zero clock and flush reactive work before scene
selection while skipping the gallery paint. Diagnostics needs the
previous gallery statistics. Preserve both paints for that scene and
one initial gallery paint for a default mount. Check actual frame counts
and first-frame order alongside pixels, animation, keyboard state, semantic
agent state, callbacks and cleanup. Cross old and new loaders with both
binaries in both GSAP profiles. Never infer speed from the paint count.
Measure matched releases with identical-build controls before publishing.

On the docs UI Kit gallery keep keyboard focus changes immediately visible
and stationary across pointer handoffs. Scope motion rules to that route.
Exercise a real click after keyboard pagination and independently verify
offscreen focus placement. Never hide a failure behind a forced click or sleep.

### Native guide source filters (#197)

Derive the source label, data-native-source and preview availability from
the same browser_capable flag. Keep every entry linked without JavaScript.
WebAssembly previews cannot establish device support. Keep host-specific
evidence and pending checks visible. Combine source and search with AND,
preserve the query and restrict zoom navigation to visible preview cards.
Publish stable IDs and synchronized pressed states on the buttons themselves.

### Native guide group visibility (#198)

Keep hidden on the section, individual links and card wrappers even when
CSS retains the layout tree. Test logical visibility with hidden ancestors
and inspectControl. A skipped subtree may retain stale rectangles. Test
browser find, roles, Tab, pointer targets, lazy requests and the geometry
of visible headings separately. Keep filtered groups out of normal flow.
Preserve display:none for individual misses and unsupported engines.
Do not infer a painted frame from offsetHeight or requestAnimationFrame.

### Performance chart links (#200)

When using performance_charts._figure, give charts sharing a source distinct
series keys from stable workload identifiers. Preserve IDs across copy and
timing changes. Keep the agent attributes on the actual link in static HTML.
Check link identity across hidden panels as well as the active panel.

### Native guide first paint and renderer refresh (#199, #201)

Reserve source-less themed previews, the initially hidden filter row and
hero tracks before the preview controller runs. Derive account dimensions
from validated equal-sized PNG pairs. Keep the no-script fallback single,
named and usable. Do not make an unavailable control focusable. Verify
missing previews.js independently of a delayed docs-app.js. Measure
document-relative geometry separately from viewport shifts and scroll.
Keep scripts under the existing CSP and integrity pins.

After integrating renderer commits, check scripts/render_catalog.py --check
again. A changed source fingerprint requires a genuine rebuild, even when
every reference pixel is identical. Reconcile both GSAP profiles, all
package hashes and provenance before publishing. Preserve the measured
version in historical reports and document subsequent build changes.

### Live chart scaling (#202)

Normalize positive measurements against the maximum before multiplying
by 100. Keep exact full-width assertions. Exercise ties, extreme finite
inputs and non-binary decimal values without changing downloaded results.

### Wide redraws and native rows (#203–205)

Before changing tile routing, compare GSAP scalar and SIMD128 on both
sides of the width threshold and at 1440. Keep reversed orders and
same-module controls. Publish unfavorable outcomes and keep frame,
pixel, allocation and semantic checks. Track the scalar exception in #206.
Keep native row addresses within the object even after the final copy,
and preserve alignment of both AVX-512 scale arrays in both blend paths.
Run release and instrumented builds with SIMD dispatch enabled.

### Saved action identity (#207)

Keep the toolbar, save selection, links and remove buttons bound to their
published agent IDs and primary actions. Use controlAvailability together
with the existing ownership checks. Treat metadata as a consistency check.
It does not authorize privileged actions. Test stale rows after reattachment,
changed destinations, unavailable ancestors and mismatched actions on the
real controls. Preserve unchanged selection text nodes during storage sync.
