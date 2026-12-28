export interface GpuiWasmStats {
  frameMs: number;
  frameAllocs: number;
  tilesDrawn: number;
  drawCalls: number;
  simdLevel: number;
  simdName: string;
  clicks: number;
  isDark: boolean;
  sliderVal: number;
  activeTab: number;
}

export interface GpuiWasmInstance {
  readonly exports: WebAssembly.Exports;
  readonly memory: WebAssembly.Memory;
  readonly simd128: boolean;
  init(width?: number, height?: number): void;
  renderToCanvas(
    ctx: CanvasRenderingContext2D,
    state?: { x?: number; y?: number; down?: boolean; clicked?: boolean; forceTheme?: -1 | 0 | 1 }
  ): GpuiWasmStats;
  stats(): GpuiWasmStats;
  benchBlendUs(pixels?: number, simd?: boolean): number;
  benchLayoutUs(groups?: number, leavesPerGroup?: number): number;
  benchVlistUs(items?: number): number;
  selfTest(): number;
}

export function supportsWasmSimd128(): boolean;
export function loadGpuiWasm(options?: {
  baseUrl?: string;
  wasmUrl?: string;
  bytes?: BufferSource;
  forceScalar?: boolean;
}): Promise<GpuiWasmInstance>;
