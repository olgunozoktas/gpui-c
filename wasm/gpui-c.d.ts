export interface GpuiLoadOptions {
  baseDir?: string;
  forceScalar?: boolean;
  verifyManifest?: boolean;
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

export class GpuiCanvasInstance {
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
