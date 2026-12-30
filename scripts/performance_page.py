"""Progressively enhance the static reports, preserving published fragments."""
from html import escape
import re

TOPICS = {
    "desktop": ("Desktop", "Desktop rendering, window timing and memory",
                "Compare drawing, window opening, text shaping and list memory on Linux. Vulkan used the CPU (llvmpipe) and windows used Xvfb. Physical GPU and display latency were not measured.",
                "Shorter bars are better. A ratio of 2× means GPUI used twice the time or memory of GPUI-C. Each pair has its own scale."),
    "cpu": ("CPU", "Work on a single CPU thread",
            "The first chart uses the published GPUI library for scrolling, hit testing and scene construction. The older Rust kernels below are separate experiments.",
            "Compare the two bars within each task. A microsecond (µs) is one thousandth of a millisecond. These timings exclude display and GPU work."),
    "web": ("WebAssembly", "Drawing and memory in the browser",
            "See what changes when a dashboard stops moving, a canvas is reused or a new module loads. Scalar runs ordinary instructions. SIMD128 can process several values per instruction.",
            "Lower redraw times and smaller memory increases are better. Compare rows only within the same experiment. A matching frame hash checks pixels, not speed."),
    "agents": ("Agents", "Finding and updating controls",
               "Measure how agents locate controls, update a large tree or jump to a row. Native ID lookup and browser drawing cover different amounts of work.",
               "Median is the middle observation. At p95, 95% of observations finished within that time. Compare the same action and units. A nanosecond (ns) is 0.001 µs."),
    "kit": ("UI Kit", "Cost of user interactions",
            "Browse results for forms, searchable lists, dialogs and keyboard navigation. The reports identify the browser, viewport, build and work included in each trial.",
            "Lower elapsed times are faster. Handler time covers immediate work. A frame callback may also include scheduling delays. Neither measures when pixels reach the display."),
    "live": ("Run locally", "Measure this browser",
             "Run a local check of pixel blending, layout, list lookup and 40 dashboard frames. The two blend rows compare scalar code with the active module. In scalar mode both use scalar code.",
             "Compare builds measures four pairs. Run benchmarks keeps up to 12 manual runs. Compare the same browser and power settings. Results stay on this page unless you save them."),
}


def render(sections, charts):
    links = []
    panels = []
    for key, (label, title, description, reading) in TOPICS.items():
        links.append(f'<a id="perf-tab-{key}" href="#bench-{key}" data-gpui-id="bench-tab-{key}">{label}</a>')
        body = sections[key]
        headings = re.findall(r'<h2 id="([a-z0-9-]+)">([^<]+)</h2>', body)
        jump = ""
        if len(headings) > 3:
            options = "".join(f'<option value="{fragment}">{name}</option>' for fragment, name in headings)
            jump = (f'<div class="report-jump" hidden><label for="jump-{key}">Jump to a report</label>'
                    f'<select id="jump-{key}" data-gpui-id="bench-jump-{key}"><option value="">Choose a measurement</option>{options}</select></div>')
        panels.append(f"""<section class="perf-panel" id="perf-panel-{key}" aria-labelledby="perf-tab-{key}">
<header class="perf-intro" id="bench-{key}"><h2>{escape(title)}</h2><p>{escape(description)}</p>
<p class="perf-tip"><strong>Reading the results</strong> {escape(reading)}</p>{jump}</header>
{charts.get(key, "")}{body}
<a class="perf-return" data-gpui-id="bench-return-{key}" href="#bench-{key}">Back to measurements ↑</a></section>""")
    return ("""<h1>Performance lab</h1>
<p class="lead">Explore recorded benchmarks or run a test in your browser.</p>
<link rel="stylesheet" href="./finder.css">
<script type="module" src="./finder.js"></script>
<search id="report-finder" aria-label="Recorded benchmarks" data-gpui-scope="bench-finder" data-gpui-component="report-finder" hidden>
<label><span class="sr-only">Search benchmark reports</span>
<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><circle cx="10" cy="10" r="7"/><path d="m15 15 6 6"/></svg>
<input type="search" id="report-search" data-gpui-id="report-search" maxlength="100" autocomplete="off" aria-controls="report-results" placeholder="Search reports"></label>
<button type="button" id="report-saved" data-gpui-id="report-saved" class="btn-ghost" aria-expanded="false" aria-controls="saved-panel" title="Saved reports">
<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linejoin="round" aria-hidden="true"><path d="M6 3h12a1 1 0 0 1 1 1v17l-7-5-7 5V4a1 1 0 0 1 1-1Z"/></svg>
<span>Saved</span><b id="saved-count">0</b></button>
<section id="saved-panel" aria-label="Saved reports" hidden>
<button type="button" id="save-current" data-gpui-id="save-current" aria-pressed="false">
<span></span><strong></strong></button>
<div class="saved-heading">Saved reports <span id="saved-capacity"></span></div>
<nav id="saved-list" aria-label="Saved measurements"></nav>
<div id="saved-note" role="status" data-gpui-id="saved-note" data-gpui-component="status"></div>
</section>
<button type="button" id="report-share" data-gpui-id="report-share" class="btn-ghost" aria-label="Copy link to visible report" title="Copy link to visible report">
<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><path d="m10 14 4-4M8 11l-2 2a4 4 0 0 0 6 6l2-2M16 13l2-2a4 4 0 0 0-6-6l-2 2"/></svg><span>Copy link</span></button>
<input id="report-url" type="text" readonly aria-label="Selected report link" data-gpui-id="report-url" data-gpui-action="select" hidden>
<div id="report-status" data-gpui-id="report-status" data-gpui-component="status" role="status"></div>
<nav id="report-results" aria-label="Matching reports" hidden></nav>
</search>
<nav id="perf-tabs" aria-label="Benchmark topics">""" + "".join(links) + "</nav>" + "".join(panels))


STYLE = """
.bench-actions { display:flex; gap:6px; flex-wrap:wrap; }
.bench-actions button { min-height:40px; }
.bench-actions button:disabled { opacity:.55; cursor:default; }
#dashboard-pairs { margin-bottom:20px; }
#pair-result { margin:16px 0; padding:16px; font-variant-numeric:tabular-nums; }
#pair-result > div:last-of-type svg { fill:var(--accent); }
#pair-result p { margin:10px 0 0; font-size:.85rem; }
.pair-range { text-align:right; font-size:.8rem; color:var(--text-muted); margin-bottom:8px; }
#pair-output, #bench-output { margin:0; font-size:.9rem; color:var(--text-muted); }
#local-blend { margin:0 0 14px; padding:16px; }
#local-blend figcaption { margin-bottom:12px; }
#bench-series { margin-bottom:18px; }
.bench-stats { width:100%; border-collapse:collapse; font-size:.875rem; font-variant-numeric:tabular-nums; }
.bench-stats caption { padding-bottom:10px; text-align:left; font-weight:650; }
.bench-stats th,.bench-stats td { text-align:right; padding:10px 6px; border-top:1px solid var(--border); }
.bench-stats th:first-child { text-align:left; }
.bench-stats td:nth-child(3) { color:var(--accent); font-weight:650; }
@media (max-width:600px) {
  .bench-stats { font-size:.76rem; }
  .bench-stats th,.bench-stats td { padding:9px 2px; overflow-wrap:normal; }
  .bench-stats td:last-child { max-width:6em; }
  .bench-actions button { min-height:44px; font-size:.76rem; padding:6px 8px; }
}
#variant-toggle[hidden] { display:none; }
#perf-tabs { display:grid; grid-template-columns:repeat(6,minmax(0,1fr)); padding:4px; border-radius:14px; gap:3px; background:var(--surface); border:1px solid var(--border); scroll-margin-top:110px; }
.main-content #perf-tabs a { display:grid; place-items:center; text-align:center; padding:7px 1px; min-height:44px; border-radius:10px; font-size:.875rem; font-weight:600; color:var(--text-muted); text-decoration:none; }
.main-content #perf-tabs a:hover { color:var(--text); background:var(--elevated); }
.main-content #perf-tabs a[aria-selected=true] { background:var(--action); color:white; }
#perf-tabs a:focus-visible,.perf-panel:focus-visible { outline:2px solid var(--accent); outline-offset:2px; }
.perf-panel { min-width:0; overflow-wrap:anywhere; scroll-margin-top:110px; }
.perf-panel .perf-intro { margin:28px 0 20px; scroll-margin-top:176px; }
.perf-intro h2 { padding:0; border:0; margin:0 0 10px; letter-spacing:-.025em; font-size:clamp(1.2rem,2.4vw,1.6rem); }
.perf-intro p { margin:8px 0; max-width:84ch; }
.perf-tip { color:var(--text-muted); font-size:.89rem; }
.perf-tip strong { margin-right:.4em; color:var(--accent); }
.report-jump:not([hidden]) { display:flex; flex-wrap:wrap; gap:10px; align-items:center; margin-top:16px; font-size:.87rem; font-weight:600; }
.report-jump select { width:min(100%,28rem); min-width:0; padding:10px; background:var(--surface); color:var(--text); border:1px solid var(--border); border-radius:8px; }
.perf-panel .plot-name { flex-wrap:wrap; gap:5px; }
.perf-panel .plot-row { overflow-wrap:normal; }
.perf-panel .plot-row svg { min-width:0; }
.perf-panel pre { white-space:pre-wrap; overflow-wrap:anywhere; }
.perf-panel .table-wrap { overflow-x:auto; }
.perf-return { display:inline-block; color:var(--accent); padding:16px 0; }
@media(max-width:1060px) {
  #perf-tabs { grid-template-columns:repeat(3,minmax(0,1fr)); }
  .main-content #perf-tabs a { font-size:clamp(.72rem,3vw,.85rem); }
  .perf-panel .perf-intro { scroll-margin-top:212px; }
  .perf-panel table.data-tbl { display:block; overflow:auto; }
}
@media print {
  .perf-panel[hidden] { display:block; }
  #perf-tabs,.perf-return,.report-jump:not([hidden]) { display:none; }
}
"""

JS = """
function initPerformance() {
  const bar = document.getElementById("perf-tabs");
  if (!bar) return false;
  const tabs = Array.from(bar.children);
  const panels = tabs.map(tab => document.getElementById(tab.id.replace("tab-", "panel-")));
  const variant = document.getElementById("variant-toggle");
  let mounted = false;
  bar.setAttribute("role", "tablist");
  function activate(index) {
    tabs.forEach((tab, i) => {
      const selected = index === i;
      tab.tabIndex = selected ? 0 : -1;
      tab.setAttribute("aria-selected", String(selected));
      panels[i].hidden = !selected;
    });
    const live = tabs[index].id === "perf-tab-live";
    if (variant) variant.hidden = !live;
    if (live && !mounted) {
      mounted = true;
      mountInteractiveDemo();
    }
  }
  function choose(i, replace) {
    if (location.hash !== tabs[i].hash) {
      history[replace ? "replaceState" : "pushState"](null, "", tabs[i].hash);
    }
    activate(i);
    tabs[i].focus({preventScroll:true});
  }
  tabs.forEach((tab, i) => {
    const panel = panels[i];
    tab.setAttribute("role", "tab");
    tab.setAttribute("aria-controls", panel.id);
    tab.dataset.gpuiAction = "activate";
    panel.setAttribute("role", "tabpanel");
    panel.tabIndex = 0;
    tab.addEventListener("click", e => {
      if (e.ctrlKey || e.metaKey || e.shiftKey || e.altKey) return;
      e.preventDefault();
      choose(i, false);
    });
    tab.addEventListener("keydown", e => {
      const n = tabs.length;
      const next = {ArrowLeft:(i+n-1)%n, ArrowRight:(i+1)%n, Home:0, End:n-1, " ":i}[e.key];
      if (!Number.isInteger(next)) return;
      e.preventDefault();
      choose(next, e.key !== " ");
    });
    panel.querySelectorAll(".matrix-replay").forEach(host => connectControls(host));
    connectControls(panel.querySelector(".perf-return"));
    panel.querySelector(".perf-return").addEventListener("click", e => {
      if (e.ctrlKey || e.metaKey || e.shiftKey || e.altKey) return;
      e.preventDefault();
      choose(i, false);
      bar.scrollIntoView();
    });
    const jump = panel.querySelector(".report-jump");
    if (jump) {
      jump.hidden = false;
      connectControls(jump);
      jump.addEventListener("change", e => {
        if (e.target.tagName !== "SELECT") return;
        const chosen = e.target.value;
        if (!chosen) return;
        e.target.selectedIndex = 0;
        e.target.dispatchEvent(new Event("input", {bubbles:true}));
        goTo(chosen);
      });
    }
  });
  function goTo(id) {
    const heading = document.getElementById(id);
    if (!heading?.matches(".perf-panel h2[id], #desktop, #upstream, .perf-intro:not(#bench-live)")) return;
    if (location.hash !== "#" + id) history.pushState(null, "", "#" + id);
    reveal(true);
  }
  bar.addEventListener("gpui-report", e => goTo(e.detail));
  function reveal(focus = false) {
    const target = document.getElementById(location.hash.slice(1));
    if (target === bar) {
      bar.scrollIntoView();
      bar.querySelector('[aria-selected=true]')?.focus({preventScroll:true});
      return;
    }
    const idx = panels.indexOf(target?.closest(".perf-panel"));
    const previous = document.activeElement?.closest(".perf-panel");
    activate(idx < 0 ? 0 : idx);
    if (idx >= 0) {
      for (let p = target.parentElement; p; p = p.parentElement) {
        if (p.tagName === "DETAILS") p.open = true;
      }
      if (focus === true || (previous && previous !== panels[idx])) {
        if (!target.matches("a, input, select, button, textarea, [tabindex]")) target.tabIndex = -1;
        target.focus({preventScroll:true});
      }
      target.scrollIntoView({behavior:"instant"});
    }
  }
  activate(0);
  // The first fragment can be positioned before the header ResizeObserver
  // runs. Use its real height for compact, single-line toolbars as well.
  if (location.hash && matchMedia("(max-width:900px)").matches) {
    const header = document.querySelector(".topbar");
    if (header) document.documentElement.style.setProperty("--compact-header", header.offsetHeight + "px");
  }
  reveal();
  connectControls(bar);
  window.addEventListener("hashchange", reveal);
  return true;
}
"""
