# GPUI-C UI Kit

Optional, dependency-free ES module and CSS for the GPUI-C WebAssembly
host. This package is local to the repository. Copy agent.js, kit.js and kit.css
to your site or install the directory as a local package. Include the CSS
in your document. Serve the verified GPUI-C web package at /wasm/.

```js
import { loadGpuiWasmModule } from "/wasm/gpui-c.js"
import { mountPanel } from "./kit.js"

const runtime = await loadGpuiWasmModule({baseDir: "/wasm"})
const panel = mountPanel(document.querySelector("main"), runtime, 103)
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

### Reusable browser components

Use a dedicated host inside a themed `.gk` container. Load `kit.css` and
the stylesheet matching the module. The following mounts create HTML
controls and require no WASM runtime.

| Module | Mount | Configuration |
|---|---|---|
| choices.js | mountTagInput | label, initial value array, onChange |
| choices.js | mountMultiSelect | label, options, selected value array, onChange |
| scales.js | mountRangeSlider | min, max, lower, upper, scope, onChange |
| scales.js | mountRating | value from 1 to 5, scope, onChange |
| steps.js | mountSegmentedControl | title, labels, index, onChange |
| steps.js | mountStepper | title, steps, index, onChange |

```js
import { mountRangeSlider } from "./scales.js"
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
