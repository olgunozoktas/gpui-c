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
  actions: Array<{ id: number; label: string }>;
}

export class GpuiCanvasInstance {
  describe(): GpuiComponent | null;
  activate(id: string): boolean;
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
