export interface GpuiLoadOptions {
  baseDir?: string;
  forceScalar?: boolean;
  verifyManifest?: boolean;
  /** Independently trusted lowercase SHA-256 pins, enforced even without a manifest. */
  trustedSha256?: {scalar: string; simd128: string};
  /** Opt in to unverified bytes only if Web Crypto is unavailable. Defaults to false. */
  allowInsecureNoSubtleCrypto?: boolean;
}

export interface GpuiFrameTelemetry {
  handle: number;
  rendered: boolean;
  needsNext: boolean;
  frameMs: number;
  allocs: number;
  idleSkips: number;
  fbHash: number;
  a11yCount: number;
}

export interface GpuiMountOptions {
  width?: number;
  height?: number;
  sceneId?: number;
  a11yRoot?: HTMLElement | null;
  /** Position scene 108 controls before focus. Requires a separate overlay
   * aligned to the unscaled canvas and absolute, borderless modal CSS. */
  dialogOverlay?: boolean;
  /** Set false to skip full framebuffer hashing. fbHash then reports zero. */
  measureHash?: boolean;
  onFrame?: (t: GpuiFrameTelemetry) => void;
}

export function detectWasmSimd128(): boolean;
export function loadGpuiWasmModule(options?: GpuiLoadOptions): Promise<GpuiWasmRuntime>;

export class GpuiWasmRuntime {
  readonly exports: WebAssembly.Exports;
  readonly meta: {
    variant: "scalar" | "simd128";
    wasmFile: string;
    wasmBytes: number;
    hasSimd128: boolean;
    hasGsap: boolean;
  };
  mountCanvas(canvas: HTMLCanvasElement, opts?: GpuiMountOptions): GpuiCanvasInstance;
}

export interface GpuiComponent {
  id: string;
  name: string;
  sceneId: number;
  state: Record<string, number | boolean>;
  props: Array<{ id: number; key: string; kind: "i32" | "f32"; type: string; label: string; default: number;
    min?: number; max?: number; step?: number; options?: Array<{v: number; t: string}> }>;
  batchActions?: Array<"activateMany">;
  nodeActions?: Record<string, GpuiNodeAction[]>;
  actions: Array<{ id: number; label: string }>;
}

export type GpuiNodeAction = "activate" | "focus" | "setChecked" | "setExpanded" | "select" | "setValue" | "scrollBy" | "scrollToRow";
export interface GpuiNodeInspection {
  /** Unsigned decimal C identifier, scoped to this scene. */
  id: string;
  parentId?: string;
  sceneId: number;
  role: string;
  label: string;
  actions: GpuiNodeAction[];
  state: { disabled: boolean; focused: boolean; checked?: boolean; expanded?: boolean;
    selected?: boolean; value?: number; min?: number; max?: number;
    /** Visible row interval [firstRow,endRow). Index is zero-based on list items. */
    /** Tables use zero-based row and displayed column indices. Header row index is -1. */
    column?: number;
    firstRow?: number; endRow?: number; index?: number; rowCount?: number;
    offset?: number; maxOffset?: number; rowHeight?: number };
  /** Framebuffer pixels from the top left, independent of CSS scaling. */
  bounds: {x: number; y: number; w: number; h: number};
  /** Pixel at floor(x+w/2), floor(y+h/2), RGBA bytes in order. May include text.
   * Null if the center falls outside the framebuffer. */
  color: {x: number; y: number; rgba: [number, number, number, number]} | null;
}

export class GpuiCanvasInstance {
  describe(): GpuiComponent | null;
  /** Current typed catalog property, or null if this scene has no such key. */
  getProp(key: string): number | boolean | null;
  /** Last rendered node. Wait for the next frame after changing state or size. */
  inspect(id: string): GpuiNodeInspection | null;
  /** Read a visible data cell from the last painted inventory, or null. Rows start at zero. */
  inspectTableCell(index: number, field: "record" | "subsystem" | "algorithm" | "status"): GpuiNodeInspection | null;
  /** Actions return false when unsupported, disabled, stale or invalid. */
  activate(id: string): boolean;
  /** Scene 107 only. Validate the entire nonempty sequence of decimal
   * header IDs before toggling. Only the last receives focus. True means
   * committed, even if a focus listener subsequently changes the scene. */
  activateMany(ids: readonly string[]): boolean;
  focus(id: string): boolean;
  setChecked(id: string, checked: boolean): boolean;
  setExpanded(id: string, expanded: boolean): boolean;
  select(id: string): boolean;
  /** Slider only, within the current inclusive min/max. */
  setValue(id: string, value: number): boolean;
  /** Relative framebuffer pixels. The list clamps at either end. */
  scrollBy(id: string, pixels: number): boolean;
  /** Zero-based row. Read inspect(id) after the next paint. */
  scrollToRow(id: string, index: number): boolean;
  selectScene(sceneId: number): void;
  setPropI32(propId: number, val: number): void;
  setPropF32(propId: number, val: number): void;
  getPropI32(propId: number): number;
  getPropF32(propId: number): number;
  triggerAction(actionId: number): void;
  resize(width: number, height: number): void;
  requestFrame(): void;
  stepNow(nowMs: number): number;
  destroy(): void;
}
