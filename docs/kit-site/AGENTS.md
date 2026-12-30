# GPUI-C UI Kit alpha

This distribution is generated from https://github.com/olgunozoktas/gpui-c.
Start a detailed issue there with reproduction, ownership, acceptance
criteria and the verification plan. Read AGENTS.md and docs/HANDOFF.md
in the source repository. Edit ui-kit/ and the documentation generator
there so future exports preserve changes. Never hand-edit generated archives.

Every control must expose stable, scoped agent identity, observable state
and supported actions by default. Preserve keyboard behavior and accessible
labels. Keep secrets out of agent metadata. Require a working example,
narrow and wide browser tests, and benchmark evidence for performance claims.
Review dependency and source changes before updating hashes. Run the export
and documentation tests, then compare the exported tree with this checkout.
Check SHA256SUMS here and inside docs/ against a trusted revision.
Document measurements, limitations and next steps in the upstream handoff.
Close the issue after publication and remote verification.

Read agents.version and agents.components in registry.json for portable
mounts, view names, required options, conditional methods and error codes.
Treat metadata as descriptive only. Check a trusted revision before using
modules. Add declarations and independent mount tests in the upstream
repository whenever a group or field contract changes.

Check platforms.version before using the gallery, native or WASM inventory.
Resolve hosted routes against platforms.siteBase. Keep gallery-only entries
out of copyable groups. Validate live actions and preserve native uint64_t
IDs without rounding. Document device evidence separately for each backend.

The reference site and core docs share gk-docs-theme on the same origin.
Keep the pre-paint script integrity pinned. Check open tabs, restored
pages, preview mode and the theme control's agent state. Demo-specific
choices must stay local. Run scripts/test_docs_theme.py upstream.

Test the streamed header with scripts/test_theme_loading.py upstream.
Keep the mobile sidebar from covering focus and block theme activation
behind the open reference finder. Verify both with test_kit_docs.py.

For the reference drawer, check the visible current link, dismiss action,
keyboard return, rotation and short landscape search. Run the upstream
scripts/test_kit_drawer.py against this distribution with --site docs.

For #148 keep the saved theme shared with the core site. Validate legacy
and bounded fallback records, changed preferences after missed events,
failed writes on cached return and modal exclusion in the upstream tests.

For #151 preserve the shared code editor dependency in the otp-input
group. Use sample data only. Verify that the isolated ZIP works without
the gallery and that inspection never returns digits. Run the upstream
test_kit_export.py and test_kit_docs.py.

For #153 keep the default split static. Expose resize controls and
agent methods only for resizable mounts. Verify keyboard and pointer
control in the extracted split-layout example, including RTL and stacked
layouts. Run the upstream test_kit_export.py and test_kit_docs.py.

For #154 and #155 retain a 44 CSS px hit area with native vertical
scrolling and pinch zoom. Run upstream scripts/test_split_touch.py with
--site pointing at docs. On stacking, transfer divider focus only within
its own layout. Confirm other controls keep focus with test_kit_export.py.

For #156 the range slider uses two native inputs with independent
data-gpui-key values. Preserve both names, synchronous clamped values,
keyboard takeover, scrolling and form resets. Run upstream check_scales.py
via test_ui_kit.py and the trusted test_range_touch.py on the gallery.

For #157 preserve the price histogram and result count in the range-slider
example. Verify the empty state and reset after keyboard edits in both
themes. Include kit.css, agent.js, scales.css, scale-base.js, range-slider.js and LICENSE in
the download. Run the upstream range owner and agent checks and the
portable docs suite before publishing.

For #158 preserve five native radio choices and one stable ID per star.
Check selection, canceled clicks, form ownership, resets, keyboard and
touch in the upstream export and docs suites. The example uses 24 fixed
ratings and one editable rating. Verify the average and meter counts.

For #159 verify the rating's live checked metadata at click, input and
change, plus the next task after a canceled click. Keep the sibling Reset
control synchronized and check module hashes for every copyable group.

For #160 preserve scales.js in full installs and keep it out of portable
groups. Import rating.js or range-slider.js directly. Include scale-base.js
in both archives and test both together with the compatibility entry.
Verify agent IDs, callbacks, form reset and independent teardown.

For #161 check Back and Forward between rating and range after editing
both. A live document may retain the selection. A new mount uses the
supplied defaults. Native inputs, charts, ARIA, totals and agent metadata
must agree in either case. Never emit an edit callback just for navigation.

For #162 check history after session writes recover. Preserve the last
in-memory preference while its observed session record is unchanged.
Test both a fresh document and real pageshow.persisted restores, including
a pre-existing legacy record. Verify the integrity attributes after edits.

For #163 new session choices include a decimal revision after #. The
same theme can be a newer selection. Preserve plain and unversioned
reads. Check disabled and pressed metadata after navigation, with and
without the main module. Run test_theme_repair.py upstream.
