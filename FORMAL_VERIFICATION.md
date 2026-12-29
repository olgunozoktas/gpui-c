# GPUI-C Formal Verification Report (TLA+/TLC & CBMC)

> **Scope & Interpretation Warning**: Passing bounded TLA+/TLC model checking and CBMC verification proves that the *abstract state-machine models* and *isolated C core primitives* satisfy their stated safety and liveness properties within the explicitly reported bounds. It does **not** constitute a mathematical proof of the entire C codebase. Conformance between models and C code is enforced by targeted model-based tests (`tests/test_handle_tla_conformance.c`, `tests/test_concurrency.c`, `tests/test_reactive.c`, `tests/test_scene_renderer.c`).

## 1. TLA+ / TLC Model Checking (`specs/tla/`)

Executed with **TLC v1.8.0** (`OpenJDK 21`) with the configurations in `specs/tla/`. All 10 specifications pass with **0 invariant/temporal errors and 0 deadlocks**.

| Specification | Modeled Subsystem | Bounds (`CONSTANTS`) | States Generated | Distinct States | Verified Safety & Temporal Properties |
|---|---|---|---:|---:|---|
| `GenerationalHandle.tla` | `handle.c`, `entity_store.c` | `MaxSlots=2, MaxGen=3` | 2,206 | 343 | `TypeInvariant`, `NoUseAfterFree`, `NoDoubleFree`, `ValidHandleMatchesSlot` |
| `EventLoopScheduler.tla` | `scheduler.c`, `app.c` | `MaxTasks=3, MaxEvents=2` | 1,540 | 430 | `TypeInvariant`, `SleepImpliesIdle`, `StoppedImpliesDrained`, `StoppedIsTerminal`, `NoWorkAfterStop`, `ShutdownEventuallyStops` |
| `FrameSyncGpuLifecycle.tla` | `sw_renderer.c` | `FramesInFlight=2, MaxResources=2` | 3,538 | 867 | `TypeInvariant`, `NoDestroyWhileInUse`, `InFlightBounded`, `NoSubmitWhenDeviceLost`, `SubmittedEventuallyCompletes`, `DeviceLossEventuallyRecovers` |
| `ReactiveDependencyGraph.tla` | `reactive_graph.c` | `NumNodes=4, version<=3` | 6,733 | 1,645 | `TypeInvariant`, `AcyclicEdges`, `DirtyDownstreamClosed`, `TopologicalCleanOrder`, `AllDirtyEventuallyClean` |
| `SpscMpscQueue.tla` | `collections.c` (SPSC/MPSC) | `Capacity=3, MaxItems=3` | 38 | 25 | `TypeInvariant`, `BoundedSize`, `FifoOrder`, `NoLostOrDuplicatedItems`, `AllProducedEventuallyConsumed` |
| `WindowResourceLifecycle.tla` | `app.c`, `platform_*.c` | `MaxWindows=2` | 20 | 10 | `TypeInvariant`, `NoRenderOnDestroyedWindow`, `ShutdownClosesAllWindows` |
| `GsapBridgeLifecycle.tla` | Animation bridge | 2 slots, 3 generations, 3 tokens, capacity 2 | 3,376 | 1,116 | Frame advancement, generation checks, bounded queue, shutdown and idle behavior |
| `NativePlatformLifecycle.tla` | Platform surfaces | Finite lifecycle model | 124 | 32 | Suspension, surface loss, destruction and resume |
| `RoundedSpan.tla` | Rounded rectangle scanlines | Half-pixel coordinates from −8 to 8 and half-width from 0 to 8 | 11,370 | 5,685 | Endpoint eligibility implies eligibility at every interior sample |
| `UniformRows.tla` | Uniform Fenwick prefix decomposition | 1–128 rows, heights 0–16 | 11,985 | 9,809 | Prefix preservation and positive progress |

The scanline model checks the geometric condition for reusing a single color. The renderer regression test compares actual pixel values across transposed edges, including fractional boundaries and tile crossings.

### Counterexamples Caught & Resolved During Development
TLC caught **two real specification/design flaws** on the initial run (archived verbatim under `reports/tla/`):
1. **`reports/tla/counterexample_EventLoopScheduler.log`**: Violated `StoppedImpliesDrained` when shutdown was requested while `dirtyFrame = TRUE` (because `DrainOnShutdown` originally drained tasks and events but forgot to clear `dirtyFrame`). Fixed both `DrainOnShutdown` and `FinishShutdown` guards, and replaced a vacuous boolean invariant with true temporal properties `StoppedIsTerminal` and `NoWorkAfterStop`.
2. **`reports/tla/counterexample_ReactiveDependencyGraph.log`**: Deadlocked once all bounded node versions hit the model ceiling (`version = 3`). Added `Quiescent` fixed-point stutter and replaced a vacuous invariant with action property `TopologicalCleanOrder`.

## 2. CBMC Bounded Model Checking (`tests/cbmc/verify_core.c`)

Executed with **CBMC 5.95.1** (`--bounds-check --pointer-check --signed-overflow-check --unsigned-overflow-check --div-by-zero-check --conversion-check`; MiniSat 2.2.1; log saved in `reports/cbmc/verify_core.log`):

- **Result**: **63 / 63 properties SUCCESSFUL (`0 of 63 failed`, UNSATISFIABLE, 1.18 s)**.
- **Verified C Functions & Exact Bounds**:
  - `gpui_ckd_add_size`: Full 64-bit symbolic `(a, b)` overflow detection & exact sum.
  - `gpui_ckd_sub_size`: Full 64-bit symbolic `(a, b)` underflow detection & exact difference.
  - `gpui_ckd_mul_size`: Full 64-bit symbolic count `b` across 10 concrete element strides `{0, 1, 4, 8, 16, 24, 32, 64, 128, SIZE_MAX}` (bounded concrete strides avoid exponential 64-bit symbolic divider circuits in SAT).
  - `gpui_align_up_checked`: Full 64-bit symbolic `val` across all power-of-two alignments `2^0 .. 2^12` (1 B to 4096 B).
  - `gpui_handle_pack / index / gen / tag`: Full symbolic `(idx: uint32_t, gen: 1..GPUI_HANDLE_MAX_GEN, tag: uint8_t)` bijective round-trip with zero truncation.
  - SPSC ring index masking `(head & mask) < cap` for `cap = 16`.

## 3. Additional Tools Evaluated
- **Apalache / TLAPS / Frama-C WP / Eva**: Not installed in this VM environment (documented as not run; CBMC + TLC were executed directly).

### Local task board (issue 30)

Run TLC on specs/tla/TaskBoard.tla with TaskBoard.cfg. The bounded model
uses three fresh keys, three columns and abstract valid and invalid title
classes. It covers draft locking, invalid retry, cancel, title-only edits,
moves and one-level deletion recovery. TLC explored 20,339 distinct states
(121,096 generated, depth 17). Dropping the latest deletion in a temporary
negative check violated the transition property. This model excludes DOM
ordering, text parsing, focus and layout. Exercise those separately with
scripts/check_tasks.py through the gallery and standalone export suites.

### Independent task pages (issue 31)

TaskPages.tla with TaskPages.cfg checks two lanes of up to five records,
two per page. TLC explored 1,831 distinct states (18,949 generated,
depth 18). The model checks page bounds, isolation of navigation, source
clamping, append visibility and undo at any allowed insertion rank. A
temporary mutation forcing undo to reveal the last page failed at depth
six. The model abstracts record identity, ordering, DOM and real focus.
See TaskBoard for editing and scripts/check_task_pages.py for browser tests.

### Invitation roles and live validation (#36)

Invitations.tla models up to three live rows, four lifetime IDs, two
roles and five abstract address values. While invalid, role changes
preserve the first error. Editing, adding or removing re-evaluates the
first invalid prefix. Reset clears the error. TLC generated 211,241
states and explored 10,200 distinct states to depth 12. Replacing the
role transition with one that clears firstError violated Safety at
depth three. Browser tests cover DOM and focus timing outside this model.

### Account request cancellation (#37)

AccountCancellation.tla bounds the system to three attempts across three
view generations. Separate preparation and dispatch allow a view to close
during focus transfer. The model tracks ownership, outstanding work,
cancellation, settlement and applied results. TLC visited 4,552 distinct
states (8,837 generated, depth 13). Removing the dispatch ownership guard
violated Cancellation at depth four. This verifies the bounded transition
system. Browser tests separately exercise JavaScript focus and abort events.
A host or remote server may continue processing after client cancellation.

### Agent refresh ordering (#38)

AgentRefresh.tla describes two mounted controls and one observed flag
per control. It coalesces records by target. A full refresh consumes
prior work before visiting controls. Mutations between visits and after
the last visit must stay queued. Partial visits preserve pending sibling
work. TLC explored 340 distinct states (1,189 generated, depth nine).
Clearing on return or on a partial refresh violated RecordOrder in
separate mutations. The model abstracts DOM structure and disposal.
Browser checks cover nested IDs, stale binding calls and remount.

### Notification inbox (#39)

Inbox.tla uses five ordered public keys and a page size of two with all
32 initial read patterns. TLC generated 2,957 states and explored 502
distinct states. Invariants check page validity, visible keys by source
rank and global unread count. Transitions constrain toggles, bulk read,
filters and movement. Internal pages are zero-based. The UI publishes
one-based pages or zero for no matches. The browser tests separately
cover focus, validation, metadata, remount and stale button rejection.
An incorrect increment on marking a notification read violated
PagingAndCounts at depth two in a temporary mutated spec.

### Inbox cursor (#40)

InboxCursor.tla models seven fixed records with all 128 initial unread
subsets. The cursor for the current page advances when its first unread
item is removed. The rank at each saved boundary must equal the number
of unread items on earlier pages. Check page membership independently
by rank. Leaving the unread filter is modeled as a reset. Inbox.tla
covers the All view and its transitions.

TLC generated 2,707 states and reached 568 distinct states with page
size two. Sizes one, three and eight reached 1,349, 386 and 255 distinct
states. Advancing the cursor by one extra position on removal violated
CursorCorrect at depth two. This finite check does not model the DOM,
input copying or mutation of the underlying dataset by a server.

## InboxRequest (#41)

The TLC run for specs/tla/InboxRequest.cfg explored 10,370 generated states, 2,305 distinct, depth 13 with six requests in one mount. Ownership and Safety hold for superseded reads, serialized writes, late completion, read-only recovery and destruction. A negative control letting stale responses commit violated Ownership at depth 3. This checks abstract request ordering. Browser tests cover response validation, reentrant remounts and focus. Server consistency and eventual responses are outside the model.

### Inherited disabled updates (#42)

AgentRefresh now includes a group mutation affecting both observed flags.
TLC generated 1,529 states, 340 distinct, depth seven. Omitting descendant
queuing from GroupToggle violated Covered. This models a common change
to two affected controls and abstracts DOM inheritance. Chromium checks
fieldset toggles, the first legend exception, role metadata, focus and IDs.

### Long-page layout (#43)

Rechecked the unchanged Inbox (2,957 generated, 502 distinct, depth 5)
and InboxRequest (10,370 generated, 2,305 distinct, depth 13) models.
The optional CSS affects neither paging nor ownership. TLC does not model
visibility or scrolling. Chromium tests check computed visibility,
keyboard focus and live identities on the 10, 11 and 50 row boundaries.

### Current page inspection (#44)

InboxRequest now tracks a map from abstract row IDs to the generation
that supplied them. Nonempty pages share one key and include a unique
key. Every third request returns an empty page on success. Ownership
requires the map to match the latest ready page and be empty otherwise.
At limit six TLC checked 10,370 generated states, 2,305 distinct, depth
13. A temporary mutation retaining the old map on Start violated Ownership
at depth three. Inbox still passes (502 distinct states). Fixed controls,
DOM presence, ancestor policy, styles and geometry are browser concerns.

### Task and project inspection (#45)

Rechecked the unchanged TLC models. TaskBoard explored 20,339 distinct
states and TaskPages 1,831. ProjectBrowser explored 6,112, ProjectPages
18,688 and ProjectJump 125. AgentControls explored 36 and AgentRefresh
340. These bounded models cover edits, paging, navigation, pinning,
selection, abstract control dispatch and update ordering. They do not
prove ownership of actual DOM slots, shadow ancestry, modal exclusion,
privacy or rendered geometry. Separate Chromium tests exercise those.

### Task key lifetime (#46)

TaskKeys.tla models all 32 initial subsets of local-1 through local-5.
Within one mount, Add skips live and retired suffixes. Delete overwrites
the single Undo entry. Undo restores the original key. TLC checked
Coherent and Fresh over 16,928 generated states, 5,628 distinct, depth 12.
Ignoring retirement violated Coherent at depth two. Checking Fresh alone
caught reuse after deletion at depth three. The unchanged TaskBoard and
TaskPages models passed as well. TLC does not cover JavaScript parsing,
BigInt, DOM slots or runtime costs. The browser suite exercises noncanonical
slugs, the longest public numeric suffix and lost Undo history.

### Indexed key allocation (#47)

TaskKeys now permits index installation at any allocation boundary with
a range ending at 1 through 5. Install migrates covered retired IDs into
the same abstract set as covered live IDs. Coherent checks exact coverage
ahead of the monotonic cursor. Fresh still requires the first unused key.
TLC explored 526,773 generated states, 176,288 distinct, depth 15. A
temporary mutation omitting retired IDs during migration violated Coherent
at depth three. The model abstracts away scan timing and bits behind the
cursor. It does not prove JS word arithmetic, parsing or memory release.
Browser tests compare against a full history, including 31/32/33 and
63/64/65 boundaries and transitions into the map fallback.

## Form reads (#48)

Rerun TLC with one worker on Settings and Invitations using the matching
configs under specs/tla. Both queues emptied with no errors. Settings
generated 591 states (176 distinct, depth 15) for one pane, two mounts,
two valid snapshots, one invalid draft and at-most-once callback settlement.
Invitations generated 211,241 (10,200 distinct, depth 12) with up to three
live rows, four lifetime IDs, five address classes and two roles. These
existing models bound the underlying transitions. They do not model DOM
identity, content omission or eventual completion. The browser checks
check_settings_inspect.py and check_invitation_inspect.py exercise actual
reads across transitions and compare exact object fields.

## Account control lookup (#49)

TLC exhausted four existing model queues without errors. AccountView
was missing from specs/tla/run_tlc.sh and now runs alongside the others.

| Model | Generated | Distinct | Depth | Scope |
| --- | ---: | ---: | ---: | --- |
| AccountCancellation | 8837 | 4552 | 13 | Three attempts across three views |
| AccountEdit | 217 | 35 | 6 | Validation classes for one mounted form |
| AccountView | 172 | 60 | 9 | Four views |
| AccountVisibility | 287 | 63 | 8 | Three renders |

These models bound lifecycle transitions. Actual DOM ownership, snapshot
keys, suppressed content reads and reentrant callbacks are covered in
check_account_identity.py and check_account_inspect.py. The models
establish no guarantee about the host authentication service.

## Invitation numbering (#50)

InvitationLabels models one editor between resets with up to eight
issued IDs. Removal shifts survivors and leaves a contiguous range of
old labels. Each backward step fixes one number. Numbering checks
strict ID order and the exact label of each processed and pending
entry. Finishes checks completion under weak fairness for Relabel.
TLC generated 4,299 states, 2,294 distinct, depth 16. Both checks
passed. A temporary mutation writing cursor + 1 violated Numbering.
The standard runner includes the model.

Also reran Invitations (10,200 distinct states), Settings (176) and
AccountView (60). All four queues emptied without errors. These bounds
exclude browser form association and DOM mutation. check_form_owner.py
and check_invitation_rows.py exercise those behaviors in Chromium.

## Incremental duplicate feedback (#51)

InvitationEdits checks five ordered rows with four abstract inputs
(blank, malformed and two valid normalized addresses). It repairs the
edited row, the next leader for the old value and the former leader
for the new value. MatchesScan independently searches every prefix.
TLC generated 20,481 states, 1,024 distinct, depth six, no errors. A
temporary mutation omitting the former leader violated MatchesScan.
Invitations and InvitationLabels also passed with 10,200 and 2,294
distinct states. All three queues drained.

The model abstracts away native validity, index storage and error counts.
check_invitation_edits.py compares a 40-row editor with a full scan and
blocks an unrelated value read. check_invitation_recheck.py exercises
preview after silent assignments, removal, reset and focus in Chromium.

## Invitation retry equivalence (#52)

InvitationRetry compares all 15,625 pairs of three-row drafts over five
abstract inputs. Two values represent equivalent case variants. There
are only two distinct valid keys, so every prior three-row draft has an
error. ReuseSafe requires equal normalized vectors to produce identical
ordered feedback under an independent prefix comparison. TLC exhausted
the state space with no errors. A temporary mutation merging blank and
malformed input failed the invariant. The routine runner includes this
model. InvitationEdits, InvitationLabels and Invitations also passed
with 1,024, 2,294 and 10,200 distinct states respectively.

These checks concern abstract values. check_invitation_guards.py exercises
native ownership paths, disabled controls, blocked retries and error
focus. check_invitation_dense.py covers 128 rows, silent replacements,
duplicate ordering and controls redirected to another form.

## Invitation prefix reuse (#53)

InvitationPrefix checks three ordered rows with blank, malformed, two
equivalent spellings and two further valid addresses. TLC compared 204
invalid prior drafts against 216 replacements each, generating 88,128
states with 44,064 distinct pairs. MatchesScan passed for every pair.
A temporary mutation dropping prefix membership failed the invariant.
The model checks group membership and feedback across the split.
check_invitation_prefix.py exercises actual field reads and focus.
check_invitation_errors.py checks published codes, ownership, privacy
and teardown in Chromium. The model abstracts away DOM behavior.

## Published field errors (#54)

FormErrors abstracts login as two fields with silent and notified edits,
publication, availability, reset and destruction. PublishedOnly checks
field order, membership, reported codes and the password code restriction.
TLC generated 4,321 states, 432 distinct, depth eight. A temporary mutation
reporting the draft classification instead of the published code violated
the invariant. The routine runner now includes this model.

AccountCancellation, AccountEdit, AccountView, AccountVisibility and
Settings passed with 4,552, 35, 60, 63 and 176 distinct states respectively.
The models omit actual DOM ownership and value getter access. Browser
checks check_account_errors.py and check_settings_errors.py cover both,
plus callback rejection, reset, focus, fresh snapshots and teardown.

## Registry and runtime agreement (#55)

Reran FormErrors (432 distinct states), Settings (176), AccountEdit (35)
and InvitationPrefix (44,064). All four queues drained without errors.
These existing models bound validation behavior. Registry serialization
is verified separately. Export tests reject malformed declarations and
check metadata against nine real Chromium mounts, including the optional
inbox source method and both account views. Form checks exercise each
declared error code and compare the returned ID with the actual field.
The manifest and source archive are checked independently of the browser.

## Platform discovery (#56)

TLC exhausted the configured AgentControls (115 generated, 36 distinct,
depth 9), AgentRefresh (1529, 340, 7) and NativeAgentAppend (84147,
28732, 18) state spaces. Append uses one UI thread, capacity three,
four IDs and batches of up to two. These models do not check browser
navigation or prove liveness. AnTT Polyglot 2.1.1 completed the C kernel
check in scripts/run_antt_if_available.sh with an empty SARIF results array.
It does not analyze JavaScript or the registry generator.

GCC C23 checks covered 53 catalog identifiers and 17 agent functions.
Both static and shared release builds exposed all 17 agent functions.
The GSAP build exposed 50 catalog functions. Disabling GSAP removed the
five adapter functions. Eight native agent test cases passed per build.
An exported X11 symbol alone cannot establish a working display.

## Native focus transfer and server observation (#57)

TLC exhausted NativeAgentQueue (352 distinct states with one target and up
to two requests), NativeAgentAppend (28732), NativeAgentPatch (1580),
AgentControls (36) and AgentRefresh (340). Queue progress assumes continued
painting. The queue model excludes multiple focus targets and failed
presentation. AnTT Polyglot completed the existing verified C kernel checks
with zero SARIF results. Neither check establishes focus or pixel equality.

The C tests compare the published node and optional mirror over all 49
ordered focus pairs across seven targets, plus a disabled-source case.
Each pair compares every RGBA pixel with the next forced repaint. Xvfb
runs the same tests and independently samples checkbox colors on the
server. This covers a software X11 window without a window manager.

## Native modal cancellation (#58)

NativeAgentQueue now covers a background and two modal IDs. TLC exhausted
8052 generated states, 1056 distinct, depth 8, with one tracked target and
at most two requests. ModalCancellation checks cancellation and unchanged
callback effects when the host changes the declaration. UntilPaint and
StableDelivery cover repeated declarations and delivery with a stable
target. Progress requires fair painting. Three negative model mutations
violated ModalCancellation or UntilPaint as expected. The model treats
paint as atomic. C tests cover overlay ordering and ID reuse within paint.
AnTT Polyglot reported no findings for the verified C kernel subset.
This check does not cover the dashboard or authorize agent actions.

## Retained X11 presentation (#59)

TLC exhausted X11Present with 4626 generated states, 513 distinct states
and depth 4. The model uses four rows with two possible contents each.
It checks that the visible rows equal the cache after presentation and
that the contiguous upload covers the first through last differing rows.
An empty difference sends nothing. Poll restores a fully exposed window
from cache before painting. The model assumes successful atomic transfers.
It omits resizing, pixel conversion, event ordering outside the app loop
and the large-coordinate fallback. Xvfb checks actual RGB after a forced
clear, image size changes, distant differences and repeated uploads.
AnTT Polyglot completed the existing verified kernel checks with no SARIF
findings. Those checks exclude Xlib and the X11 backend.

## X11 channel conversion (#60)

For each bit position in the low byte, let d be red XOR blue. Red XOR d
equals blue, and blue XOR d equals red. Masking d to eight bits and applying
it at offsets 0 and 16 leaves green and alpha unchanged. All shifts operate
on unsigned 32-bit values. The Xvfb fixture checks all 65536 red/blue pairs
against an independent mask-and-shift RGB reference across two odd-size
images. The 24-bit display does not observe alpha.

TLC rechecked X11Present (4626 generated, 513 distinct, depth 4).
Skipping the first changed row in a negative control violated VisibleFrame
and ExactBand at depth 3. This model covers band publication, independent
of the pixel representation. AnTT Polyglot reported no findings for the
existing verified kernel subset. It does not verify the Xlib code or compiler.

## Native focus ownership (#61)

ModalFocus models one host with up to two overlays above the background,
three distinct dialog identities and two shared control IDs. The raw focus
owner persists until explicit assignment. The host saves an active opener,
preserves it on replacement and resolves it on returning from a reversible
fade. The host supplies eligibility and a valid override or blur. TLC checked
101,017 generated states, 9,324 distinct, depth 11. Removing owner filtering
from Active violated ScopedFocus after 15 generated states in a temporary copy.

This checks safety at transition boundaries. Painting order, scheduling,
pointer dispatch and pixel output require implementation tests. AnTT Polyglot
completed the existing verified C kernel checks. They exclude the modal code.

## Focus ring rebuild (#62)

FocusRing compares the C storage scheme against an independent sequence and
cursor. Three slots and four IDs allow full replacement, repeated IDs,
forward and reverse wrap and traversal during registration. TLC explored
9,450 generated states, 2,045 distinct at depth 8. A temporary change
restoring on the first registration violated StableFocus. Null and rejected
calls are modeled as stuttering and checked separately in C. The model
excludes window ownership, browser synchronization and pointer dispatch.
AnTT Polyglot passed the existing verified kernel subset including the
bounded focus-step arithmetic. It does not verify the widget implementation.

## Horizontal tab navigation (#63)

TabKeys covers two groups with four reused IDs each, focus independent
of selection, one scene replacement per group, disposal and stale events.
Roving checks exactly one sequential stop for each live group.
CorrectDispatch checks boundaries, isolated selection and ignored keys.
TLC explored 40,004 generated states, 8,529 distinct, depth 12. A temporary
mutation removing scene identity validation violated the dispatch property.

The model combines dispatch and presentation. Browser tests check actual
event ordering, pending focus and redraws separately. AnTT Polyglot passed
the existing C kernel suite, which excludes this DOM and WASM bridge.

## Accordion presentation (#64)

AccordionKeys checks two instances with reused IDs, two independent answers,
absolute and toggle requests, reset and stale events during replacement or
disposal. A pending change can precede presentation. The second header must
match the last painted first answer at vertical position 182 or 146. TLC
explored 22,837 distinct states at depth 22. Focus, synthesized keyboard
events, horizontal sizing, clipping and actual scheduling require separate
tests. AnTT Polyglot completed the existing verified kernel subset. It
does not verify the JS, the new WASM exports or assistive technology.

## WASM dialog lifecycle (#65)

DialogKeys models two mounts, two openings per mount, one active modal
and one delayed activation. It assumes a mounted opener remains eligible.
Leaving the scene is modeled as disposal. TLC visited 1,040 distinct
states out of 8,805 generated at depth 11. Dropping the generation guard
violated CorrectDispatch. The browser binding uses object identity to
reject retired nodes. Numeric IDs by themselves have no generation.
The model excludes layout, browser events and host callbacks. Exercise
those independently with scripts/test_dialog_keys.py.

## Matched visible accordion (#66)

Reran AccordionKeys for Presentation, CorrectDispatch and CorrectReset.
TLC generated 185,726 states and visited 22,837 distinct states to depth
22 with an empty queue. The optimization leaves the state machine intact.
The model does not cover CSS layout, timing or DOM metadata. Paired input
updates are checked synchronously in the Chromium suite. AnTT Polyglot
2.1.1 checked the existing verified C kernel with the minimum threshold
of 12 obligations. Its SARIF reported no findings in that subset.

## Dialog profiling and synchronous focus callbacks (#67)

DialogKeys again passed Containment, Lifecycle and CorrectDispatch.
TLC generated 8,805 states with 1,040 distinct at depth 11 and no
remaining queue. Browser focus callbacks fall outside this model.
The Playwright suite exercises replacement and destruction from three
focus transfers. AnTT Polyglot 2.1.1 verified 12 contracts and 28 guards
under 12 assumed preconditions in src/core/gpui_verified.c. Neither
check proves the renderer. The independent rounded shadow reference
checks every pixel on a fractional clipped and partly covered fixture.

## Passive accordion hover (#68)

AccordionKeys checked Presentation, CorrectDispatch and CorrectReset
over 185,726 generated and 22,837 distinct states at depth 22. The queue
drained without errors. The existing model covers delayed actions on
two mounts but excludes browser event synthesis, horizontal geometry,
clipping and callback timing. Playwright exercises the new hover check
with actual mouse movement and direct WASM coordinates at the edges.
AnTT Polyglot 2.1.1 passed the existing verified C kernel subset with
the 12-obligation minimum. The check does not cover the WASM adapter.

## Overlay alignment at first focus (#69)

TLC rechecked DialogKeys containment, lifecycle and dispatch over 8,805
generated states, 1,040 distinct, depth 11. AnTT Polyglot checked the
existing verified C kernel subset with zero SARIF findings. Neither
method establishes DOM geometry, shadow focus or browser timing.
The new browser tests sample bounds during capture of the first focus
event, before a later layout pass can repair an incorrect hitbox.

### AccordionBatch (#70)

Run the AccordionBatch case in specs/tla/run_tlc.sh. TLC generated 17,664
states (11,584 distinct, depth 3). One mount, up to four entries, two headers
and an invalid ID exercise parity, validation, focus and an optional redirect.
Availability is fixed during validation. The model excludes callback timing,
browser visibility and nested actions. Use scripts/test_accordion_batch.py
for integration coverage. The AnTT Polyglot kernel check covers
src/core/gpui_verified.c only, outside the adapter and WASM command.

### Dialog CPU timing and autofocus (#71)

Reran DialogKeys with TLC (8,805 generated states, 1,040 distinct, depth
11). Containment, Lifecycle and CorrectDispatch hold within the two-mount,
two-opening and one-pending-activation bounds. This model excludes host
callbacks, focus event synthesis, layout and scheduling. The one-shot
redirect in scripts/test_dialog_keys.py covers a host callback in Chromium.
AnTT Polyglot 2.1.1 reported no findings on the verified C kernel subset
(minimum 12 contracts). This check does not cover the JavaScript changes.

### Accordion focus transfer (#72)

TLC passed AccordionKeys (185,726 generated, 22,837 distinct states)
and AccordionBatch (17,664 generated, 11,584 distinct). Keys models two
instances with pending presentation, stale dispatch and reset. Batch
models atomic validation of up to four entries and an optional redirect
on one mount. Neither models DOM event order or the absence of events
when an outside blur handler intercepts focus. Test those in Chromium.
AnTT Polyglot 2.1.1 proved 12 contracts and 28 guards in the GPUI kernel
and 26 contracts and 50 guards in the GSAP kernel, assuming a total of
38 preconditions. These results exclude JavaScript and browser behavior.

## Searchable combobox (#74)

[Combobox.tla](specs/tla/Combobox.tla) and its adjacent configuration
exercise one required picker with four choices, one disabled choice and
a two-row window. TLC generated 45,872 states, found 1,596 distinct states
and exhausted the queue at depth 6. The model abstracts filtering as match
subsets. It checks selection, active option visibility, errors, composition,
reset and destruction within those bounds. It does not establish substring
search correctness, browser event order, ownership, movement to a fully
disabled page, callback behavior or remount safety. Use
`python3 scripts/test_combobox.py` for browser regressions. AnTT Polyglot
f7ad188 checked 12 GPUI-C and 26 GSAP-C annotated kernel contracts with
28 and 50 guards respectively. This leaves the JS implementation and the
concurrent layout change outside that proof scope.

## Accordion merge repeat (#75)

Re-ran AccordionKeys (185,726 generated, 22,837 distinct) and
AccordionBatch (17,664 generated, 11,584 distinct) with TLC. The models
cover bounded presentation, reset, dispatch, redirect and atomic batch
behavior. They do not prove browser event order, timing attribution
or statistical significance. The new benchmark checks scroll, hover,
redirected focus and idle behavior in Chromium. Production code and model
transitions are unchanged.

## Combobox snapshot (#76)

Re-ran Combobox.tla with TLC (45,872 generated and 1,596 distinct states).
The model abstracts search as a subset and does not model JavaScript
allocation, iterators or string operations. AnTT Polyglot f7ad188 checked
12 + 26 contracts and 28 + 50 guards for the annotated GPUI-C and GSAP-C
kernels, with 12 + 26 assumed preconditions. None of these checks proves
the storage transformation.

For each accepted prefix of k options there must be k unique keys and
each stored column at index i below k must reflect the same original
record. The length supplied by the input is a reservation hint. Trim all
columns to the actual iterator count after validation. On a nonempty
normalized query the valid match buffer prefix is exactly the ordered
source indices whose normalized label, space and detail contain the query,
including disabled rows. An extension may filter this prefix in place
because its write cursor cannot pass its read cursor. Other changes
rescan the snapshot. Empty search uses identity indexing. Browser tests
exercise shorter and longer iterators, late invalid entries, source
mutations, disabled rows, search across label and detail, reset and remount.

## Team directory (#77)

[TeamDirectory.tla](specs/tla/TeamDirectory.tla) models a single mount
with four source positions, a disabled member, two rows per page,
all filter subsets and three orders including a tied pair. TLC generated
49,648 states and exhausted 2,012 distinct states at depth 9. The checks
cover order, page movement, preserving selection across view changes,
bulk and individual selection, clear, reset and terminal destruction.
An independent mutation that cleared a mixed page instead of selecting
the remaining eligible rows produced a counterexample at depth 4.
The model does not cover the string comparator, search implementation,
DOM events, focus, form defaults, callbacks, remount or memory. Use
scripts/test_directory.py for browser behavior. AnTT Polyglot f7ad188
verified the annotated C kernels under 12 GPUI-C and 26 GSAP-C assumed
preconditions (40 and 76 obligations). The JS module is outside that scope.

## Directory filter projection (#78)

[DirectoryFilter.tla](specs/tla/DirectoryFilter.tla) models four immutable
source positions and every subset of text matches under four status
filters and three permutations, including a tied pair. TLC exhausted 192
distinct states from 5,389 generated at depth 5. It compares the marked
membership, projected sequence, source sequence and count to a full scan
in display order. Replacing a query or changing status restores the full
candidate set. A normalized extension may only remove members. Filtering
the previous result in place in display order preserves relative order.

The model abstracts strings, allocation, the six-row threshold and the
implementation of reverse sorting. It models a reusable source sequence
and projection, whereas the implementation directly filters the displayed
results when at most one page matched. The browser reference independently
sorts each filtered source and checks every page, including Unicode,
composition, ties and recovery after a miss. The original TeamDirectory
model also passed (2,012 distinct states). AnTT Polyglot f7ad188 checked
40 GPUI-C and 76 GSAP-C obligations under 12 and 26 preconditions for
annotated C kernels. This does not verify JavaScript or the renderer.
