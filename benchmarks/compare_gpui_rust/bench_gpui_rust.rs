//! Head-to-Head Rust / Zed GPUI Reference Benchmark Suite
//! Compiled with: rustc -C opt-level=3 -C lto=fat bench_gpui_rust.rs
//!
//! Includes:
//!   1. GPUI-style `Arena` algorithm (from zed-industries/gpui crates/gpui/src/arena.rs:
//!      chunked bump allocator + `ArenaElement` destructor vector + `Rc<Cell<bool>>` scope tracking)
//!   2. Zed GPUI `EntityMap` pattern (`SlotMap` + `Box<dyn Any>` per entity + `RwLock` refcounts)
//!   3. Rust `std::str::from_utf8` (1 MB UTF-8 validation)
//!   4. Rust idiomatic 1080p premultiplied RGBA8 alpha blend slice loop
//!   5. Zed GPUI AoS `Vec<Hitbox>` sequential hit-testing (100,000 hitboxes)
//!   6. Rust AoS Flexbox Layout tree (100,000 nodes FULL recompute vs 1-node mutation)
//!   7. Rust `Vec<f64>` variable-height VirtualList (1,000,000 items: scroll + height update)

use std::alloc::{self, Layout, handle_alloc_error};
use std::any::Any;
use std::cell::Cell;
use std::hint::black_box;
use std::num::NonZeroUsize;
use std::ptr::{self, NonNull};
use std::rc::Rc;
use std::sync::RwLock;
use std::time::Instant;

fn print_stats(name: &str, samples: &mut [f64]) {
    samples.sort_by(|a, b| a.total_cmp(b));
    let n = samples.len();
    let mean = samples.iter().sum::<f64>() / (n as f64);
    let var = samples.iter().map(|x| (x - mean) * (x - mean)).sum::<f64>() / ((n.saturating_sub(1).max(1)) as f64);
    let ci95 = 1.96 * var.sqrt() / (n as f64).sqrt();
    let pct = |p: f64| -> f64 {
        let idx = (p * ((n - 1) as f64)).min((n - 1) as f64);
        let lo = idx.floor() as usize;
        let hi = (lo + 1).min(n - 1);
        samples[lo] + (samples[hi] - samples[lo]) * (idx - (lo as f64))
    };
    println!(
        "{:<40} | n={:4} | min={:8.2} | med={:8.2} | mean={:8.2} +/-{:6.2} | P95={:8.2} | P99={:8.2} | max={:8.2} us",
        name, n, samples[0], pct(0.50), mean, ci95, pct(0.95), pct(0.99), samples[n - 1]
    );
}

// =========================================================================
// 1. GPUI-style Arena (crates/gpui/src/arena.rs)
// =========================================================================
struct ArenaElement {
    value: *mut u8,
    drop: unsafe fn(*mut u8),
}
impl Drop for ArenaElement {
    #[inline(always)]
    fn drop(&mut self) {
        unsafe { (self.drop)(self.value) };
    }
}
struct Chunk {
    start: *mut u8,
    end: *mut u8,
    offset: *mut u8,
}
impl Drop for Chunk {
    fn drop(&mut self) {
        unsafe {
            let chunk_size = self.end.offset_from(self.start) as usize;
            let layout = Layout::from_size_align_unchecked(chunk_size, 1);
            alloc::dealloc(self.start, layout);
        }
    }
}
impl Chunk {
    fn new(chunk_size: NonZeroUsize) -> Self {
        let layout = Layout::from_size_align(chunk_size.get(), 1).unwrap();
        let start = unsafe { alloc::alloc(layout) };
        if start.is_null() {
            handle_alloc_error(layout);
        }
        let end = unsafe { start.add(chunk_size.get()) };
        Self { start, end, offset: start }
    }
    fn allocate(&mut self, layout: Layout) -> Option<NonNull<u8>> {
        let base = self.offset as usize;
        let aligned_addr = base.checked_add(self.offset.align_offset(layout.align()))?;
        let next_addr = aligned_addr.checked_add(layout.size())?;
        if next_addr <= (self.end as usize) {
            let aligned = self.offset.wrapping_add(aligned_addr - base);
            self.offset = self.offset.wrapping_add(next_addr - base);
            NonNull::new(aligned)
        } else {
            None
        }
    }
    fn reset(&mut self) {
        self.offset = self.start;
    }
}
struct GpuiArena {
    chunks: Vec<Chunk>,
    elements: Vec<ArenaElement>,
    _valid: Rc<Cell<bool>>,
    current_chunk_index: usize,
    chunk_size: NonZeroUsize,
}
impl GpuiArena {
    fn new(chunk_size: usize) -> Self {
        let chunk_size = NonZeroUsize::try_from(chunk_size).unwrap();
        Self {
            chunks: vec![Chunk::new(chunk_size)],
            elements: Vec::new(),
            _valid: Rc::new(Cell::new(true)),
            current_chunk_index: 0,
            chunk_size,
        }
    }
    fn alloc<T>(&mut self, init: impl FnOnce() -> T) -> *mut T {
        let layout = Layout::new::<T>();
        let ptr = loop {
            if let Some(p) = self.chunks[self.current_chunk_index].allocate(layout) {
                break p.as_ptr() as *mut T;
            }
            self.current_chunk_index += 1;
            if self.current_chunk_index >= self.chunks.len() {
                self.chunks.push(Chunk::new(self.chunk_size));
            }
        };
        unsafe {
            ptr::write(ptr, init());
            if std::mem::needs_drop::<T>() {
                unsafe fn drop_in_place<T>(p: *mut u8) {
                    unsafe { ptr::drop_in_place(p as *mut T) };
                }
                self.elements.push(ArenaElement {
                    value: ptr as *mut u8,
                    drop: drop_in_place::<T>,
                });
            }
        }
        ptr
    }
    fn clear(&mut self) {
        self.elements.clear();
        for c in &mut self.chunks {
            c.reset();
        }
        self.current_chunk_index = 0;
    }
}

// =========================================================================
// 2. Zed GPUI EntityMap Pattern (Box<dyn Any> + generational slot + RwLock)
// =========================================================================
struct GpuiEntitySlot {
    gen: u32,
    value: Option<Box<dyn Any>>,
}
struct GpuiEntityMapRef {
    slots: Vec<GpuiEntitySlot>,
    free: Vec<u32>,
    lock: RwLock<usize>,
}
impl GpuiEntityMapRef {
    fn new(cap: usize) -> Self {
        Self { slots: Vec::with_capacity(cap), free: Vec::with_capacity(cap), lock: RwLock::new(0) }
    }
    fn insert<T: 'static>(&mut self, val: T) -> (u32, u32) {
        let mut guard = self.lock.write().unwrap();
        *guard += 1;
        if let Some(idx) = self.free.pop() {
            let s = &mut self.slots[idx as usize];
            s.value = Some(Box::new(val));
            (idx, s.gen)
        } else {
            let idx = self.slots.len() as u32;
            self.slots.push(GpuiEntitySlot { gen: 1, value: Some(Box::new(val)) });
            (idx, 1)
        }
    }
    fn remove(&mut self, idx: u32, gen: u32) {
        let mut guard = self.lock.write().unwrap();
        *guard -= 1;
        let s = &mut self.slots[idx as usize];
        if s.gen == gen && s.value.is_some() {
            s.value = None;
            s.gen += 1;
            self.free.push(idx);
        }
    }
}

// =========================================================================
// 5. Zed GPUI AoS Hitbox
// =========================================================================
#[derive(Clone, Copy)]
struct Hitbox {
    _id: u64,
    x: f32,
    y: f32,
    w: f32,
    h: f32,
    _opaque: bool,
}

// =========================================================================
// 6. Rust AoS Flexbox Layout (mirrors Taffy / GPUI style tree)
// =========================================================================
struct LayoutNode {
    width: f32,
    height: f32,
    flex_col: bool,
    children: Vec<usize>,
    out_x: f32,
    out_y: f32,
    out_w: f32,
    out_h: f32,
}
fn compute_layout_aos(nodes: &mut [LayoutNode], id: usize, ox: f32, oy: f32, aw: f32, ah: f32) {
    let w = if nodes[id].width > 0.0 { nodes[id].width } else { aw };
    let h = if nodes[id].height > 0.0 { nodes[id].height } else { ah };
    let is_col = nodes[id].flex_col;
    nodes[id].out_x = ox;
    nodes[id].out_y = oy;
    nodes[id].out_w = w;
    nodes[id].out_h = h;
    let children_len = nodes[id].children.len();
    let mut cursor = 0.0f32;
    for i in 0..children_len {
        let c = nodes[id].children[i];
        let cw = if nodes[c].width > 0.0 { nodes[c].width } else { w };
        let ch = if nodes[c].height > 0.0 { nodes[c].height } else { h };
        if is_col {
            compute_layout_aos(nodes, c, ox, oy + cursor, w, ch);
            cursor += ch;
        } else {
            compute_layout_aos(nodes, c, ox + cursor, oy, cw, h);
            cursor += cw;
        }
    }
}

fn main() {
    println!("=== Rust reference kernels modeled on GPUI ===");

    // 1. GPUI-style Arena (10K * 64B + reset)
    {
        let mut arena = GpuiArena::new(2 * 1024 * 1024);
        let mut samples = vec![0.0; 200];
        for _ in 0..10 {
            arena.clear();
            for _ in 0..10_000 {
                black_box(arena.alloc(|| [0u64; 8]));
            }
        }
        for s in &mut samples {
            let t0 = Instant::now();
            arena.clear();
            let mut last = ptr::null_mut();
            for _ in 0..10_000 {
                last = arena.alloc(|| [0u64; 8]);
            }
            black_box(last);
            *s = t0.elapsed().as_nanos() as f64 / 1e3;
        }
        print_stats("Rust/GPUI Arena 10K*64B+reset", &mut samples);
    }

    // Same 64-byte, 8-byte-aligned allocation without initialization.
    {
        let mut arena = GpuiArena::new(2 * 1024 * 1024);
        let mut samples = vec![0.0; 200];
        for r in 0..210 {
            let t0 = Instant::now();
            arena.clear();
            let mut last = ptr::null_mut();
            for _ in 0..10_000 {
                last = arena.alloc(std::mem::MaybeUninit::<[u64; 8]>::uninit);
            }
            black_box(last);
            if r >= 10 { samples[r - 10] = t0.elapsed().as_nanos() as f64 / 1e3; }
        }
        print_stats("Rust raw arena 10K*64B+reset", &mut samples);
    }

    // 2. Zed GPUI EntityMap create+destroy 10K * 64B (Box<dyn Any> + RwLock)
    {
        let mut map = GpuiEntityMapRef::new(10_000);
        let mut handles = Vec::with_capacity(10_000);
        let mut samples = vec![0.0; 100];
        for _ in 0..5 {
            handles.clear();
            for i in 0..10_000u64 { handles.push(map.insert([i; 8])); }
            for &(idx, gen) in &handles { map.remove(idx, gen); }
        }
        for s in &mut samples {
            let t0 = Instant::now();
            handles.clear();
            for i in 0..10_000u64 { handles.push(map.insert([i; 8])); }
            black_box(handles.last());
            for &(idx, gen) in &handles { map.remove(idx, gen); }
            *s = t0.elapsed().as_nanos() as f64 / 1e3;
        }
        print_stats("Rust/GPUI EntityMap 10K*64B Box+RwLock", &mut samples);
    }

    // 3. Rust std::str::from_utf8 (1MB)
    {
        let buf = vec![b'A'; 1024 * 1024];
        let mut samples = vec![0.0; 100];
        for _ in 0..5 { black_box(std::str::from_utf8(black_box(&buf)).is_ok()); }
        for s in &mut samples {
            let t0 = Instant::now();
            let ok = std::str::from_utf8(black_box(&buf)).is_ok();
            black_box(ok);
            *s = t0.elapsed().as_nanos() as f64 / 1e3;
        }
        print_stats("Rust std::str::from_utf8 1MB", &mut samples);
    }

    // 4. Rust 1080p RGBA8 Alpha Blend (slice loop)
    {
        let mut fb = vec![0x40404040u32; 1920 * 1080];
        let src: u32 = (140u32 << 24) | (((246 * 140 + 127) / 255) << 16) | (((130 * 140 + 127) / 255) << 8) | ((59 * 140 + 127) / 255);
        let inv_a = 255u32 - 140u32;
        let sr = src & 0xFF;
        let sg = (src >> 8) & 0xFF;
        let sb = (src >> 16) & 0xFF;
        let sa = (src >> 24) & 0xFF;
        let blend_fn = |dst: &mut [u32]| {
            for px in dst.iter_mut() {
                let d = *px;
                let dr = ((d & 0xFF) * inv_a + 127) / 255;
                let dg = (((d >> 8) & 0xFF) * inv_a + 127) / 255;
                let db = (((d >> 16) & 0xFF) * inv_a + 127) / 255;
                let da = (((d >> 24) & 0xFF) * inv_a + 127) / 255;
                let r = (sr + dr).min(255);
                let g = (sg + dg).min(255);
                let b = (sb + db).min(255);
                let a = (sa + da).min(255);
                *px = r | (g << 8) | (b << 16) | (a << 24);
            }
        };
        let mut samples = vec![0.0; 100];
        for _ in 0..5 { blend_fn(&mut fb); }
        for s in &mut samples {
            let t0 = Instant::now();
            blend_fn(&mut fb);
            black_box(fb[0]);
            *s = t0.elapsed().as_nanos() as f64 / 1e3;
        }
        print_stats("Rust Blend 1080p (scalar slice)", &mut samples);
    }

    // 5. Zed GPUI AoS Hitbox scan (100K hitboxes)
    {
        let hitboxes: Vec<Hitbox> = (0..100_000usize)
            .map(|i| Hitbox { _id: i as u64, x: (i % 1920) as f32, y: (i % 1080) as f32, w: 48.0, h: 32.0, _opaque: true })
            .collect();
        let mut mask = vec![0u8; 100_000];
        let mut samples = vec![0.0; 100];
        let px = 500.0f32;
        let py = 500.0f32;
        for _ in 0..5 {
            for (h, m) in hitboxes.iter().zip(mask.iter_mut()) {
                *m = u8::from(px >= h.x && px <= h.x + h.w && py >= h.y && py <= h.y + h.h);
            }
        }
        for s in &mut samples {
            let t0 = Instant::now();
            for (h, m) in hitboxes.iter().zip(mask.iter_mut()) {
                *m = u8::from(px >= h.x && px <= h.x + h.w && py >= h.y && py <= h.y + h.h);
            }
            black_box(mask[0]);
            *s = t0.elapsed().as_nanos() as f64 / 1e3;
        }
        print_stats("Rust/GPUI HitTest 100K (AoS Vec)", &mut samples);
    }

    // 6. Rust AoS Flexbox Layout 100K nodes (200 groups * 500 leaves)
    {
        let mut nodes = Vec::with_capacity(100_201);
        nodes.push(LayoutNode { width: 0.0, height: 0.0, flex_col: true, children: Vec::with_capacity(200), out_x: 0.0, out_y: 0.0, out_w: 0.0, out_h: 0.0 });
        for _ in 0..200 {
            let gid = nodes.len();
            nodes.push(LayoutNode { width: 0.0, height: 36.0, flex_col: false, children: Vec::with_capacity(500), out_x: 0.0, out_y: 0.0, out_w: 0.0, out_h: 0.0 });
            nodes[0].children.push(gid);
            for _ in 0..500 {
                let lid = nodes.len();
                nodes.push(LayoutNode { width: 24.0, height: 0.0, flex_col: false, children: Vec::new(), out_x: 0.0, out_y: 0.0, out_w: 0.0, out_h: 0.0 });
                nodes[gid].children.push(lid);
            }
        }
        let mut samples = vec![0.0; 100];
        for _ in 0..5 { compute_layout_aos(&mut nodes, 0, 0.0, 0.0, 1920.0, 1080.0); }
        for (r, s) in samples.iter_mut().enumerate() {
            let t0 = Instant::now();
            compute_layout_aos(&mut nodes, 0, 0.0, 0.0, 1920.0 + ((r & 1) as f32), 1080.0);
            black_box(nodes[50_000].out_x);
            *s = t0.elapsed().as_nanos() as f64 / 1e3;
        }
        print_stats("Rust AoS Layout FULL 100K nodes", &mut samples);
        let target = nodes[nodes[0].children[100]].children[250];
        for r in 0usize..105 {
            nodes[target].width = 24.0 + (r.saturating_sub(5usize) & 7) as f32;
            let t0 = Instant::now();
            compute_layout_aos(&mut nodes, 0, 0.0, 0.0, 1920.0, 1080.0);
            black_box(nodes[target].out_w);
            if r >= 5 { samples[r - 5] = t0.elapsed().as_nanos() as f64 / 1e3; }
        }
        print_stats("Rust AoS Layout INCR 1-node 100K nodes", &mut samples);
    }

    // 7. Rust Vec<f64> prefix-sum VirtualList (1M items: scroll vs height update)
    {
        let n = 1_000_000usize;
        let mut heights = vec![28.0f64; n];
        for i in 0..10_000usize { heights[i * 97] = 24.0 + ((i % 60) as f64); }
        let mut prefix = vec![0.0f64; n + 1];
        for i in 0..n { prefix[i + 1] = prefix[i] + heights[i]; }

        let mut samples = vec![0.0; 500];
        for (r, s) in samples.iter_mut().enumerate() {
            let off = ((r * 137_191) % 25_000_000) as f64;
            let t0 = Instant::now();
            let start = prefix.partition_point(|&v| v < off);
            let end = prefix.partition_point(|&v| v < off + 1080.0);
            black_box(start + end);
            *s = t0.elapsed().as_nanos() as f64 / 1e3;
        }
        print_stats("Rust Vec PrefixSum 1M scroll (binsearch)", &mut samples);

        // Dynamic height update in plain prefix array = O(N) rebuild vs GPUI-C Fenwick O(log N)
        let mut upd_samples = vec![0.0; 60];
        for (r, s) in upd_samples.iter_mut().enumerate() {
            let idx = (r * 1997) % n;
            let new_h = 32.0 + ((r & 31) as f64);
            let t0 = Instant::now();
            let delta = new_h - heights[idx];
            heights[idx] = new_h;
            for v in &mut prefix[(idx + 1)..] { *v += delta; }
            black_box(prefix[n]);
            *s = t0.elapsed().as_nanos() as f64 / 1e3;
        }
        print_stats("Rust Vec PrefixSum 1M height update O(N)", &mut upd_samples);
    }
}
