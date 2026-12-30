# GPUI-C Testing & Quality Assurance Strategy

## 1. Automated Test Suites (11 CTest Executables)

| # | Test Binary | Categories Covered |
|---|---|---|
| 1 | `test_memory` | Arena, double-buffered frame arena, slab alloc/free, debug allocator budget/OOM fault injection, string interner |
| 2 | `test_handle_tla_conformance` | Model-based conformance tests mirroring `GenerationalHandle.tla` (pack/unpack, stale rejection, retirement at `MAX_GEN`) |
| 3 | `test_collections` | SwissMap, SparseSet, Fenwick Tree prefix/lower-bound, SPSC & MPSC queues |
| 4 | `test_simd` | Differential Scalar vs. SSE4.2 vs. AVX2 vs. AVX-512 equivalence for alpha blend, hit-testing, rect intersect, 4×4 matrix, UTF-8 |
| 5 | `test_reactive` | Generational entity store + type safety, reactive DAG cycle rejection, topological flush, clean-node skip |
| 6 | `test_layout` | SoA Flex layout, constraint memoization, incremental single-node dirty pruning on 10K-node tree |
| 7 | `test_text` | Piece Table insert/delete/undo/redo, HarfBuzz shaping, FreeType glyph atlas rasterization, FriBidi RTL |
| 8 | `test_scene_renderer` | Scissor clip stack, viewport culling, spatial hitbox Z-order, CSR tile rendering, golden PNG export, device-loss recovery |
| 9 | `test_concurrency` | Multi-threaded SPSC (500K items), 4-producer MPSC, scheduler task cancellation, idle sleep & shutdown |
| 10 | `test_widgets_e2e` | End-to-end GPUI-Kit dashboard, **0 steady-state heap allocs** check, idle frame skip, A11y tree, coalescing events & keymap, animations/springs & NaN guards, Grid + `DISPLAY_NONE`, UTF-8 backspace, VirtualList scroll re-clamp, non-ASCII SIMD UTF-8, multi-window reactive epoch |
| 11 | `test_property_fuzz` | Seeded PRNG property-based & fuzz tests for Piece Table, SwissMap, Fenwick Tree, SIMD differential equivalence (`seed` printed on failure) |

## 2. Executed Verification Matrix (All Passed: 11/11)

| Configuration | Compiler / Tool | Result | Log File |
|---|---|---|---|
| `release` | GCC 13.3.0 `-O3 -Werror` | **11/11 PASS** | `reports/sanitizers/build_test_matrix.log` |
| `clang-release` | Clang 18.1.3 `-O3 -flto=thin -Werror` | **11/11 PASS** | `reports/sanitizers/build_test_matrix.log` |
| `release-hardened` | GCC 13.3.0 `-O3 -flto` + StackProtector/FORTIFY=3/CET/RELRO | **11/11 PASS** | `reports/sanitizers/build_test_matrix.log` |
| `asan-ubsan` | GCC 13.3.0 ASan + UBSan + LSan | **11/11 PASS (0 leaks)** | `reports/sanitizers/build_test_matrix.log` |
| `clang-asan-ubsan` | Clang 18.1.3 ASan + UBSan | **11/11 PASS** | `reports/sanitizers/build_test_matrix.log` |
| `tsan` | GCC 13.3.0 ThreadSanitizer | **11/11 PASS (0 races)** | `reports/sanitizers/build_test_matrix.log` |
| Valgrind Memcheck | Valgrind 3.22.0 (`--fair-sched=yes --leak-check=full`) | **11/11 PASS (0 errors)** | `reports/sanitizers/valgrind_memcheck.log` |
| C++20 Header Check | `g++ -std=c++20 -Wall -Wextra -Werror` | **PASS** | Verified directly in shell & CI |
| Cppcheck | `cppcheck -Dnullptr=NULL` | **0 errors/warnings (32/32 files)** | `reports/sanitizers/cppcheck.log` |
| Golden Visual Output | `dashboard_app` (1280×720) & `test_widgets_e2e` (800×600) | Visually inspected & verified | `reports/golden/*.png` |

## 3. Independent Multi-Agent Validation
Per Section 17, five independent read-only validation agents inspected the codebase with clean isolated contexts (synthesized in `reports/agents/multi_agent_audit.md`), followed by a sixth independent verification agent re-auditing every remediation fix.

## 4. Tests NOT RUN (Environment Constraints)
- **Physical X11 / Wayland / macOS / Windows / ARM64 / WASM interactive window tests**: Not run (headless Linux x86_64 VM without display server or cross-OS SDKs).
- **Physical GPU Vulkan rendering & multi-monitor / 4K-8K 240–360 Hz display latency**: Not run (no physical GPU or display hardware in VM; Vulkan draw pipeline is planned).
- **Multi-hour soak tests & automated mutation testing (`mull`/`mutmut`)**: Not run in this session (documented in `ROADMAP.md`).
- **AnTT / `antt-polyglot` audit**: Not run (HTTP 403 private repo; see `ANTT_RESULTS.md`).

## Local review with Alibaba Open Code Review

Install the [official CLI](https://github.com/alibaba/open-code-review) separately
(tested with 1.15.5). Put `ocr` on PATH or set OCR_BIN to its absolute path.
Python 3.9+ and Git are required. No CLI is linked into the app or Pages build.

```sh
python3 scripts/review.py                 # working changes
python3 scripts/review.py --base origin/main  # committed range
python3 scripts/review.py --all           # current source tree
```

The last mode stages regular tracked and nonignored files in a temporary
repository against an empty commit. It skips symlinks and does not inspect
history. See build/review/{workspace,range,all}/preview.json for file selection
and exclusions, and rules.json for batches of up to 50 paths. Delegate mode
prepares inputs for a reviewer. It does not submit source to an inference
provider or issue an automatic pass. Inspect the selected files and record
findings and omissions separately. See [the initial review](reports/ocr-review.json).

## Component regression checks

After `cmake --build --preset web-scalar-gsap --target docs_verify`, run
`CAPTURE=1 python3 scripts/test_component_previews.py` with Python Playwright
and Chromium installed. Captures go to build/visual. The tests check interaction
and layout. Inspect the captures for typography, color and composition.

Generate the component schema with `python3 scripts/component_contract.py`.
Both web packaging and docs_verify check it. After building the site,
`python3 scripts/test_ui_kit.py` mounts every component in the optional kit
and reports the DOM synchronization benchmark in Chromium.

### Reproducible local inputs

Use a trusted checkout. The GSAP-enabled builds compare prepared files to
the pinned offline archive at configuration and build time. Run
`bash scripts/test_supply_chain_failures.sh` for the nine offline fixtures.
Use `python3 scripts/verify_kit.py` to check the separate local package before
packing with lifecycle scripts disabled. No external package is installed by
the kit. The generated HTML pins its direct module and CSS entries with SRI.
The gallery loader checks WASM against build-time pins as well as the
manifest. For an independent host, pass trustedSha256 with both variant
digests from your trusted release record. Repository, OS, compiler, browser,
HTML origin and imported module delivery remain trust boundaries.

### Pointer idle checks

After building the WASM packages, extract the pre-change GSAP modules from
Pages revision 7dc3ff8 and run the paired tests from the project root.

```sh
mkdir -p build/idle-reference
for variant in scalar simd128; do
  git show "7dc3ff8:wasm/gpui-c-$variant.wasm" > "build/idle-reference/$variant.wasm"
  node tests/test_pointer_idle.mjs "build/idle-reference/$variant.wasm" "dist/web-gsap/gpui-c-$variant.wasm"
done
```

Compare plain builds against the corresponding baseline built at 9674fdd.
The Node regression checks pixels and agent nodes after each step, including
release before the next frame and the delayed click follow-up. Browser tests
in scripts/test_component_previews.py check real DOM identity, temporary
canvas hiding and pointer leave. PointerIdle.tla abstracts positions into
hover classes. Run it with TLC from specs/tla. Its scope excludes concrete
hit testing, pixel values and event queue delivery.

### HTML app shell

Run `python3 scripts/test_kit_export.py` and, after generating the site,
`python3 scripts/test_ui_kit.py`. Both run scripts/check_app_shell.py.
Use 320, 599 and 600 CSS pixel hosts with two simultaneous mounts. Check
disabled and invalid destinations, detached handles, caller-owned fields,
long labels, RTL, theme, target height, keyboard and focus restoration.
The gallery additionally verifies the Projects view. Run AppShell through
specs/tla/run_tlc.sh. It models navigation inputs on the rail, settled
resize and focus changes. Programmatic select, callback reentrancy, actual
DOM, slot interactions and teardown are outside that finite model.

### Workspace settings (#17)

The gallery and standalone export suites both run scripts/check_settings.py.
Exercise two independent mounts, RTL and long labels, invalid initial
options, 0/whitespace/81-unit names, keyboard focus and linked errors.
Verify rejected callbacks including synchronous throws, exact draft retention,
retry, disabled duplicate submissions, native reset, discard after save
and teardown with deferred completion. Use synthetic values. The tests
monitor metadata, HTML, console and outgoing requests during the fixture.
The gallery additionally checks same-hash navigation, preserved identity
and the local theme preview. Run the Settings model via specs/tla/run_tlc.sh.
It abstracts two valid snapshots and one invalid draft across two mounts,
with out-of-order completions. It does not verify JS, DOM or host callbacks.

### Local invitations (#18)

Both scripts/test_kit_export.py and scripts/test_ui_kit.py call
scripts/check_invitations.py. Check synthetic example.invalid addresses,
visible errors, first-invalid focus, duplicates, removal in the middle
and at the end, keyboard, RTL, two mounts, hidden targets, fresh metadata
at focus, privacy and teardown. Cover 300, 479, 480, 599 and 600 px hosts.
The gallery additionally checks switching to settings and returning.
Invitations in specs/tla/run_tlc.sh represents three concurrent rows,
four lifetime IDs, two roles and five abstract address values. Browser
syntax and accessibility are outside this model.

### Native suffix removal (#5)

Run `ctest --test-dir build/release -R test_agent --output-on-failure` and
the full release/native/GSAP and ASan+UBSan matrix. tests/test_agent.c
covers the old view during paint, ordered removals, wraparound collisions,
reserve after shrink, repeat/no-op deltas, empty, full reappend, stale
revisions, duplicate emission, modal and widget exclusion. The debug
allocator in tests/test_agent_oom.c denies all allocations during a trim
and then independently fails both growth stages on full re-emission.
Check exact recovery of the last accepted removal delta.

Run IdMapTruncate via specs/tla/run_tlc.sh or from specs/tla with
`java -cp "$TLA_JAR" tlc2.TLC -workers 2 IdMapTruncate`. The model
enumerates all home slots in eight buckets up to five live positions.
It checks lookup reachability and absence of stale slots through pops
and appends. It does not model hashing, resizing, frame publication,
duplicate inputs or allocation. Use the C tests for these boundaries.

### Native custom append (#19)

Build test_agent and test_agent_oom, then run
`ctest --test-dir build/release -R test_agent --output-on-failure`.
Cover empty and nonempty prefixes, zero count, single-row capacity,
UINT32_MAX, duplicate old and new keys, exact changed indices, action
masks, wrapped collisions, old-view visibility, post-append patch,
truncate, reappend, full reorder, modal and built-in exclusions.
The allocator fixture independently exhausts the payload and spare map,
fails reserve halfway through growth, then disables allocation during
a valid append. Static builds also simulate a failed presentation by
ending collection without commit and retrying with overlapping keys.
This is a transaction test, not a forced platform presentation failure.

Run NativeAgentAppend through specs/tla/run_tlc.sh or from specs/tla with
`java -cp "$TLA_JAR" tlc2.TLC NativeAgentAppend`. Four IDs, capacity
three and batches of at most two model revision checks, abort, duplicate
rejection, read gating, full recovery and exact publication. The finite
model does not check C memory, probe arithmetic or renderer behavior.

### Native custom range removal (#20)

Use the same test_agent and test_agent_oom targets as #19. Compare all
15 intervals over four colliding IDs with another window emitting the
survivors in full. Repeat the result with a zero-length operation, even
on an empty tree. Check the old view in paint and the exact revision,
changed positions, removed IDs, retained properties and lookups after
presentation. Exercise dense and oversized maps, reserve, patch, append,
truncate, invalid ranges, recovery, mixing, modal and widget restrictions.
Run static tests too for discarded collection and allocation denial.

From specs/tla run
`java -Xmx768m -cp "$TLA_JAR" tlc2.TLC -workers 1 IdMapRemoveRange`.
Check both replay strategies against ordered insertion for every home
bucket assignment up to four records in eight buckets. Check no-op
preservation, removal order and moved indices. This abstracts away
hashing, C memory, capacity validation and presentation.

### Gallery startup (#21)

On the generated site, run `python3 scripts/check_gallery_startup.py`.
Hold the WASM response while opening the login deep link, tabbing to the
password field and back, submitting an empty form and entering synthetic
email text. Center the recovery button. Disable scroll anchoring and
smooth scrolling so browser compensation cannot hide layout movement.
Release or abort the request. Check focus, retained input, picker state,
canvas or failure diagnostics, page overflow and a click or tap at the
original center. Require both document and viewport movement within one
CSS pixel. Separately abort demo.js and check static recovery guidance.

For a comparison against older generated sites use `--measure-only`.
This omits the new status, keyboard and pass/fail requirements. Compare
the JSON lines using the same script and browser on both builds.
The mobile widths use simulated touch. Real keyboards, Safari, Android,
native layout and platform-specific focus remain open in #11.

### Account text size and focus (#22)

Run `python3 scripts/check_account_scale.py --screenshots account-scale`
against the generated site. The root CSS font is set to 16 and 32px.
This is independent of browser zoom, operating system scaling or a real
keyboard. Each of the 24 configurations checks both forms. Submit empty
fields from the button, walk forward and backward, toggle password
visibility both ways, correct email, retry, and switch screens. Inspect
the first invalid field before centering for Tab traversal. Check the
focused rectangle against both viewport edges vertically and the actual
toolbar bottom. Verify text bounds, style and field height separately.
The optional 320px form screenshots in build/visual hide the toolbar for
the crop only. They do not serve as focus evidence.

Use `--measure-only` for older sites. This retains functional assertions
but omits new geometry gates and the 16 extra jump-link checks. Compare
the same browser and reduced-motion setting. For actual mobile text
settings, IME and virtual keyboard coverage see #11.

### Account visibility (#23)

Run scripts/test_ui_kit.py against the generated site and
scripts/test_kit_export.py against the independent package. Both use
scripts/check_account.py with ephemeral synthetic input. Read pressed
and disabled immediately after activation and inside a deferred sign-in
callback. Check invalid submission, rejection, retry, duplicate submit,
success, ignored clicks, Tab traversal, recovery and late completion
after switching back to a new login form. Verify stable IDs on the
current view and rediscover the new controls after a switch.

From specs/tla run
`java -cp "$TLA_JAR" tlc2.TLC -workers 1 AccountVisibility`.
The model checks masking transitions, pending state, immediate metadata
and stale completions over up to three renders and three outstanding
callbacks. Disabled activations and duplicate submits stutter. Browser
tests exercise those assumptions, field clearing, focus and actual events.
The model contains no field data or authentication protocol.

### Native HTML reset (#24)

Run scripts/test_ui_kit.py on the generated site and
scripts/test_kit_export.py for the standalone package. Both call
scripts/check_form_reset.py. Exercise real clicks and Enter, form.reset(),
cancellation, textarea defaults, numeric and range fields, select indices,
checked states, nested radio groups, independent fieldsets, external form
associations, detached controls and disposed bindings. Check stable IDs
and no extra input/change events. scripts/check_account.py also checks
pending rejection, invalid state cleanup, masking, cancellation and
intervening edits, toggles and submissions.

From specs/tla run `java -cp "$TLA_JAR" tlc2.TLC -workers 1 FormReset`.
The model checks a single reset and one public bit with two nested
binding generations per owner. Changes in ownership abstract connection,
containment and form association. Fair dispatch and timer execution are
assumptions. DOM timing, controllers and individual field types are
covered separately by Chromium tests.

### Account input events (#25)

Run scripts/test_ui_kit.py and scripts/test_kit_export.py. Both use
scripts/check_account_edit.py with synthetic input in login and recovery.
Verify focus, IDs, linked errors, filled and invalid flags immediately
and after observer delivery. Change the message without changing status,
correct two invalid fields in both orders, clear success and rejection,
and check repeated nonempty idle and invalid edits for zero attribute,
child-list and text mutations. Keep actual keyboard coverage alongside
synthetic events. Existing checks cover submission, pending and reset.

From specs/tla, run
`java -cp "$TLA_JAR" tlc2.TLC -workers 1 AccountEdit`.
Compare incremental publication against a full snapshot on one mounted
form with missing, mismatched and valid email and optional password.
The model includes submit, settlement and delivered reset. It abstracts
focus, DOM events, scheduling, disabled synthetic input and teardown.

### Split layout touch and keyboard checks

From a freshly built site, run these checks with Chromium and Playwright.

```sh
python3 scripts/test_split_touch.py
tmp=$(mktemp -d)
python3 scripts/export_kit.py "$tmp/kit"
python3 scripts/test_split_touch.py --site "$tmp/kit/docs"
python3 scripts/test_kit_export.py
```

In the tablet viewport, verify a drag 21 CSS px from the center,
a canceled drag followed by another drag, a tap with jitter, a vertical
pan and two-contact zoom. Check ARIA, agent metadata and measured panel
width together. Forced-colors assertions inspect the grip and keyboard
outline. The export suite checks stacking with two independent mounts,
RTL, a scaled host, detached controls and keyboard takeover. On a real
tablet, repeat with a screen reader and an external keyboard, rotating
while focused. Record OS, browser and assistive technology versions.

### Range slider (#156)

Run `python3 scripts/test_range_touch.py` on freshly generated docs.
The test uses Chromium's touch emulation at 390 × 900 with trusted
pointer events. Test both directions from equal values, a tap, canceled
capture, keyboard takeover, RTL and a vertical scroll with horizontal
jitter. Require a scroll delta and no transient range publication.
The full `python3 scripts/test_ui_kit.py` run covers coincident mouse
drags, clamping, disabled inputs, form reset, an immediate edit, prevented
reset and disposal. Run TLC on specs/tla/RangeGesture.tla with its cfg.

### Portable price filter (#157)

Run `python3 scripts/test_kit_export.py` to check the extracted ZIP, the
standalone registry and the per-handle and form ownership tests. Run
`python3 scripts/test_kit_docs.py` for nested paths, previews, keyboard
input and Reset. The initial 100–240 selection includes 141 sample stays.
At 240–240 there are five. At 239–239 there are none. Reset must restore
both handles, the count and 15 highlighted price buckets. Recheck
`specs/tla/RangeOwner.tla` with its configuration when changing reset
timing, ownership or teardown.

### Star rating (#158)

Run `python3 scripts/test_kit_export.py` for the isolated ZIP and
check_rating.py. Run `python3 scripts/test_kit_docs.py` on a fresh site
for 14 previews, touch at 320 CSS px and forced color focus. Confirm
that five stars shows 4.36, one star shows 4.20 and Reset restores 4.32.
Test the rating before and after changing forms, canceled clicks,
separated form owners, immediate selection after reset and disposal.
Use Rating.tla with its cfg to verify the abstract selection lifecycle.

### Browser-delivered rating changes (#159)

Run `python3 scripts/test_kit_export.py` for check_rating_delivery.py
and `python3 scripts/test_kit_docs.py` for the public example. Require
trusted Chromium mouse and arrow events. Inspect at the event target,
inside the change callback and after a canceled click. Cover a repeated
choice, disabled sibling, changed ARIA, nested selection in the callback
and an injected button. The first interaction discovers siblings once.
A repeat and an arrow selection should introduce no additional root
queries. Adding a button should introduce one. Check RatingDelivery.tla
and its cfg for cancellation and subsequent timer behavior.

## Portable module boundaries (#160)

Build to a fresh output directory when retiring a module. The docs builder
intentionally refuses to remove unknown output files. Run test_kit_modules.py
for transitive cache keys and test_kit_export.py for check_scale_modules.py,
the offline examples and the trusted event tests. Use test_kit_docs.py for
network dependencies, test_ui_kit.py and test_range_touch.py for the gallery.
Test theme navigation, cache upgrades from #159 and #kit-payload deep links
with test_docs_theme.py, test_docs_cache.py and test_performance_tabs.py.
Repeat the RangeOwner and RatingDelivery TLC checks for reset and event
ordering. Neither model exercises browser module resolution.

## Scale history and cache (#161)

Run python3 scripts/test_scale_history.py --site-dir _site on the built
site. For a negative control use a site from 39221ea. test_kit_docs.py
also exercises both orders under a nested prefix. Check the light theme,
agent and native values, histogram, labels and totals after traversal,
then a keyboard edit and reset. A new document may show defaults. A
retained live document may preserve edits. Do not infer a BFCache hit.

Run TLC on specs/tla/ScaleHistory.tla with its cfg (246 distinct states,
depth 7). The model assumes autocomplete suppression for fresh documents
and retained live state for BFCache. Its alternative deferred read is
exploratory and is not shipped. KitModuleCache (64 distinct states) checks
shared imports and exact URL reuse on a representative three-module graph.
Real cache behavior requires the browser check in BENCHMARKS.md.
AnTT Polyglot checks the C kernels and has no browser semantics.

## Cross-engine theme and history (#162)

Run the following from the GPUI-C repository with the generated site
in _site. Both scripts also accept --site-dir. Use Playwright 1.62.0
with its matching Firefox and WebKit binaries. Chromium defaults to the
installed system binary when present. An unavailable engine fails the run.

```sh
set -e
for engine in chromium firefox webkit
do
    python3 scripts/test_scale_history.py --browser "$engine"
    python3 scripts/test_docs_theme.py --browser "$engine"
done
python3 scripts/test_theme_bfcache.py
python3 scripts/test_theme_loading.py
```

The independent checks/browser-history-162 branch holds an isolated
generated fixture, hash-pinned wheels and a digest-pinned Playwright
container. It fetches the public commit with no GitHub token permissions.
Give Firefox a temporary HOME owned by the test user. Both Linux engines
exercise the desktop and narrow viewport theme flows, restored controls,
keyboard edits, reset and agent metadata. A viewport is not a device.

The dedicated Chromium check enables the back/forward cache, requires
trusted pageshow.persisted and covers four combinations of absent or
legacy initial records and unchanged or updated session preference.
Without the fix, Back may show light despite a later dark@missing record.
The separate blocked-read recovery case uses synthetic pageshow.
ThemeHistory.tla checked 972 distinct states assuming readable stores and
successful cleanup. ThemeSync checked 1,822 and ScaleHistory checked 246.
AnTT Polyglot covers native kernels independently of browser behavior.

## Restoring an unchanged theme with stale button state (#163)

Run python3 scripts/test_theme_repair.py on _site and with --browser
firefox and --browser webkit when available. Synthetic persisted events
cover two headers, two themes, enabled/disabled and normal/blocked main
modules. All eight core checks failed on 3809c23 with stale disabled
metadata. Check labels, preview, ARIA, theme notifications, storage and
agent JSON in the same turn. Run test_docs_theme.py and test_theme_loading.py
for real navigation and streamed HTML.

Run python3 scripts/test_theme_bfcache.py in Chromium. It now tests
eight real cache returns with empty, plain, unversioned and revisioned
session records. The old dark@missing scenario reproduced stale light
after an intervening light then dark selection. Require an increasing
counter and a trusted persisted pageshow. ThemeHistory.tla checks 2,716
distinct states with at most two revisions, readable stores, successful
cleanup, no wrap and no removal followed by recreation while observed.
ThemeSync covers queued notifications separately. AnTT checks C kernels.

## Saved reports (#164)

Build _site and run scripts/test_saved_reports.py in Chromium, Firefox
and WebKit with --browser. Exercise keyboard and touch, blocked storage,
reload, the 12-item cap, duplicate and unknown IDs, invalidation from
another tab, stale controls and a pending clipboard rejection. Validate
data-gpui-id, actions, expanded, disabled and pressed state. Check Back,
static access, short screens and delayed WASM with test_report_finder.py,
test_report_share.py, test_report_updates.py, test_performance_tabs.py,
test_docs_search.py, test_docs_on_demand.py and test_docs_cache.py OLD_SITE.

TLC examined 1,140 distinct SavedReports states at depth 14, using two
slots, three known IDs and one unknown. It models ordered edits, failed
writes, reload and stale actions. ReportShare and ReportFinder cover 2,729
and 20 distinct states. Browser focus, actual storage and concurrent
writers need browser tests. AnTT Polyglot checks the existing C kernels.

### Native reference coverage and measurement menus (#166, #167)

After packaging dist/web-gsap, run the following from the project root.
Regenerate with python3 scripts/render_catalog.py only after reviewing
the rendering inputs. It requires Playwright and Chromium.

```sh
python3 scripts/render_catalog.py --check
python3 scripts/build_docs_site.py --root . --web-dist dist/web-gsap --out-dir _site --base-path /gpui-c/
python3 scripts/verify_docs_site.py --root . --site-dir _site --base-path /gpui-c/
python3 scripts/test_platform_guides.py
python3 scripts/test_report_combo.py
python3 scripts/test_performance_tabs.py
python3 scripts/test_docs_cache.py
python3 scripts/bench_report_combo.py
(cd specs/tla && java -cp "$TLA_JAR" tlc2.TLC ReportCombo)
bash scripts/run_antt_if_available.sh
```

Use an absolute path for TLA_JAR. ReportCombo models ownership, filtering,
empty results, wraparound and selection in two topics with three options
each. TLC reached 224 distinct states. Browser checks cover actual labels,
focus, history targets, menu placement and fallback if finder.js fails.
Repeat test_report_combo.py with --browser firefox and --browser webkit
when installed. AnTT Polyglot checks C kernels only.

The five native guides must expose exactly one working reference per
catalog ID, including partial facilities. Static verification checks
preview inputs, file contents and versioned links. Chromium tests decode
images and exercise search by name, category and C symbol at 320, 390
and 1360 pixels with light and dark layout checks. Use physical hardware
for native host timing, input methods and accessibility verification.

### Saved row ownership (#165)

From a verified generated site run the following. BASE_SITE is an extracted
copy of the previous Pages tree. Use an absolute path for TLA_JAR.

```sh
python3 scripts/test_saved_edits.py
python3 scripts/test_saved_edits.py --browser firefox
python3 scripts/test_saved_edits.py --browser webkit
python3 scripts/test_saved_reports.py
python3 scripts/bench_saved_edits.py --baseline "$BASE_SITE" --candidate _site
(cd specs/tla && java -cp "$TLA_JAR" tlc2.TLC SavedRows)
(cd specs/tla && java -cp "$TLA_JAR" tlc2.TLC SavedReports)
```

SavedRows explores three keys, two generations per key and both subcontrols
under atomic list changes. SavedReports checks bounded persistence including
failed writes. Neither models concurrent storage writes or browser geometry.
The browser suite uses two tabs, a temporary quota failure, a read denial,
stale handles, real storage notifications and a 568 × 320 landscape layout
at 150% root font size. Keep focus and hit testing assertions together.

### First Saved opening (#168)

Use a verified site extracted from Pages commit afa5d8f as BASE_SITE.
For matched content, copy that site, rebuild the finder module with the
same versioned agent import and update its integrity pin and URL in the
copy. Alternatively use the same docs generator and catalog in both arms.
Do not rebuild either directory while the benchmark runs.

```sh
python3 scripts/profile_saved_open.py "$BASE_SITE" > before.json
python3 scripts/profile_saved_open.py _site > after.json
python3 scripts/bench_saved_open.py --baseline "$BASE_SITE" --candidate _site --samples 30 > open.json
python3 scripts/bench_saved_edits.py --baseline "$BASE_SITE" --candidate _site
```

The profiler adds markers to a temporary copy only. The setter and the
scroll reset can trigger layout in different phases. Compare complete
clicks through forced layout in the separate uninstrumented benchmark.
The synchronous contract check uses another document before any pending
mutation observers run. Repeat the three-engine Saved tests above. Check
keyboard reopening on a scrolled list with 150% text and verify all
controls are usable immediately after a click.

For the #168 intermediate build use the updated finder.js with the
aa8af67 finder.css. For the second build use both updated assets. Match
the HTML apart from entry asset version and integrity attributes. Compare
each build to its own paired baseline. The 15 observations per order make
each order-specific nearest-rank p95 its maximum. Avoid inferring a stable
tail or a change in device response times from those values.

## Mobile account regression checks (#169)

Run CTest with the regular and sanitizer presets, filtering with
`-R 'test_(account|android_account|ios_account)$'`. Check Android with
`tests/android_host/check.sh` and `ports/android/build_local.sh`. Model
IosAccount.tla with IosAccount.cfg in specs/tla for the abstract lifecycle,
focus and publication rules. Also run scripts/run_antt_if_available.sh for
the separate verified C kernels. Neither covers UIKit callbacks.

Follow [the iOS guide](ports/ios/README.md) on macOS and run smoke on both
an iPhone and an iPad Simulator. Exercise the interactive app separately
with touch cancellation, rotation, VoiceOver and background transitions.
Build the docs and run scripts/test_platform_guides.py to verify both
downloadable artifacts, agent controls and responsive layout.

## Simulator launcher checks (#170)

Run `python3 -m unittest discover -s tests -p 'test_ios_*.py'` on Linux
or macOS. The fake tools check runtime selection, cleanup on failure, paths
with spaces and rejection of absent, outdated or multiline markers. They
do not run UIKit. For that, run `bash ports/ios/check_simulators.sh` on a
disposable Mac or dispatch the UIKit account workflow. Inspect both jobs
and confirm an iPhone and an iPad success notice per job.

## UIKit reference frames (#172)

Follow ports/ios/README.md for the serial, two-device capture command.
The Python launcher suite covers output paths, build modes, marker checks
and missing files with mock tools. It does not decode the PNGs. Build the
site and run scripts/test_platform_guides.py in Chromium to decode each
image and check its dimensions, theme, tonal range, full-size link and
corresponding source bytes. Inspect the composition, orientation and type
manually before publishing.

### Themed native guides (#173)

After packaging dist/web-gsap, run `python3 scripts/render_catalog.py`
then `python3 scripts/render_catalog.py --check`. Rebuild and verify
_site. Run `python3 scripts/test_platform_guides.py` and
`python3 scripts/test_docs_cache.py /path/to/previous/site`. The guide
test covers all catalog routes at 320, 390 and 1360 CSS pixels, decoded
image URLs and sizes, filtered theme changes, cold light startup without
the docs module, storage events, keyboard focus and disabled scripting.
Run `python3 scripts/bench_native_previews.py /path/to/previous/site _site`
to compare both initial themes. Check wrong_downloads and wrong_displayed
are zero in the new build. Active viewport counts vary by browser.

### Offline platform inventory (#174)

Use `python3 -BS scripts/test_native_catalog.py` in a clean LF checkout.
The Native catalog workflow also runs on main pushes, pull requests and
manual dispatch. It constructs each platform page shell and gallery,
compares the generated agent contract with the checked-in loader and
verifies both PNG sets against the manifest. The tests also feed invalid
IDs and broken card markup to the validators. No site packages, compiled
WASM or browser are needed. If the fingerprint fails, review rendering
input changes and follow #173. For published output run verify_docs_site.py
and test_platform_guides.py to include packaged assets, iOS account
captures, active theme selection, focus, navigation and no-script behavior.

### Linux account captures (#175)

On Linux with X11 development headers, Xvfb, xvfb-run, xauth and the
verified GSAP-C dependency, run from the project root.

```sh
cmake --preset release-gsap
cmake --build --preset release-gsap --target test_account_x11
out=$(mktemp -d)
GPUI_ACCOUNT_CAPTURE_DIR="$out" ctest --test-dir build/release-gsap -R '^test_account_x11$' --output-on-failure
diff -qr docs/linux "$out"
python3 scripts/bench_account_x11.py
```

CTest starts a private X server. The fixture temporarily remaps test keys.
Never run the binary with the isolation flag on an existing desktop.
Verify six empty 390 × 640 images, including the focus ring on email
then password, two errors on Enter and focus restored to email. Check
font or rendering changes before accepting any differences. The test
runs RGB checks even without the capture directory. The benchmark uses
separate private displays and disables file output. Rebuild the site
and run scripts/test_platform_guides.py to exercise the published files.

### Linux account on Wayland and X11 (#176)

Use the verified X11 references from #175, Wayland with xkbcommon enabled,
Sway and swaymsg, wtype, grim and Python with Pillow for PNG decoding.
The base input fixture does not import Pillow. On Linux, run as an
unprivileged user with these tools already available.

```sh
cmake --preset release-gsap
cmake --build --preset release-gsap --target account_app test_account_wayland
out=$(mktemp -d)
python3 scripts/test_account_wayland.py build/release-gsap --parity "$out/parity.json"
```

First the 1120 × 760 integration test checks focus, repeat, UTF-8,
validation, close and disconnect. A fresh private headless Sway then
maps the unmodified account_app in each theme. It waits for the focused
PID and 390 × 640 geometry, sends Tab and Return and compares raw P6
RGB from grim to the six opaque X11 PNGs. Retry stale frames for up to
four seconds with a separate six-second subprocess timeout. Never capture
the filled desktop fixture. Check mismatches before publishing. If a new
report is warranted, inspect the output, copy the reviewed JSON into
reports/benchmarks/account-wayland-parity.json and rebuild the site.
Run python3 -BS scripts/test_native_catalog.py and the browser release
checks. Timing and readback counts can vary. Image hashes must agree.

### Reproduce the Wine and Linux account comparison (#177, #178)

Use the pinned GSAP-C dependency, X11 and PNG development files, MinGW
and a dedicated Wine prefix on Xvfb. Use the system Python with Pillow
available for the comparison step. Set WINELOADER to an absolute Wine
loader path. Run from the repository root. Do not reuse capture outputs.

```sh
set -e
cmake --preset win64-mingw-gsap
cmake --build --preset win64-mingw-gsap --target test_account_win32
cmake --preset release-gsap -B build/embedded -DGPUI_USE_SYSTEM_FONTS=OFF
cmake --build build/embedded --target test_account_x11
out=$(mktemp -d)
mkdir "$out/raw" "$out/embedded"
GPUI_ACCOUNT_CAPTURE_DIR="$out/embedded" ctest --test-dir build/embedded -R '^test_account_x11$' --no-tests=error --output-on-failure
exe="$PWD/build/win64-mingw-gsap/test_account_win32.exe"
(cd "$out/raw" && xvfb-run -a -s "-screen 0 1360x900x24" "$WINELOADER" "$exe" --capture)
xvfb-run -a -s "-screen 0 1360x900x24" "$WINELOADER" "$exe" --bench >"$out/bench.json"
python3 scripts/check_account_gdi.py "$out/raw" "$out/embedded" "$exe" "$out/bench.json" "$out/report.json" --wine 10.0
```

Use the actual Wine version in the last command. Repeat with win64-mingw
and compare the raw files. The C test checks focused nodes and both error
alerts, client size and every GDI pixel before creating each RGBA file.
The Python comparison expects a successful capture and compares each dump
to an independent X11 PNG using the embedded atlas. Review all six
matching PNGs and the JSON before updating docs/windows and
reports/benchmarks/account-gdi.json. Use the #175 system-font reference
set in docs/linux. The offline job checks stored evidence and hashes.
Run the browser suite and keep the opt-in GDI test separate from timing.

## Changed rows and idle Win32 paint (#179)

Build test_account_win32 with the win64-mingw and win64-mingw-gsap presets.
Use an isolated, initialized Wine prefix and point WINELOADER at the Wine
executable. Use a private display for each readback. Run the six #177 captures
and compare decoded pixels to the previous release. In both builds run

```sh
xvfb-run -a -s "-screen 0 1360x900x24" "$WINELOADER" build/win64-mingw/test_account_win32.exe --repaint
taskset -c 3 xvfb-run -a -s "-screen 0 1360x900x24" python3 scripts/bench_win32_pairs.py /absolute/baseline.exe /absolute/candidate.exe --cpu 2 > pairs.json
gcc-14 -std=c23 -O3 -Wall -Wextra -Werror benchmarks/bench_bgra_rows.c -o build/profile-rows
taskset -c 2 build/profile-rows > build/rows.csv
```

Substitute the second build directory for GSAP. Compare like builds only.
Use available processor IDs on other hosts. Keep the server warm for the
paired run. The repaint probe changes boundary rows, repeats a frame, damages
the client area, requests paint and checks DPI and resize behavior. Keep
readback outside timings. Run TLC on specs/tla/Win32Paint.tla with its
matching cfg and run test_simd for channel and band boundary coverage.

### Saved toolbar ownership, feedback and renderer CPU (#180, #181)

Run scripts/test_saved_edits.py on all three engines. Retained controls
must leave both tabs, storage and navigation unchanged while detached or
outside the toolbar. Run scripts/test_report_share.py in Chromium to check
the copy confirmation against actual toolbar and viewport rectangles at
320, 390, 640 and 1360 pixels. The browser also tests manual link selection.

Build both sites from 9968aef with the same content, changing only
scripts/report_finder.js and scripts/report_finder.css in the candidate.
Keep both sites immutable during each run.

```sh
python3 scripts/bench_saved_open.py --baseline "$BASE_SITE" --candidate _site --samples 40 > wall.json
python3 scripts/profile_saved_thread.py "$BASE_SITE" _site --samples 30 > thread.json
python3 scripts/bench_saved_edits.py --baseline "$BASE_SITE" --candidate _site --samples 30 > edit.json
```

The profiler uses Chromium tracing with blink.user_timing only. It discards
warmups, checks mark order and renderer thread identity, and retains only
durations and benchmark metadata. The trace brackets a synthetic click,
one promise continuation and forced layout. The tts clock counts CPU on
that thread and ts measures elapsed time. Both include marker overhead.
Neither measures display latency. Use the ordinary run for release comparisons.

### Incremental WebAssembly provenance (#182)

Run these checks from the project root with the pinned dependency prepared.

```sh
python3 tests/test_wasm_package.py
python3 scripts/test_gsap_profile.py
bash scripts/test_supply_chain_failures.sh
(cd specs/tla && java -cp "$TLA_JAR" tlc2.TLC WebRevision)
```

In a disposable copy configure web-scalar and web-simd128, then build both.
Repeat with the -gsap presets. Run web_package and web_verify on the scalar
tree in each pair. Without .git, the source and module revisions must be
unknown even in a parent checkout. Initialize a test repository in that
copy, commit the sources and reuse all four build trees. Verify an unchanged
repeat leaves both module and sidecar timestamps intact. Advance the test
repository with an empty commit. Direct package_web.py package calls must
reject the two old artifacts with exit 4 and preserve the existing output.
After building only scalar, web_package must reject mixed revisions. Build
SIMD128 too and confirm packaging succeeds. Repeat with detached HEAD and
check web_verify accepts the previous consistent distribution before a new
package is made. A modified tracked file marks the package dirty while
module revisions remain the plain commit. Use a clean tree for release.

### Historical matrix replay (#183)

Use a full Git checkout including Pages history, Chromium and Playwright.
Start in the repository root. The generated trees are local experiments
and must never be published. The historical docs generator may log that
its temporary source archive has no Git repository and use rev=local.
Verify the pinned inputs and the generated site checks.

```sh
python3 scripts/test_matrix_builder.py
python3 scripts/test_accordion_matrix.py
python3 tests/test_wasm_package.py
work=$(mktemp -d)
python3 scripts/prepare_dialog_matrix.py "$work/dialog" --historical-pair
python3 scripts/bench_dialog_matrix.py "$work/dialog" --smoke > "$work/dialog.json"
python3 scripts/test_shadow_parity.py "$work/dialog"
python3 scripts/prepare_accordion_matrix.py "$work/original" --historical-pair
python3 scripts/prepare_accordion_matrix.py "$work/merged" --merged
for run in original merged
do
    python3 scripts/bench_accordion_matrix.py "$work/$run" --smoke > "$work/$run.json"
done
```

Expect 12 Dialog page trials and 24 per Accordion run. In the original
matrix only j0w0 and j0w1 keep the old C focus during the redirect probe.
The merged matrix must pass both focus checks on every page. Recheck TLC
WebRevision, DialogKeys, AccordionKeys and AccordionBatch. These finite
models do not verify Git extraction, archived code or browser behavior.

### Platform preview viewer and copy feedback (#184, #185)

Use a verified GSAP-enabled web package and generate the docs in _site.
Use the previous published tree as the first argument to the transfer run.

```sh
python3 -BS scripts/test_native_catalog.py
python3 scripts/test_catalog_wasm.py _site/wasm
python3 scripts/test_platform_guides.py
python3 scripts/test_docs_cache.py "$PREVIOUS_SITE"
python3 scripts/bench_native_previews.py "$PREVIOUS_SITE" _site
python3 scripts/bench_native_viewer.py _site
(cd specs/tla && java -cp "$TLA_JAR" tlc2.TLC -metadir "$(mktemp -d)" PreviewViewer)
```

Use Chromium with Playwright for runtime checks. Match all 40 PNGs for
each renderer. Exercise five guides at 320, 390 and 1360 CSS pixels.
Check a single result, wrap in a filtered subset, Escape, focus return,
actual size on narrow screens and selection after a theme change in a
second tab. Keep the fallback when scripts are unavailable. Simulate
clipboard completion in reverse order and verify both status resets.
Run timing measurements without concurrent test jobs. Inspect the first
open separately and require zero extra PNG requests for a decoded card.

### Rotate an open preview (#186)

```sh
python3 scripts/test_viewer_resize.py _site --baseline "$PREVIOUS_SITE"
```

The previous tree is optional and is measured without applying candidate
checks. Use the #184 release for the recorded comparison. A touch-enabled
Chromium page moves through ten sizes in sequence. At the sixth size the
test enables actual pixels. It checks the active control, centered scroll
offsets, both keyboard axes, navigation, switching back to fit and newer
focus after closing. The follow-up at 568 × 320 taps the launcher and
close button on each platform and decodes every available preview. Width
and height are CSS pixels. This does not simulate a physical rotation
sensor, browser chrome or device safe-area insets.

### Paired viewer timings (#187)

Use a full Pages history. Extract the published trees without changing
the current checkout. Run timing jobs sequentially on an otherwise idle
host with Playwright and Chromium installed. The script uses local HTTP
servers, normal caching and a fresh context for each arm.

```sh
set -eo pipefail
work=$(mktemp -d)
mkdir "$work/a" "$work/b"
git archive af972ea | tar -x -C "$work/a"
git archive e42dfee | tar -x -C "$work/b"
python3 scripts/bench_viewer_pairs.py "$work/a" "$work/b" > "$work/run.json"
python3 -BS scripts/test_viewer_pairs.py
python3 scripts/test_performance_tabs.py
```

The archived pilot ended request counting immediately after each session.
The current runner also checks DOM cleanup, records two more stylesheet
and theme script hashes and allows two frames for late requests. It fails
on extra image GETs during observation. The close event has a five-second
timeout. The reported close event interval includes the synchronous click.
One round visits both themes in two matched pairs. Use multiples of four
to balance both theme and arm ordering. Never use the maximum of ten
repeats as a stable tail estimate. Keep pooled percentiles descriptive.
Recheck viewer rotation and cache handling against the generated site.

For a reproducible dark tail shift run
`python3 scripts/bench_viewer_factors.py "$work/b" > "$work/factors.json"`.
This uses temporary copies, changes one grid rule and one pre-open focus
call independently and recalculates entry integrity pins. Never publish
the altered sites. Eight rounds rotate four variants through each order
position twice. The trigger starts focused, so removing its redundant
focus call cannot measure navigation from an unrelated element.

For #189 keep the touch input real. Wait for the interactive filter,
font readiness and thumbnail decode, center the trigger without animation
and verify its hit target before tapping. Report the host and resulting
URL if the tap navigates. This sweep measures the settled guide with reduced motion enabled.

### First touch with default motion (#189)

Use a verified _site and the original Pages tree for the comparison.

```sh
set -eo pipefail
before=$(mktemp -d)
git archive b17b551 | tar -x -C "$before"
python3 scripts/test_catalog_startup.py _site --baseline "$before"
python3 scripts/test_platform_guides.py
python3 scripts/test_viewer_resize.py _site
python3 -BS scripts/test_native_catalog.py
(cd specs/tla && java -cp "$TLA_JAR" tlc2.TLC -metadir "$(mktemp -d)" CatalogStartup)
```

Omit --baseline for a current-only check. Each visit starts with default
motion at 568 × 320 in a fresh Chromium context. The direct test asks
Playwright to tap the first expand control immediately after load.
The second visit delays the shared docs module at the local server.
Center the launcher, record geometry, release the module, then touch
the original screen point without repositioning. Require the same
pointer and click target and the correct open dialog. Baseline scroll
positions and misses depend on scheduling. Preserve the original trace.
The optional reduced-motion sweep covers all previews separately.

### Post-layout viewer wait (#188)

Use Chromium 156 and a full Pages history. Run on an idle host with no
other benchmarks. The runner checks both fixture hashes before launching
and again at the end. Retain the published JSON for comparisons.

```sh
set -eo pipefail
work=$(mktemp -d)
mkdir "$work/a" "$work/b"
git archive af972ea | tar -x -C "$work/a"
git archive e42dfee | tar -x -C "$work/b"
python3 scripts/bench_viewer_wait.py "$work/a" "$work/b" > "$work/waits.json"
python3 -BS scripts/test_viewer_wait.py
python3 -BS scripts/test_viewer_pairs.py
(cd specs/tla && java -cp "$TLA_JAR" tlc2.TLC -metadir "$(mktemp -d)" ViewerWait)
```

Four fresh browser launches per pass each visit four independent contexts.
Each context starts with a decoded thumbnail and uses normal caching.
Both cycles open the same modal. Only the target of the timed decode
changes. The control also awaits the viewer image outside the timer before
checking state and closing. Exclude the first pair per context. Count
waits at or above 16 ms and click-to-resolution times at or above 50 ms
per context. For the latter, add each cycle's layout and wait before
computing percentiles. The separate MessageChannel run waits for both
callbacks before closing. Rounded timestamps cannot prove callback order.
Run the performance tabs, resize, catalog and cached-asset checks after
updating the charts.

### Platform-specific field reference (#190)

Build `_site`, then run from the repository root with Playwright and Chromium.

```sh
python3 scripts/test_field_views.py --report /tmp/field-views.json
diff -u reports/benchmarks/field-views.json /tmp/field-views.json
python3 -BS scripts/test_native_catalog.py
python3 scripts/test_platform_guides.py
```

Review any browser version change separately. Check each theme and direct
entry in a fresh context. Reject extra GETs, wrong hashes, broken dimensions,
incorrect guide fragments and missing agent selection. Exercise focus
without selection, Space, Enter, history, touch, reload and fallback links
at 320, 390 and 1360 px for navigation and at desktop size for script failures.
Run TLC in specs/tla with `java -cp "$TLA_JAR" tlc2.TLC FieldViews`.
The model bounds history to three entries. Browser tests cover actual image
loads, layout and DOM behavior outside that abstraction.

### Field history and shared WASM frames (#191, #192)

For the original comparison, extract `git archive ae8aaf7` into an empty
directory named by `OLD_SITE`. Build the current site at `_site`. Run

```sh
python3 scripts/test_field_history.py --baseline "$OLD_SITE" --report /tmp/field-history.json
python3 scripts/test_field_views.py
python3 scripts/test_catalog_wasm.py dist/web-gsap
python3 scripts/test_catalog_wasm.py --plain dist/web
```

The history test puts the first tab 10 px below the viewport top, then
checks focus, hit testing and the entire tab against the sticky toolbar
after Home. It checks Back after a keyboard activation and the remembered
platform after visiting API, switching tabs, returning and reloading.
Run without `--baseline` for a single current build. The shared frame
test requires the package digest and GSAP profile to match the request.
Reversing the two distribution paths must fail. Only the two adapter
frames are excluded in plain mode.

### OPT-18 dashboard order (#193)

Extract the two Pages archives from the repository root. Use Linux
Chromium 156.0.8078.79 for a matched replay. Run one process at a time
without other browser tests.

```sh
set -eo pipefail
d=$(mktemp -d)
mkdir "$d/a" "$d/b"
git archive ae8aaf7 wasm | tar -x -C "$d/a"
git archive 92d35dc wasm | tar -x -C "$d/b"
for rev in a b; do
  python3 scripts/package_web.py verify --root "$PWD" --out-dir "$d/$rev/wasm" --expect-gsap yes
done
for test in scalar simd128 control_b control_a; do
  first=a
  second=b
  target=simd128
  case "$test" in
    scalar) target=scalar ;;
    control_b) first=b ;;
    control_a) second=a ;;
  esac
  python3 scripts/bench_dashboard_pairs.py "$d/$first/wasm" "$d/$second/wasm" \
    --target "$target" --pairs 10 --blocks 16 > "$d/$test.json"
done
PYTHONPATH=scripts python3 - "$d" <<'PY'
from dashboard_report import opt18_summary
from pathlib import Path
import json, sys
trial = {p.stem: json.loads(p.read_text()) for p in Path(sys.argv[1]).glob("*.json")}
print(json.dumps(opt18_summary(trial), indent=2))
PY
```

Compare new trials with reports/benchmarks/opt18-isolated.json without
overwriting the published record. Run `python3 -BS scripts/test_native_catalog.py`
for offline checks. After building the docs, run test_performance_tabs.py,
test_report_finder.py, test_docs_search.py, test_docs_on_demand.py and
test_docs_cache.py with the prior site as the cache fixture. Run
`java -cp "$TLA_JAR" tlc2.TLC DashboardOrder` from specs/tla to check the
abstract alternating schedule. Timing and browser behavior are outside TLC.

### Dashboard lifecycle (#194)

Use the verified Pages package directories `$d/a/wasm` and `$d/b/wasm`
from #193 and Linux Chromium 156.0.8078.79. Stop other browser tests during
collection. The diagnostic pass requires CDP user timing marks with both
`ts` and `tts` on the same process and thread. Keep the original report.

```sh
python3 scripts/bench_lifecycle.py "$d/a/wasm" "$d/b/wasm" "$d/lifecycle.json"
PYTHONPATH=scripts python3 - "$d/lifecycle.json" <<'PY'
from lifecycle_report import summarize
import json, sys
from pathlib import Path
trial = json.loads(Path(sys.argv[1]).read_text())
archive = json.loads(Path("reports/benchmarks/opt18-isolated.json").read_text())
for key, stats in summarize(trial, archive).items():
    print(key, stats)
PY
python3 -BS scripts/test_native_catalog.py
```

The collector runs four visits per variant, pairing and mode. Each visit
starts a new Chromium process. Check all hashes and all 24 pairs per visit.
The offline fixture rejects missing controls, swapped releases, incorrect
order, incomplete rows, invalid clocks and impossible stage sums. After a
site build run the #193 browser suite and verify the new fragment at 320,
390 and 1360 px, including expanded state and the raw download. From
specs/tla run `java -cp "$TLA_JAR" tlc2.TLC DashboardLifecycle`. This model
reduces the schedule to two warmup and two measured blocks with two cycles
per arm. It covers successful lifecycles, pairing and completion.

### Explicit scene first paint (#195)

For a historical replay use Chromium 156.0.8078.79 and the verified
ABI 2 GSAP packages 7688a6e (A) and 9fa3507 (B). Extract A from Pages
4e4f978. Build plain packages from the same source revisions. For
development use the current candidate as B in the compatibility tests.

```sh
set -eo pipefail
for package in "$OLD_GSAP" "$NEW_GSAP"; do
  python3 scripts/package_web.py verify --root "$PWD" --out-dir "$package" --expect-gsap yes
done
for package in "$OLD_PLAIN" "$NEW_PLAIN"; do
  python3 scripts/package_web.py verify --root "$PWD" --out-dir "$package" --expect-gsap no
done
python3 scripts/test_scene_mount.py "$OLD_GSAP" "$NEW_GSAP"
python3 scripts/test_scene_mount.py "$OLD_PLAIN" "$NEW_PLAIN"
for mode in "" "--direct"; do
  python3 scripts/test_catalog_wasm.py "$NEW_GSAP" $mode
  python3 scripts/test_catalog_wasm.py "$NEW_PLAIN" --plain $mode
done
python3 scripts/test_mount_cycles.py "$NEW_PLAIN" "$NEW_GSAP"
python3 scripts/test_canvas_growth.py "$NEW_PLAIN" "$NEW_GSAP"
python3 -BS scripts/test_native_catalog.py
```

Check the default, numeric zero, diagnostics, keyboard and throwing
callbacks. Require stale handles after disposal, identical DOM and
agent state and first callback flags. The direct catalog test also
checks empty framebuffer getters before step, frame count and zero
frame allocations. Run TLC on ExplicitMount from specs/tla. The model
covers clock priming, ordering and cleanup, without rendering pixels.

For isolated timings stop all other browser jobs, then run

```sh
python3 scripts/bench_scene_mount.py "$OLD_GSAP" "$NEW_GSAP" /tmp/mount.json
PYTHONPATH=scripts python3 - <<'PY'
import json
from scene_mount_report import summarize
for key, result in summarize(json.load(open("/tmp/mount.json"))).items():
    print(key, result)
PY
```

The published summary pins historical sizes and hashes. Keep new builds
in separate reports. Run test_component_previews.py, test_table_cells.py,
test_ui_kit.py and the responsive performance, report finder, docs search,
cache and on-demand browser suites against the generated site.

### Gallery focus and pointer handoff (#196)

Run `python3 scripts/test_ui_kit.py` against the built site. The directory
sequence selects a row with Space, changes pages with Enter, checks the
restored identity and selection, then clicks Reset and verifies the checkbox
and agent state. Separately scroll to the top, refocus the offscreen Reset
control and check immediate visibility and less than one CSS pixel of drift
over two animation frames. For a negative control set the root inline
scroll behavior to smooth before the focus probe.

### Native reference sources (#197)

Build the site, then run these from the repository root.

```sh
python3 -BS scripts/test_native_catalog.py
python3 scripts/test_platform_guides.py
python3 scripts/bench_catalog_source.py
```

The offline suite mutates the source assignment and filter group. Chromium
checks the five platform routes at 320, 390 and 1360 CSS pixels, including
keyboard selection, empty intersections, query retention and restored results.
The benchmark additionally checks that inspectControl excludes the source
buttons during modal zoom and reports pressed state and geometry after close.
CatalogSource.tla models arbitrary match sets on five cards with an inert
background during zoom. Check text parsing, focus and actual images in Chromium.

### Restoring catalog groups (#198)

Use the generated 594ee05 site as A and the matching site with the new
catalog stylesheet as B. Pass built site roots, including the platforms
directory. Run browser benchmarks sequentially with other jobs idle.

```sh
python3 scripts/bench_catalog_restore.py "$A" "$B" > /tmp/restore.json
python3 scripts/check_catalog_restore.py "$A" > /tmp/guide-a.json
python3 scripts/check_catalog_restore.py "$B" > /tmp/guide-b.json
python3 scripts/check_catalog_restore.py "$B" > /tmp/guide-b2.json
python3 scripts/check_catalog_restore.py "$A" > /tmp/guide-a2.json
python3 -BS scripts/test_native_catalog.py
python3 scripts/test_platform_guides.py
python3 scripts/test_performance_tabs.py
```

Compare the nine geometry records at each width across visits. Check
interaction_cls separately from the full session score and inspect
the raw events, including recent-input shifts. The geometry probe uses
direct child sections because the outer catalog is itself a section.
The timing probe switches after decoding all images. The independent
interaction probe keeps lazy loading enabled. Run CatalogSource.tla for
logical visibility. The model does not cover CSS or rendering.

### Chart link identity (#200)

The catalog-restore visit in test_performance_tabs.py also checks the shared
chart inventory across all panels. Keep the benchmark scope stable, check
each link's globally unique ID and navigation contract, and verify each
JSON target exists under the generated performance directory.

### Native guide startup (#199)

Run against complete generated roots. A is the a142b1b release and B is
the candidate. Use the same local browser and no parallel browser jobs
for the comparison. The docs use system fonts, with no external font
resource to delay. The probe waits for document.fonts.ready.

```sh
python3 scripts/bench_guide_startup.py "$A" "$B" > /tmp/guide-startup.json
python3 scripts/test_catalog_startup.py "$B"
python3 scripts/bench_native_previews.py "$A" "$B"
python3 scripts/test_platform_guides.py
python3 scripts/test_docs_cache.py "$A"
python3 scripts/test_performance_tabs.py
python3 -BS scripts/test_native_catalog.py
```

The last four tests use _site. Block the preview controller with normal
scripting, disable JavaScript entirely and delay the docs module as separate
cases. Check names, source identity, keyboard focus and theme restoration.
The recorded boxes are document Y and height in CSS pixels, in order of
hero image, catalog, filter header, first card and first preview. The target
is the distance from the sticky header bottom to the catalog at the fragment.
Never equate a zero CLS score with unchanged offscreen geometry.

### Renderer refresh (#201)

Run the publication runbook for both GSAP profiles. Rebuild and verify all
four WASM variants at the same clean source revision. Then run
`python3 scripts/render_catalog.py --wasm-dir "$GSAP_PACKAGE"`, inspect the
PNG diff and run `python3 scripts/render_catalog.py --check`. Exercise
test_catalog_wasm.py on each package with and without --direct, adding
--plain only for the package without GSAP. Test the loader matrix against
ABI 2 before create_scene, then run mount cycles and canvas growth checks.

### Chart scaling (#202)

Run `python3 scripts/test_live_benchmarks.py --site "$B"` and
`python3 scripts/test_performance_tabs.py --site "$B"`. Both accept a
built site directory. Run `python3 scripts/test_docs_cache.py "$A" "$B"`
with old and new roots to exercise worker comparisons with stale cache
entries. The controlled test injects values only in a disposable test page.

### Wide redraw gate (#203–205)

Use GSAP package directories from 9fa3507, 27a32e2 and 5e8498e respectively.
The harness checks SHA-256 before loading modules. Use Chromium and Python
Playwright with an idle runner. Do not benchmark alongside CI tests.

```sh
python3 scripts/bench_wide_redraw.py "$EARLY" "$OPT19" > /tmp/opt.json
python3 scripts/bench_wide_redraw.py --patched "$OPT19" "$DIRECT" > /tmp/direct.json
python3 -BS scripts/test_native_catalog.py
python3 scripts/test_performance_tabs.py
ctest --test-dir build/asan-ubsan-gsap -R '^test_scene_renderer$' --repeat until-fail:5 --output-on-failure
ctest --test-dir build/asan-ubsan-gsap --output-on-failure
ctest --test-dir build/release-gsap --output-on-failure
```

The offline test validates the committed reports, including synthetic BA
inversion, controls, corrupt hashes and missing visits. The published
browser version is pinned for this historical record. Review new versions
separately. The scene test compares clipped 1024×256 and 1025×257 surfaces
against the original-stride reference. Inspect row address expressions too.
Pixels alone cannot detect formation of an unused out-of-range pointer.

For #206 rerun on the same host without concurrent tests.

```sh
python3 scripts/bench_wide_redraw.py --repeat "$OPT19" "$DIRECT" > /tmp/repeat.json
(cd specs/tla && java -cp "$TLA_JAR" tlc2.TLC -workers 1 WideRedraw)
```

WideRedraw covers the successful 8-visit and 16-visit schedules, exclusion
of the warmup pairs, equal order counts and balanced first slots in each
phase. TLC checked 650 distinct states. This model omits browser behavior,
timings and raster arithmetic. AnTT Polyglot covers gpui_verified.c only.

### Saved action identity and timing (#207, #168)

The paired fixtures are the 85bcd3e site (Pages a433d96) and site/ from
5158b69 on checks/browser-history-162. Only performance/finder.js and its
HTML version and integrity references differ. The archived #165 site (Pages afa5d8f) is
identified by its HTML hash in saved_identity. Use a separate idle run
for each command on Linux with Chromium 156 and affinity to CPUs 1–4.

```sh
taskset -c 1-4 python3 scripts/bench_saved_open.py --baseline "$OLD" --candidate "$NEW" --samples 40 > open.json
taskset -c 1-4 python3 scripts/bench_saved_edits.py --baseline "$OLD" --candidate "$NEW" --samples 30 > edit.json
taskset -c 1-4 python3 scripts/bench_saved_open.py --baseline "$OLD" --candidate "$OLD" --samples 20 > same.json
taskset -c 1-4 python3 scripts/profile_saved_open.py "$OLD" > before.json
taskset -c 1-4 python3 scripts/profile_saved_open.py "$NEW" > after.json
taskset -c 1-4 python3 scripts/bench_saved_edits.py --baseline "$ARCHIVE" --candidate "$NEW" --samples 30 > earlier.json
```

Bundle the six JSON objects by filename stem in saved-identity.json.
Run python3 -BS scripts/test_native_catalog.py for the offline checks.
Run test_saved_edits.py in all three engines. On 85bcd3e the changed
action on report-saved still closed the panel. The regression test also
checks retained rows swapped into the live list after removal and re-add.
The TLC models SavedRows and SavedReports cover logical lifetime and
membership. DOM attachment and event behavior require browser tests.
