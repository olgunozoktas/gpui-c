# GPUI-C UI Kit

Optional, dependency-free ES module and CSS for the GPUI-C WebAssembly
host. This package is local to the repository. Copy kit.js and kit.css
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
