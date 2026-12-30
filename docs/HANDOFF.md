# GPUI-C engineering handoff

Read [AGENTS.md](../AGENTS.md), [open issues](https://github.com/olgunozoktas/gpui-c/issues) and [the task template](../.github/ISSUE_TEMPLATE/upgrade.md) before editing. Start with `git status -sb` and `git log -5 --oneline`. Update this log on each upgrade. Release evidence and final commit links belong in the issue too.

## Product goals and prior decisions

- Make the C core fast and portable. Keep the optional UI kit independent. Measure real workloads against [Zed GPUI](https://github.com/zed-industries/zed/tree/main/crates/gpui) and GSAP-C integration with [reproducible workloads](../BENCHMARKS.md). Existing Linux GPU comparisons used software rendering. Physical hardware, end-to-end display latency and mobile device comparisons remain open. Require profiles before introducing a compiler or language change.
- Preserve visual quality and accessibility across themes and viewports. The original badge example exposed bitmap typography and spacing issues. Review the whole catalog using rendered controls and keyboard tests. GPUI Kit and open-design-rs are design references. Verify tool provenance and version before use. [NSH](https://github.com/longbridge/nsh) topics are inventoried in [component-map.json](component-map.json). Related examples do not establish feature parity.
- [Vercel UI](https://github.com/vercel-labs/ui) was a design reference for discoverability. The project contract lives in [catalog.json](catalog.json), the widgets themselves and [ui-kit/agent.js](../ui-kit/agent.js). Commits 5e89824, 4cc2a0e and ee50f74 introduced browser state, the optional kit and coverage checks. Commit 1f6dd88 added window deltas and mobile samples. See [prior review scope](../reports/ocr-review.json) and [publication runbook](PUBLICATION_RUNBOOK.md).
- Minimize dependency risk with reviewed pins, hashes and local distribution. Keep external assets off Pages. Treat host permissions, compiler provenance and deployment credentials as residual risks. [Alibaba Open Code Review](https://github.com/alibaba/open-code-review) delegate mode prepares review inputs. Preparation alone cannot certify code.

## Issue 1 • a207b4e to fa9332f

The existing fixed C99 header accommodates 512 IDs. Preserve it for small clients. Native windows now use [id_map.h](../include/gpui/id_map.h) with dense positions and linear probing. C99 keeps the index reusable across C and C++ projects. C23 remains the native API. Pre-reserve both banks to avoid growth in paint. The second bank preserves the published snapshot during collection. A duplicate or allocation error makes the affected frame unavailable. Compare action masks as well as state when advancing revisions. Copy borrowed data before reserve, repaint or teardown.

### Operations and constraints

| Surface | Discovery | Operations and caveats |
|---|---|---|
| Native | [agent.h](../include/gpui/agent.h) properties, action bits, revision deltas and bounds | Queue one click, focus, checked state, expansion, slider value or tab selection. Step a frame and inspect again. Sliders clamp. Pixel sampling reads composited RGBA. Custom emits are inspection-only. |
| WASM | Use the actual control's data-gpui-id, data-gpui-state and data-gpui-actions. Read instance.inspect(id) and getProp(key). | Use activate, focus, setChecked, setExpanded, setValue or select when advertised. Browser sliders reject invalid ranges. A sampled center pixel may contain text. The demo accessibility tree has its own limit. |
| [Portable adapter](https://github.com/olgunozoktas/gpui-c/tree/agent-id) | aid_inspect returns public host data including bounds and colors. | aid_perform checks revisions and dispatches ten typed operations, including text, scroll and drag. The application must implement effects, enforce policy and update revisions. |
| Android and iOS samples | Dashboard accessibility bridges | Host-side coverage only. Device-level action parity remains open in #4. |

Use stable application IDs and decimal strings for JSON. Keep the top 2³² IDs for native anonymous items. Avoid using anonymous positions for persistent actions. Never recycle a live ID across roles. A numeric ID grants no permissions. Exclude secrets and editable values from properties. An action accepted into a queue can be dropped if the target changes.

### Verification and findings

- Release-native, release, release-gsap and asan-ubsan-gsap passed 17, 16, 17 and 18 tests respectively. Run `cmake --preset release && cmake --build build/release && ctest --test-dir build/release --output-on-failure`. The expanded test initially reused modal ID 8 in a new large list. Removal was correctly absent. The fixture now uses a disjoint ID and checks 4,096 removals.
- Run `scripts/bench_agent_scale.sh` after release. See [raw frame measurements](../reports/benchmarks/agent-scale.json), [index results](../reports/benchmarks/agent-map.json) and [method](../BENCHMARKS.md#native-control-lookup). The map compared favorably with sorted pairs on these workloads. Full emission remains linear. The window test exercises one million semantic nodes without drawing them. The standalone benchmark covers up to ten million keys.
- Package web-scalar and web-simd128 together and repeat with the -gsap presets. Run web_package, web_verify and web_test on the matching scalar preset. Run `cmake --build --preset web-scalar-gsap --target docs_verify`, `python3 scripts/test_component_previews.py` and `python3 scripts/test_ui_kit.py`. The catalog contains 20 browser and two native-only entries. Chromium checks used widths 390 and 1360. The DOM test varied under load. Repeat before attributing a timing change to code.
- From specs/tla run `java -cp "$TLA_JAR" tlc2.TLC NativeAgentQueue`. TLC reached 352 distinct states without an error for two requests and one target. The model omits allocation and rendering. `bash scripts/run_antt_if_available.sh` ran [AnTT Polyglot](https://github.com/olgunozoktas/antt-polyglot) on the existing verified C kernels only. Check that the tool actually ran. `python3 scripts/review.py --base a207b4e` prepared 11 files and excluded seven for the runtime commit.

## Issue 3 • sparse custom updates from 05b68f8

Commits 90a80c4 and d2e612e add gpui_window_agent_patch. Start with the
[README paint example](../README.md#native-control-lookup) and
[paired measurements](../BENCHMARKS.md#sparse-updates-to-stable-custom-trees).
The public snapshot uses a contiguous array. Paging would change pointer
semantics or require materialization. Virtualization remains preferable if
only visible rows must be exposed. For a stable custom tree whose producer
already tracks changes, stage dirty records in the spare bank and update the
published bank after successful presentation. Keep full emission for
built-in widgets and structural changes except contiguous removal (#5, #20) and append (#19). Invalid frames block reads until a
valid full presentation. No additional runtime dependency was introduced.

Independent review caught role and parent changes, malformed emission and
a modal clearing pending errors. Tests now exercise all three and failures
in both spare-bank allocations. The initial benchmark fixture mistakenly
reset values on unchanged repeats. Its full-record verifier caught this
before any results were published. The final runs use identical toggles in
both paths. Stable RSS savings rely on lazy page commitment. See #5 for
the structural fallback cost.

Run `ctest --test-dir build/release -R test_agent --output-on-failure`,
then the full matrix above. In specs/tla run
`java -cp "$TLA_JAR" tlc2.TLC NativeAgentPatch`. The two-node,
three-revision model reached 1,580 distinct states. Recovery assumes a
successful full retry. AnTT checks the existing verified kernels only.
Alibaba OCR prepared six reviewable files and excluded six for the runtime
range. Raw results live in reports/benchmarks/agent-patch.json.

## Issues 6 and 7 • list navigation and alpha gallery

- 77dec4f adds visible row IDs for scene 110. Use `scrollToRow("11001", index)`, then inspect the visible row by its decimal string ID. Row IDs combine the list ID in the high 32 bits with a zero-based index. Offscreen rows leave the mirror. Preserve double precision past 2^24 px. Test focus, resizing, URL restore and stale IDs with scripts/test_component_previews.py. See BENCHMARKS.md for measured costs.
- Six optional web controls ship in choices, scales and steps. The gallery and search use docs/component-map.json. Keep the reviewed file list and exports in scripts/verify_kit.py aligned. Inspect changes before --update. Run docs_verify and scripts/test_ui_kit.py. Browser viewport tests leave physical touch and native parity open under #4. TLC AgentControls and UniformRows cover existing models only.
- Keep the local Alpha badge and site label until release criteria are agreed. Expand component coverage before the deferred rust-video-engine campaign. Collect new like-for-like GPUI and GPUI Kit results before preparing any X media.

## Issues 8–10 • reusable application screens

From b4bb69f. Build application flows first. Account uses shell, buttons and
local callbacks. Its two alternate screens share one layout. Period uses
UTC civil dates and persistent per-day IDs. Standalone modules work without
the docs renderer. Tests in check_account.py and check_period.py run in the
gallery and a minimal independent host. AccountView.tla checks pending and
stale completions over four view generations (60 states). It does not prove
browser or backend behavior. AnTT Polyglot covers existing C kernels only.
An experimental status cache did not improve invalid resubmission and was
removed. See BENCHMARKS.md for the final synchronous workload.

GitHub denied createRepository for olgunozoktas/gpui-c-ui. The ui-kit
branch has independent history. From a clean main checkout, verify the kit
lock, run python3 scripts/test_kit_export.py and export into a new directory
with python3 scripts/export_kit.py DEST. Compare the generated tree with
the remote branch. Parent any future update on its existing tip. Keep #10
open until a separate public repository is available. Next application
work should cover an app shell with navigation, responsive sidebar and a
complete settings form, with the same validation and privacy checks.

## Issue 11 • platform evidence

Run python3 scripts/check_account_layout.py on the generated site. Against
983baa9, Linux Chromium 156 passed 16 checks across 320, 390, 768 and
1360 CSS px, two themes and both account modes. The two smallest widths
use touch emulation. Raw data in reports/benchmarks/account-layout.json.
System fonts and responsive wrapping may differ across platforms.
Playwright downloads returned HTTP 403. Repeat with --engine webkit and
--engine firefox where those binaries are available. Follow with actual
Safari, Android and desktop device checks including IME, software keyboard
and large text. Do not equate engine tests with native support.

## Issue 12 • one source for theme defaults

From 9bf42cc. Keep the literal C constructors authoritative. The generated
section of kit.css ships inside the standalone kit. No runtime extraction,
network font or new dependency. The kit verifier rejects stale themes even
when updating the lock. Follow AGENTS.md for regeneration. The host probe
compiles theme.c independently and compares its 42 values with CSS. A
post-initializer mutation and missing mode once escaped the parser. Both
are regression cases in test_theme_tokens.py. check_theme_web.py covers
primary and danger buttons including pressed colors, account fields and
focus on both themes. Short accent is still suitable for dark-surface text.
Override the solid color pair for branded filled buttons. Older overrides
of --gk-accent alone no longer change those fills.

One concurrent 390px touch run timed out finding the back action. An isolated
repeat passed. The probe now waits for the preceding asynchronous canvas
and asserts the mode after each tap. The two successful 16-case reports
matched. Early interaction during layout changes remains part of #11.

The underlying C theme and WASM were unchanged. Native switches and tracks
need separate contrast review in dark mode. Check widgets.c against actual
rendered samples before changing non-text contrast. Device work stays #11.

## Issue 13 • native and WASM control contrast

8431de7 → ea00771. A separate rail palette preserves button contrast, public
struct layout, hitboxes and agent actions. Only exact default color
combinations select the new colors. Revisit those comparisons in widgets.c
when editing theme.c. Keep custom colors on the original path. The native
test_control_contrast checks framebuffer interiors and geometry, both
surfaces, both switch positions, idle, hover and pointer-down.
The browser probe checks idle controls in both modes. Both variants must
actually load. See BENCHMARKS.md for all samples, including slower scalar
switch results. Keep historical hashes tied to their recorded binaries.

76 native test runs passed across release, release-native, release-gsap and
asan-ubsan-gsap. AgentControls TLC covered the existing 36-state identity
model. AnTT Polyglot verified existing C kernels only. Neither measures
color. Run the pixel tests and all four package builds after palette changes.
Next isolate switch paint cost from full-frame rasterization on a quiet
machine before making any performance claim.

## Issue 14 • isolate the switch timing variation

At 23e6477 the 40-round scalar slowdown prompted a 24-process follow-up.
See BENCHMARKS.md for commands and raw data. Benchmarks only. Public WASM
unchanged. Rebuild probes in temporary trees using build_switch_probe.py.
switch_worker.mjs checks actual variants, published hashes, clock counts,
framebuffer parity and zero allocations. switch_profile.py saves collection
metadata and uses balanced positions. The switch loop was about 3 µs vs
178 µs for software rendering. No consistent scalar median slowdown was
isolated. Keep the SIMD128 tail increase visible. Next inspect redundant
pointer redraws in gpui_web_pointer and renderer dirty tiles. Compare
identical input traces and verify clicks, animation and accessibility before
considering changes. Keep full redraw and coalesced event timings distinct.

## Issue 15 • passive hover in web scenes 100–102

f86ae2e checks every emitted enabled rectangle before suppressing a passive
move in a clean instance. The platform queue also dirties on poll, so the
move is consumed before enqueue. Coordinates still update, and JS still
requests a step to flush animation and reactive work. Never extend this
allowlist to coordinate-sensitive controls or a scene whose mirror differs
from its pointer regions. Keep full redraw measurements separate by using
benchmarks/components.mjs and same-scene selection. See TESTING.md,
PUBLICATION_RUNBOOK.md and BENCHMARKS.md for reproduction and scope.

Four builds × two themes × 97 steps matched 7dc3ff8 (plain reference built
at 9674fdd). Each skipped 25 steps. Browser checks covered DOM identity,
pointer leave and temporary hiding. PointerIdle TLC explored 6,096 states.
AnTT Polyglot checked existing C kernels only. Sweeps avoided 90 of 96
paints. Crossing workloads saved none and showed variable higher paired
times. Profile the always-redraw path before extending the optimization.
The separate UI Kit branch is unaffected. Resume the application shell
and responsive navigation work described under issues 8–10.

## Next work

1. [#2](https://github.com/olgunozoktas/gpui-c/issues/2) tracks separate repository creation. The integration denied creation. Clone the independent agent-id branch, run `sh check.sh` and retain history. Verify the new remote before changing links. Keep the public headers and examples/agent-id synchronized.
2. [#5](https://github.com/olgunozoktas/gpui-c/issues/5) measured first-touch cost and added tail removal. See the native tail removal section below for the remaining full rebuild cost.
3. [#4](https://github.com/olgunozoktas/gpui-c/issues/4) tracks real-device validation and richer operations on actual controls. Start with docs/component-map.json and tests/test_agent_controls.c. Record unsupported behavior and validate delayed actions across modal changes.

## [#16](https://github.com/olgunozoktas/gpui-c/issues/16) · responsive application shell

Started at 777e222 after #9, #10 and #12. See ui-kit/app-shell.js and
app-shell.css, the usage example in ui-kit/README.md, and demo.js for
a studio with three destinations. Used the dashboard template from
[open-design-rs bfb3dcf](https://github.com/olgunozoktas/open-design-rs/blob/bfb3dcffcaf8816de241d91723e92f25c8c4f2e5/crates/ods-core/templates/dashboard.xml)
as a layout reference. No new runtime dependencies. ResizeObserver measures
the shell border box. An inline disclosure keeps navigation in flow and
avoids a separate modal focus trap. At 600 px the sidebar resumes.
Public developer keys persist across resize. Rediscover IDs after remount.

Review found duplicate slot input IDs, numeric value exposure from observing
the whole layout and activation after removing a button. Observe only the
rail and heading. Keep connectedness and membership checks before dispatch.
Callers mount and destroy their own slot controls. See TESTING.md and
BENCHMARKS.md for reproduction. AppShell TLC covered 76 states and 668
generated transitions/states including the initial cases. AnTT Polyglot
2.1.1 checked the existing C kernels only. No native code changed.
For publication export the reviewed group with scripts/export_kit.py and
verify main, ui-kit and Pages together. Device evidence remains open in #11.
A useful follow-up is a settings pane with dirty, saved, rejected and
discard states. Open a separate issue before starting that work.

## [#17](https://github.com/olgunozoktas/gpui-c/issues/17) · workspace preferences

Based on ccd609b. Used the grouped rows and sidebar pattern in the latest
[open-design-rs settings template at implementation time](https://github.com/olgunozoktas/open-design-rs/blob/bfb3dcffcaf8816de241d91723e92f25c8c4f2e5/crates/ods-core/templates/settings.xml).
See ui-kit/settings.js and settings.css for the standalone module, demo.js
for studio integration and ui-kit/README.md for the save contract. Keep
one mounted form behind a hidden container. Rebuilding from a snapshot
would require duplicating pending state and replacing control IDs.
The gallery previews a saved color scheme locally. It neither persists
settings across reloads nor sends notifications.

Review reproduced disabled retry after rejection of a whitespace-padded
name that normalized to the saved name. Keep a separate exact draft.
Restore it on rejection and never expose exception messages. Independent
tests cover two mounts, keyboard, privacy and stale completions. See
TESTING.md and BENCHMARKS.md. TLC found 176 distinct states out of 591
generated. A temporary model without the generation guard produced a
six-state counterexample. AnTT Polyglot 2.1.1 checked existing C kernels
only. No native code or new runtime dependency. Recheck distribution
on main, ui-kit and Pages. Real device evidence remains open under #11.
For the next form workflow consider a local invitation editor with
per-row validation, removal and stable keyed controls. Start a new issue
before implementation. Keep real delivery outside the demo.

## [#18](https://github.com/olgunozoktas/gpui-c/issues/18) · invitation editor

Baseline ce03dd7. See ui-kit/invitations.js, invitations.css and the
standalone group in scripts/export_kit.py. The People section of the
[open-design-rs settings template](https://github.com/olgunozoktas/open-design-rs/blob/80d1d2accd44223cf610d3fd94a2f6627e346975/crates/ods-core/templates/settings.xml)
informed the grouped rows. The studio keeps this HTML form mounted while
hidden. It previews counts only. No delivery, storage or permission changes.

Use an insertion-ordered map keyed by row nodes and monotonic mount-local
IDs. Rebuilding would discard surviving node identity. Add initializes
only new controls and the first remove button when enabling it. Removing
a row updates positional accessibility labels. Validation scans once
with a Set, flagging later duplicates after trimming and lowercasing.
This is a product convention, not a universal rule for mailbox equality.
Keep local and domain handling documented in ui-kit/README.md.

Four reviewers covered behavior, tests, the model and the benchmark.
Review found stale counts when adding during editing, hidden actions and
a metadata delay on focus. Keep the scoped refresh in ui-kit/agent.js,
live checks and equal-phase count test. TLC explored 10,200 distinct
states out of 211,241 generated. Removing duplicate detection in a
temporary model produced a five-state counterexample. AnTT Polyglot
checked existing C kernels only. See TESTING.md and BENCHMARKS.md.
Recheck all three published branches. Real-device work stays under #11.
For a performance follow-up resume #5 on the native snapshot path.

## [#5](https://github.com/olgunozoktas/gpui-c/issues/5) · native tail removal

Baseline 8a33083 reproduced the full rebuild after patches. Native custom
trees can now call gpui_window_agent_truncate during paint with the exact
revision and retained count. See include/gpui/agent.h and README.md. Reuse
the empty patch transaction guards. Stage only a count and wait for
successful presentation. Copy the removed IDs in original order to the
existing delta array. Pop the index newest first. Because insertion and
rehash both use insertion order and first-empty linear probing, an older
key cannot depend on a newer slot. No tombstones or second node array
are needed for the operation. This argument must be revisited if the
map switches to a placement policy that relocates existing keys.

Keep only an unchanged prefix with no parent in the removed suffix.
That property is a caller guarantee. Scanning the retained prefix
would defeat the intended optimization. No reserved capacity is freed.
Reject stale, mixed and widget operations. As for patches a rejected
transaction requires full emission to recover. Middle removal still
requires a full rebuild. The no-op on an unchanged count preserves the
previous delta. No WASM ABI, standalone ID header or UI Kit change.

See TESTING.md, BENCHMARKS.md and scripts/bench_agent_truncate.py.
Four independent reviews covered native and allocator tests, TLC and
implementation review. All 76 test executions passed across release,
release-native, release-gsap and asan-ubsan-gsap. IdMapTruncate reached
37,449 distinct states. AnTT Polyglot verified existing kernels only.
The first-touch gap persists for arbitrary full emission. For follow-up,
profile a versioned append operation separately with exact revision,
allocation failure and failed-presentation tests before changing the map.

## [#19](https://github.com/olgunozoktas/gpui-c/issues/19) · native custom append

Started at c6615fa after #5. Two exploratory full rebuilds after truncation
incurred 30,254 minor faults each. See BENCHMARKS.md for paired release
measurements, including the following patch, process peaks and caveats.
A retained contiguous prefix avoids moving 990,000 records. Growth in
paint could invalidate visible pointers, so reserve the total before paint.
The API is declared in include/gpui/agent.h. See the example in README.md.

src/app/agent.c reuses the empty patch guard. Only unpublished node slots
are written during staging. Check IDs against the published map and a
bounded view of the spare map. This view borrows memory, must never grow
or destroy it, and must be reset on rejection too. The initial count must
be zero. The size guard ensures no borrowed-map insertion can reallocate.
During commit insert in input order for #5 compatibility, clear action
masks and publish changed positions. A dropped frame leaves unreachable
bytes outside count and no visible IDs. Full recovery is required after a
presented error. No change to the standalone ID headers or WASM interface.

Four independent reviewers covered transaction modeling, API tests,
failure injection and implementation. Initial fixture failures exposed
assumptions about row order, widget counts and enum dispatch. Check the
actual previous view after reorder and explicitly bound test dispatch.
The separate spare-capacity test starts after only one bank has grown.
All 76 native matrix executions and two shared-only tests passed. Static
tests simulate skipped commit. TLC checked 28,732 distinct states and a
model without intra-batch duplicate detection failed. AnTT Polyglot
checked existing kernels only. See TESTING.md for model limits.

Follow-up #20 profiles stable ordered middle removal separately.
Determine whether a bulk move plus index repair beats a full rebuild
without breaking borrowed views or #5 reverse deletion. Open an issue
and compare moved-index and removal deltas before adopting an API.

## [#20](https://github.com/olgunozoktas/gpui-c/issues/20) · ordered custom removal

At cd23cd8, middle removal required a full second bank. The new
gpui_window_agent_remove_range stages a revision and interval only.
After presentation, copy removed IDs, undo insertions newest-first or
clear a dense index, move the suffix and replay in payload order. When
the affected part is at least as long as the prefix and slots are at
most four times live size, clear and replay. This heuristic avoids
scanning an oversized reservation on small edits. It is not a measured
optimum. Truncate shares the commit helper. Keep finite properties,
unchanged geometry and surviving parent links. Fall back to full
emission on reflow or recovery. The portable headers and WASM ABI
are unchanged.

Four independent checks covered API equivalence, allocation denial
and discarded collection, probe modeling and implementation review.
Review identified an incomplete initial model and stale shared output.
The revised model checked 332,402 distinct states. Reporting replayed
prefix records as changed failed the mutation test. All 76 matrix runs
including ASan/UBSan and two shared tests passed after rebuilding,
with the new symbol exported. AnTT Polyglot covers existing kernels
only. See TESTING.md and BENCHMARKS.md for reproduction.

The paired middle speedup was 7.43×, but the 40.1 ms median is still
too slow for 60 Hz. For the next performance experiment compare prefix
replay from the compact ID array against rereading node payloads. First
run the paired baseline with scripts/bench_agent_range.py. Preserve
collision and later truncate behavior. No device parity inference.

## [#21](https://github.com/olgunozoktas/gpui-c/issues/21) · gallery startup

At 8982392 the asynchronously mounted renderer and its state pushed
the entire gallery down. Chromium usually adjusted the scroll offset,
masking the problem. With scroll anchoring disabled the original
recovery button center missed on all eight successful loads. See
BENCHMARKS.md and scripts/check_gallery_startup.py for the matched
fixture. An early experiment replacing styles.css invalidated its
integrity hash. Discard those runs. The committed probe changes only
scroll behavior in the test page and waits for a centered target.

Keep both variable-height blocks after the HTML examples. The first
gallery shortcut now leads to #kit-playground. This increases manual
scroll distance to the canvas but avoids guessing a reserved height
across different widths and scenes. The demo keeps the picker disabled
until initial render, shows a static hint for missing JS, gives a
readable WASM failure message and focuses email on same-mode links.
The optional standalone package excludes demo.js. No package or native
API change. Checked the latest open-design-rs dashboard reference
d70435429cf415ddbabbfccddd49e0376b15ed82 and retained existing tokens.

Four independent reviews covered focus, fallback, responsive layout
and the test itself. Added checks for keyboard submission, pre-load
overflow, picker gating, state and JS failure. Both themes passed at
four widths with successful and aborted responses. Also checked the
direct playground link and repeated login navigation at 390 and 1360.
The existing AgentControls TLC run covers stale scene actions only
(36 distinct states). AnTT Polyglot checks existing C kernels. Neither
models DOM geometry. Actual devices and cross-engine coverage stay in
#11. Next, test account navigation with large text and a reduced visual
viewport. Keep physical software keyboards and IME separate.

## [#22](https://github.com/olgunozoktas/gpui-c/issues/22) · account text and focus

At dafcdfb, fixed text sizes ignored changes to the document root and
the toolbar covered fields on reverse Tab. Relative sizes in shell.css
and account.css allow larger text and line boxes, retaining the default
44px input height. The gallery header scrolls away at heights up to
480px. At other sizes the account focus handler checks the real toolbar
bottom. An initial focus-dependent header passed the traversal checks
but direct navigation put the email field below a short viewport and a
repeat click lost focus. Replaced that approach with the height rule
and explicit field visibility checks. Keep testing same-mode links.
Static standalone hosts own their navigation and scroll management.

Four independent checks covered focus, CSS, metadata and test design.
The final fixture includes invalid submission before centering, reverse
Tab, password visibility, retries, both modes and repeated links. See
TESTING.md and BENCHMARKS.md for commands and matched results. Reviewed
open-design-rs settings.xml at d704354. Confirmed the standalone export,
scalar and auto UI Kit, startup and layout suites. AgentControls TLC
checked 36 states for existing action handling. AnTT Polyglot checked
existing C kernels. Neither proves browser geometry. The optional
screenshots stay under build/visual. No snapshot stores typed data.

Next, reproduce the review finding on toggling visibility while waiting
for a host callback in [#23](https://github.com/olgunozoktas/gpui-c/issues/23)
using scripts/check_account.py. Actual keyboards and device work stay
under #11. Do not infer OS scaling from changing CSS root font size.

## [#23](https://github.com/olgunozoktas/gpui-c/issues/23) · password visibility

At 12efcbc the capture listener ran before the reveal handler, so pressed
was stale until observer delivery. A deferred sign-in left reveal enabled.
Tab and Space could re-expose the field and the empty field could remain
in text mode after success. A new check failed on synchronous reveal.

In ui-kit/account.js use the existing binding to refresh just the button
after a user toggle. The submit listener already masks before validation.
Disable reveal in the same update as the inputs and submit, and ignore
disabled or inactive activation. Recovery remains available. See
BENCHMARKS.md for the comparison with synchronous whole-form refresh.
Programmatic clicks do not measure user-perceived latency. Standalone
account group size is 26,895 bytes, up from 26,652.

Four independent reviews covered keyboard navigation, agent metadata,
the model and regression coverage. Added callback-entry assertions and
a keyboard switch back to a fresh login before old completion. Scalar
and auto gallery checks and standalone export passed. AccountVisibility
TLC explored 63 distinct states. A temporary mutation leaving the button
enabled failed Locked. AnTT Polyglot checks existing C kernels only.
See TESTING.md for abstraction limits.

Next, [#24](https://github.com/olgunozoktas/gpui-c/issues/24) tracks a
separate issue found in review. At 390 and 1360 CSS px, native reset
cleared an email field but filled stayed true after a task. Start with
a failing fixture in scripts/check_account.py. Separately profile idle
input events that refresh an unchanged form. Keep validation flags
accurate when the overall form status stays invalid.

## [#24](https://github.com/olgunozoktas/gpui-c/issues/24) · native HTML reset

At 6eb0227 reset cleared email but left filled true. A microtask saw
defaults for form.reset() called from JavaScript yet old state for
pointer and Enter activation. Use one capturing listener per bound
document or shadow root. Capture binding identities for form.elements,
including external controls. On a timer task check cancellation,
connection, binding lifetime and membership before reading live values.
Deduplicate writes to fields separately from owning radio groups.
The listener is removed with the last explicitly destroyed binding.
Rebind after changing roots. Programmatic changes without events outside
this reset window still require refresh().

Account reset clears stale validation and remasks a revealed field.
Newer submissions and visibility choices take precedence. Cancel native
reset during a pending host request to keep the draft available for
retry. Custom settings and invitation controllers retain their own
canceled reset behavior. No dependency or WASM ABI change.

Four independent checks covered native events, lifecycle, the model
and browser fixtures. Initial fixes missed outer group state and left
an untouched field invalid after reset followed by an immediate edit.
Both now have regressions. The final TLC model uses one shared delivery
and checks 1,396 distinct states. Mutations publishing defaults instead
of live state at remount and delivery failed their respective properties.
AnTT Polyglot checked the existing C kernels only. See TESTING.md and
BENCHMARKS.md for commands, size growth and the small-form tail cost.

Standalone export passed. During concurrent checking, the prior #23
keyboard fixture once missed focus on Recover after Tab at 1360px.
Twelve isolated repetitions and an unchanged full rerun passed on
390 scalar and 1360 auto. Cause not established. Recheck under load.
Next profile idle account input updates in scripts/check_account.py,
preserving immediate validation, reset ordering and the pending guard.

## [#25](https://github.com/olgunozoktas/gpui-c/issues/25) · account edits

At cfcaed0, a second nonempty input event produced four mutations even
when the form remained idle. Input capture already publishes filled.
Keep the rendered phase in account.js, skip form work on idle input
and revalidate active errors. If one clears while another remains,
refresh the corrected field before returning. A message can change
without changing validity. Keep full updates on submit, settlement and
reset. See scripts/check_account_edit.py and TESTING.md for a regression
that failed on the original password field and checks both correction
orders, status messages, metadata, focus and keyboard editing.

Four independent reviews covered events, model, fixtures and measurements.
The initial timing harness mounted two versions with duplicate counters.
Separate shadow roots now keep the label and alert references independent.
The benchmark runs three fresh processes because single-run tails varied.
See BENCHMARKS.md for paired samples, code size and limitations.
AccountEdit TLC checked 35 distinct states. Removing the partial correction
refresh failed Synchronized. AnTT Polyglot covers existing C kernels only.

The intermittent #24 pending keyboard assertion recurred at 1360 px.
All 16 isolated attempts left focus on BODY after disabling the field,
though Tab then worked. A first fix checking only BODY missed browsers
still reporting the disabled field at the time of update. Anchor focus
on the named form during a callback if the prior control became disabled
and focus has not moved elsewhere. Do not move focus back after a user
navigates away. The revised isolated run showed FORM and then Recover
16 times. This does not establish the original intermittent trigger.

Final scalar and auto gallery checks, standalone export, AccountEdit,
AccountVisibility and FormReset passed. The standalone account group
is now 30,715 bytes uncompressed. Next, replace the static Projects
definition list inside the gallery app shell. Start by capturing
ui-kit/demo.js showStudio("projects") at mobile and desktop widths and
checking the latest open-design-rs dashboard and board references.

## Issue 26 • project browser from db20389

Forma Studio previously exposed three static rows. See the [old panel](site/projects/before26-1360.png),
[new grid](site/projects/after26-1360.png) and [compact list](site/projects/list26-390.png).
Reviewed the board and dashboard templates at open-design-rs b097a6e.
Use the [projects group](../ui-kit/README.md) on the independent ui-kit
branch, or load /ui-kit/#example-projects. The HTML module snapshots
recent order, uses native controls, keeps stable nodes and moves only
the affected row on pin. No new dependencies or changes to native/WASM.
All cards remain in memory, even when filtered. This trades scale for
stable control identity and simple keyboard navigation on small teams.

Four independent contributions covered the model, standalone tests,
measurement and visual review. Tests caught hidden and inert ancestor
activation. Guard actions and clear the search on disposal. Logical
margins prevent pin overlap in RTL. Hide artwork in narrow list mode.
Rechecked 320 and 1360px at 200% root type with 48 unbroken characters.
No horizontal overflow. Linux Chromium viewport checks cannot establish
physical display or cross-platform parity (issues 4 and 11).

Run scripts/test_ui_kit.py against the rebuilt site and scripts/test_kit_export.py
for standalone coverage. scripts/check_projects.py exercises two scopes,
stale actions, labels, query privacy, keyboard, sorting and cleanup.
TLC ProjectBrowser checked 6,112 distinct states with three keys, two
status groups and abstract search subsets. Tracking focus by position
instead of key failed a separate negative check. The model excludes DOM,
actual strings and platform behavior. AnTT Polyglot verified existing C
kernels only. See BENCHMARKS.md for the full DOM scaling limit. Next,
bound mounted cards and compare the same workflows with explicit paging.

## Issue 27 • optional project paging from df89493

The full grid kept every filtered card. Add pageSize to mountProjects
to limit attached cards. Preserve the existing default for small sets.
See [desktop](site/projects/after27-1360.png), [mobile](site/projects/list27-320.png)
and [integration notes](../ui-kit/README.md). Reviewed the dashboard at
open-design-rs 95f3c27. Six cards per page in the demo, twelve in the
paired measurement. Use BENCHMARKS.md and scripts/bench_project_pages.py.
Search and sort still operate on local records. Card creation is deferred.
The list delegates actions, drops departed references and reuses the actual
pin button across pages. The same stable ID can later identify a fresh node.
The app must resolve the current node before invoking it.

Independent tests found that a detached navigation button still moved
pages. Now recheck button ownership, connection and visibility. Visual
review found the gallery toolbar covering Menu at 320px. Allow it to
scroll at 360px and narrower. Rechecked the 320px capture. Use
scripts/check_project_pages.py via both gallery and export suites.
TLC ProjectPages explored 18,688 distinct states for five keys, page size
two, arbitrary filters and two orders. A mutation keeping the old page
after pinning failed. Browser tests cover stale references and real focus.
AnTT Polyglot covers the existing verified C kernels, outside this HTML change.

Remaining friction from visual review: a long mobile grid forces scrolling
back up to navigate. At 84 pages sequential navigation also takes many
actions. Next design a compact end-of-list navigation and direct page
selection. Keep stable IDs distinct and check focus and traversal costs.

## Issues 28 and 29 • distant pages and host resets from 4d80bd6

A 1,000-project portfolio with pageSize 12 previously took 83 Next actions
to reach page 84. On narrow screens even the six-card demo required
scrolling back to the top to advance. Add a bounded jump field, Go and an
end-of-list pager to the existing HTML projects group. Keep the unpaged API.
See [mobile](site/projects/list28-320.png), [desktop](site/projects/after28-1360.png),
[usage](../ui-kit/README.md) and [benchmarks](../BENCHMARKS.md).
Reviewed open-design-rs dashboard and board templates at 95f3c27.
Use text with a numeric keyboard hint so the generic numeric publisher
does not mirror draft values. Validation announces the allowed range.
Only current page and total go into navigation metadata.

Four independent contributions covered journey timing, keyboard and
agent tests, the bounded model and visual review. The list thumbnail CSS
also hid pager labels at 200% type. Scope thumbnail styling to card
descendants. Keep both arrows on a single line in narrow layouts.
Rechecked RTL at 200–420px container widths, regular and double type.

A form.reset() probe during integration left an empty query with one
filtered card out of nine, a blank jump field and one page. After the
default action, reapply live filter and sort values and preserve newer
input drafts. Ignore cancelled resets, moved controls and disposed mounts.
Now three cards are visible on page one of three. Do not move a mounted
component across owner forms. Destroy and remount it.

Run scripts/check_project_jump.py and scripts/check_project_reset.py via
scripts/test_ui_kit.py and scripts/test_kit_export.py. TLC covered
ProjectJump (125 distinct states), ProjectPages (18,688) and FormReset
(1,396). A missing invalid-submit error failed a separate mutation test.
These abstractions exclude parsing, physical input and actual DOM focus.
AnTT Polyglot 2.1.1 covers existing C kernels only. No native UI or
WASM changes. Next consider replacing the static My tasks list in
ui-kit/demo.js with a reusable keyboard-accessible board.

## Issue 30 • My tasks from 4d42404

The [three static rows](site/tasks/before30-1360.png) are now a
[three-column board](site/tasks/after30-1360.png) with a [mobile editor](site/tasks/edit30-320.png).
Review the [standalone API](../ui-kit/README.md) and /ui-kit/#example-tasks.
Used the board and dashboard in open-design-rs 1250381 as design references.
The optional HTML module ships through the tasks group on the ui-kit
branch. No change to C/WASM, new packages, remote assets or persistence.

Use one editor to avoid competing drafts. Disable other task controls while
editing, and refresh metadata synchronously for all affected elements.
Enter commits a trimmed single-line title. Escape discards the draft.
Use native select for moving without dragging. Delegate card events to
the lanes. Move live nodes, issue new local keys monotonically, reserve
original keys and restore deletion history with a new node and the same ID.
Only the latest deletion can be restored. Do not treat IDs as authorization.
The form attribute isolates controls from enclosing application forms.

Independent review identified ambiguous DOM ID separators and RTL summary
order. Use colons outside the key alphabet and auto direction for text.
Tests include separate instances, hidden/inert actions, validation, retry,
200% text, cancellation, undo, outer-form events, stale references, remount,
key reuse, navigation drafts and the CSS threshold. Run scripts/check_tasks.py
through scripts/test_ui_kit.py and scripts/test_kit_export.py. TaskBoard
TLC passed 20,339 bounded states. See FORMAL_VERIFICATION.md for scope.
AnTT Polyglot checks the existing C kernels only.

Profiling pointed to changing the fieldset disabled state and focusing
a distant card. At 900 records deferring offscreen content helped, but
the early threshold penalized moving cards on medium boards. Keep the
original trial in reports/benchmarks/tasks-early.json. The final rule
applies above 96 per column. This is a heuristic, not a device-independent
optimum. Keep all controls in the DOM for this version. See BENCHMARKS.md
and scripts/bench_tasks.py. Next investigate bounded per-column paging,
focus after crossing a page boundary and the cost of locking large boards.

### Task paging and gallery links (#31, #32)

The default board retains all controls. A positive integer pageSize keeps
only a window per lane mounted. Global counts, keyed moves and undo survive
page changes. Use scripts/check_task_pages.py via both kit test suites.
TLC checked 1,831 distinct TaskPages states and caught an incorrect undo
mutation at depth six. The model abstracts browser focus and timing.
See BENCHMARKS.md for small-board regressions. Profile edit tail latency next.
On narrow screens native fragment alignment placed the shell above the
toolbar. ui-kit/demo.js now measures the nested offset. Recheck fresh and
repeated links with scripts/check_studio_links.py at 320, 390 and 1360 px.
[Desktop](site/tasks/after31-1360.png) · [Mobile](site/tasks/light31-390.png)

### Separate documentation (#33, #34)

The core guide starts with a native build, a dashboard and a WASM scene.
Its search index omits unrelated gallery topics. The old /ui-kit/ gallery
keeps its own index. Historical UI Kit metrics are grouped at the end of
/performance/ and expand for existing fragment links. Native examples
were built locally and produced dashboard.png and button.png.

The [UI Kit site](https://olgunozoktas.github.io/gpui-c/ui/) follows the
shadcn/ui pattern of showing working examples with copyable source.
Edit docs/kit-site and scripts/kit_examples.py, regenerate both sites and
verify the ui-kit branch docs/ tree matches _site/ui. Archive hashes
provide reproducibility when compared against a trusted commit. The
browser examples do not establish native device parity. Check #10 for
repository status. GitHub denied createRepository on this installation.
The owner subsequently provided an empty public olgunozoktas/gpui-c-ui.
Publish the same verified export to its main branch and gpui-c:ui-kit.
Check Pages configuration independently of Git push access. Retain the
portable /gpui-c/ui/ route for existing links.

### UI Kit finder (#35)

Search ranks titles above categories, so workspace returns Workspace
settings before category matches. It moves the same native anchors and
keeps their agent IDs, focus order and aria-current. The previous
implementation copied href into IDs. Public keys now identify controls
and downloads publish a download action. Refresh input state on clear.
The slash shortcut defers to editors. Escape returns from a sidebar
search to Menu on narrow screens. Run scripts/test_kit_docs.py after
building docs. Check assistive technology announcements on devices next.

### Invitation error timing (#36)

On f647e7a a synchronous requestSubmit moved focus before agents saw the
error. Reproduced via scripts/check_invitations.py. Refresh changed inputs
before moving focus, including duplicate errors resolved by removing an
earlier row. The role handler skips redundant email checks while invalid.
Hosts must dispatch input after assigning an email value. A subsequent
role change alone will not report a silent edit. Submit still rechecks
every address. Tail removal can skip relabeling when multiple rows remain.
See FORMAL_VERIFICATION.md, BENCHMARKS.md and the invitation editor docs.
Next measure visible input latency with mixed valid and duplicate rows.

### Account request cancellation (#37)

At 7bb4287, switching modes from a blur handler while entering pending
could invoke the old callback with cleared inputs. Recursive teardown
could remove the same form twice. Reproduce with check_lifetime in
scripts/check_account.py. Validate and snapshot the payload before
disabling controls, then check the view again after both focus boundaries.
Give each dispatched handler a fresh second argument containing signal.
The original payload stays unchanged. Existing one-argument callbacks
work. Forward the signal to a cancellable host request when applicable.

Detach the old view and clear its fields before aborting. An abort handler
may synchronously replace the new view or destroy the whole mount. Ignore
late resolutions and rejections. The offline example performs no network
requests. See AccountCancellation.tla, BENCHMARKS.md and issue #11 for
remaining device coverage. Next test with host-owned focus dialogs on
WebKit and Android before making cross-platform focus claims.

### Agent refresh ordering (#38)

On 57745bf the split layout and account form each watched the same
controls. Each full refresh published the live state, then both observers
repeated work. The account now shares the layout binding. It survives
mode changes and only the layout destroys it. A full refresh consumes
prior observer records at entry. A partial visit never consumes them.
Also initialize nested roots even when the host is itself a component.
A stale binding can no longer overwrite metadata after a rebind.

The new regression in scripts/check_agent_refresh.py runs in both test
suites. Keep the during-visit mutation test. An observer queue drained
after traversal can lose changes to a control already visited. The
performance harness counts control aria-busy reads separately from timing.
Next check physical-device latency and user-perceived focus behavior (#11).

### Notification inbox (#39)

Added a local HTML module for workspace notifications. The standalone
[example](https://olgunozoktas.github.io/gpui-c/ui/inbox.html) has nine
component groups in its surrounding catalog. See ui-kit/inbox.js and
inbox.css for the implementation. The legacy gallery uses #example-inbox.
[Mobile light](site/inbox/inbox39-390.png) · [Desktop dark](site/inbox/gallery39-1360.png)

The component copies public records, indexes unread keys and only mounts
one page. Mark all read applies to the full snapshot. All-mode toggles
retain the actual button. A filtered removal moves focus to the same
slot when available, the last remaining slot otherwise, or the filter
when empty. A detached button reinserted at its old position initially
passed key checks. Now require the current map entry to be that exact
button. See scripts/check_inbox.py for the regression and both test
runners for integration. Automated review also covered RTL and large text.
This module neither delivers messages nor persists choices. See
BENCHMARKS.md for the 100,000-item case. Next profile filtered deletion
cost and design a host-backed data API before handling unbounded streams.

### Unread page cursors (#40)

The b6b926b inbox filtered all keys on every entry to Unread. It also
shifted the suffix for a filtered removal. The new implementation keeps
ordered records, one byte per read flag and a stack of offsets for the
current unread traversal. Only validation requires a temporary key set.
Each page stops when full. Marking the first visible item read advances
the saved scan position to avoid repeated scans of the same cleared prefix.
All and bulk read reset the stack. Empty last pages pop a single boundary.

The invariant assumes earlier pages cannot change while on a later page.
Invalidate boundaries if adding live host updates or remote data. A sparse
gap may require scanning the whole flag array. Mark all fills the array.
See InboxCursor.tla and scripts/check_inbox_cursor.py for rank and reference
checks. The browser fixture mutates the caller's records after mounting
and covers gaps of 4,096 entries. See BENCHMARKS.md for host variability,
including slower bulk actions. Next measure sparse repeated removals and
memory retention before adding a server-backed mode.

## Issue 41 • host-paged inbox from 6f0040f

A local snapshot still copies every item. The optional source in [inbox.js](../ui-kit/inbox.js) lets the application supply only the visible page. See [the contract](../ui-kit/README.md) and the offline example in scripts/kit_examples.py. Wait for ready before reading totals or selecting rows. The provider owns stable keys, ordering, counts, authorization, persistence and clamping after changes. Cancellation cannot undo a server write. Retry reads authoritative state.

Independent review found two lifecycle cases. Publish mount ownership before aborting the old request since abort handlers can synchronously remount. Hold focus on the status during pending navigation even when the disabled control briefly retains focus. Never take focus back from another control. scripts/check_inbox_source.py drives delayed and out-of-order replies in both test_ui_kit.py and test_kit_export.py. Run test_kit_docs.py for the live keyboard example and bench_inbox_source.py for the local comparison. See FORMAL_VERIFICATION.md for the bounded model. The change affects browser modules only. No C kernel changed for AnTT. Next measure a host with realistic latency and reconcile concurrent edits across clients before making service-level claims.

## Issue 42 • agent updates from 9cc0d9e

A fieldset disabled change inside a binding left descendant metadata stale.
Visit that subtree on delivery and rely on :disabled for the first legend
exception. This covers changes observed inside the bound host. External
ancestors still require an explicit refresh. Derive the scope token only
for new identities and run input-specific selectors only for inputs.
The expanded check_agent_refresh.py caught the old behavior on a stale
site. test_ui_kit.py now checks every unmodified public module against
its source before launching Chromium. The generated demo embeds WASM
hashes and stays outside this byte comparison.

Run scripts/bench_inbox_binding.py with the pinned baseline in Git history.
Both sessions showed lower unchanged scan medians. A trial cloning static
row shapes had inconsistent paired Next results and was discarded. The
50-row Next regression remains open for profiling. Separate DOM creation,
style and layout before attempting another optimization. No C or WASM
kernel changed for AnTT. See BENCHMARKS.md and FORMAL_VERIFICATION.md.

## Issue 43 • long notification pages from 6bced84

Use scripts/bench_inbox_layout.py with the base commit available. It
instruments only a temporary copy, traces the main thread separately and
compares two fresh Chromium sessions with alternating programmatic Next
trials. See BENCHMARKS.md for the results and limits. A trial with all
rows eligible for deferral forced repeated layouts while querying visible
geometry. Keeping the first ten eager avoids this in the measured viewport.
Full geometry scans still cost more, so the feature is opt-in.

The long RTL keyboard test caught an offscreen focused button after
estimated heights changed. inbox.css restores ordinary flow whenever the
inbox has focus and for print. scripts/check_inbox_long.py exercises the
10/11 boundary, opt-in validation, print, two themes, long labels, stale
actions and keyboard navigation in both the site and standalone suites.
Existing source tests cover delayed updates. No C kernels changed for
AnTT. The open-design-rs reference was refreshed to d49f6a2. Next test
real scroll anchoring, screen readers, tab and pointer frame latency on
other engines and devices before considering broader use.

## Issue 44 • current inbox controls from 90fb2d2

The #43 full geometry cost motivated a targeted lookup. mountInbox now
exposes inspect(fullButtonId, options) for the current page and fixed
buttons. Row lookup and click handling share the key, element and slot
check. The existing map stores the live row and slot alongside the button.
No new index of off-page notifications is kept. A separate small map
covers the fixed controls. See ui-kit/README.md and the inbox API page.

Independent review reproduced background activation behind showModal()
and an inert host missed at a shadow boundary. Check the focused modal
and walk through shadow hosts for inspection and clicks. A live dialog
collection handles body focus without a repeated document selector.
This is not authorization. Hosts remain responsible for application
overlays and inaccessible shadow trees. No generic DOM object or
notification text is returned. Metadata-only requests skip geometry
and computed style. Exact bounds can still force layout.

Run scripts/bench_inbox_inspect.py, test_ui_kit.py and test_kit_export.py
after rebuilding the site. check_inbox_inspect.py covers snapshots,
clones of public identity via stale elements, moved rows, modal, fieldset
and shadow behavior. check_inbox_source.py covers delayed transitions.
InboxRequest models ownership of abstract row keys. Browser-only work
did not change a C kernel for AnTT. Next evaluate a shared lookup API
for other modules with keyed controls, including modal stacks and
cross-engine focus. Preserve public string IDs and explicit actions.

## Issue 45 • task and project inspection from 852a439

Task boards and project browsers now share the inbox inspection contract.
Examples in scripts/kit_examples.py use sprint:move:t1 and studio:pin:p1.
Resolve current IDs in each component before inspecting the live control
in agent.js. Fixed entries retain their original parent. Task lookup uses
the existing record map. Projects index only instantiated cards, removing
entries on page eviction. Nonpaged filtered cards remain mounted but
hidden. Check slot order as well as identity. In unpaged boards deleting,
moving and undoing renumber the affected suffix. Select snapshots report
only a zero-based index. No typed text is included.

Review found that reordering a card could leave a stale action available,
and descending through shadow focus could lose an enclosing native modal.
Tests in check_task_inspect.py and check_project_inspect.py exercise these
cases alongside fieldsets, focus, paging, pinning, privacy and remounts.
The shared helper does not implement host authorization, CSS hit testing
or custom modal stacks. Run test_ui_kit.py, test_kit_export.py and
test_kit_docs.py after generating the site. See BENCHMARKS.md for the
two Chromium runs. Investigate the observed task mount regression in #46
before applying this strategy to more modules. No C or WASM kernel changed
for AnTT. open-design-rs reference HEAD remained d49f6a2.

## Issue 46 • task board setup from 60f23b7

The #45 reproduction showed slower task mounting, but rotating the old
and current modules with an identical control did not consistently
reproduce that attribution. The trace showed independent opportunities in
grouping and copying all keys. tasks.js now validates and groups records
in one pass, trims each title once and checks map growth for duplicates
before replacing a live board. Keep original CR/LF rejection, title limits
in UTF-16 units, stable lane order and invalid remount behavior.

Instead of a full second key set, check the live record map while allocating
and reserve deleted canonical local-N keys only while their suffix exceeds
the counter. BigInt keeps decimal suffixes exact. Discard a reservation on
Undo or when passing the key. The first insertion may still scan a long
contiguous run of supplied local-N keys. This tradeoff needs its own
interaction measurements. No changes to agent lookup or UI styles.

Run scripts/bench_task_setup.py with the two pinned commits in history.
See BENCHMARKS.md for startup, retained heap and the 100-card limitation.
TaskKeys models one mount and check_task_keys.py exercises real DOM keys
including 42-digit suffixes. Browser-only changes had no AnTT C kernel
to verify. Updated the open-design-rs reference checkout to 9e4e612.
Next measure first insertion on dense local-N data and separate rendering
and binding costs on wider pages. Keep the keyboard and stale ID tests.

## Issue 47 • dense task creation from 7e5f9ad

First Save used to generate and probe every local-N string up to the
first free suffix. An eager bitmap reduced dense creation latency but
charged sparse imports too. The shipped version waits for 32 consecutive
collisions within one allocation. It then indexes the low range of live
and retired canonical numeric keys. An imported key stays occupied even
if deleted. Generated keys are behind the cursor. After the final word,
resume exact BigInt and map checks for higher suffixes. The 2 MiB cap is
on the optional bitmap only. Short sparse runs stay on the direct path.

See scripts/bench_task_add.py and BENCHMARKS.md for results and limitations.
check_task_dense.py compares to a lifetime history with shuffled and gapped
data, including deleted keys on both sides of the bitmap boundary before
and after installation. Rebuild the site before the browser suites and
run TaskKeys after edits. No C kernels changed for AnTT. The reference
checkout for open-design-rs was updated to 7fe99d2. Next investigate
the cost of triggering a full scan after a short dense prefix followed by
a very large sparse tail. Keep noncanonical slugs out of the bitset.

## #48 · Form inspection from 954389e

Extended #45 to mountSettings and mountInvitations. Read the real
data-gpui-id via inspect(id, options). Components retain owners and phase
locally and pass a validated slot to inspectFormControl. Reset replaces
invitation IDs. Renumbering preserves them. Discard keeps settings IDs.
The invalid flag reports published aria-invalid, so it may be false before
submit. Host code can read DOM values independently. Four independent
passes covered each form, the lifecycle models and code review. An extra
aria-pressed on a host field now cannot expand the form response schema.

See BENCHMARKS.md and FORMAL_VERIFICATION.md for measurements and bounds.
Verify the kit lock, rebuild the site and run test_ui_kit.py, test_kit_export.py
and test_kit_docs.py. No new dependencies or C kernel changes for AnTT.
Checked open-design-rs at f45a85e. Next examine account forms including
password visibility and recovery. Ensure snapshots never reveal password
length or callback messages. Measure the index overhead on invitation row
creation and retirement separately from lookup. Track standalone access
under #10.

## #49 · Account control inspection from ef5a3a0

mountAccount now resolves inspect(id, options) inside the current view.
The per-view map holds five login or three recovery controls. Switching
back to a mode deliberately reuses its IDs. The lookup must resolve the
fresh node even if an earlier form is reinserted first. Only reveal
reports pressed. Phase follows the current status and invalid reflects
published field errors. No callback or input data is needed.

Four independent passes covered exact response fields, view identity,
model runs and code review. Review reproduced an ownership mismatch
when a submit button targeted another form without moving. Check el.form
and regression-test reassignment, missing owners and restoration. The
privacy check makes input value reads throw with the password visible.
The standard TLC runner now includes AccountView. See BENCHMARKS.md for
the --account command and FORMAL_VERIFICATION.md for the model limits.

Verify the kit lock, rebuild the site, run test_ui_kit.py, test_kit_export.py
and test_kit_docs.py. Reference open-design-rs revision 93f4b20. No new
dependencies or C kernels for AnTT. Next extend native form ownership
checks to settings and invitations while preserving inspection of the
settings status span. Measure the cost of creating and retiring row slots.
Keep tracking standalone repository access under #10.

## #50 · Form ownership and invitation rows from 2b7c805

Centralized native form ownership in inspectFormControl for settings,
invitations and accounts. Preserve ownerless status spans. Build a new
recipient off-tree to avoid observing every child insertion. Start at
the final row and renumber backward through the deleted row's successor.
Leave earlier labels untouched. Keep duplicate validation in insertion
order. Four independent passes covered form ownership, row sequences,
bounded models and implementation review. Review found detached rows
can skew numbering. Reject removal when the list count differs from
the live map. Host reordering or equal-count substitution is unsupported.

See BENCHMARKS.md for paired timings and FORMAL_VERIFICATION.md for the
new InvitationLabels model and mutation check. Verify the kit lock,
rebuild the site, then run test_ui_kit.py, test_kit_export.py and
test_kit_docs.py. Reference open-design-rs at 8cfcf9e. No C kernel changes
for AnTT. Next measure large invalid-list edits separately. Preserve
case-insensitive duplicate promotion and native syntax validation when
exploring incremental updates. Track standalone access in #10.

## #51 · Incremental invitation validation from 087324e

The invalid phase used to rescan the whole list per input. Keep ordered
groups for valid normalized addresses and an entry per owned field.
Repair at most three messages per event and track the error count to
leave invalid feedback. Drop the private index on the last correction,
reset and destroy. Structural changes while invalid and every Preview
rebuild from current DOM values. Row IDs never include addresses.

Four independent passes covered the full-scan oracle, lifecycle tests,
a bounded TLC model and implementation review. Review confirmed silent
assignments can leave live feedback stale. Dispatch input or change per
field. Preview is authoritative. See FORMAL_VERIFICATION.md for the
mutation test and BENCHMARKS.md for the 10-row preview regressions and
500-row gains. Verify the kit lock, rebuild the site and run test_ui_kit,
test_kit_export and test_kit_docs. Reference open-design-rs at f322e75.
No changed C kernels for AnTT. Next compare lazy index creation with
eager grouping on small forms. Measure first correction, repeated preview
and large same-address groups before choosing a threshold. Standalone
repository access remains tracked in #10.

## #52 · Invitation preview from d05847c

Supersedes the unconditional preview rebuild in #51. Check the shared
form path once, then the exact owned row paths, native form associations
and role values. Reject reordered controls before reading addresses.
Only reuse an invalid index after checking every normalized address and
distinguishing malformed from blank. On mismatch validate the whole
list. First preview and invalid structural changes still build groups.
Keep eager grouping for edits. Delaying index creation would move work
to the first correction and requires separate measurement.

Four independent passes covered dense duplicates, guard tests, TLC and
code review. A broad selector prototype had inconsistent timings and
rejected unrelated hidden helpers. Direct path checks replaced it.
Review also prompted a separate guard pass before address reads.
See BENCHMARKS.md for --preview timings and FORMAL_VERIFICATION.md for
the retry invariant. Verify the kit lock, rebuild and run test_ui_kit,
test_kit_export and test_kit_docs. Reference open-design-rs at 88bf914.
No C changes for AnTT. Next isolate visible focus cost, initial preview
and silent edits near the end of a large form. Track standalone access
under #10.

## #53 · Published errors and visible preview from d00982a

Call editor.errors() for published {id, code} pairs. Use inspect(id)
for details. Codes are required, malformed and duplicate. Check phase
before concluding that a form passed. The list omits targets rejected
by inspect and does not include draft text. A retry with a changed field
now reuses the validated prefix and first mismatch reading while rebuilding
group membership for all rows. This avoids a second value read for every
unaffected earlier control. The operation still walks the list.

Four independent passes covered public errors, prefix read counts, the
bounded model and implementation review. Baseline failed the single-read
check. New code passed. Review exercised 3,000 mixed edits and retries.
See BENCHMARKS.md and FORMAL_VERIFICATION.md for visible timings and
model bounds. Run the kit lock check, rebuild, then run test_ui_kit,
test_kit_export and test_kit_docs. Reference open-design-rs at b5b7dd4.
No changed C kernels for AnTT. Next profile the first-preview regression
before specializing that path. Measure bulk errors() enumeration against
individual queries, then consider a shared contract for settings and
account forms. Continue standalone access tracking under #10.

## #54 · Shared field errors from 89ad1e8

Settings, login and recovery now follow #53's errors() contract. Keep
codes in component state as part of field validation. Workspace names
publish required or too-long. Email publishes required or malformed.
A password can only publish required. Inspect the original ID before
reporting it. An empty array cannot confirm success. Check phase for
rejected settings saves and account failures. Hidden or replaced fields
are omitted and callback messages never enter results.

Four independent passes covered settings, accounts, bounded models and
review. A queued reset must preserve feedback from newer submissions.
See FORMAL_VERIFICATION.md for the FormErrors mutation and BENCHMARKS.md
for sparse versus dense enumeration. Verify the kit lock, regenerate
the site and run test_ui_kit, test_kit_export and test_kit_docs.
Reference open-design-rs fetched at 2968243. No C changes for AnTT.
Next move the field error contract into public component metadata so
agents can discover supported error codes without executing examples.
Keep the initial visible invitation preview regression from #53 open
for profiling. Track standalone repository access under #10.

## #55 · Portable registry from 2069a43

Read ui/src/registry.json on Pages or registry.json in the ui-kit branch.
Version 1 adds agents alongside files and groups. The nine exported groups
cover ten scoped views. scripts/kit_registry.py supplies static declarations
to both the generator and the component docs. The browser test allowlist
is independent. An unknown shape fails export. Live tests catch a missing
method, view or error code. Keep registry.json in SHA256SUMS and out of
its own files map. Require a trusted release before relying on digests.

Four independent passes covered real mounts, form errors, model checks and
review. Project mounts require onOpen. Initial full tests caught missing
link identities and absent state on newly identified task/project roots.
Use verification scopes on discovery links. Task roots expose total and
done. Project roots expose total and matches. Counts update on moves and
filtering without exposing titles or queries. The README clone example
uses the published ui-kit branch while separate access is tracked by #10.

Verify the lock, regenerate the site, run test_ui_kit, test_kit_export
and test_kit_docs. See BENCHMARKS.md for artifact sizes. Reference
open-design-rs at 3a9f349. No changed C kernels for AnTT. Next extend
discovery to the gallery-only components, keeping native and web
availability distinct. Preserve the first-preview investigation in #53.

## [#56](https://github.com/olgunozoktas/gpui-c/issues/56) · choose a target before dispatch

Starting from f177b10, keep agents.version 1 stable for the nine portable
groups. scripts/platform_registry.py builds a separate platforms.version 1
from component-map.json, catalog.json, component_contract.py and agent.h.
Join by explicit view and module. Never join WASM and native controls by
display name. A null gallery group means no portable recipe. Resolve route
against siteBase in a trusted release. Native symbols map to the declaring
header individually because gpui_window_paint_text belongs to app.h.
Query runtime action masks before invoking controls.

Independent checks covered gallery navigation, native declarations and
exports, TLC models and code review. The two account modes lacked real
fragment targets. A gallery-local observer now tracks form replacement.
Rapid fragment changes could leave an example offscreen, so align it on
hashchange and check intersection with the viewport in Chromium. Rebuild
the full site after changing demo.js to refresh script integrity. Run
test_ui_kit.py, test_kit_export.py and test_kit_docs.py after regeneration.
See BENCHMARKS.md and FORMAL_VERIFICATION.md for scope. Design reference
open-design-rs 24d8123. No new dependency.

Next add per-device evidence for native controls and validate action
availability against live backends. Preserve the #53 first-preview work.
The separate repository push dry run returned HTTP 403. Track access in
#10 and keep publishing the verified ui-kit branch in the meantime.

## [#57](https://github.com/olgunozoktas/gpui-c/issues/57) · focus transfer on Linux X11

Baseline 401f534 passed headless checks but a new assertion reproduced two
focused records after Save → checkbox. The immediate-mode renderer had
already emitted Save before checkbox activation. An independent review
found the disabled-source case too. The native window now corrects the
staging node through the existing ID index and restores the old quad's
unfocused colors and border by index, including tab pills. A culled
quad must never overwrite the preceding primitive. The optional mirror
uses a slot and ID without retaining a tree pointer. Scratch space is
constant per window. Replaying paint could duplicate application work.

CMake registers test_agent_x11 when X11, Xvfb, xvfb-run and xauth are
available on a native build. tests/agent_x11.h observes the window in an
isolated X server and reuses tests/test_agent_controls.c for all six
actions and a control ID above 2^53. See BENCHMARKS.md for reproduction.
Independent passes covered Xlib, masks, TLC and the native diff.
Release with GSAP passed 20 tests, release without GSAP passed 20 and
ASan+UBSan passed 21. Set VK_DRIVER_FILES to Mesa's lvp_icd.json for
software Vulkan when the default loader skips test_vk_offscreen. A build
with X11 disabled passed the headless contract. Scalar and SIMD128 modules
rebuilt byte-identically after isolating native decoration handling.
The design reference was open-design-rs 86d7d62.

Next reproduce [#58](https://github.com/olgunozoktas/gpui-c/issues/58)
when a host opens a modal before a queued action is painted. Clearing
metadata after painting cannot undo callbacks. Preserve legitimate actions
that open their own modal. Real devices, other display servers and #10
remain separate work.

## [#58](https://github.com/olgunozoktas/gpui-c/issues/58) · host-declared native modal input

At 8125eeb, queue Save and open an external dialog before the next frame.
The old button ran while the background was painted. Resetting the index
in the overlay came too late. An immediate-mode callback cannot predict a
later overlay, and a second paint would replay application code.

Native hosts declare the topmost overlay on transitions and before controls.
See README.md, agent.h and animated_dashboard_scene.c. Changing the ID
cancels an outstanding request. During paint compare the declaration, the
overlay reached so far and the last presented scope before consuming an
action. A zero-ID legacy overlay needs a separate presence bit. Empty the
published tree when a declared overlay has not arrived. The API cannot
reverse earlier callbacks. The host still owns pointer routing, focus and
any separate mirror. New code should use unique nonzero IDs. The queue
and activation path now reuse each ID lookup to check its action mask.

Independent passes covered the dashboard regression, queue model, dispatch
review and legacy zero-ID behavior. Reproduce with test_agent_controls,
test_agent_x11 and test_platform_acceptance. Release GSAP, release native
and ASan+UBSan with Mesa software Vulkan passed 20, 20 and 21 tests.
The X11-off headless contract also passed. Both WASM variants matched
the prior hashes. Chromium checked 20 scenes at two widths, the standalone
export and all nine docs previews at both widths. Regenerate the registry
size report on native API changes. See BENCHMARKS.md for the mixed timing
result and FORMAL_VERIFICATION.md for the bounded model. Design reference
open-design-rs 3d4faee. No added dependency.

Next investigate X11 tail variance with CPU scheduling and server timing
separated. Verify focus restoration when nested overlays reuse a control
ID and when the host replaces an active dialog. Device access and separate
repository publication in #10 remain independent.

## [#59](https://github.com/olgunozoktas/gpui-c/issues/59) · retained X11 presentation

The 1f315bd backend ignored Expose while idle and sent a full image on each
checkbox flip. XClearArea reproduced the missing restoration. The backend
now handles a poll batch with one full resend of the last converted image.
A new or resized image always uploads in full. For equal sizes compare
converted rows from the two outer edges until a difference is found.
Convert and send the enclosing band, with a full-origin fallback beyond
signed 16-bit destination coordinates. This uses the existing XImage
without another framebuffer, public ABI change or renderer damage hints.

An earlier one-pass comparison wrote every row, improved submission and
worsened observer p95. The final outer-edge approach avoids writing
unchanged outer rows. See BENCHMARKS.md for paired reproduction, reduced
checkbox latency and the dense-frame regression. Keep the wrappers in the
static benchmark only. The attached executable hashes identify this run.

Independent passes covered exposure, renderer assumptions, TLA+ and the
diff. Release with GSAP passed 20 tests, release without GSAP 20, and
ASan+UBSan 21. Mesa llvmpipe supplied software Vulkan. X11-off controls
and shared-only X11 also passed. Check the performance table and download
at 390 and 1360 px. Design reference open-design-rs 86d76e3.

Next isolate continuous dense animation from the repeat workload, profile
larger windows and compare a direct full-frame path before extending this
optimization. Retain the sparse and exposure regressions. Device-specific
timings and the separate UI Kit publication in #10 remain independent.

## [#60](https://github.com/olgunozoktas/gpui-c/issues/60) · continuous X11 updates

The #59 alternating dense/repeat test left open the cost of consecutive
different frames. See BENCHMARKS.md for the balanced three-build experiment
and paired controls. GCC 14.2 portable release-gsap generated scalar loops
at 9daba17. Expressing the red/blue swap as XOR of the differing bits enabled
packed shifts and XOR in both the boundary scan and conversion. The source
remains portable C23 with unchanged storage, dispatch, ABI and WASM path.
A hard-coded ISA or a separate dense-mode heuristic was unnecessary here.

Independent reviews covered compiler output, burst timing, TLC and the diff.
The common Xlib wrappers live in benchmarks/x11_calls.h. Keep both benchmark
targets and the tests in sync when preparing earlier builds. Tests include
all red/blue pairs, odd strides, sparse upload and idle restoration. Release
GSAP and native passed 20 tests each. ASan+UBSan passed 21. X11-off controls
and shared X11 passed. Software Vulkan used llvmpipe. Verify the two tables
and downloads at /performance/#x11-motion on narrow and wide viewports.
Design reference open-design-rs 86d76e3. No added external dependency.

Next investigate the observer tail separately from Xlib submission.
Retain #60's full-motion samples as history. Check a different compiler
and machine before generalizing. Nested modal focus restoration and #10
remain independent.

## #61 · Native dialog focus and pointer isolation

Reviewed from ca5f5ad. A bare ID could light up a different button in a
nested dialog. Pointer hit testing also bypassed the input queue. The kit
now checks the declared layer and the owner of the raw host ID. A staged
node index clears the previous built-in focus even for a non-actionable
dialog. No public ABI change or new per-widget allocation. Reassigning the
same ID after declaration intentionally changes ownership. Reusing an
overlay identity preserves its owner until the host explicitly changes it.

Use examples/animated_dashboard_scene.c for one-layer return policy.
The host owns nesting, overlay identity, eligibility and custom pointer
tests. Revalidate the opener only after the fade. The demo controls are
always enabled and hidden sidebar targets are dropped. Custom mirrors must
be cleared if the layer changes after emission. A mismatched declaration
during paint schedules one more frame so a snap close cannot strand the
old pixels. The renderer never replays the callback within a frame.

Four independent reviews covered the model, baseline, dashboard and final
diff. The last review caught covered CTA hover and reduced-motion dismissal.
Release with and without GSAP passed 20 each, ASan+UBSan with GSAP 21,
shared X11 and X11-off controls passed. Vulkan used llvmpipe. Both WASM
binaries matched the published inputs. See ModalFocus, BENCHMARKS.md and
/performance/#modal-focus. Design reference open-design-rs aa4632d.
Next address #62, stable keyboard traversal across registration order
changes. Track separate UI repository publication in #10.

## #62 · Stable keyboard traversal and selected tabs

Baseline e986077 reset the second stop on the first registration even when
the list was unchanged. begin_frame now saves the active 64-bit ID in the
last unused slot. A sentinel marks a pending match. Compare before writing
the final slot to keep all 256 entries, constant work per registration and
the existing public layout. No heap allocation. A missing frame forgets the
ID. Early traversal overrides pending restoration. Legacy duplicate stops
are retained and the first matching ID restores. Use unique IDs in apps.
The ring is per traversal group and independent of the large agent index.

Pointer activation now focuses a selected tab without reporting a change.
Native and browser tests check semantic state. Browser tests also compare
document.activeElement and the painted state after activate and select.
Scene changes clear stale C focus and switching to the three-tab gallery
drops an invalid fourth selection. Clamp raw tab properties to the available
range. Four independent reviews covered the failing baseline, edge tests,
TLC and the patch. The last review identified stale DOM and scene focus.

Use scripts/bench_focus_ring.py with the previous archive retained outside
the tree. Read BENCHMARKS.md for small-group overhead. Validate the public
downloads at /performance/#focus-ring, /agent-id/#keyboard-order and
/components/tabs/. Design reference open-design-rs d1fbe81. Continue with
#63 for horizontal keyboard navigation and keep #10 separate.

## #63 · Direct keyboard access to the WASM tab preview

At 6e099b6 the tab buttons lived inside a closed inspector, lacked connected
panels and all took sequential focus. Scene 106 now mounts a named tablist
and four panels. gpui_web_tab_text_ptr returns the same public example text
used by the renderer. The docs position transparent buttons over C hitboxes
so users see a single set of controls. Keep the module and loader together.
On deployment verify scene changes, resize, both color modes and keyboard
access with the inspector closed. Local IDs are scoped by instance. Generated
DOM IDs link tabs and panels and must never become persisted agent IDs.

Tab activation resolves by ID in C and updates the keyboard stop immediately.
Repeated actions share presentation. inspect() describes the last painted
state. Check it after stepNow or the next frame. The generic click path
remains for other scenes. Four independent agents covered the model, tests,
timings and code review. Review reproduced stale focus after non-tab clicks
and redundant scene selection. Both have regressions. The site generator
also leaked a benchmark loop variable into release labels. Keep the catalog
version check in verify_docs_site.py. Design reference open-design-rs d1fbe81.
Continue with accordion #64. UI Kit publishing permissions remain in #10.

## #64 · Accordion headings and answer state

At a40be8d the second answer shared extra_options[0] with checkbox and
switch scenes. Scene 107 now uses undo_expanded (property 22) independently
of expanded (10). IDs 1020 and 1021 remain local to the instance. C handles
absolute writes and toggles against pending state. A redundant absolute
write returns success without changing focus. Read bounds via inspect()
after presentation. Keep the WASM files and loader together.

The preview positions transparent native buttons over the C hit targets.
Each heading owns one button. The connected region uses the same C answer
as the canvas. The overlay updates on expansion and resize. Four agents
covered TLC, implementation review, browser regressions and timings.
Review found rejected pointer hits falling through to raw clicks, inert
focus and a stale pending click after a miss. Test those paths on both
group types before generalizing the shared input code. The browser matrix
covers two live instances, canvas fallback and explicit roots. It does
not establish screen reader or hardware parity.

Design reference open-design-rs 3df3dfb. See #66 for single-click costs,
#65 for dialog lifecycle and #10 for the standalone repository. Keep
the current kit export separate from the WASM demo.

## #65 · Dialog focus and keyboard navigation

At 93e1419 the catalog opened scene 108 on load, while the C demo started
closed. Opening from closed required two paints and left Cancel unfocused.
Align both defaults and use the C state transition before painting.
Mirror 1031 as a native modal with a C description and two child buttons.
Use document ownership for GPUI activation between dispatch and paint.
Never dispatch a delayed action using only a reused number.

Four agents covered TLC, independent browser checks, measurement and
review. Review reproduced three failures fixed here. A canvas child
dialog had no layout, a backdrop click lost focus and batched transitions
could leave Archive focused instead of Cancel. The default mount now
places the modal beside the canvas. The docs use an explicit mirror and
align its controls to the C bounds. Inspect both paths after changes.
Design reference open-design-rs 6dd7c91. Chromium viewport tests leave
screen readers, device testing and embedding in host modals unverified.
Continue with the matched accordion baseline in #66. Standalone kit
publication still depends on #10.

The disabled accordion test once failed during concurrent runs because
a hover frame could replace the temporary disabled flag. Apply the flag
in pointerdown capture before the app handler and verify capture ran.
Track the dialog burst p95 and matched profiling in #67.

## #66 · Visible accordion comparison

The earlier inspector-only comparison could not isolate the cost of
visible controls. Keep the headings visible and use the same browser
and viewport across revisions. See BENCHMARKS.md for the matched run.
Four agents reviewed focus and layout, ran formal checks and extended
the typed control regression test. Design reference open-design-rs b54e108.

Use scoped refresh for each changed property so a sibling mutation is
not discarded. Size and layout containment are local to the absolutely
positioned overlay. Only the second top changes on first-answer toggles.
A remount or width change still reads every coordinate from C. Keep C
validation on every activation and skip browser focus only for the
already active element in its own document or shadow root.

Next profile dialog latency in #67 and attribute the extra paints and
narrow burst costs in #68. Test host callbacks that replace a dialog
during focus or showModal before broadening dialog embedding support.
Standalone kit distribution remains tracked in #10.

## #67 · Shadow spans and dialog focus callbacks

Four agents covered the independent pixel reference, focus regressions,
formal checks and layout inspection. Design reference open-design-rs
b54e108. The native dialog can synchronously move focus while opening,
closing or restoring the opener. A host callback that destroyed the app
caused a null write. Replacing the scene during close could overwrite the
new checkbox snapshot. Validate dialog identity and epoch before resuming
and skip outgoing frame callbacks after teardown. Exercise all six cases
in scripts/test_dialog_keys.py. Measure the open overlay before writing
input properties. The closed opener uses the unscaled canvas coordinates
shared with tabs. Revisit this if the docs start scaling the canvas.

Shadow coverage depends only on the row when both endpoint pixel centres
lie within the horizontal inset. The positive outside distance is constant
there and negative distances saturate. Use the existing SIMD blend,
retaining scalar corners and opaque cover skips. The independent fractional
fixture checks 40,777 pixels and catches a one-pixel truncation. For the
paired browser test, blur both restored openers before the next sample
so one instance cannot accidentally change the focus ring of its peer.

See BENCHMARKS.md for the visible comparison. Time the verified files
with page-local measurement wrappers. Editing injected module source
invalidates the integrity digest. Keep release verification intact.
The SIMD128 burst tail remains open in #69. Continue with #68 for
accordion drain attribution. Standalone kit permissions remain in #10.

## #68 · Passive pointer events on Accordion

After the last real click the mouse rests on the second button. Toggling
the first answer by ID moves the second heading between y=146 and y=182.
When it returns beneath the mouse, Chromium delivers a canvas leave.
That cleared an already empty C hover and invalidated a clean scene.
Use the existing two-bound membership check on scene 107. Keep storing
the coordinates, polling animation and honoring dirty frames and press
transitions. CSS handles the visible overlay. Direct hosts still paint
C hover on either header, including after layout changes.

Four agents traced the baseline, added hover coverage, reviewed the
change and checked TLC and AnTT. Design reference open-design-rs b54e108.
Use the --trace comparison in BENCHMARKS.md. The reversal between
sessions matters because a fixed alternation otherwise labels every
follow-up as an agent issue. No extra paints remained, but synchronous
burst medians rose. Track focus and timing in #70. Continue with #69
for the dialog tail. Standalone UI Kit publishing remains in #10.

## #69 · Dialog controls at first focus

The previous docs page positioned buttons in onFrame. Native showModal
and explicit opener restoration had already delivered focus by then.
A host reading the button rectangle during focus could see a different
location from the painted C control. Keep the opt-in dialogOverlay
mount setting for a separate overlay aligned to the unscaled canvas.
The top layer uses document coordinates. Read the canvas rectangle
before DOM writes and assign absolute bounds from C before either focus
transfer. Use the active element of the control's root to avoid focusing
Cancel again inside a shadow root. The default standalone mirror and
canvas fallback require no special positioning.

Four agents covered focus timing, first-event regression tests, model
and kernel checks, and independent experiment review. Design reference
open-design-rs b54e108. The earlier profile script now accounts for the
separate geometry read and positioning write pass. Keep historical and
new results distinct. Only the two current sites are eligible for the
release comparison. Never deploy the four locally mixed historical
fixtures. Continue with agent command costs in #70. Standalone UI Kit
distribution remains tracked in #10.
See #71 for isolating elapsed mirror time from scheduling delays.

## #70 · Accordion agent batches

Only scene 107 opts into activateMany. Read batchActions from describe()
or data-gpui-batch-actions from its canvas and buttons. Exact decimal
strings 1020 and 1021 are local to a live instance. Validate a dense
array in one pass with constant scratch. Track touched, odd and last
separately so even repetitions cannot bypass checks. C rechecks the
painted buttons and pending pointer state, then updates pending properties
and focus in one call. Use getProp immediately and inspect after paint.
There is no rollback of caller getters or host callbacks. Focus redirects
and nested commands take precedence. Retain activate for every intermediate
event. Native modal detection is best effort for inaccessible shadow roots.

Four reviewers covered integration tests, TLC, kernel checks and host
edge cases. Recheck detached canvases, CSS-hidden controls and modal
blocking when changing the mirror. Design reference open-design-rs
2d7de6d. Run scripts/test_accordion_batch.py and the #68 visible trace
alongside the paired experiment in BENCHMARKS.md. The opt-in path
reduces synchronous work. Track ordinary timing variance in #72.
Continue with #71 for dialog scheduling. #10 tracks standalone publishing.
The separate #68 trace (--samples 4) recorded zero idle and follow-up
paints. Each build also logged one outside-window paint at 1360 px.
Keep these counts separate from the measured batches.

## #71 · Dialog reads and host autofocus

Starting from 622d604, read scroll offsets and bounds in the same phase
before DOM writes. Use the property snapshot for both the canvas and the
open/close decision. A one-shot focus handler directing Cancel to Archive
reproduced an unwanted return to Cancel on the old adapter. Honor the
active live action after native show, update C focus for the next paint
and retain the epoch check for teardown. Do not pool retired nodes.

Four independent reviews covered redundant reads, redirected focus,
trace interpretation and TLC/AnTT checks. Design reference open-design-rs
6c9c531. See BENCHMARKS.md for the two experiments. Keep the controls
and traced measurements separate. The adapter grew from 47,602 to
48,205 bytes. Scalar and SIMD128 remain byte-identical at 267,822
and 275,603 bytes. Continue with ordinary Accordion commands in #72.

## #73 · Portable release parity

The ui-kit branch at 3e9086f lacked current WASM discovery including
undo_expanded and activateMany. scripts/check_kit_release.py detected six
stale paths, all registry copies, manifests or the full source ZIP.
The current export has 119 files including 76 Pages UI files. Verify
both the Git tree and the generated site whenever platform metadata
changes. Keep #10 open for the independent repository.

## #72 · Ordinary Accordion commands

The baseline committed C focus before moving browser focus, then sent
a second identical C notification for the ensuing focusin. Suppress
that duplicate only during an explicit transfer. Native clicks, nested
actions and redirects still dispatch. A separate failure reproduced
when neither the old nor new DOM focus was in the group. An outside
blur handler could divert focus before the new header received focusin,
leaving inspect() inconsistent. Read the active root after the call,
clear stale C focus and guard against teardown or mount replacement.
Avoid rewriting aria-expanded when the docs sidebar is already closed.

Independent agents reviewed callbacks, built crossed fixtures, added
regression cases and checked the formal scope. The first swapped renderer
correctly failed loader verification until the local host pins and SRI
were regenerated. See BENCHMARKS.md for the paired analyses. For release
checks run test_accordion_matrix, test_accordion_keys, test_accordion_batch
and bench_accordion_visible with --trace alongside normal browser,
parity and native gates. Design reference open-design-rs 6c9c531.
Next product issue #74 covers a standalone searchable picker. The
gallery currently offers a four-language datalist in fields.js.

Publication encountered 7510e9b on main. Merged without force and
kept the isolated JS measurements for 81254df. Use the second results
file for the merged 62611fb build. The changed renderer affected WASM
size even though workers are native-only. If another renderer update
arrives, compare artifacts before reusing any measurements.
See #75 after #74 to investigate the 390 px parked regression in the combined release.

## Issue 74 • portable searchable choices

Started on bb90b90 and fast-forwarded to 834fe5e before building WASM.
The C layout engine changed upstream. The portable browser picker has
no WASM dependency or new runtime dependency. Keep the small language
datalist separate. See ui-kit/README.md for the key-based form API.
The registry now covers ten groups and eleven views. The example is
exported as ui/combobox.zip. Use the existing kit theme and check the
narrow and wide layouts in both themes. Design reference open-design-rs
84cd318 (0.7.0), targets guide. The implementation is HTML and CSS.

Four agents worked separately on packaging, browser tests, TLC and
interaction review. Recheck read-only inputs, changed row IDs, focus
redirects, opening with ArrowUp, reverse Tab and pending native reset
before teardown. An owner may retain a destroyed handle. Clear the
validation set, result index, option rows, field and pending reset.
Do not replace the retained-handle heap probe with a dropped reference.
Run test_combobox.py, test_kit_export.py, test_kit_docs.py, test_ui_kit.py,
test_component_previews.py and test_shadow_parity.py under scripts/.
See BENCHMARKS.md for fixtures and FORMAL_VERIFICATION.md for proof limits.

Next investigate #75 at 390 px with the pointer parked. Isolate the
upstream layout change from the prior accordion observations. #10 tracks
the separate public repository. Its main branch was still empty and a
Git push dry run returned HTTP 403 despite account-level push metadata.
Check the new repo for intervening commits before any initial push.

## Issue 75 • repeat the Accordion merge experiment

Start 2211bf4. Read the #75 section in BENCHMARKS.md to regenerate the
local experiment. Do not use the old check72 directory as provenance.
Four independent reviews covered fixture sources, timing, paired analysis
and behavioral checks. Centering the same heading controls for hover
scroll. The merged preparation mode uses the published runtime inputs on
one host. It also extracts both unmodified releases. Separate probes
record step, canvas and accessibility work. The paired analysis checks
cell identity and computes interaction and synchronous step distributions.
For the #68 gate pass --trace --samples 4. The first attempt used the
default 24 samples, which produced 120 idle checks per run instead of
40. It failed the count gate. Repeated with four and retained the original
thresholds. No idle or follow-up paints occurred in the accepted runs.

The earlier parked regression did not repeat consistently. The release
change was −265 µs [−740, +462.5]. The direction varied across sessions.
Keep the focus correction. No production runtime or package change.
The public chart uses existing styles and the open-design-rs b8da55c
targets guide. See #76 next for the large combobox mount. Start with
a paired baseline and preserve the retained-handle heap probe. #10 still
tracks the independent UI Kit repository.

## Issue 76 • first interaction with large option lists

Baseline 20c3d0b with the #74 module. See the #76 section of BENCHMARKS.md
for the reproduction and limitations. Profiled copying, key validation,
case folding, index allocation and control publication. Tried direct
iteration with objects and separate growing columns before reserving
columns. snapshotOptions in ui-kit/combobox.js retains only copied values
and normalized text. It isolates the temporary validation set and uses
one insertion per key, checking the resulting size. Reserve at most 2^20
slots initially to bound sparse-input speculation. Arrays grow beyond
that and shrink to the iterator count. No search work was deferred.

Independent reviews covered option validation, source mutations, paired
timing and the abstraction boundary in Combobox.tla. Keep the custom
iterator tests, the prefix cache invariants and retained-handle probes.
The first paired run overlapped local builds and was discarded. The
separate clean run and #74 scenarios use the verified export. The new
public comparison uses the existing chart styles and the open-design-rs
eea527d targets guide. The release decision rests on consistent 100k heap
savings and the wide-view first interaction. The 390 px result remains
uncertain. Review 10k and small-list tails before tuning further.

Next product issue #77 covers the portable team directory. Start with
the table semantics, stable row identity, page selection and browser
fixtures before polishing responsive views. Keep #10 separate.

## Issue 77 • portable team directory

Started at 32c9d17. The existing C table scene stays independent.
ui-kit/directory.js and directory.css implement a browser directory
with search, status, stable sort, page selection and six visible rows.
The source index persists across view changes. Host keys and member
text are absent from agent metadata. User selection emits a fresh array
of keys in selection order. Reset is silent. Read the portable README
for the data contract. Follow the directory group through kit_examples,
kit_registry, the component map and export scripts for new groups.
The inventory now has 76 gallery examples, 11 groups and 12 views.

Four independent work streams covered packaging, direct browser tests,
TLC and interaction review. Review reproduced an empty first page,
a delayed reset erasing newer input and destruction inside a blur callback.
Initialize the visible count from the snapshot, reconcile pending resets
and guard row removal against nested redraw. Keep the reset, remount,
hidden control and blur tests. Visual reference open-design-rs 2a53901
targets guide. Checked the actual docs component at 320, 390 and 1440 px.
Narrow views keep all columns, omit initials and wrap email at the domain.
No external assets or new runtime dependencies.

Next #78. Reproduce with python3 scripts/bench_directory.py against
the verified export. The 100k sorted scan took 43–54 ms median and the
sort added about 3.6 MB. Keep mount, sort and first search in the paired
comparison. Do not trade an apparent scan improvement for a larger stall.
#10 still tracks separate repository distribution.

## Issue 78 • sorted directory scans

Started at 61e1028. Fast-forwarded to e38f4c2 before building to include
the concurrent renderer and strbuf update. Regenerated scalar and SIMD128
packages from that clean revision. The directory itself uses HTML only.
The #77 reference comes from Pages 8d630e2. Keep this separate from WASM
claims. The verified GSAP-C pin during this work is f234a8d.

A synthetic 100k probe compared scanning in display order, scanning
sequentially and sorting results by rank, and projecting byte flags.
For dense matches, rank ordering required sorting the result again.
Use a temporary byte per source row on filtered sorted scans instead.
For up to one page of prior results with the same order and status,
a normalized text extension filters only that page. Reverse each group
of equal keys after reversing the permutation on direction changes.
No new public methods or data attributes. Keep the independent browser
reference in scripts/test_directory.py. It exercises every page and
checks ties, Unicode, IME, status changes, selection and narrow-to-empty
followed by recovery. Four reviewers covered that test, measurement
design, model bounds and the runtime algorithm.

scripts/paired_kit.py and analyze_kit_pair.py now serve both paired
browser experiments. Run the two smoke workloads, the picker analysis
test and the directory measurements as in BENCHMARKS.md. The static
report lives in scripts/directory_report.py. Design reference
open-design-rs 2a53901. Keep archived comparisons distinct from the
standalone workload. Next #79 compares the active GSAP-C pin to upstream
67721f0. Check for new commits in both repositories first. No decision
to update the dependency has been made.

Sorted search and reverse were faster in all six matched sessions at
100k on both viewports. Initial sort remains expensive. Investigate
the desktop 100k combined p95 and the 100-row tails separately before
claiming an across-the-board improvement. Preserve 8d630e2 as the #78
baseline and keep the standard #77 results linked to their original source.

## #79 · Retain the GSAP-C pin

See BENCHMARKS.md for commands, paired trial and limitations. The second
clean build reproduced all eight WASM files (four harness and four full).
Keep deps, SBOM and production binaries unchanged. Candidate 67721f0 reports
2.5 in package.json and 2.0 in CMake. Its GitHub archive SHA-256
f2ff0459e53097d14a97e3a5e891558e2ae24c88a3aad7fca2395668601f3d6a
decompressed to the git archive. Deterministic gzip -n -9 digest
353e191daf8465e59e904e881730f29db318aa9621c83ab24edbca1b081ecc6b
belongs to the isolated fixture only. MIT license unchanged. Rebuild the
private core with its headers. Never reuse engine storage across revisions.
Required bytes at default capacities rose from 3,442,784 to 3,455,104.
The opaque adapter already queries this size and owns the allocation.

Independent reviews covered archives, API and ABI, formal scope and timing.
The last review prompted the active sidebar and changing hash assertions.
Both upstream suites and 505 candidate host checks passed. Both isolated
release and ASan/UBSan suites passed. GSAP disabled ran with software Vulkan.
TLC explored 1,116 distinct bridge states and 749,076 upstream host states.
AnTT Polyglot f7ad188 proved 40 GPUI and 76 per GSAP verified C kernel
with 12 and 26 assumed preconditions respectively. The host has no AnTT
contracts. These checks do not establish full adapter correctness.

Next #80 covers dbd6da1, released during this evaluation. Recheck upstream,
quantify the cost of the enlarged tween struct, and check both sides of the
four-property boundary. Preserve #79 as a historical comparison.

## #80 · Four-track cache and redraws

Keep the verified f234a8d dependency. See BENCHMARKS.md for the full recipe.
No production source, SBOM, archive or lock change. Reviewed dbd6da1 against
67721f0. Private C changes are in gsap.h and gsap_core.c. MIT unchanged,
133 blobs verified against git, deterministic gzip -n -9 SHA-256
e6af6862fa3bd398de8b027bb5a64331e1c1d9a42e888707cc069829d8f70d06.
Always rebuild with matching headers. Tween size rose from 152 to 224
bytes, adding 147,456 bytes over 2.5 at default capacity. Relative to
the pin the default engine needs 159,776 additional bytes. Scalar and
SIMD128 grew by 7,502 and 8,083 bytes respectively. Dense four-property
medians improved but dashboard redraws did not consistently win.

Independent source, behavior, formal and timing reviews. The first smoke
test caught a static gallery. Select dashboard scene 1 explicitly and
normalize its signed WASM i32 hash before comparing. Native boundary
tests check callback identity and order, reverse, cancellation, overwrite,
dirty masks, reset and recycling. All three release builds and boundary
tests passed, including sanitizer boundary runs. Reused matching #79
sanitizer archives for 2.0 and 2.5. Fresh 2.6 sanitizer suite passed.
C11 upstream 225 core and 505 host tests passed. GPUI-C GSAP-off passed
with software Vulkan. TLC explored 1,116 bridge and 749,076 host states.
AnTT Polyglot f7ad188 verified 40 GPUI obligations with 12 assumptions
and 91 GSAP obligations at the pin and candidate with 32 assumptions
each. The 76 C obligations cover gsap_verified.c. Neither the models
nor these proofs cover the inline cache itself.

Next #81 profiles the 2,138,912-byte pinned engine structure and its fixed
bulk storage. Measure before changing private capacity. Preserve public
defaults, verify any patch and prove equivalent adapter behavior.

## #81 · Private GSAP memory

Production source 195dc23 includes 7bd6958 and concurrent renderer update
35598e5. Rebuilt both profiles after merging and reran the comparison.
Follow BENCHMARKS.md for reproduction. Stock f234a8d and its MIT license
are unchanged. The original bulk hypothesis explained only 17,920 bytes.
Custom easing, path and morph arrays together occupy 2,102,304 bytes on
Linux x86-64. Reduce those three counts from 64 to one. No registration
API for them is exposed by this adapter. Keep segment limits, built-in
curves, scroll, bulk and user capacities intact.

scripts/gsap_profile.py produces a forced include in the binary directory
from the verified upstream headers. Upstream relative includes make a
search path override insufficient. Prefix private functions to prevent an
independent stock archive resolving a different layout at static link time.
The compact header digest is pinned in deps/manifest.json and checked
at configure and build. Metadata, SBOM and provenance identify the profile.
Use -DGPUI_GSAP_COMPACT=OFF to rebuild all units with stock headers.
Never mix the two profiles. The compact coexistence test links both ways.
The stock fallback retains the original unprefixed static symbols.

Four independent agents covered memory measurements, ABI, coexistence and
formal review. Production and stock release suites plus disabled release
passed. ASan/UBSan passed. Test every creation allocation failure, 1,024
bindings, 10k recycle cycles, callbacks and 48 frames with agent snapshots.
TLC distinct states were 1,116 bridge, 773,844 engine and 58 scroll. AnTT
accepted 51 declarations using temporary library mount remapping. Polyglot
proved 40 GPUI and 91 pinned GSAP obligations with 12 and 32 assumptions.
These cover bounded lifecycle and annotated kernels. Direct tests cover
ABI and layout. No proof establishes end-to-end registry correctness.

Next #82 investigates the interner in src/core/intern.c. A 64 MiB native
virtual reservation uses sys_alloc on WASM. Preserve string pointers and
capacity. Keep the 256 MiB ceiling. Treat the eight-mount report as an
experiment. The allocator keeps acquired pages after destruction and can
grow again on remount.

## #10 · Standalone repository delivered

The owner granted push access. Published the ui-kit history and exported
ce3c8a6 to https://github.com/olgunozoktas/gpui-c-ui on main. All 133 files
and 86 Pages files match the generated tree. Source edits still belong in
gpui-c. Verify both remotes on every kit change. The docs directory ships
in the repository. GitHub Pages activation via API returned HTTP 403. Keep
the current /gpui-c/ui/ site live and follow #84 for independent Pages.
Never overwrite unrelated commits if the two destinations diverge.

## #82 · Stable interning on WASM

Source 9a4b332, merged into 4a33d4b with upstream 401d078. At baseline the
linked application creates and destroys a pool but no app or example calls
gpui_intern. The 64 MiB reservation allocated that entire range in WASM.
Use 16 KiB stable blocks from the backing allocator, allocate large strings
exactly and preserve the larger unused tail. Never move published strings.
The logical limit counts 64 MiB including terminators. Block headers and
slack are extra. Native mappings remain unchanged. Probe before resizing
so duplicates remain available under allocator failure. A failed new
string can leave larger metadata tables, without publishing an ID.

Four independent contributions covered tests, CPU benchmarking, formal
model and review. The old code failed duplicate lookup at 30 entries under
injected OOM. Added checks after exact-block and oversized inserts. Native
release with and without GSAP passed 22 tests each, sanitizer 23. All four
WASM libraries passed direct C tests including 64 MiB saturation. Chromium
compared both GSAP and plain variants. X11 smoke under Xvfb rendered 23
frames with zero tracked live bytes at shutdown. UI Kit and portable docs
were tested before the SIMD merge. The final browser trace and component
checks cover the merged renderer. TLC Interner explored 2,331 distinct
states out of 15,086 generated. The bounded model abstracts byte copying,
chunk sizes and arithmetic. AnTT passed the existing verified GPUI kernels
only. See BENCHMARKS.md for throughput and slower redraws.

Next #83 starts the shared native account UI with a Linux executable,
mobile-width tests and separate real-device milestones (#4 and #11).
#85 tracks the plain WASM sixth remount loss. Do not raise the memory cap.

## #83 · First native account form

Starting from 68dca43, the X11 backend only forwarded raw key codes and
the window loop discarded text input. A narrow event hook now runs before
default dispatch. A true return consumes the keymap binding only. Detach
before freeing the context. On X11 installing the hook opts into handling
WINDOW_CLOSE. The callback must arrange loop exit outside the frame.
See examples/account_app.c, examples/account.c, tests/test_account*.c and
the [field page](https://olgunozoktas.github.io/gpui-c/components/field/).
The form uses the existing theme and renderer. The open-design-rs app
guide at edf48c9 informed the single primary task and initial email focus.

Run the release-gsap preset and account_app on Linux X11 (--light, --smoke).
Use artificial data. Printable ASCII only, append/backspace up to 127 bytes,
no selection, paste, IME, transport or real authentication. Only a count
is stored for the password in the model. Input events and visible email
are not private storage. Do not use this demo for real credentials.
Stable IDs 8301–8303 support focus and click. Labels 8304–8306 report
errors and local success. Never give agents field text. A later focus
change clears the previous caret and ring in the same frame.

Run ctest with the release, release-gsap and asan-ubsan-gsap builds.
Use VK_DRIVER_FILES pointing at lvp_icd.json for the software Vulkan test.
Xvfb checks native X events and WM protocol registration. Headless tests
cover compact, desktop, 2x, both themes and cancel/retry. Benchmarks and
reference frames are in BENCHMARKS.md. TLC AccountForm (specs/tla) checked
1,101 distinct abstract states, 15,415 generated. The model abstracts syntax
and password lengths above eight. AnTT Polyglot covered existing verified
core kernels only. Independent reviews covered tests, X11, model and focus.

Keep #83, #11 and #4 open. Next compare equivalent browser and native
scenes including error messages. The browser also has recovery and
asynchronous handlers. Normalize platform keys before enabling interaction
outside X11. macOS key codes are physical and need a window-close hook.
Wayland text delivery landed in #93. Test Windows execution, macOS, Android and
iOS with real keyboards, accessibility and touch, including short windows
where scaling down can make controls too small. Recheck on device before
claiming visual parity. #85 remains separate WASM memory work.

## #85 · Reclaim aligned WASM allocations

Baseline 8cab264 consumed whole free blocks in reverse release order.
A smaller allocation could keep a much larger payload, and alignment gaps
never rejoined free space. Repeated ordinary teardown alone reproduced the
plain 6 → 5 loss. A best-fit alternative (smallest adequate
aligned original block within the old size cutoff) retained six plain and
five GSAP in a scalar experiment. It still failed the fenced-hole reuse
check in tests/wasm_allocator.c. Choose address order, split large suffixes
and absorb the alignment prefix in the existing 16-byte header. Recover
both neighbors on release and rewind only the free heap suffix. A 16-page
growth request that exceeds the cap now retries the exact required count.
Each operation examines at most the current holes once, without allocating
metadata. Free now takes linear time in the number of holes. A long series
of alternating releases can be quadratic. This is a single-threaded runtime
for valid allocation lifetimes. A magic tag cannot validate arbitrary pointers.

Four independent contributions covered the lifecycle harness, allocator
tests, TLC and review. The review caught the near-cap false failure.
WasmHeap explored 204,082 generated and 17,246 distinct states at depth 12.
It models ten units and abstracts growth, byte copying, pointer arithmetic
and list representation. AnTT Polyglot proved 40 obligations on the
existing core kernels only. The local Alibaba OCR delegate prepares review
inputs. It does not supply an independent approval.

See BENCHMARKS.md for commands and costs. Both shipping profiles passed 48
reference steps on both targets. The browser adapter test checks actual
pixels in both canvases after a second mount invalidates the first view.
Release 23/23, release-gsap 24/24, ASan+UBSan 25/25 with software Vulkan.
Both stock/private link orders passed. Keep previous #82 measurements
historical. The per-module ceiling and slot limit did not change.

Next #87 compares same-binary and alternating controls on a quiet host.
Both timing runs showed slower active SIMD128 and lifecycle medians.
Do not infer a cause from code layout or allocation without a profile.
Continue native work separately in #83 and #86.

## Dashboard trials and virtual list storage (#87, #88)

- See [controls](../BENCHMARKS.md#dashboard-controls-87) and [uniform lists](../BENCHMARKS.md#uniform-lists-88).
  The order-controlled rerun did not establish allocator causation. Profiling pointed to eager
  creation of the 1M heights. Only the WASM scene switched to gpui_vlist_init_uniform.
  Restore gpui_vlist_init there to roll back. The native eager benchmark is unchanged.
- Null arrays with positive count represent uniform integer rows. Total and height must be
  below 2^53. Both arrays commit together on a differing edit. Check the result and retry
  after OOM. Independent review prompted tests for rounding past the final row, offsets
  rounding into the next row and a large decrease to fractional height. Public layouts,
  list node 11001 and scroll actions remain stable.
- TLC UniformMaterialize explored 852 distinct states for five rows, heights 1–3 and
  allocation failures. Floating-point edges are covered by C tests. AnTT Polyglot covers
  the existing verified kernels only. Alibaba delegate preparation produces review inputs.
- Next profile the renderer on identical sustained redraws before changing SIMD fills.
  Keep #83 and #86 open for platform input and native device evidence. A narrow Chromium
  viewport cannot establish mobile OS or native adapter parity.
- Integrated concurrent renderer work 879073b into 7d326b9 and rechecked capacity,
  timings and traces. Keep a4ec94a as the isolated trial. Check scalar redraw and idle
  timings on an otherwise idle host. See [release recheck](../BENCHMARKS.md#release-recheck).

## Redraw isolation and dashboard reads (#89, #90)

- [Workload, revisions and raw trials](../BENCHMARKS.md#dashboard-idle-89-90).
  The four archived builds separate list storage from concurrent renderer changes.
  The scalar redraw signal is stronger on the renderer branch. An unchanged binary
  varied by about 4% on active redraw. Preserve this control when retesting.
- CPU samples attributed 1,204/5,669 scalar and 1,374/5,949 SIMD128 idle samples
  to gpui_gsap_get. Skip twelve reads on clean web dashboard steps. Native code
  permits direct writes. The lab can seek immediately even while paused. Keep
  their getters and the full scheduler, reactive flush and frame trace. Revert
  the refresh check in examples/animated_dashboard_scene.c to roll back.
- Independent review covered order and timers, arc costs, the GSAP adapter and
  wake semantics. scripts/test_dashboard_idle.py compares 508 frames per variant
  across themes including 60 seconds of synthetic suspension, reduced motion,
  interruption, paused seek, reset, framebuffer hashes, agent nodes and properties.
  TLC DashboardMirror checked 972 states, assuming delivery of dirty values.
  PointerIdle and GsapBridgeLifecycle checked 6,096 and 1,116 states. These models
  abstract actual C and browser execution. AnTT covers existing core kernels.
- Next isolate flat interior tiles before arc work in src/renderer/sw_renderer.c.
  Compare exact pixels across fractional bounds, clipping, border and alpha cases
  before considering any shortcut. Keep #83 and #86 for platform verification.
- During #89 release review, a direct mobile link to the dashboard chart put the
  heading behind the sticky header. Apply the existing 8rem anchor clearance to
  headings with IDs. Check /performance/#dashboard-idle at 390 and 1360 px in
  light and dark mode. The heading top must be below the bottom of .topbar.
  #91 tracks the separate renderer experiment.

## Tile experiments (#91, #92)

The 71f3bd9 dashboard spends most scalar redraw samples in the renderer.
Tested a rounded-quad shortcut and unrolled stores independently. Rejected
both. The selected WASM experiment uses fixed-width stores for full clears
and opaque spans. Native and translucent blends retain existing dispatch.
See scripts/probe_flat_tiles.py, tests/test_scene_renderer.c, scripts/test_tile_pixels.py
and tests/wasm_tile_rows.c for eligibility and boundary checks. FlatTile models
only the rejected distance shortcut. Recheck after integrating concurrent
extreme-radius fixes from 3ac3c6f. Preserve the new corner tests on both sides.

The integrated source is cef778f. [Methods and data](../BENCHMARKS.md#wasm-tile-rows-91-92)
include module hashes and rejected diffs against 71f3bd9. The native benchmark
remained byte-identical to 3ac3c6f. To roll back the WASM-only change, revert
the src/renderer/sw_renderer.c diff from 3ac3c6f to cef778f while retaining
the extreme-radius fixes and tests. Four independent reviews covered clipped
pixel oracles, the distance model, guard assumptions and negative cases.
The existing rounded scalar reference now includes 11 additional scenes.
Odd strides, partial widths, translucent clears, exact source-over alpha and
pixel counters have a separate freestanding fixture. Compare the complete
framebuffers across all browser catalog components and the dashboard in both
themes before publishing. Each target compares 252 frames and 46,593,792 pixels.

TLC checked 24,163 FlatTile cases for the unshipped SDF alternative and 30,640
TileStores cases for overwrite eligibility and word ranges. Neither model
proves compiler behavior or floating-point blend output. AnTT covers existing
core kernels. Next revisit the scalar and SIMD128 idle shifts on a quiet host
and the SIMD128 lifecycle spread before changing allocation or scheduling.

## #93 · Wayland account input, part of #86 and #83

At 15ed829, zero-time polls missed fresh socket data, BTN_LEFT was
truncated and raw key numbers could not edit the account fields.
The native adapter now handles XKB keymap replacement, composition,
modifiers, repeat, focus and close. The public event ABI and control IDs
are unchanged. Retain the evdev code even when emitting UTF-8 separately.
A 512-event private callback buffer coalesces consecutive motion. Overflow
or connection loss returns an I/O error to avoid submitting a partial edit.
Presentation retries after buffer release without a blocking roundtrip.

Build account_app, test_account_wayland and test_wayland_keys via release-gsap
with system wayland-client, wayland-scanner, xdg-shell.xml, xkbcommon and
xkeyboard-config. For a private sysroot set XDG_SHELL_XML explicitly.
Use --wayland for interaction or omit it for X11. Disabling
GPUI_ENABLE_WAYLAND_XKB keeps Wayland --smoke and raw key events.
See BENCHMARKS.md for the private Sway fixture and process timing.

Release, release-gsap and ASan/UBSan suites passed 24, 25 and 26 tests.
The private compositor exercised empty submit, Shift+Tab, held input and
deletion, shortcut suppression, invalid retry, count reset, idle close and
display disconnect. A separate local wlr virtual pointer run clicked submit.
Sway IPC cursor commands alone did not create a pointer on the headless seat.
The repeat model explored 236 distinct states and AccountForm explored
1,101. They abstract transport, capacity, keymaps and rendering. AnTT
Polyglot verified the existing core kernels only. Four independent reviews
covered keyboard tests, the model, host integration and lifecycle issues.

Keep #86 open for Win32 and AppKit and #83 for mobile parity. The example
accepts printable ASCII, even though the backend emits UTF-8. Still test
physical input, IME, fractional scale, touch and accessibility on devices.
The browser kit remains separate. No GPU timing or cross-platform visual
parity follows from this software compositor run.

## #94 and #95 · Windows input and proportional fallback

Baseline 24a5cb5 sent control edits via WM_CHAR, split supplementary
characters, lost queued edits, and stayed suspended on restore. See
src/platform/platform_win32.c, src/app/app.c and tests/test_account_win32.c.
Raw VK codes survive. Keydown carries Tab, Enter, Backspace and Escape.
Reset UTF-16 assembly across focus changes and close. Resize and motion
coalesce independently. A genuine staging overflow fails before dispatch.
The example uses --win32 explicitly until Windows hardware sign-off.

Build win64-mingw and win64-mingw-gsap. Run test_text.exe, test_account.exe,
test_account_win32.exe and account_app.exe --win32 --smoke on a private
desktop. Tested with Wine 10 under Xvfb, Debian MinGW GCC 14, scale 1.
Packages were extracted in an isolated tool directory after checking the
Debian archive signatures and SHA-256 hashes. Wine reported unrelated RPC
and Bluetooth service warnings. No native OS or touch input was available.
Configure CMAKE_CROSSCOMPILING_EMULATOR with an absolute wine64 path.
Start Wine inside the isolated display with a separate command before
running CTest. A cold first test can hang while Wine services hold its
pipes open. The warmed suites passed 22/22 without GSAP and 23/23 with
GSAP. Linux passed 24/24, 25/25 with GSAP and 26/26 under ASan/UBSan.
The fixture targets its own thread's HWND. Independent reviews covered
key translation, tests, the model, capture and resize overflow. Win32Text
explored 529 states covering sampled UTF-16 units and reset messages.
AccountForm explored 1,101. AnTT Polyglot covers existing core kernels.
See BENCHMARKS.md for the rejected GDI experiment, pictures and raw data.

Win32 without FreeType now uses the web renderer's checked-in Noto Sans
masks in src/text/text_engine.c. Ship ui_font.OFL.txt with binary releases.
The limited glyph set includes Turkish letters. It cannot display arbitrary
Unicode or shape complex scripts. Account edits still accept printable
ASCII only. Preserve the four unchanged WASM artifacts.

Keep #86 open for physical Win32 and AppKit. Next verify Windows native
IME, screen readers, AltGr and multiple DPI settings, then compare the
AppKit close and focus path. Keep #83 open for mobile work.

## #96 · Shared portable typography

At a9162ca only web and Win32 selected the reviewed Noto masks. The Apple
and Android builds lacked a FreeType face and used a fixed 5×7 fallback.
In src/text/text_engine.c the embedded renderer now covers every engine
without a loaded face. A successful system load retains its shaping path.
The fallback has 121 glyphs. It substitutes ? for unsupported characters
and cannot shape complex scripts. Large text can exhaust small atlases.
The example's printable ASCII input policy is unchanged.

The first scalar version regressed on 26px titles. The native path now
unpacks adjacent nibbles and reuses two horizontally interpolated rows in
64-pixel chunks. No per-glyph heap allocation. Keep the compact WebAssembly
loop as the reference. See BENCHMARKS.md, benchmarks/bench_fallback.c and
scripts/bench_fallback.py. Local comparison of the 121 glyphs at 13 sizes
from 6 through 155.5 px matched 54,525,952 atlas bytes. tests/test_text.c
also samples skipped rows and wide tails against bilinear interpolation.

Release Linux suites passed 24 and 25 tests and sanitizer passed 26.
Disabling PkgConfig and Vulkan passed 21 tests and a separate sanitized
text and account run. Wine 10 passed 22 and 23. Linux ARM64 under QEMU
passed 21 using Debian signature and package checksum verification for
the isolated cross-tools. Reproduce with the linux-arm64 preset and
CMAKE_CROSSCOMPILING_EMULATOR set to qemu-aarch64 with its -L sysroot.
All four WASM builds matched the published binaries. TLC FontFallback
covered 726 cache states across two sizes, two faces and the embedded
renderer. AnTT Polyglot covers the existing core kernels. Independent
reviews covered tests, packaging, model and scaled rasterization.

Follow ports/README.md for native OFL packaging. CMake install passed
a byte check. Apple script path checks used stub tools. The Android
source path was checked without Gradle. The consuming iOS target must
include the notice in Copy Bundle Resources. Keep #11 and #83 open
until real Android and Apple builds, target bundles, keyboard input,
display scales and accessibility are verified. AppKit remains in #86.

## #97 · Native Turkish input

Supersedes the ASCII-only account notes through #96. The renderer and
offline account example share the generated list in src/text/ui_codepoints.h.
The form accepts printable ASCII and 26 additional scalars. A malformed,
unsupported or over-capacity event is rejected as a unit, preserving
validation state. Backspace removes one scalar. Email holds up to 127 bytes
and password stores only a count up to 127. The demo still has no network,
IME or international address validation. Decomposed accents are unsupported.

The X11 adapter now translates legacy Turkish and punctuation keysyms,
Latin-1 and direct Unicode. The host can deliver more characters than the
form accepts. Use CTest to run test_account_x11 on a disposable Xvfb
display. The fixture saves and restores its key map. The private Wayland
fixture uses Turkish text and Win32 tests exercise dotless i and repeated
ş input. Four independent reviews covered the model, X11, form tests and
decoder. See BENCHMARKS.md for the rejected fast path and timing scope.

Linux suites passed 24 release, 25 GSAP, 26 sanitized and 21 portable
tests. The isolated Wayland test passed release and sanitized builds.
Linux ARM64 under QEMU passed 21 and Win64 under Wine passed 22 and 23.
The four rebuilt WASM binaries matched the published files. Generated font
headers were reproduced with the pinned font and Pillow 13.0.0. A local
cross-check in both fields covered all Unicode code point encodings
(including invalid surrogate encodings) and all two-byte combinations.
TLC explored 81 AccountEdits states with abstract scalar widths and 1,101
AccountForm states. AnTT Polyglot verified existing core kernels only.
The next native-device sign-offs stay in #83 and #86. Verify physical
keyboard layouts, IME composition and accessibility before widening scope.

### #98 · Native account viewport

Starting from a195f53, examples/account.c selects tall, stacked or wide
geometry and reserves feedback space. Controls shrank to 14.67 units at
560 × 160 before this change. The form now drops pointer hits against stale
agent geometry. Tests include direct and queued resizing, 1.5×, 2× and the
576 × 165 rounding case. The account example owns these changes. The public
core ABI and the independent UI kit are unchanged.

Four independent passes covered tests, model, event handling and layout.
They exposed stale activation, a six-unit overlap and a rounding boundary.
AccountViewport checked 183 distinct states for focus and press behavior.
AccountForm and AccountEdits checked 1101 and 81. TLC abstracts geometry.
AnTT Polyglot verified the existing core kernels only. Linux release,
GSAP, sanitized, portable, ARM64 QEMU and Win64 Wine tests passed. All
six short portable ARM64 frames matched x86-64. The field page shows three
synthetic previews. See BENCHMARKS.md for the redraw regression and replay.

Next under #83 and #11, measure the 390 × 240 p95 with scheduling traces,
check real IME insets and touch on Android and iOS and run physical desktop
tests. Never use real credentials. Roll back by reverting the #98 commit
and regenerating Pages. No dependency or persisted state migration.

### #86 · AppKit follow-up after 427d66b

The original adapter lost close requests, exposed control characters as
edits and could reuse or free pixels still referenced by Core Graphics.
The new private C helpers translate virtual controls and preserve Option
text. The AppKit view delegates focus, resize and closure. Event pressure
cancels a press, keeps the last resize and retries close until accepted.
Input can still be dropped on overflow. The frame provider now owns
immutable CFData. This costs a frame-sized allocation per presentation.
Window and view use explicit retain/release semantics. No public ABI change.

Four independent reviews and implementations covered keyboard semantics,
ownership, queue pressure and the model. A reviewer caught lost final
resizes. Tests reproduce that case with a one-slot output queue. Linux
release, GSAP, sanitizers, portable, ARM64 QEMU and Win64 Wine passed.
TLC checked AppKitClose (18 states, capacity three) assuming a draining
consumer and fair retries. It abstracts the staging ring and teardown.
AccountViewport, AccountForm and AccountEdits also passed. AnTT Polyglot
covered only verified C kernels. Local Objective-C syntax checks used
temporary declarations on Linux. Apple framework compilation is pending.
See BENCHMARKS.md for the portable event timing.

On a logged-in Mac with Xcode, run the fixture from the repository root.

```sh
cmake -S . -B build/appkit -DGPUI_TEST_APPKIT=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/appkit --target test_appkit test_macos_keys test_macos_events
ctest --test-dir build/appkit -R 'test_appkit|test_macos' --output-on-failure
```

This fixture sends synthetic events directly to the test view. Before
enabling the interactive account demo, check actual dispatch, focus loss,
keyboard layouts, composition, Retina pointer alignment, screen changes
and close on a Mac. Record OS, SDK and scale under #86. Track #83 and #11
for devices. Revert this AppKit change and rebuild Pages for rollback.

### #99 · Android account adapter after 6573581

The Android launcher still opens the dashboard. The account intent extra
selects the same C form used on desktop. The JNI bridge stores one scene
in a union and uses the window agent snapshot for account nodes. Touch
and hardware keys go directly to account_event on the UI thread. A fresh
presented frame gates input after pause, surface loss or rotation. The
Java accessibility provider exposes field roles, focus, errors and
password semantics while keeping values private. Avoid real credentials.

Independent work covered Java, C tests, lifecycle modeling and integration
review. The initial NDK build failed under -Wmissing-prototypes. Declaring
the existing surface function under __ANDROID__ in platform.h fixed it.
The existing Gradle project remains available. The new offline SDK script
packages both native libraries with D8, AAPT2, the font notice and zipalign.
No runtime dependency was added. Tool archives came from Google's Android
repository and matched repository2-3.xml checksums. Observed SHA-256 values

- platform-35_r02.zip 0988cacad01b38a18a47bac14a0695f246bc76c1b06c0eeb8eb0dc825ab0c8e0
- android-ndk-r27c-linux.zip 59c2f6dc96743b5daf5d1626684640b20a6bd2b1d85b13156b90333741bad5cc
- build-tools_r35_linux.zip bd3a4966912eb8b30ed0d00b0cda6b6543b949d5ffe00bea54c04c81e1561d88

Run tests/android_host/check.sh with ANDROID_HOME set on Linux. This uses
OpenJDK 21 with -Xcheck:jni, real NDK JNI declarations and a stand-in for
the native surface. The synthetic JVM class exercises native methods,
excluding Android UI dispatch. Local test signing used an ephemeral key
and v2/v3 verification. No private key or APK is in Git. See BENCHMARKS.md
for sizes and host timings. Linux, sanitizer, QEMU ARM64 and Wine tests
passed. AndroidAccount TLC explored 553 distinct states assuming serialized
callbacks. AnTT Polyglot covered existing core kernels only.

Restart with ports/android/README.md on a device under #83, #4 and #11.
No KVM or connected device was available. IME composition, TalkBack,
safe insets, rotation, focus and physical display timing remain open.
The sample only supports hardware keyboard text. Keep dashboard as the
fallback. Revert the #99 commit and rebuild the app and Pages to roll back.

## #100 Android account keyboard

Two launcher entries keep the dashboard available while making the offline
form reachable without ADB. The old intent extra still works. ImeTail tracks
composition length and the C adapter validates the entire replacement before
editing the suffix. Passwords retain only a count. Revert the Android keyboard
commit as a unit to return to the hardware-only adapter.

AndroidIme TLC explored 3,618 states. Native, sanitizer and JVM checks passed.
The AnTT Polyglot checks cover core kernels only. See BENCHMARKS.md for the
Linux cost of a replacement cycle. The dual-ABI build passed packaging checks.
Next run the device checklist in ports/android/README.md under #83 and #4.
Check Next, Done, Turkish composition, TalkBack and rotation on a real device.

## #101 Native guides and panel comparison

The field page had become a long mix of host instructions. Its legacy anchors
now point readers to five guides in the Native platforms sidebar. Each guide
separates tested behavior from checks still needed. Android uses a Linux
portable reference, Apple previews come from scripts/render_platform_references.sh,
Windows uses Wine and Linux uses headless Sway. Replace these with labeled
device captures after host validation. Keep the source and tests together
when reverting the guide change.

Both design studies use docs/platform-panel.xml at 1152 × 720. C used the
library markup importer and Chromium capture of HTML because the headless
PPM omitted text. RS used ods 0.8.0 picture at scale 1. Fonts differ, so use
this comparison for spacing and hierarchy only. Keep the production pages
responsive. Run the site verifier and Chromium guide tests including image
decoding, menu, themes, search and keyboard slider endpoints after updates.

## #102 Unstyled homepage after release

Serving 7ed07ca CSS and module bytes to 4f2ce65 HTML reproduced both SRI
blocks in Chromium and left the sidebar unstyled. This is a reproduction,
not a trace from the affected browser. The runner proxy returned 403 for
Pages. Version each generated entry URL with the first 96 bits of its
SHA-384 digest and keep full SRI. Verify both required links, their versions
and digests. Standalone ui/ remains independent. Run scripts/test_docs_cache.py
with an optional old site directory containing assets/ to reproduce the check.
Older cached HTML can still require a refresh. If reports recur, collect
response status, MIME type and console messages without personal data.

## #103 Direct comparison input

The original line had no pointer handling. The stage now maps pointer
position to the native slider and captures drags. Preserve touch pan-y,
keyboard focus, both full-image links, aria-valuetext and the design-split
agent state. In Chromium, default pointer handling blurred the range after
a tap. The guide test now checks focus, touch and mouse input at 25 percent
and keyboard endpoints. Device touch behavior still needs hardware checks.

## #104 Missing pages at arbitrary depths

The server retained the missing URL. Relative resources under that directory
returned 404, leaving the page unstyled and search unavailable. Only the
fallback now sets a same-origin base, uses noindex and omits the home
canonical and active state. Exercise scripts/test_docs_recovery.py with the
matching --base-path and --site-dir. Tested /, /gpui-c/ and /docs/project/
via serve_static.make_handler in Chromium, including a no-script return link.
The runner uses local HTTP responses. Confirm edge behavior separately.

## #105 Sidebar reference groups

The flat sidebar exposed all 23 catalog links at all times. Keep guides and
platforms visible. Four native disclosures now separate UI controls, workspace
examples, engine internals including animation, and native APIs. Grouping is
presentation only. Routes, search categories and the standalone UI Kit remain
unchanged. Map new catalog categories in build_sidebar. The verifier checks
each active link in the generated markup. Chromium tests check keyboard
and touch, agent state, mobile focus on reopening and navigation by search.
Revert the sidebar commit as a unit to restore the previous flat list.

## #106 Documentation search

Search indexes load on focus. Rank normalized titles, keys and C symbols
before substrings. The 110 gallery titles present in fb13206 returned their
own route first 102 times before and 110 times after, replayed as browser
input events against the two builds. This measures ranking only. The
standalone picker benchmark was also run against the verified export.
Run scripts/test_docs_search.py and retain arrow, Escape, Enter and Tab
semantics, short-screen scrolling and privacy of typed queries.

## #107 Performance lab

Six link-based tabs expose the desktop, CPU, WebAssembly, agent, kit and
local reports. Without scripting the reports stay visible. Keep historical
IDs for direct links, and keep the original GPUI crate separate from Rust
kernel experiments. Only entering the live panel mounts the WASM demo.
performance_charts.py uses the existing benchmark JSON for the new printed
values. The live chart reads the two blend timings for the current run.
Test hash links, Back, keyboard navigation, jump selectors and real live runs.

## #108 Persistent documentation theme

The shell always started dark while the UI Kit already remembered a mode.
Reuse gk-docs-theme on the same origin. The early theme.js sets the document
mode before styles load. The controller synchronizes the toggle, canvas,
other tabs and browser history. A shared demo configuration can still
override its own preview. Do not store it as a site preference. Storage
denial keeps toggling usable for the current document. Test navigation,
reload, UI Kit return, missing module and storage denial with test_docs_theme.
See BENCHMARKS.md for the combined initial resource change.

## #109 Browser measurement history

A single dashboard time varied substantially across repeated activations.
performance/live.js is an integrity-pinned module built from scripts/live_benchmarks.js
only on the performance route. It waits for the verified WASM runtime, alternates
blend order and shows the latest, median and range of up to 12 accepted runs.
Downloads include the module digest and no typed or device identifiers.
Reload, variant changes and Clear start fresh. The new test uses real exports
and a separate controlled fixture for rollover, hash and timer failures,
teardown and clearing. BenchSeries TLC checked 466 distinct states with a
12-sample limit and 15 attempts per sequence. AnTT Polyglot covers only
the verified C kernels. See BENCHMARKS.md for measured examples and caveats.

### Clock resolution and cached releases (#110–112)

The short seek trace sometimes completed within one clock tick. See
BENCHMARKS.md for the comparison and reproduction procedure. The Web
panel links #seek-clock to the local lab. Keep reporting failed intervals
even on browsers with coarser clocks. SeekBatch TLC (1,053 distinct
states) models batching, not the browser or CPU. AnTT checks cover C
kernels. Neither establishes a timing guarantee.

WASM packages were generated from ffae9af. Pages versions the loader
import and the pinned manifest and binary URLs. Keep SHA checks active.
Run scripts/test_docs_cache.py with a previous generated site as its
argument. The gallery test now holds versioned requests. Chromium cleared
email focus when resolving a direct form fragment. The gallery restores
it once after initial navigation if the same form is still targeted and
no control has focus. The standalone export is unchanged. Retest
scripts/check_gallery_startup.py and scripts/test_docs_theme.py after
navigation changes. Follow up with physical mobile keyboard tests and
browser clocks coarser than 1 ms before extending the measurement claims.

### Shared theme and observable demo state (#113–114)

The standalone reference originally defaulted to light and read storage
once in a deferred module. Core and kit now share a dark fallback and
the same blocking, integrity-checked theme script. Kit entry assets use
content versions. The kit restores the latest valid choice when modules
start, another tab saves it or a cached page returns. This only crosses
paths on the same origin and browser profile. When storage is denied, the
toggle still works for the current document. The new local mark avoids
a request for an icon at the host root on project sites.

The studio formerly captured markup defaults before loading the theme
and URL overrides. Its initial scan now runs after assigning properties.
On a variant remount the bound controls keep their IDs and refresh once.
Check scripts/test_docs_theme.py for a saved light choice, local dark
override, shared URL, reset and remount. The test covers Chromium history
navigation and a synthetic persisted pageshow. Physical Safari and Android
back-forward caching still need verification. Run test_docs_cache.py with
the previous site, test_kit_docs.py and test_kit_export.py before publishing.
The component archives and C/WASM binaries are unchanged.

### Separate paired dashboard worker (#115)

The manual blend test compares two paths inside one module. Keep that
series intact when running the new comparison. The paired action creates
two fresh verified modules in a short-lived same-origin worker. Loading
begins only on request. The worker excludes warmups and returns a report
only after validating every call. Cancel and pagehide terminate the
worker. Callbacks check worker identity to avoid publishing stale results.
The build inserts the trusted module digests before computing the worker
URL version and the live script integrity attribute. Verify the generated
site after any loader or worker change.

See BENCHMARKS.md for exact workload and publication rules. Chromium tests
cover narrow and wide views, both page variants, agent state, export,
cancellation, missing SIMD, unavailable module, output drift and invalid
timers. DashboardPairs TLC explored 82 distinct states for a two-worker
abstraction. BenchSeries covered 466 states. AnTT Polyglot checks the
verified C kernels only. Physical phone memory pressure with both modules
resident and non-Chromium module worker behavior remain open checks.

### Documentation startup (#116)

The recorded performance tabs already deferred WASM instantiation but
eagerly downloaded the host module and live controls. The shared controller
now imports the host only for a mounted demo. Canvas routes start the
same loader URL early with modulepreload. Live controls stay in a template
until the first lab activation. Importing the script node retains its
version and integrity attribute. Both operations must complete before
the single readiness event. The variant button is disabled while loading.
The loader URL uses a SHA-384 prefix to match the preload. The URL is a
cache key. SHA-256 pins still validate the WASM bytes separately.

Use the cold script benchmark in BENCHMARKS.md, the delayed and failed
module fixture, cached previous Pages tree and normal tab, theme, gallery,
dashboard pair and manual series checks. Compare generated site versions
against final bytes for every loader consumer. Test future loading work
on WebKit and Firefox as well as Chromium, especially imported template
scripts, modulepreload reuse and request order under slow connections.

A no-JavaScript visit from a nested 404 to the home page exposed an
unnecessary modulepreload request. Restrict the hint with the scripting
media feature and retain the no-request assertion in test_docs_recovery.py.
LabStartup TLC explored 60 distinct states covering both dependency orders,
errors, revisits and reload. The model abstracts browser scheduling.

### Account corrections and short screens (#117–120)

A corrected email could become malformed again while password feedback
was visible. The old handler only revisited fields that still had a code.
During invalid phase every dispatched edit now rechecks its field. Refresh
only that control if its invalid flag changes, or publish idle once the
last issue clears. Repeated errors with the same code return early. Silent
assignments still require input dispatch. The old behavior failed the
new error-list fixture and both strengthened model invariants.

Chromium already preserved pending state during a blur-triggered edit
in the #118 fixture. The explicit phase guard removes dependence on
the order in which controls are disabled. Preserve the deferred callback,
duplicate-submit and retry checks in check_account.py. No observed
Chromium race or authentication backend is claimed.

An invalid input at the bottom of a short viewport retained focus without
showing its alert. Scroll its field group using nearest alignment when
focused or resubmitted. The reference reserves room for the sticky mast.
The gallery now handles a repeated unmodified account fragment itself,
since a second native anchor jump cleared email focus after routeExample.

Run the two browser suites, check_account_scale.py, check_gallery_startup.py
and the benchmark procedure in BENCHMARKS.md. Check physical touch
keyboards, visual viewport resizing and screen reader announcements before
claiming mobile device coverage. Account UI changes here target the HTML kit.

## #121 · Browser cache across UI Kit upgrades

The entry scripts had fresh URLs but reused bare account imports after #117.
The gallery and standalone reference now link browser copies under modules/
in dependency order. Truncated SHA-256 keys cover final linked bytes. Raw
source and archive exports remain portable. See BENCHMARKS.md and
[the chart](https://olgunozoktas.github.io/gpui-c/performance/#kit-cache).
KitModuleCache models two revisions of agent, shell and account with distinct
content keys, a consistent server snapshot and full-URL cache matches. It
does not model overlapping deployments or integrity enforcement. When
adding a module update the reviewed allowlist and propagation tests, verify
all hosted imports and compare exported docs against Pages before push.

## #122–123 · Theme synchronization and isolated diagnostics

Core and reference pages now use docs/kit-site/theme.js for pre-paint
selection, buttons and restored tabs. A missing or invalid stored key
means dark. A read exception preserves the current page mode. The
gpui-theme event updates mounted demos only on global changes. Gallery
Reset follows the most recent host choice. The C parity trace still
reinitializes its input. Showcase now uses a temporary handle and releases
it even on failure. Replacing handlers on remount avoids duplicate runs.
ThemeSync models one observer and a writer with at most two delayed
notifications. Browser checks include missing controller modules and
synthetic persisted pageshow. Real mobile suspension remains unverified.
Next measure the impact of the larger pre-paint script on slow devices.

## #124 · Showcase selection, commands and frame cost

At f71c685 switching variants reset the canvas to Gallery while the tab
still displayed Editor. During failed remounts the old controls addressed
a destroyed instance. The controller in docs/showcase/scenes.js now owns
the request and accepts only the six slugs generated by scripts/showcase.py.
A link such as [the editor](https://olgunozoktas.github.io/gpui-c/showcase/#scene=editor)
restores selection, not buffer contents or interaction history. Keep the
script before docs-app.js so the requested tab is ready before mounting.
The shared loader signals pending, failure and success. The current tab
can change during loading. Commands require a live matching scene.
The table is backed by 100,000 rows. The separate VirtualList has a million.
TLC checked one outstanding mount, including retry. Browser tests check real
keyboard and history navigation in Chromium, with failed downloads simulated.
Next verify table interaction on touch devices and non-Chromium browsers.

## #125 · Table navigation and memory

The Showcase table exposed only wheel input and painted empty data columns.
Its old constructor allocated a sort index and two height arrays even for
unrelated demos. Both web tables now use the same fixed-height inventory
painter. The demo embeds its column descriptors and initializes a uniform
list without a sort permutation. Native sortable tables retain their
original ownership and support variable heights. The 1M list remains separate.

On [the table page](https://olgunozoktas.github.io/gpui-c/showcase/#scene=table)
set the number input with data-gpui-id table-row and activate table-jump.
Read table-visible or the canvas after a rendered frame. State includes
scroll in pixels, rowCount, firstRow and the exclusive endRow. The last
jump clamps to the final viewport. Use getPropF32(23) for the pending
offset on scenes 3 and 111. The DataTable preview exposes scroll through
the generated property catalog and supports sharing a position.
A Showcase link restores the scene only. Keyboard and swipe handling lives
in the shared browser host. Listeners are removed when leaving a table.

TableSeek checks small finite geometry. Chromium touch events are emulated.
Next verify mobile screen readers, real touch and scrolling inside nested
containers. Row contents are illustrative. Range metadata does not yet give
agents a semantic node for each table cell.

## #126 · Visible table semantics

Scenes 3 and 111 now provide table, row, columnheader and cell nodes.
Pass data-gpui-id as a string to inspect on the owning instance. The
table ID is the scene shifted left by 32. OR in (index + 2) shifted left
by three for rows (header index -1), then logical field 1 through 4 for
cells. Compact State keeps Status field 4. state.column is the zero-based
display position. ARIA positions include the header and start at one.
The inventory is read-only. Scroll before querying a distant row.

The C paint loop clips each row and emits up to 331 nodes. The host
reuses surviving rows, batches appends and uses canvas fallback content
when a closed details element could hide the mirror. Chromium exposed 76
data cells at 800 × 500 on Showcase and 32 at 760 × 320 on DataTable.
TableCells.tla checks bounded ID and visibility examples. See BENCHMARKS.md
for scroll costs. Next profile distant jumps, check actual screen readers
on mobile and desktop and test mutable records before reusing this cache.

## #127 · Distant inventory jumps and fractional scrolling

The host keeps a bounded array in C traversal order. For disjoint windows
of the same size and width, _rebindTable rebuilds the lookup map, replaces
IDs, row state, parent references and labels, and keeps column positions.
Save data-gpui-id as a string before scrolling. A connected element may
now represent a different record. Overlapping windows still preserve
surviving nodes by ID. Revisit this strategy before adding actions, focus
or editing to rows. Exercise compact State and medium Algorithm separately.

A float step below 24 px used to blank the body. Keep double precision
through clipping in paint_inventory. Avoid rounding scroll to six decimal
places in _readState, which can drop a partially visible final row.
Run test_table_cells.py and TableCells.tla. TLC explored 61 distinct
states including disjoint rebinding on four logical rows. AnTT Polyglot
checked the existing verified C kernels only. Chromium AX checks do not
cover physical screen readers. Next profile small SIMD128 row steps and
verify virtual cursor behavior on a real device. See BENCHMARKS.md.

## #128 · Inventory field lookup and overlapping scrolls

Call instance.inspectTableCell(index, field) on scenes 3 and 111 after
paint. The zero-based data index and one of record, subsystem, algorithm,
status map to the same read-only snapshot as inspect(id). Invalid requests,
hidden fields and offscreen records return null. See the DataTable example
and the Agents performance tab. A caller that already has the decimal ID
can still call inspect directly. No C API or native behavior changed.

At fixed width the host copies the intersection from the previous slot
array, refreshing the index and epoch without re-reading IDs for surviving
rows. This requires immutable inventory records and constant column order.
Resize still reconciles by ID. The TableCells model explored 61 states
over four rows and four layouts. AnTT Polyglot covered existing C kernels,
outside the JS path. Keep the browser regression checking 11 ID reads
for a one-row advance with four columns, including the header and root.
Next isolate the disjoint jump cost with longer, interleaved traces.
Physical screen reader and GPU presentation timing remain unmeasured.

## #129 · Inventory jump profiling

For disjoint fixed-layout jumps, _rebindTable reads one C ID per row and
adds the field cached from the old cell ID. This relies on the three low
bits, the two small scene namespaces, immutable field order and read-only
getters. The temporary memory view must not survive heap growth. A row
and its first cell share one label. Data cells now take accessible names
from text content. Consumers reading aria-label directly should use
inspect(id).label or textContent. Headers and row labels stay explicit.

Chromium checks include matching AX names, two mounted tables, responsive
breakpoints, hidden columns, missing text node recovery and stale IDs.
TLC covered 61 distinct states across four rows and layouts. AnTT Polyglot
covers existing C kernels only. The first experiment reduced ID traffic
without reducing elapsed time. See BENCHMARKS.md for both final runs.
Next verify speech output on hardware and profile smaller scrolls on a
stable host before attributing the scalar timing increase to a cause.

## #130 · Search and share recorded measurements

The UI Kit and WebAssembly selectors had 55 and 22 headings respectively.
The performance page now indexes existing headings and the two Zed comparison
figures in memory. Use the report search, arrow keys and Enter to select,
Escape to dismiss and Copy link to share the current fragment. Only the
recognized variant parameter is preserved. Without clipboard permission
a selected read-only URL is available. Return links now have agent metadata.
No other page requests finder.js or finder.css.

Add stable h2 IDs in the original panel. Keep finder entry assets pinned in
build_docs_site.py and verify_docs_site.py. Run scripts/test_report_finder.py
and the performance tab, cache, theme, on-demand and docs search suites.
See BENCHMARKS.md for the pre-report measurement. The final page indexes
89 reports. ReportFinder.tla checks tab activation and result dismissal
for two recorded topics and a live topic. It abstracts text matching and
clipboard behavior. AnTT Polyglot covers existing verified C kernels only.
Next check mobile virtual keyboards and real screen readers. Chrome
touch emulation does not establish either. For multilingual headings
extend the search normalization beyond the English catalog.

## #131 · Share the report in view

At bf1d031 a manual scroll left location.hash pointing at the previous
report. The finder now checks positions only when the user copies a link.
For each panel, keep the ordered report references and binary search for
the last heading at or above the reading line just below the sticky bar.
Before the first heading use the topic. At the document end several short
reports can share a scroll position. Prefer a selected heading that is
also clamped there, otherwise use the last visible report. Search can
resolve this ambiguity. Do not forward arbitrary hashes or query fields.
The success message names the destination and exposes its fragment as
data-copied. The read-only clipboard fallback uses the same URL.

The browser test reproduces manual forward and reverse scrolling, checks
all indexed report destinations and verifies hidden tabs do not interfere.
ReportShare.tla compares the binary search with a linear count for up to
four sorted positions. TLC covered 2,729 distinct states including ties,
empty ranges and termination under weak fairness. CSS and the end-of-page
exception require browser tests. AnTT Polyglot covers existing C kernels
only. Next check the mobile visual viewport with a physical keyboard or
screen reader and preserve the no-scroll-listener design.

## #132 • Same-tab theme fallback from 8e8f594

The shared docs/kit-site/theme.js now saves a tab choice only when the
persistent write fails. A readable local value may be stale after quota
failure. Prefer the tab choice until another persistent write succeeds or a
local preference event arrives. A cached page that misses an external event
can retain its tab choice. With neither store available only the current
page can reliably retain a toggle. No cookies, URL changes or identifiers.
The UI Kit export includes the shared script and regenerated integrity tags.

Run scripts/test_docs_theme.py against both builds, test_docs_cache.py with
the old site, test_theme_scenes.py and test_kit_export.py. ThemeSync.tla
checks 898 distinct states with two queued notifications and an available
session fallback. Browser tests cover both stores denied. AnTT verifies
existing C kernels only. Follow #132 for release evidence. Next verify
history on physical Safari with restricted storage and true cache restores.

## #133 • Direct task focus from 4f547ac

A host with a public key can now call board.reveal(key) before inspecting
a card outside the current page. The task module uses the existing record
map and an absolute slot hint. After a splice an unseen slot may be stale,
so verify object identity and scan the lane only on mismatch. Rebuild just
the requested page. The editor stays closed. Validate the active title
after focus handlers and honor unavailable lists as well as pager buttons.
Independent review caught the inert-list case. Keep ID discovery limited
to mounted controls. The registry, API example and kit README cover reveal.

Run scripts/test_ui_kit.py, test_kit_export.py and test_kit_docs.py after
building the site. TaskPages.tla covers two lanes of up to five rows and
page size two (2,731 states). Key identity, drafts and synchronous focus
are browser checks. AnTT covers existing C kernels only. See BENCHMARKS.md
and the release evidence in #133. Next measure shifted lookups under
repeated edits before adding a more expensive order index.

## #134 • Task mutation lookup from a1a222f

A one-million-task tail delete and undo repeated five times produced ten
long indexOf searches. The same probe with rowIndex produced zero. Check
the saved slot, the previous and next rows by object identity, then scan.
The existing slot is sufficient. No extra per-task index or public fields.
Moves, deletions, undo and reveal share this helper. Insertion and removal
can still shift many array entries. See ui-kit/tasks.js and README.md.

A first 30-pair trial had inconsistent results including slower shifted jumps.
The published script uses four fresh sessions alternating build launch order.
See BENCHMARKS.md for the full comparison including regressions. Use
check_task_mutation.py via test_ui_kit.py and test_kit_export.py to cover
both shift directions, a nine-move gap, undo after successor relocation,
focus and order. TaskPosition.tla models bounded object positions and
survivor order, excluding DOM events. AnTT applies to existing C kernels.
See #134 for release evidence. Next isolate focus and style costs during
moves across empty lanes before changing the DOM reconciliation path.

## #135 • Task keyboard continuity from 159d558

A keyboard move detached the selector, briefly sent focus to the body
and made inspection unavailable in blur handlers. ui-kit/tasks.js uses
moveBefore for connected cards and scrolls preserved focus into view.
The insertBefore fallback can emit blur and refocus. A blur handler may
destroy the board, so revalidate the mount before source reconciliation.
Check destination availability before splicing. Avoid redundant progress,
summary and pagination writes. Comparing progress.value alone missed a
stale value attribute after lowering max, so compare explicit attributes.

Run scripts/test_kit_docs.py for ArrowDown and ArrowUp in the generated UI,
test_ui_kit.py and test_kit_export.py for check_task_focus.py, including
forced fallback, teardown and narrow scrollers. See BENCHMARKS.md and
issue #135 for timing and release evidence. TaskPages and TaskPosition
cover ordering and pagination only. AnTT checks existing C kernels.
Follow up with physical keyboard and screen reader tests on Safari and
Firefox before claiming continuous focus across all browser engines.

## #136 • Task draft validation from 4887e76

The task editor used to remove the alert on any input. After a rejected
Save, tasks.js now validates the trimmed title until corrected. Reuse the
existing UTF-16 boundary and publish required or too-long on the title
input and board.errors(). The latter reads published state, never draft
text. Avoid rewriting unchanged alerts. Independent review reproduced
stale filled metadata after a host silently changed empty to whitespace
then retried. Explicitly refresh the input on repeated failed Save.

See ui-kit/tasks.css and README.md, scripts/kit_registry.py, kit_examples.py,
check_registry_forms.py and check_task_errors.py. Run test_kit_export.py,
test_kit_docs.py and test_ui_kit.py after building the site. TaskTitle.tla
checks abstract draft boundaries, rejection, correction and cancellation.
Chromium checks synchronous focus, keyboard, privacy, teardown and stale
controls. AnTT covers existing C kernels only. See #136 for releases and
BENCHMARKS.md for measurement scope. Next review whether inline error
codes should follow the same convention across the other kit forms.

## #137 • Inline field codes from 230bb06

Only task titles exposed their validation code directly. The five UI Kit
modules with errors() now call publishFieldError in ui-kit/agent.js. The
helper admits four literal codes and skips identical writes. The account
form publishes even when required becomes malformed without a change to
the invalid flag. Invitations use the same mapping for duplicate promotion
and error snapshots. Combobox custom validity remains separate from visible
feedback. Hidden controls can retain feedback. Check availability via inspect.

Independent testing reproduced stale settings metadata on focus and after
correction, and stale required feedback on retry after silent restoration.
Refresh the field before focus, republish on correction, and return to clean
without a save callback when the restored draft already matches. Registry
attribute error is additive in v1. Use check_field_codes.py through both kit
runners and check_registry_forms.py for declared code coverage. Running
test_kit_docs.py against the old site failed its registry assertion as
expected. Rebuild before testing. See #137 for release evidence. TLC checks
existing form models, not DOM publication. AnTT checks C kernels only.
Next verify live screen reader feedback across account and invitation
forms and audit host-provided validation paths before adding new codes.

## #138 — Date range picker inspection and keyboard focus

At 5c12d16 a copied day could select a date and one arrow rewrote every
day. The picker now resolves current IDs through at most 36 slots, verifies
the button and its container chain and delegates availability to the shared
agent helpers. A date ID may return in another month visit with a new node.
Read inspect again after navigation. Bounds and colors are opt-in.

Review caught implicit tab stops on rollover, a synchronous blur handler
destroying the picker during month replacement, and duplicate tab stops
when a host edited data-date. Render using the stored dates. Check the
live target after replacement. Both kit runners include the regression
cases. PeriodCursor models focus changes for 28–31 day months, including
boundary requests. It does not model DOM events or date arithmetic.
TLC explored 118 distinct states. See BENCHMARKS.md for timings. Next
measure month replacement separately and test real assistive technology
before extending the keyboard contract to localized calendars.

## #139 and #140 — Paging from a focused day and stacked dialogs

At e1d4164 an agent focusing February 17 while the cursor was on the
second would land on January 2 after PageUp. Pass the keyboard source to
page and leave the header controls on the stored cursor. Clamp January 31
to February 29 in 2024. Clone only a private template with static attributes.
Generate fresh IDs from the date and format the label from UTC midnight
plus a day offset. The control registry still refreshes synchronously.

Independent review reproduced a second bug. Blurring the upper dialog
sent focus to body and allowed clicks on the first calendar in DOM order.
Shared availability now rejects ambiguous document modals. A second
review caught focus loss when paging inside the active dialog because
removing the old day also sends focus to body. A previously accepted
key may restore native focus within that same modal, subject to browser
inertness. It grants no extra inspection or selection privileges. A
directed Chromium test reproduces both failures and checks recovery.

Run check_period_inspect through test_ui_kit and test_kit_export. TLC
covers the resolved cursor and tab stops only. The document dialog
collection excludes shadow trees. Next test cross-root modal blur and
native focus behavior on WebKit and Firefox before broadening claims.
See BENCHMARKS.md for the year traversal and limits.

## #141 and #142 — Early theme interaction and mobile navigation

At 8f04777 the stylesheet and header could be visible while the parser
waited for main. Clicking the theme button during that interval saved
nothing. Both sites use docs/kit-site/theme.js. A temporary observer binds
the button once and disconnects after the generated label arrives or at
interactive. The preview can arrive later. Apply the current root theme
then, even when both stores rejected the early click. A blocked store
still cannot persist a preference across navigation without a fallback.
When changing the literal Light label update the parser guard and fixture.

Run test_theme_loading.py against the generated site. It gates the HTML
response after the header and inside the core label, checks real clicks
and verifies one event per change. Existing test_docs_theme.py covers
navigation, storage notifications and recovery. ThemeSync checks settled
storage and cached restores only. Stream timing and quota exceptions
require browser tests. The benchmark isolates unchanged pageshow events.

Independent review found Tab could leave the mobile navigation expanded
over the next control and programmatic theme clicks could write through
the open reference finder. Close the sidebar on outside focus, keeping
the menu button available for normal toggles. Check the finder before
changing the theme. Next run the streaming and mobile focus checks with
other browser engines, including VoiceOver navigation on iOS.

## #143 — Mobile reference navigation

At af8f7be, tapping next to the open drawer on the account page could
toggle the password reveal control. Resizing through desktop left the
mobile drawer open. Every unrelated click wrote aria-expanded. The
generated reference now includes a dismissal button behind the drawer.
The button is outside the Tab sequence. Escape and dismissal return
focus to the menu. The active link receives focus on open. Section
headings keep the drawer open. Reset at the 950 px breakpoint and allow
ordinary Tab exit. Keep header actions accessible. The shield covers the
content below the header and each mobile link is at least 44 CSS px tall.

Independent tests also found the close button scrolled out of view on
short displays. Only the result list scrolls now. Reset its position
after showModal because a hidden list can retain its old offset. See
test_kit_drawer.py for mouse, emulated touch, narrow and landscape cases.
The KitDrawer model checks settled disclosure state, focus, finder
exclusion and click interception across 28 distinct states. Browser
tests cover geometry and publication. See BENCHMARKS.md for costs.
Next verify iOS Safari with a physical keyboard, large text and a
visible software keyboard. Physical rotation remains unverified.

## #144 — Core docs mobile navigation

Independent Chromium review at 7a88196 reproduced click-through on
components/button/ at 390 × 900. A tap at (348, 664) beside the drawer
changed the underlying disabled setting. The disclosure also remained
expanded across desktop transitions and lacked live agent state. Reuse
the interaction pattern from #143 in the separate core generator. The
core breakpoint is 900 px. Its search is an inline list. The KitDrawer
model covers shared disclosure and interception rules only. Test real
layout and the core search separately.

Use docs-menu to toggle and docs-menu-dismiss to dismiss. Refresh the
trigger after updating aria-expanded. Dismissal returns focus. Ordinary
Tab exit preserves its destination. ResizeObserver shares header height
with the drawer and performance finder. Observe the sidebar only while
open so text resizing can reveal the focused link. At 125% text on
560 × 320, positioning search relative to the input overflowed by 22 px.
Anchor it to the whole toolbar row. Test drawer, guide search, 404
recovery, themes, performance anchors, cache recovery and accordion
keyboard behavior. The previous desktop accordion test programmatically
opened a hidden button. It now verifies the hidden trigger cannot open
the drawer and keeps the compact focus and mutation checks.

See BENCHMARKS.md for the layout matrix. Next verify touch dismissal
with real iOS and Android keyboards and browser text scaling. Root
font-size changes in headless Chromium simulate only one aspect of zoom.

## #145 — Table mirror regression coverage

The broad component preview suite stopped at DataTable on the published
7a88196 build and the #144 candidate. The first inspected cell had the
correct text Row #0. The assertion read only aria-label. Match the
production reader and scripts/test_table_cells.py by requiring nonempty
cell text, exact agreement with inspect and no overriding aria-label.
Keep role, action, pixel and geometry checks for every mirror and the
existing aria-label checks for other roles. Run both suites when changing
the mirror contract. No change to the WASM binaries or renderer was needed.

## #146 — Core documentation search

At e28191b Escape hid live anchors, the first click on a focused search
field could leave results closed, and a new hit could have an ID before
its action and state were ready. Agents now read disabled, filled and
expanded on docs-search. The native searchbox controls a list of links.
The list binding refreshes synchronously when its children change. Hidden
results are detached. Retained links reject clicks while outside the
visible list. Keep generated IDs independent of query text.

Home and End on results focus the first and last link. In the input they
keep native text editing. Enter during loading explains when to retry.
No deferred navigation is queued. Escape preserves the query. Click or
use an arrow to reopen. Delayed completion cannot reopen a dismissed list.
Check a failed index request followed by a successful edit as well as
the separate gallery index with scripts/test_search_updates.py.

Only replace results when the ordered matches change. Unchanged aliases
retain scroll position. Track actual scrolling to avoid resetting
scrollTop after every render. This avoids forcing layout during ordinary
typing. Compare both scopes in BENCHMARKS.md. DocsSearch models settled
visibility, focus, delayed completion, retry and stale activation across
71 distinct states. It abstracts ranking and browser event scheduling.
Next verify assistive technology feedback for changed result sets with
the same count and exercise input method composition on real devices.

### #147 — Performance report search

The finder recreated every match on input. Detached anchors could still
navigate and new links lacked agent actions until a microtask ran.
Cache one anchor per matching report, reconcile changed sets and refresh
the agent binding synchronously. Keep the same DOM on equivalent queries.
Home and End jump between result boundaries while the input keeps its
native caret behavior. Short viewports scroll the finder into view and
reveal the focused link again on resize.

Run the #130 and #147 checks in AGENTS.md. See BENCHMARKS.md for the
identical-corpus comparison. The ReportFinder TLA+ model checks abstract
navigation and live startup. Browser tests cover actual focus, metadata,
detached activation and scroll position. AnTT checks C kernels only.
Next measure cold search memory and test phone keyboards that resize only
the visual viewport. Layout viewport emulation cannot establish either.

## #148 • Theme choices after missed storage events

Reproduced stale light in the UI Kit after another tab saved dark while
the first tab was away. The shared script now stores a temporary mode and
its observed baseline in one session write, for example light@missing.
Only the two modes and five baseline categories are accepted. Legacy
plain modes still work. No timestamps or raw invalid values are retained.
If both writes fail, a cached document remembers its choice in memory.
A modal also blocks scripted activation of the background theme control.

Run test_docs_theme.py, test_theme_loading.py, test_theme_scenes.py,
test_kit_docs.py, test_kit_export.py and test_docs_cache.py with the
previous site. See BENCHMARKS.md for unchanged restore costs. TLC checked
1,822 distinct ThemeSync states with readable persistent storage and a
working session fallback. AnTT covers only C kernels. Browser tests cover
denied writes and synthetic persisted pageshow.

A change away and back to the same stored value is indistinguishable
from no change after missed notifications. A legacy or unreadable
baseline needs a live notification or a successful write to supersede it.
A full navigation cannot retain memory-only choices. Next verify actual
cache restoration on Safari and Android under storage restrictions.

## #149 • Gallery field feedback and reset

On 06717c3 the host published OTP presence before filtering, browsers
truncated formatted pastes before stripping separators, and invalid file
names had no explanation. The HTML gallery now links messages to quantity,
file name, date, time and code inputs. The code waits for change or blur
before flagging a short draft. Check agent state after filtering, native
reset, correction and teardown. The reset handle used to reconnect to an
unrelated replacement host. Abort listeners on teardown and use only the
original binding. See ui-kit/README.md and BENCHMARKS.md for scope.

Run test_ui_kit.py, test_kit_export.py, test_kit_docs.py, test_kit_modules.py,
check_gallery_startup.py and test_docs_cache.py against the prior site.
The existing TLC FormReset and FormErrors models cover abstract lifecycle
and error snapshots. They do not model clipboard or browser validity.
AnTT checks C kernels only. Follow up with system clipboard and partial
date/time input on mobile Safari and Android. These fields remain HTML
gallery examples, outside the portable group and native inventories.

## #150 • Selected code replacement

On 59697c3 formatted keyboard insertion lost a digit before the input
listener ran. A letter could also delete selected digits. The gallery
now handles cancelable formatted insertions before maxlength is applied,
normalizes four digit ranges and stops filtering when the available
slots are filled. Plain typing and plain trusted paste use the browser
editing path. The gallery keeps codes masked and uses no SMS service.

The browser test in check_code_input.py exercises 84 starting selections
with zero to seven incoming digits each, plus keyboard, composition,
silent drafts and control restrictions. CodeInsertion checked 609 distinct
states with TLC. The model abstracts normalized digits and excludes IME
and DOM event ordering. AnTT covers only existing C kernels.
See BENCHMARKS.md for paste samples. Verify both generated repositories,
gallery startup, prior cache and performance routes on release.

Next check native undo and change events after transformed edits on real
mobile keyboards. The custom path dispatches input and uses setRangeText,
which need not record native undo history. A noncancelable edit already
truncated by the browser cannot recover omitted characters.

## #151 • Portable one-time code field

The previous gallery required mounting 14 examples to get the code input.
The new otp-input group shares code-edit.js with fields.js. Keep the
existing gallery route. The independent page is ui/otp-input.html with
a deterministic ZIP. The component checks six-digit format only. It
does not authenticate, send messages or name the field for submission.

Use mountOtpInput(host, {required:true}) in a themed container and call
validate() before reading application input. The agent interface reports
live completion, focus, availability, optional geometry and colors, and
published required or malformed errors. A revision protects newer validation
from a queued reset. Review found that read-only inputs also need to
disable the Clear action. Teardown erases the field and detaches listeners.

Run test_ui_kit.py, test_kit_export.py, test_kit_docs.py, test_kit_modules.py,
test_performance_tabs.py, check_gallery_startup.py and test_docs_cache.py
with the previous build. Regenerate the registry report with
bench_kit_registry.py and see BENCHMARKS.md. TLC models CodeInsertion
and FormReset cover selection and abstract reset delivery. Browser tests
cover actual focus, registry claims and stale instances. AnTT covers C
kernels only. Follow up on real device composition and autofill policies
before enabling OS suggestions. The web example keeps autocomplete off.

## #152 • Masked input in native HTML forms

The #151 standalone preview had no submit action. Its replacement handles
Enter and button submission locally. A successful format check clears
on the next edit. The form uses noValidate with explicit validate() for
inline feedback. The independent two-field test also checks native
constraint validation, focus order and empty FormData.

Existing agent capture already publishes filled state. Avoid a second
scan on ordinary input and change events when the invalid bit stays
constant. Normalization, manual checks and blur still refresh as needed.
Keep the live form owner and recheck after focus. Review caught a later
reset listener validating an old draft. Compare published presence with
the post-reset value before trusting the revision. Fieldsets present at
mount are observed for disabled changes. Remount after changing owners.

Run test_kit_export.py, test_kit_docs.py, test_kit_modules.py,
test_performance_tabs.py, test_docs_cache.py and the #150 selection checks.
TLC FormReset and CodeInsertion cover the abstract reset and selection
contracts. The browser tests cover the actual listener ordering. AnTT
checks existing C kernels. See BENCHMARKS.md for measurement scope.
Next test physical mobile Enter keys, software keyboard dismissal and
screen reader feedback. No device results are inferred from Chromium.

### #153 · Responsive split panels

The web kit now offers `mountSplitLayout(host, {resizable: true})`.
Existing account pages retain the static 44/56 layout. The interactive
example supports 30–60% with arrows, Shift, Home, End, drag and double
click. Below 42rem the panels stack and retain the last ratio for the
mount lifetime. Agents use inspect, setRatio and reset on opted-in mounts.
Check scripts/check_split.py for keyboard takeover during pointer capture,
scaled coordinates, RTL, accessible names and inactive handles.
SplitResize.tla explored 2,318 distinct states covering the abstract
lifecycle. Browser tests cover event delivery. AnTT checks C kernels.
See BENCHMARKS.md for timing scope. Next verify physical touch dragging
and screen reader announcements on devices. Rotated hosts remain untested.

### #154 and #155 · Touch gestures and focus

At a414cee a swipe on the full-height divider blocked native scrolling.
A focused separator could also disappear during stacking and leave the
keyboard on the document body. The optional split now reserves horizontal
dragging after 8 CSS px of touch motion. Vertical pans and pinch zoom
belong to the browser. A system-color grip remains visible in forced
colors. Only the focused disappearing divider transfers focus to the
named layout region. The region is outside sequential Tab order.

SplitResize.tla models gesture intent as categories, including keyboard
takeover and cancellation. TLC visited 3,652 distinct states. It does
not model the DOM or the browser's pixel threshold. See check_split.py
for focus behavior and test_split_touch.py for trusted Chromium input
at 820 × 760. The latter checks geometry, ARIA, agent state, native page
scroll, actual viewport zoom, edge drags and zero ratio writes for jitter.
AnTT Polyglot covers existing C kernels. Next check Safari and Android
hardware with assistive technology, especially focus after rotation.
No physical device timings are claimed.

The gallery range-slider drag missed its expected value once during
the combined run. check_scales.py now centers the track, checks pointer
actionability and verifies the drag target before pressing. Twenty
isolated drags then passed across 390 and 1360 CSS px. The original
cause remains unconfirmed. Keep the ±1 tolerance and inspect the logged
geometry if it recurs.

### #156 · Range slider input and gestures

Chromium at 390 × 900 reproduced a vertical pan changing 25–70 to 41–70
at 990462d. Pointerdown selected a handle before scroll intent was known.
Defer touch updates until a tap or horizontal intent. Near overlap wait
for direction. Keyboard input releases capture. Keep the native controls,
the interval, accessible bounds and data attributes synchronized. Input
capture already updates thumb metadata, so skip redundant whole-card scans
and only repair clamped values or direct pointer writes. Preserve the
rating control's full scan. Review caught native reset restoring both
handles to 50. Set explicit defaults and settle reset after the browser's
default action or before a subsequent edit.

RangeGesture.tla covers five logical positions, ordering, vertical
cancellation and keyboard takeover in 959 distinct states. The model
abstracts pixels and excludes DOM and form reset. AnTT checks C kernels.
See TESTING.md and BENCHMARKS.md for reproduction and limits. The earlier
isolated mouse miss still has no confirmed cause. Next check real touch
devices and screen readers and test moving a mounted slider between forms.

### #157 · Portable range slider

The standalone kit now has 13 copyable groups. range-slider.html is a
local nightly price filter with a histogram, match count and empty state.
The portable registry points to scales.js. Capture the IDs only after
initial publication. The two inspect results have different effective
limits. setValue rejects crossing, non-integer and unavailable targets.

At 2adc4da, moving the mounted range to a new form left the first reset
listener behind. Immediate edits could use a stale upper bound of 91
instead of 68. The new handler routes native reset by current form
membership with weak per-input registration and a shared tree listener.
An accepted reset survives a move before the timer runs. An unrelated
or canceled reset cannot overwrite it. Both handles must travel together
within one document or shadow tree. Remount when changing trees.

TLC explored 1,433 distinct RangeOwner states with two forms, no owner,
five positions, disposal and eventual timer delivery. Browser tests cover
actual event ordering. AnTT checks the existing C kernels. See TESTING.md
and BENCHMARKS.md. Further work should check physical mobile screen readers
and consider a separate portable rating guide using the same scale module.

### #158 · Star rating and native reset

At 55d16f9 resetting a form cleared all radio choices and the displayed
score but retained stale root metadata. The new implementation sets
defaultChecked, reconciles the original score and checks the active
form owner. A canceled click needs a deferred metadata update because
the browser reverts preactivation after dispatch. Keep the five inputs
in one form. The portable rating example uses 24 local ratings plus one
editable review. Its average is not submitted anywhere.

Rating.tla explored 4,295 distinct states with eventual timer delivery.
Browser tests cover native cancellation, form moves, touch, forced colors
and cleanup. AnTT checks the existing C kernels. See TESTING.md and
BENCHMARKS.md for scope. Next check physical touch with screen readers,
and profile native click and keyboard delivery separately from synthetic
change events. Remount when crossing document or shadow tree boundaries.

### #159 · Rating event delivery

At 17dd4b2 each trusted radio choice caused three full visits of the
rating card. The opted-in binding now reads live inputs, serializes the
four ordinary radio states once per module, and rechecks ARIA overrides
at every capture. Element insertion or removal invalidates cached siblings.
The first prototype missed synchronous updates to an appended button.
check_rating_delivery.py preserves that case and measures root queries
independently from timing. Generic bindings retain their original route.

RatingDelivery.tla covered 500 distinct states for one enabled group with
eventual timer delivery. Rating.tla separately covers ownership and
disposal. AnTT checks existing C kernels. See BENCHMARKS.md for both
runs and TESTING.md for validation. Next compare the added shared module
size with a rating-specific module and test a physical browser's input
to presentation latency independently of event processing time.

## #160 · Portable rating and range

The #159 fast path shipped with unrelated controls via agent.js. Move the
specialized tracker into rating.js, install it only for that group and
share card creation and reset routing via scale-base.js. Keep scales.js
for full installs. The portable registry, source manifest, examples,
offline downloads and benchmark harnesses must agree on the imports.
See TESTING.md and BENCHMARKS.md. All 14 ZIPs shrank at the cost of one
extra module request for each scales example. TLC covered 500 distinct
RatingDelivery and 1,433 RangeOwner states. AnTT covers C kernels only.
Next measure cold and cached browser requests separately and investigate
trusted input tail variability before claiming a latency improvement.

## #161 · History traversal and module cache

The #160 follow-up measured HTTP reuse and exposed a separate Chromium
history issue. Selecting 1 star then following the sidebar to the price
filter, pressing End on Minimum and navigating Back restored native 1
with state 4. Forward restored native 240–240 with filtering at 100–240.
All four directional checks failed on 39221ea. The browser could restore
inputs silently after mount. Per-input autocomplete off keeps controlled
mount defaults authoritative without resetting unrelated host form fields
or triggering app callbacks. A live page may retain its edits. Apps can
persist selections explicitly across mounts. See TESTING.md for limits.
Next test Safari, Firefox and physical-device history restoration before
assuming the same suppression behavior. Measure presentation separately
from HTTP cache hits and event delivery.

## #162 · Newer session choice on restored pages

Chromium restored a frozen API page with light in memory after a newer
dark selection on the reference page. On 49dfc1e memory always won.
The shared pre-paint theme.js now saves the observed session record only
after both writes fail. Compare it on restore before applying the existing
persistent baseline policy. Keep at most 16 characters of session data
and never record user inputs. A write of identical content cannot be
distinguished from no write. Recovery to an empty store after a blocked
read preserves the current choice. Tests include actual cached returns,
legacy choices, session changes and touched scale controls.

Local Playwright CDN downloads returned 403. The isolated public test
branch used the pinned Playwright image. Firefox required a temporary
user-owned HOME. GitHub Actions run 52704897354 passed on Firefox 153
and WebKit 26.5. See TESTING.md for Linux reproduction and BENCHMARKS.md
for overhead. Real iOS Safari and Android back gestures remain unverified.
Next measure the fallback path separately and avoid additional storage
reads in the common case. Keep the hash-pinned UI Kit and core copies
identical on publication.

## #163 · Repeated selection and stale button metadata

A frozen page could see the same session bytes before and after two
intervening toggles. On 3809c23 that let an older in-memory light choice
override the latest dark selection. The shared pre-paint script now
increments a decimal revision on fallback writes only. New readers accept
plain themes, theme@baseline and theme@baseline#revision (24 characters
maximum). Older scripts may ignore revisioned records until reloaded.
A deletion followed by recreation or counter wrap after 4,294,967,295
can still repeat a record. Storage is per tab and origin. This does not
provide synchronization between different origins.

Headers compare each visible or agent property before writing. Skipping
all checks on matching themes left disabled state stale. The fixed set
of JSON strings covers the two header shapes. Update them and the repair
tests together if those controls gain more state. Chromium verified eight
trusted cached returns. Linux Firefox and WebKit passed in Actions run
52706124722 on fixture e159354. See TESTING.md and BENCHMARKS.md for
commands, slower core results and limits. Next investigate real device
navigation and a separate stale record after session removal and recreation.

## #164 · Saved performance reports

At b89d5ab comparing distant sections required returning to the search
field repeatedly. The performance-only finder now uses its existing
reading target for Saved and Copy link. The selection is captured when
the panel opens. Follow the named links to compare the original sections.
The list preserves save order, skips unknown IDs and caps input at 2,048
characters and 12 entries. Only recognized report IDs and recorded topic
intro IDs are persisted to gpui-c.saved-reports.v1. Same-origin tabs read
updates. Failed writes keep an in-page list. Concurrent writes are last
writer wins. No queries, URLs or measurements are stored. The full report
catalog stays available without JS.

An unconditional scroll on short screens originally changed the reading
position. Align the finder only when below the sticky position. Compact
landscape deep links need header geometry before the first ResizeObserver
callback. Invalidate pending clipboard feedback on opening Saved. Accept
recorded introduction headings in the existing jump handler. Do not let
saved IDs launch the live suite. See TESTING.md and BENCHMARKS.md for
reproduction and the extra script size. Next measure cold construction
and review short-screen focus under browser text zoom.

Linux Firefox 153 and WebKit 26.5 passed the final navigation suite on
fixture eb4e83e in GitHub Actions run 52707802262. This includes the
640 × 360 direct fragment check and a saved CPU introduction.

### #166 and #167 — topic search and native platform references

The native measurement menu was difficult to scan on long topics.
report_finder.js enhances the generated options and reuses rows within
one opening. Closing discards nodes so old references cannot act on a
new menu. Keep the fallback in performance_page.py and route selection
through the existing report navigator. The sticky finder and visual
viewport determine available space. See ReportCombo.tla, TESTING.md
and BENCHMARKS.md for the model, checks and workload.

Android, iOS/iPadOS, macOS, Windows and Linux now link to the same
23 C references from #components. Separate host evidence stays above
the gallery. Shared frames use the packaged scalar GSAP-C renderer at
760 × 320 with fixed timestamps. Text field, X11 and Vulkan are documented
as partial native facilities. Keep the separate web UI Kit inventory
out of native support claims. Check scripts/render_catalog.json after
rebuilding, review every changed image and rerun the full docs verifier.
Next collect host captures with OS, architecture and scale recorded,
starting with the Android keyboard and Apple SDK checks. Resume the
saved-report follow-up in #165 separately.

Fixture 9187974 passed the combo and blocked-module fallback suite on
Linux Firefox 153 and WebKit 26.5 in GitHub Actions run 52709569648.
Chromium checks cover all five native guide inventories. A modified
copy with a missing Android link and corrupted button PNG was rejected.
Final fixture a46ab87 added hit testing of the input and active option
after rotation to 568 × 320, 480 × 280 and 390 × 760. Chromium 156 and
Actions run 52709953185 (Firefox and WebKit) passed. Keep the secondary
toolbar in flow during short landscape selections.

### #165 — retained Saved rows and focus

Replacing the entire saved report list disrupted keyboard users and
retired every agent handle on any change. report_finder.js now holds
at most twelve rows keyed by catalog ID. Move siblings around a focused
row because reparenting it can blur the active link. If the focused row
disappears, retain the control type at the old index, clamped to the last
row. Fall back to an enabled panel control or the disclosure when empty.
A removed key gets a fresh row on return, even after an observed removal
while closed. Check ownership, action identity and availability on use.
A storage error makes this document temporary until reload. A later
successful write must never replay its unsynchronized list over another tab.

TLC reached 1,086 distinct SavedRows states and 1,320 SavedReports states.
See TESTING.md and BENCHMARKS.md for scope and reproduction. The edit path
improved in all 30 immediate-parent pairs. Initial opening still constructs
all entries and its p95 rose. Next profile that path without eager indexing
or delayed action metadata. Cross-tab membership updates use storage
notifications and are not transactional. Simultaneous writes and coalesced
unobserved intermediate states remain outside the guarantees.

The three-engine regression suite passed with Chromium 156 locally and
Linux Firefox 153 and WebKit 26.5 on fixture e262585 in Actions run
52711362829. #168 tracks first-open tail profiling. #83 tracks native
UI Kit parity independently of these browser-only measurements.

### #168 — first-open measurements and regression coverage

The original Saved first-open handler set scrollTop even on an untouched
scroller. It also published metadata for inserted rows synchronously and
then visited them again during mutation delivery. Use the existing full
finder refresh once after first-open ARIA changes. It drains queued records
and visits the completed controls before returning. Keep the selective
refresh path for edits. Reset scrolling only on subsequent openings.
The second trial also isolated the finder layout and reserved gutter
space to avoid wrapping twice with classic scrollbars.

See TESTING.md for the paired protocol. BENCHMARKS.md includes both trials
and the repeat. The full list showed mixed p95 results. Follow up on a
controlled host with longer runs, separating wall time and renderer CPU
time before claiming a tail improvement. Do not infer device latency from
these browser results. #83 remains the separate shared native UI Kit effort.

Linux Firefox and WebKit passed all six jobs on the final generated
fixture 9e17a7f in Actions run 52713357151. The matrix exercised Saved
editing, normal and restricted storage, reopening and searchable menus.
TLC rechecked SavedRows and SavedReports. The chart generator rejected a
mismatched profile, invalid median and missing sample in local controls.

## #169 · Offline UIKit account sample

Starting at 6104029, moved Android snapshot guards and private edits into
examples/mobile_account.h. Keep examples/account.c as the only model for
the two mobile demos. ports/ios/GpuiAccount.m binds two UIKeyInput views
and accessible activation to the same IDs as Android. Delay keyboard
changes until pointer release so layout changes cannot cancel submission.
Use ports/ios/README.md for a simulator run. Dashboard and account are
separate executables. The two account illustrations are Linux renders.

A strict POSIX build hid anonymous mmap on Apple. Enable Darwin extensions
for Apple targets. Xcode 16.4 built the GSAP-off slices on arm64 and Intel.
Xcode 26.6 rejected the exact-length digit tables in src/core/strbuf.c.
Infer sizes to include the terminator. Four WASM hashes and twenty
previews remained unchanged. TLC covered 388 distinct abstract states.
Both the focus and validity negative controls failed as expected. Release
passed 28 tests, ASan/UBSan passed 29 with offscreen Vulkan skipped.
See BENCHMARKS.md for Linux batch timings. The next #83 checks include
rotation during entry, floating keyboard, VoiceOver and Retina clarity.
Do not infer hardware input or frame performance from synthetic callbacks.

The first Xcode 16.4 XCFramework passed packaging but failed x86_64
linking in run 52715508042. CMake chose one SIMD source list for a
two-architecture build. Configure each architecture independently using
CMAKE_OSX_ARCHITECTURES for dispatch selection. Link the form against
both archives and combine just the simulator slices before packaging.

Run 52718698605 (40f596e) linked both architectures and passed the iPhone
and iPad callback tests under Xcode 16.4 on Apple Silicon with GSAP off.
Repeat on an Intel simulator and Xcode 26.6. GitHub did not allocate
the original macos-26 runner for the lookup table fix. See #169.

Main advanced to a29819a (OPT-12) before publication. Merge 7fdc6aa
preserves the AVX floating-point contraction flags and the Apple target
selection. This integration changed all four WASM hashes. All 20 catalog
previews stayed identical and also matched SIMD128. See BENCHMARKS.md
for both noisy paired dashboard runs. Repeat isolated shadow measurements
before attributing any dashboard effect to vectorization.

Merged fixture fbccb2d passed both simulators in run 52720903085. The
follow-up renderer audit 7b66c37 arrived after that simulator run.

## #170 · Repeatable Apple Simulator checks

From a493cb0, the UIKit account workflow fetches its public Git revision
without third-party actions or write permissions. Use workflow_dispatch
or bash ports/ios/check_simulators.sh on a disposable host. The script
selects shutdown simulators per family, boots and cleans up only its own
devices and prints the requested SDK and actual runtime. The SDK limit is
a conservative selection rule for this runner. Follow ports/ios/README.md.

Xcode 26.6 (run 52722963210) rejected bitwise combination of different
Core Graphics enum types. Convert the alpha flag before OR in platform_ios.m.
Keep warnings as errors. Clear handles after a failed launch, and skip
inactive callbacks without a window. Four independent checks examined
lifecycle, synthetic input, docs and runner cleanup. A malformed marker
containing the current UUID on its own line falsely passed with grep.
Use exact bytes and check populated frames before password clearing.
Run the five offline Python tests from TESTING.md for launcher behavior.
The Linux account trio passed Release and ASan/UBSan. TLC covered 388
states, AnTT ran the separate C kernels. All four WASM digests and twenty
previews were unchanged. There is no new performance claim for these
test and host changes. For device parity continue #83 with synthetic data.

Run 52723112263 at 5b4924f passed all four account callback scenarios
on Apple Silicon (Xcode 26.6, SDK/runtime 26.5) and Intel (Xcode 16.4,
SDK/runtime 18.5). See ports/ios/README.md for the device matrix. Repeat
the workflow when upgrading the UIKit bridge or Xcode. Preserve the
distinction between Linux illustrations and tested simulator behavior.

## #171 · Concurrent OPT-13 integration

Main advanced to 9905380 after the Simulator run. The merged renderer
at bfaf3ad built in Release but failed the sanitizer build with three
-Werror=conversion diagnostics in simd_avx512.c. Narrow the bounded
conditional result once after integer promotion. GCC with release flags
and -fno-lto -g0 emitted identical 50,302-byte assembly listings before
and after the cast fix. Release passed 28 tests, sanitizers passed 29
with Vulkan offscreen skipped. Android JNI and APK builds passed.
All twenty scalar and SIMD128 images matched. The Apple results above
apply to 5b4924f and predate the glyph optimization.

## #172 · Light and dark account views

At c26bb36 the iOS account guide showed two Linux renders at different
sizes without following the site theme. The new Simulator-only capture
bundle at 575732a draws only an empty, noninteractive app layer. Inspect
the separately launched smoke test and the captures independently. See
ports/ios/README.md for manual reproduction. Use disposable hosts and
serialize launches on each device. Do not publish typed sample data.

Four reviewers covered UIKit isolation, portable layout, guide claims and
launcher regression tests. Nine offline tests, including missing PNG and
malformed marker cases, passed. TLC enumerated 388 account states. AnTT
checked the separate verified kernels. Simulator capacity cancelled
52731560039 and 52734136687. Intel run 52736598314 passed both callbacks
and exported four frames, but annotation truncation prevented local
digest verification. Reject partial frames. Keep the test workflow with
image output on the temporary checks branch only.

The account links expose stable ios-preview-phone and ios-preview-tablet
IDs. Switching themes updates both links and image sources. The platform
tests caught an overwritten search title during asset copying. A dedicated
copy function isolates filenames and the suite checks titles, agent IDs,
decoding, sizes, tone range, theme and source equality. Use bench_account
with phone-light, phone-dark, tablet-light or tablet-dark to compare
portable Linux output at fixed reference sizes. Run on a no-FreeType
build and convert each PPM to PNG with convert -strip.

After merging 98579d0 at d5473b7, all 20 WASM reference frames matched
between variants and all four headless Linux form images were unchanged.
Release passed 28 tests, ASan/UBSan passed 29 with Vulkan offscreen
skipped. JNI and unsigned Android APK builds passed. BENCHMARKS.md links
both paired dashboard runs with module hashes and sampling caveats.

Run 52739301342 hit a per-step annotation count limit. On the isolated
check branch, run 52741544108 (b569797) delivered the four complete
losslessly compressed PNGs in groups. Matched SHA-256 for every file and
reviewed both appearances. The production workflow does not export images.
Use local capture instructions for subsequent refreshes. These are UIKit
layers, not captures of the physical device. They predate 7e53454.

Merged 7e53454 into 203fef4 after the captures. Release and sanitizer
results repeated, including the Vulkan skip. Four portable views remained
byte-identical and 20 WASM previews matched across variants. The web
performance tab shows the separate CPU-pinned repeat from BENCHMARKS.md.

### #173 · Native galleries follow the site theme

The #167 catalog had one dark reference per browser scene. Use the
shared theme property (i32 1) for both variants, including the dashboard
without an exposed theme control. Preserve the open dialog and the ninth
animation frame. All 40 packaged scalar frames matched SIMD128 byte for
byte. The five guides retain 23 individual reference links each. Only
the 20 browser scenes have shared 760 × 320 WASM thumbnails. Field, X11
and Vulkan still need separate host evidence.

An early dark src fetched four extra images (56,896 bytes) on a saved
light Linux guide. scripts/native_previews.js now sets the source once
the shared theme is known, independently of docs-app.js. With scripting
disabled the noscript markup supplies dark images. The same listener
updates #172 iOS full-size links. See BENCHMARKS.md for the measured
tradeoff. Continue native captures separately and label each device,
backend and runtime. Keep real host images distinct from WASM examples.

### #174 · Continuous gallery verification

At a1a9d56 the verifier counted URLs across a whole page. Swapping two
light images or moving a dark URL from noscript to a live image kept
the counts unchanged. scripts/native_catalog_check.py parses each card
and binds images, symbols, route and agent ID to one catalog entry.
scripts/component_contract.py checks IDs and routes across native and
browser entries and requires uint32 property and action IDs. The static
checks cannot establish runtime accessibility or device parity.

Run python3 -BS scripts/test_native_catalog.py from a clean checkout.
The Native catalog workflow uses the exact public revision and no
third-party actions. Offline fixtures cover five galleries with their
page shells. Release verification checks the actual packaged HTML.
See BENCHMARKS.md for local cost. Keep the #173 browser checks and #83
device work separate. If hosted checkout changes, reproduce locally
first and repair the fetch step without introducing write permissions.

### #175 · X11 keyboard and validation views

Follow #83 and #86. The Linux guide at 6bfa7e4 offered one Wayland
capture. tests/test_account_x11.c now exercises compact keyboard states
on a private Xvfb server. Validate mapped size and depth, stable focus
IDs, outline color and both error nodes. XFlush is asynchronous, so
retry the readback on the observer connection for up to one second
without forcing a repaint. Save only empty renderer frames after exact
RGB comparison. Two local captures matched. Follow TESTING.md to repeat.

scripts/platform_guides.py and build_docs_site.py share the existing
theme-aware image and full-size link behavior with iOS. The Linux
section uses three states and a verified timing summary. The Chromium
suite checks source bytes, decoded image uniqueness, agent navigation and
both themes. See BENCHMARKS.md for limitations. Next compare equivalent
mapped states on Wayland. Physical keyboard, IME and scanout testing
remain separate. The shared component thumbnails are still WASM renders.

### #176 · Compare the same empty form on two Linux backends

At 4bf6e7d only X11 had full RGB evidence for the compact gallery.
scripts/test_account_wayland.py --parity now drives the production
account_app in a separate, single-output headless Sway session. It waits
for the correct process, focus and dimensions. A first read may contain
the previous frame. Keep polling bounded and compare the final raw bytes
before recording a match. X11 reference PNGs are reused on the Linux
guide. No duplicate assets or recordings of filled fields are needed.

Both release-gsap and asan-ubsan-gsap matched six states. Substituting
password-dark for email-dark in a temporary copy failed with 4,563 RGB
pixel differences and wrote no report. Sway reported missing optional
swaybg on this host. Each opaque client covered the entire output.
AccountForm and WaylandInput TLC checked 1,101 and 236 distinct states,
respectively. AnTT covered the existing core kernels. Static CI checks
the report inventory, source hashes and result structure. It cannot
exercise a compositor. See TESTING.md for regeneration. Next extend
the matched states to another scale or adapter and preserve #83 tracking
for real hardware, keyboard and accessibility work.

### #177 and #178 · Win32 account verification and Linux typography

At ce3f20d the Windows guide showed only the large validation view.
tests/test_account_win32.c now uses the test thread's own HWND and a
top-down GDI DIB for six empty states. Read after GdiFlush and compare
BGR to opaque renderer data. Only the verified software bytes are saved.
The default Windows test and separate --bench mode still run without
capture. Both MinGW variants produced identical frames in Wine 10.
A wrong focus reference caused scripts/check_account_gdi.py to reject
the set. Follow TESTING.md in fresh directories.

The system-font comparison showed 38,524 differences. The new Linux
GPUI_USE_SYSTEM_FONTS option gates both detection and cached library
flags. OFF yielded exact matches to all Win32 frames and kept X11, PNG
and Wayland. ON remains the default. The six published PNGs are the
verified embedded X11 control files with identical decoded Win32 bytes.
The Windows guide shares the Linux account sequence and documents the
Wine scope. Rebuilt web modules kept identical hashes. Next rerun on a
native Windows desktop at multiple DPI settings and measure Tab timing
under paired load before attributing any performance change. #86 remains
open for host keyboard and accessibility checks.

## #179 · Win32 focus and idle paint

Follow-up to #177 and #95. Reused the X11 channel swap and row comparison
in a private header. The existing scratch buffer now doubles as the last
successful Win32 frame. Send one contiguous band at 1:1, keep full sampling
for scaling and invalidate on size changes, minimize or failure. Independent
review highlighted idle exposure and same-size DPI transitions. WM_PAINT
now restores through the clipped paint DC and requests a new frame on failure.
The opt-in private desktop probe and Win32Paint model cover recovery at
different levels. TLC checks an abstract four-row cache, without modeling GDI.

See [paired results](../BENCHMARKS.md#win32-focus-and-pixel-conversion-179)
and the Desktop report at performance/#win32-tabs. All six #177 captures
remained identical in both builds. Next repeat with native Windows, mixed
DPI monitors, occlusion and sustained animation. Keep the Wine results
separate from hardware evidence. Check the X11 shared helper on future edits.

## Saved toolbar follow-up (#168, #180, #181)

Four independent reviews covered measurement, JavaScript, layout and
browser regressions. Retained buttons still had valid local parents when
the entire list left its owner. On 9968aef a detached remove reduced the
count from 12 to 11. Validate the original connected ownership path and
reject hidden or inactive actions. Publish count metadata once per size.
The fixed copy status also overlapped the 64px toolbar at desktop width.
Disable layout containment during confirmation. Browsers lacking :has keep
style containment only. Check the actual rectangles when changing its CSS.

Run 52753451818 passed all six Firefox and WebKit suites. Chromium covers
clipboard, manual fallback, storage failure, stale handles and keyboard edits.
TLC rechecked SavedRows, SavedReports and ReportShare. These models abstract
browser geometry and DOM ownership. AnTT checked the C kernels separately.
See TESTING.md and BENCHMARKS.md for the two timing protocols. Retain the
historical samples even if they disagree with a shorter trial.

Upstream 4c8915f landed during the trials. The measured pair kept the
9968aef page and changed only finder assets. Live WASM was never loaded.
Release packaging includes OPT-16. Reconfigure every cached web build
directory before packaging until #182 is resolved. On this host Clang 19
and Chromium 156 reproduced all 40 preview image hashes. Compiler and
binary hashes differ from the upstream Clang 18 package. The published
site retains the exact upstream d68462b WASM tree after comparing checksums,
provenance and SBOM. The local Clang 19 builds were verification controls.

#168 remains open. The 40-pair ordinary comparison improved twelve-row
median and p95, yet the 30-pair edit run showed worse p95 and slower
remove/restore cycles. Trace clocks sometimes disagree. Next isolate CSS
invalidation from the ownership checks with crossed builds, keep both
negative controls, and repeat on an otherwise idle machine. Never use
difference of clock readings as a direct measurement of scheduler delay.

## #182 · WebAssembly source revision

The two modules used to agree with each other even when CMake still held
an old configure-time HEAD. The build now samples the checkout into a
content-stable link dependency. The post-link hook records that sample
alongside the digest. Both matching stale builds and one-sided rebuilds
fail before replacing a distribution. The packager rechecks HEAD before
publishing staged output. Read-only verification checks the manifest,
SBOM, provenance and both modules against each other.

Four independent reviews covered build ordering, historical callers, stale
pair fixtures and a TLC model. See TESTING.md and BENCHMARKS.md. The model
assumes successful atomic link and metadata writes. Concurrent source edits,
unsigned metadata and uncommitted content remain outside its guarantees.
The docs retain the already verified OPT-16 release and its original
provenance. All 40 previews matched. The independent review found an older
matrix compatibility gap tracked separately in #183. Isolate adaptations
to the local fixtures and keep production verification strict.

## #183 · Restore local matrix replay

All three historical preparation commands raised KeyError on gsap_profile
after the production package format changed. Four independent reviews
covered the two matrix families, benchmark protocol and negative tests.
The archived sources contain the same package builder. The loader checks
its pinned digest and runs exactly those bytes. Both workflows validate
the archived artifacts. The production package path is unchanged and
rejects the synthetic revision labels.

The optional original pair loads Dialog Pages eb67ede and 7cc17cb. The
pre-merge Accordion replay pairs Pages 83d9fc5 with the 81254df adapter
and identical renderer bytes. The seven generated hashes match the
200a697 record. The merged experiment still uses the published sites.
The #75 redirect assertion previously stopped the #72 historical control.
Preserve the original observation only for the recorded JS digest and
cells. See TESTING.md for commands. Use new output paths for full sessions
and preserve the original reports. A replay never authorizes deployment
of crossed sites.

## #184 and #185 · Inspect reference frames on native guides

The guide grid made captions inside 760 × 320 frames difficult to read.
Each browser-capable reference now has a sibling expand button. Agent ID
`native-android-zoom-button` opens the Android guide's Button preview.
Read `data-native-current` and `data-gpui-theme` on `#native-viewer`.
Arrow keys wrap over the filtered selection. On narrow screens use 1:1
to center the frame and pan. Focus the image region to scroll with arrow
keys. Escape returns to the opener. The ordinary links, native-only cards
and no-script dark fallback still work. The dialog uses a single image
and stays independent of WASM startup. Only the account sections carry
host-specific evidence. Collect more real captures as devices become
available. Never relabel these shared reference images as device tests.

Independent review reproduced stale copy feedback on rapid repeats.
Capture the idle label once, ignore late results and reset both outcomes.
The clipboard test uses a simulated writer. Real permission prompts
remain browser-dependent. The bounded PreviewViewer model passed 88
distinct states. It assumes an attached opener and an inert background.
AnTT Polyglot checked the existing core kernels only.

Integrated renderer revision 01bacfe. Both verified Clang 19.1.7 web
profiles were packaged against clean checkouts of that revision. The
GSAP-enabled scalar and SIMD128 modules each reproduced all 40 checked-in
frames in Chromium 156. The older Pages package used Clang 18.1.3.
Avoid attributing byte or speed differences to the renderer change alone.
Keep the package and page revision distinct during the next upgrade.

## #186 · Rotation with an open preview

Independent review reproduced toolbar clipping, a hidden focused size
control and the delayed close handler stealing focus from the search box.
The viewer now gives its two bars intrinsic height and the frame the
remaining space. The contained image fits both dimensions. Actual pixels
pan inside the frame, with a ResizeObserver connected only in that mode.
Instant keyboard steps avoid a previous smooth pan finishing on the next
image. Keep the focused or pressed size button visible through resizes.
Focus the opener before showModal and leave any newer focus alone when
the queued close event arrives.

The TLC model covers compact and roomy views, actual size and size focus
in 464 distinct states. Its ordinary return-to-opener assumption excludes
an intervening focus request, covered in Chromium instead. AnTT Polyglot
ran against the existing core kernels. Browser tests cover CSS viewports
and synthetic touch. Repeat on physical Safari and Android with browser
chrome, zoom and safe areas when available. No native renderer change.

## #187 · Measure the same viewer in alternating order

Single sessions in #186 suggested a slower first open and dark tail.
Compare the exact Pages snapshots af972ea and e42dfee. Each pair uses
two separate browser contexts in a shared process. The report keeps
synthetic layout, decode, synchronous close and queued event durations.
The displayed paired data come from the stricter second run. Preserve
the pilot with its shorter request observation window. The bounded
ViewerPairs model covers arm order, fresh contexts, first and repeat
sampling, timeouts and lost focus. It does not establish browser speed.

The larger dark repeat p95 appeared in both paired series. In the
four-way run even the unmodified viewer fell to 31 ms p95. Removing the
grid rule and the pre-open focus call together yielded 29.6 ms. Neither
change explains the full difference. Leave production focus and grid
behavior intact. Next record post-layout decode wait and scheduling
with a matching no-op control. Keep trace collection outside release
timing and preserve the paired inputs and viewport.
Track the scheduling control in #188. Keep the published timing and
functional reports separate. ViewerPairs explored 321 distinct model
states and PreviewViewer 464. AnTT Polyglot ran on the existing C core.

#189 followed one synthetic landscape tap that opened the Button reference
during startup. The page has smooth anchor scrolling. The precise cause
was not isolated. The settled guide sweep now checks the hit target and
destination, with reduced motion and instant centering before a synthetic touch tap.
This is test stabilization. The production touch handler is unchanged.

## #189 · Default-motion gallery startup

Reproduced an expand touch turning into a link click on the Linux guide.
The former filter setup ran after zoom activation. Delaying docs-app.js
also delayed fragment positioning and lazy account images with auto
sizes could move subsequent content. Moving the filter into previews.js
stabilized the header. Reserving image bounds from the capture dimensions
stabilized document coordinates. The intermediate build still jumped
from screen Y 138 to 479 on the Windows launcher. Loading the shared
module asynchronously only on native guides lets fragment navigation
settle independently. The native catalog target uses immediate scrolling.
The presence of the module still controls agent synchronization, site
search and copy actions. The catalog filter works with it blocked.

CatalogStartup verified 24 states for header and zoom ordering. The model
does not check geometry. Chromium traces cover default motion, a delayed
module and both pointer and click targets. Keep the reduced-motion sweep
for all 100 reference views. AnTT Polyglot ran on the existing C kernels.
Repeat with physical devices and dynamic browser bars when available.

## #188 · Separate elapsed decode waits from rendering work

The forced-layout benchmark now shares its fresh context and cleanup
checks with a separate wait experiment. Compare the same modal under
both targets. The control awaits the predecoded thumbnail before checking
the viewer outside the timer. Keep task probes in separate launches.
The earlier dark tail direction reversed in the primary comparison.
In the diagnostic pass slow dark B waits coincided with delayed message
callbacks. No production change follows from those observations. Keep
the mobile grid, explicit focus and detached-image cleanup. If revisiting
this, use independent process batches and actual presentation evidence
before attributing a user-visible delay to decode.

The bounded ViewerWait model covers both target orders, task and promise
completion, close and restored focus. TLC found 548 distinct states.
It abstracts timing and rendering. AnTT Polyglot covers the existing
C kernels. The report stores fixed labels, relative times, viewport,
browser version and asset hashes without browser traces or local paths.

## #190 · Return to the same platform from Text field

The five native cards formerly opened a shared example without platform
context. The field page now uses the existing reviewed account images in
`scripts/field_views.py` and route-local JS and CSS. Linux is the default.
The guide link in each panel returns to that host. Keep the old fragment
targets for links from existing documents. No WASM scene or runtime changed.

TLC explored 6,430 distinct states. The AnTT Polyglot run covers the existing
C kernels only. See BENCHMARKS.md for gallery transfer and TESTING.md for
the browser replay. Next obtain Android and macOS host captures with the
same focus and validation states, document scale and input conditions,
then replace the fixed Linux references and update the TLC variants,
gallery budget and offline assertions together. Confirm real hardware,
IME and screen reader behavior independently of the screenshots.

## #191 and #192 · Field history and OPT-18 replay

Home could leave the focused tab behind the sticky header. Moving focus
now scrolls only as far as needed with the header margin. Section history
stores an allowlisted platform fragment in the current entry, so Back and
reload recover context while a fresh API URL still opens Linux. The TLC
model now records the selected panel per entry. It checked 6,190 distinct
states with at most three entries. Reintroducing the old traversal failed
the consistency invariant. The browser handles focus and geometry outside
the model. The existing AnTT Polyglot checks cover C kernels.

Upstream 7688a6e changed renderer inputs during this work. Rebuilt the four
WASM variants, refreshed package reports from clean source and regenerated
the catalog digest. All 40 reference PNGs stayed byte-identical. The new
plain replay also checks the 38 shared frames in each plain build. Keep
the GSAP adapter excluded only for plain packages. TESTING.md lists the
commands. Next verify history and forced colors with platform assistive
technology and obtain the missing native device captures from #190.

For the next performance pass, #193 tracks isolated OPT-18 measurements.
The first run shared the host with guide tests. Both targets won 12/24
redraw blocks, with opposing changes in their medians. Use the archived
modules and keep the original mixed-load observations for comparison.

## #193 · Control the order of dashboard measurements

Published the 01bacfe and 7688a6e comparison at performance/#opt18-isolated.
The two real builds and two SIMD128 identical-module controls ran one at
a time. The new dashboard_report.opt18_summary validates trial inputs
using block_summary, then separates visit ratios from pooled p50/p95.
See BENCHMARKS.md for results and TESTING.md for archive replay. The
DashboardOrder model checked 340 distinct states for order balance and
warmup exclusion. AnTT Polyglot covers existing C kernels only.

The SIMD128 redraw comparison flips with block order. A/A and B/B also
showed variation. No renderer change is justified from that signal alone.
Investigate the higher lifecycle p95 next under #194. Retain the original
raw trial, split timing instrumentation from the control, and avoid
concurrent browser checks while collecting samples.

## #194 · Dashboard lifecycle stages

The #193 SIMD128 lifecycle tail appeared again in the separate untraced
A/B trial. The scalar direction reversed. Both paired ratios were 1.005.
The shell checks the archived packages before bench_lifecycle.py verifies
the exact module hashes. The probe measures a whole eight-cycle block with
CDP marks, and groups scene selection with the requested first step. A
clock inversion of 13.692 ms in a scalar B block prevents attributing the
observed tail to scheduling. Keep the signed values and the 100 µs timer
limit when comparing future samples. The TLC model covers order, temporary
instance counts, pairing and completion in 592 distinct states. AnTT
Polyglot covers existing C kernels only. See BENCHMARKS.md and TESTING.md.

The next lead is #195. gpui_web_create draws scene 0 before returning.
The host in wasm/gpui-c.js selects an explicit scene, invalidates and steps
again. Inspect gpui_web_create, gpui_web_select_scene and mountCanvas
together. Preserve existing users’ immediate framebuffer, clean step,
hashes, accessibility semantics and loader compatibility. Keep the original
benchmark workload and compare an explicit-scene path with matched output.

## #195 · One paint for explicit WASM scenes

The #194 probe identified the eager gallery render. In 9fa3507 the C
window step can prime time and flush the reactive graph without painting.
The ABI 2 loader feature-detects create_scene for numeric requests.
Legacy create still exposes an immediate framebuffer. Keep diagnostics
on the previous two-frame path because the scene reads gallery statistics.
The public frame counter measures completed software frames. See
PUBLICATION_RUNBOOK.md for raw ABI usage and the pre-step boundary.

The first prototype skipped the entire initial timed step. Both GSAP
adapter theme frames changed despite the historical agent trace matching.
An intermediate prototype cleared dirty, which reactive work could set
again. The shipped path explicitly gates paint after that work. Keep the
clock and full catalog regression fixtures. TLC explored 86 distinct
ExplicitMount states. AnTT covers the verified C kernels only.

BENCHMARKS.md separates measured dashboard lifecycles from screen latency.
B won all twelve paired visits. Keep the four-profile package records
together. A future pass should measure download, actual loader and DOM
presentation costs independently before generalizing to page startup.

## Issue 196 • UI Kit docs focus placement

The 390 px directory check once retained selection after Reset. Pointer
traces did not reproduce that failure, but the offscreen focus probe
consistently showed movement. Scope instant focus scrolling to the document
containing #kit-gallery. Keep the original click check and independent
focus regression in test_ui_kit.py. See BENCHMARKS.md for both controls.
The standalone kit and other docs routes retain their own motion settings.
If a click fails again, record the pointer targets and row IDs before
changing selection logic.

## Issue 197 • Native catalog sources

All five guides expose 20 WebAssembly previews and three native-only
references. Cards identify their source even when reached below the intro.
The latter cover the field, X11 and Vulkan. The platform-specific field
fragment and Linux backend restrictions still apply. This work adds no
device captures or new native ports. Continue host verification under #83.

Use data-native-source-filter on the actual buttons and data-native-source
on the links. The static generator and checker use docs/catalog.json.
Filtering updates visibility in place. The existing preview viewer snapshots
only visible triggers at open. TLC explored 192 distinct states. Chromium
passed all 15 guide and width combinations. AnTT covers C kernels only.
For timings see BENCHMARKS.md. The initial benchmark stalled waiting for
lazy offscreen images, so the fixture loads all thumbnails before timing.
Profile the Native only → All transition separately before changing layout.
Preserve document search, keyboard order, lazy image behavior and agent visibility.

## Issue 198 • Reuse hidden native preview groups

A forced height read dominated the warm restore path. The new catalog
stylesheet skips fully hidden sections while preserving descendant layout
trees. Individual misses still disappear normally. Read hidden attributes
for logical state. Avoid geometry reads on skipped descendants because
they can force rendering work. The first prototype left zero-height boxes
in flow, moving later headings down 16 px. Absolute placement relative
to the catalog restored the original visible geometry in all nine queries.
Early inline CSS experiments were blocked by CSP and discarded. Test the
built external stylesheet and check its computed effect.

See BENCHMARKS.md for paired samples, timing boundaries and control noise.
The 192-state CatalogSource TLC check covers logical visibility. AnTT
Polyglot ran on the C kernels. Chromium covered native find, focus,
accessible links, modal previews, hidden agent inspection and lazy
thumbnail traffic. WebKit and Gecko need separate validation. Startup
shifts are tracked in #199. No native device rendering changed here.

## Issue 200 • Shared chart agent links

The #198 performance test found the shared plot helper emitted a plain
link with no navigation metadata. The performance host binds controls on
selected interactive charts. Static plots now carry their contract in the
generated markup, including during startup and with script disabled.
The ID uses the source and an optional series, such as theme or window
width. Keep series stable when adding variants. See #198 for the related
filter experiment and BENCHMARKS.md for the markup cost.

## Issue 199 • Stable native guide startup

A Linux guide trace showed the account captures could add 1,232 CSS
pixels above the catalog at 320 px. Hero grid sizing also depended on the
decoded image width. The catalog initially lacked the filter header and
all themed preview boxes. Reserve space in catalog.css before JavaScript,
using the real validated portrait dimensions, a full-width hero track,
the static count and the thumbnail aspect ratio. Keep only one image
visible with scripting disabled. The first no-script test found unnamed
iOS links, so account anchors now have explicit accessible names.

If previews.js fails, the docs module restores static themed images and
links and removes the inactive filter. If both scripts fail with browser
scripting enabled, themed images can stay blank. Reference links remain
available. The no-script fallback is separate. Preserve the strict CSP
and test the actual SHA-384 cache key and SRI together.

The startup trace, benchmark and controls are in BENCHMARKS.md and TESTING.md.
TLC passed CatalogStartup (24 distinct states), CatalogSource (192) and
PreviewViewer (464). They check abstract input and visibility rules.
Use browser tests for actual dimensions, shifts and touch targets. Further
measurements should cover WebKit and Gecko and longer page lifetimes.

## Issue 201 • Integrate upstream OPT-19

During the guide work, main advanced to 27a32e2. The local renderer
input check reported stale catalog previews and native catalog CI run
52782253187 had failed. Fast-forwarded and built all four web variants
from the new renderer sources. Refreshed provenance and SBOMs from clean
27a32e2 package roots. Regenerating the gallery changed the source and
renderer hashes only. Do not replace the historical performance data with
a new binary size. Retest throughput separately before attributing native
speed differences to the new WASM builds.

## Issue 202 • Live chart arithmetic

The 1360 px performance suite once failed the exact full-width assertion.
That run did not preserve raw inputs. A controlled decimal case reproduces
the arithmetic failure independently. The local chart and paired worker
display now use the same ratio-first helper. Keep the strict assertion and
the separate controlled test even if normal timings happen to pass.

### #203–206 · WebAssembly row routing and native correctness

Renderer source 5e8498e. Independent review found that the old destination
pointer could advance beyond one-past-end after the last bottom row. Native
flushes now index only copied rows and keep full-width constant copies.
The tile cache no longer reserves 16 KiB per instance in WASM. The native
cache and heuristics remain intact. Both AVX-512 scale array pairs have
64-byte alignment. Two GCC 14 sanitizer failures at the scale load preceded
five successful isolated reruns with alignment. The underlying compiler
or runtime cause remains unproven. Release passed 29 tests, ASan/UBSan
passed 29 and skipped offscreen Vulkan. Both GSAP profiles passed package
verification, 312 catalog comparisons, mixed loaders, mount and growth
checks. The published 40 PNGs were unchanged. See TESTING.md for the
TLC scope and BENCHMARKS.md for the raw report method. Keep the historical
results pinned when updating packages.

The #206 isolated repeat did not reproduce the initial 1.28× early slowdown.
The last eight blocks reached 1.137× with noisy identical-build controls.
No narrow-specific workaround was applied. For a future change, repeat on
a second browser and device with separate compilation telemetry before
attributing any difference to V8 or the cache layout. The dashboard
sidebar changes the node count during the trace. Compare ordered IDs
between builds at matching steps and check initial counts separately.

### #207 and the #168 repeat · Saved action identity

Four independent reviewers covered JS, timing, lifecycle models and test
gaps. A synthetic click with an obsolete primary action closed Saved
on 85bcd3e. All four control types now check their stable ID, action,
availability and connected ownership before acting. Rows still validate
the live map entry, parent and destination. Storage-driven reorders keep
unchanged selection text nodes. The browser test swaps a retired row into
its original list to separate live identity from document attachment.
Firefox and WebKit passed all six jobs on fixture 5158b69 in Actions
run 52788657031. TLC checked 1,086 SavedRows and 1,320 SavedReports states.
These checks cover logical and UI consistency. Do not rely on DOM metadata
to authorize writes outside the local UI.

Use the fixtures pinned in TESTING.md to repeat the measurement before
changing the selection or toolbar again. The public report is appended
after measurement, so its page hash differs from the measured document.
Keep the checks even when investigating timing. A whole-script comparison
cannot identify the cost of an individual availability check.
