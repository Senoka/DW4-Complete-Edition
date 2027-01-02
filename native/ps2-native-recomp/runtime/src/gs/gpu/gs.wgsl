struct Params {
    v: array<vec4<u32>, 16>,
}

@group(0) @binding(0) var<storage, read_write> vram: array<atomic<u32>>;
@group(0) @binding(1) var<storage, read> tables: array<u32>;
@group(0) @binding(2) var<uniform> params: Params;
@group(0) @binding(3) var<storage, read> data: array<u32>;
@group(0) @binding(4) var<storage, read_write> clut: array<u32>;
@group(0) @binding(5) var<storage, read_write> scratch: array<u32>;
@group(0) @binding(6) var<storage, read> cache: array<u32>;
@group(0) @binding(7) var<storage, read_write> decoded: array<u32>;
// The lines that begin with "//G" belong to a second draw program (gpu.cpp, make_marking), used while the enhanced graphics are on (enhance.cpp): it
// also notes which shape record every sample with a depth was drawn from. The plain program does not have them.
//G@group(0) @binding(8) var<storage, read_write> marks: array<u32>;
//Gvar<private> mark: u32 = 0u;

override SCALE: u32 = 1u;
override TILE: u32 = 16u;
// The tile lists are kept per strip of two pixel rows (gpu.cpp PS2_GPU_STRIPS, tiles.hpp): a tile's table entry holds one list per strip, and each
// strip is drawn by a workgroup of its own (TILE x 2 threads: ROWS = 2), which walks only the strip's list. One workgroup per strip, not four strips in
// one TILE x TILE workgroup: the list's start and length must be the same for the whole workgroup, or the compiler reads every shape per thread
// (a first try that took the strip from the thread's row ran the raster program 2.8 times as long on Intel graphics, with the same pictures).
override STRIPS: bool = false;
override ROWS: u32 = 16u;  // rows of a raster workgroup: TILE, or 2 with STRIPS or SPLIT (set by gpu.cpp)
// Split tiles (gpu.cpp PS2_GPU_STRIPS=2): the lists stay per tile, as without strips, but each strip of two pixel rows of a tile is drawn by a
// workgroup of its own (TILE x 2 threads, ROWS = 2), which walks the tile's whole list. On a laptop's Intel graphics this alone gave most of what
// the lists per strip saved in the God of War fights, with no extra work for the processor.
override SPLIT: bool = false;

override EXPLICIT_FMA: bool = false;
// Mipmap levels (docs/mipmap.md). The program that reads them takes about twice as long to translate on FXC (Direct3D 12 without DXC), so
// the host builds the draw program twice: HAS_MIP = false (plain, the one every draw without mipmap words uses, built at start) and
// HAS_MIP = true (built in the background, used by the batches that carry a mipmap table). With false every use below folds away.
override HAS_MIP: bool = false;
// The texture filter of today's graphics cards in place of the console's (ps2/video.hpp, set_texture_filter): a third build of the draw program,
// used only while somebody wants it. The console takes the smaller copy of a texture (its mipmap level) by the distance alone, tuned for a picture of
// 640 x 224: at 4x the ground is as soft as it was there. With FILTER the level comes from the size a sample really has on the texture, and where the
// surface is seen at a slant, several places along the slant are read (prm 20: at most how many).
override FILTER: bool = false;

// Where a*b+c is fused into one rounding differs between shader compilers: FXC and the graphics drivers fuse their own way and
// Microsoft's DXC another, which moved a colour or a texel position by the last bit on a few pixels (docs/speed.md, section DXC).
// With EXPLICIT_FMA the sums below are written as fma() in the order the other compilers' pictures show (checked by the memory
// fingerprint of two saved frames), so DXC draws the same picture. Without it the plain expressions stay as they always were.
fn lerp1(a: f32, b: f32, t: f32) -> f32 {
    if (EXPLICIT_FMA) {
        return fma(b - a, t, a);
    }
    return a + (b - a) * t;
}

fn lerp4(a: vec4<f32>, b: vec4<f32>, t: f32) -> vec4<f32> {
    if (EXPLICIT_FMA) {
        return fma(b - a, vec4<f32>(t), a);
    }
    return a + (b - a) * t;
}

fn bary1(a: f32, b: f32, c: f32, w1: f32, w2: f32) -> f32 {
    if (EXPLICIT_FMA) {
        return fma(c - a, w2, fma(b - a, w1, a));
    }
    return a + (b - a) * w1 + (c - a) * w2;
}

fn bary4(a: vec4<f32>, b: vec4<f32>, c: vec4<f32>, w1: f32, w2: f32) -> vec4<f32> {
    if (EXPLICIT_FMA) {
        return fma(c - a, vec4<f32>(w2), fma(b - a, vec4<f32>(w1), a));
    }
    return a + (b - a) * w1 + (c - a) * w2;
}

fn weighted4(a: vec4<f32>, b: vec4<f32>, c: vec4<f32>, w0: f32, w1: f32, w2: f32) -> vec4<f32> {
    if (EXPLICIT_FMA) {
        return fma(c, vec4<f32>(w2), fma(a, vec4<f32>(w0), b * w1));
    }
    return a * w0 + b * w1 + c * w2;
}

fn weighted2(a: vec4<f32>, b: vec4<f32>, t: f32) -> vec4<f32> {
    if (EXPLICIT_FMA) {
        return fma(b, vec4<f32>(t), a * (1.0 - t));
    }
    return a * (1.0 - t) + b * t;
}

fn cross2(a: f32, b: f32, c: f32, d: f32) -> f32 {
    if (EXPLICIT_FMA) {
        return fma(a, b, -(c * d));
    }
    return a * b - c * d;
}

fn sum2(a: f32, b: f32, w1: f32, w2: f32) -> f32 {
    if (EXPLICIT_FMA) {
        return fma(b, w2, a * w1);
    }
    return a * w1 + b * w2;
}

const PSMCT32: u32 = 0x00u;
const PSMCT24: u32 = 0x01u;
const PSMCT16: u32 = 0x02u;
const PSMCT16S: u32 = 0x0Au;
const PSMT8: u32 = 0x13u;
const PSMT4: u32 = 0x14u;
const PSMT8H: u32 = 0x1Bu;
const PSMT4HL: u32 = 0x24u;
const PSMT4HH: u32 = 0x2Cu;
const PSMZ32: u32 = 0x30u;
const PSMZ24: u32 = 0x31u;
const PSMZ16: u32 = 0x32u;
const PSMZ16S: u32 = 0x3Au;

const T_OFF32: u32 = 0u;
const T_OFFZ32: u32 = 2048u;
const T_OFF16: u32 = 4096u;
const T_OFF16S: u32 = 8192u;
const T_OFFZ16: u32 = 12288u;
const T_OFFZ16S: u32 = 16384u;
const T_OFF8: u32 = 20480u;
const T_OFF4: u32 = 28672u;

const CLUT_ENTRIES: u32 = 512u;

fn prm(i: u32) -> u32 {
    return params.v[i / 4u][i % 4u];
}

struct Loc {
    word: u32,
    shift: u32,
    mask: u32,
}

fn page_addr(bp: u32, bw: u32, x: u32, y: u32, pw: u32, ph: u32) -> u32 {
    let per_row = max(1u, bw * 64u / pw);
    return bp * 256u + ((x / pw) + (y / ph) * per_row) * 8192u;
}

fn locate(psm: u32, bp: u32, bw: u32, x: u32, y: u32) -> Loc {
    var a = 0u;
    var shift = 0u;
    var mask = 0xFFFFFFFFu;
    switch psm {
        case 0x30u {
            a = page_addr(bp, bw, x, y, 64u, 32u) + tables[T_OFFZ32 + (y & 31u) * 64u + (x & 63u)];
        }
        case 0x31u {
            a = page_addr(bp, bw, x, y, 64u, 32u) + tables[T_OFFZ32 + (y & 31u) * 64u + (x & 63u)];
            mask = 0xFFFFFFu;
        }
        case 0x01u {
            a = page_addr(bp, bw, x, y, 64u, 32u) + tables[T_OFF32 + (y & 31u) * 64u + (x & 63u)];
            mask = 0xFFFFFFu;
        }
        case 0x02u {
            a = page_addr(bp, bw, x, y, 64u, 64u) + tables[T_OFF16 + (y & 63u) * 64u + (x & 63u)];
            shift = (a & 2u) * 8u;
            mask = 0xFFFFu;
        }
        case 0x0Au {
            a = page_addr(bp, bw, x, y, 64u, 64u) + tables[T_OFF16S + (y & 63u) * 64u + (x & 63u)];
            shift = (a & 2u) * 8u;
            mask = 0xFFFFu;
        }
        case 0x32u {
            a = page_addr(bp, bw, x, y, 64u, 64u) + tables[T_OFFZ16 + (y & 63u) * 64u + (x & 63u)];
            shift = (a & 2u) * 8u;
            mask = 0xFFFFu;
        }
        case 0x3Au {
            a = page_addr(bp, bw, x, y, 64u, 64u) + tables[T_OFFZ16S + (y & 63u) * 64u + (x & 63u)];
            shift = (a & 2u) * 8u;
            mask = 0xFFFFu;
        }
        case 0x13u {
            a = page_addr(bp, bw, x, y, 128u, 64u) + tables[T_OFF8 + (y & 63u) * 128u + (x & 127u)];
            shift = (a & 3u) * 8u;
            mask = 0xFFu;
        }
        case 0x14u {
            let n = tables[T_OFF4 + (y & 127u) * 128u + (x & 127u)];
            a = page_addr(bp, bw, x, y, 128u, 128u) + n / 2u;
            shift = (a & 3u) * 8u + (n & 1u) * 4u;
            mask = 0xFu;
        }
        case 0x1Bu {
            a = page_addr(bp, bw, x, y, 64u, 32u) + tables[T_OFF32 + (y & 31u) * 64u + (x & 63u)];
            shift = 24u;
            mask = 0xFFu;
        }
        case 0x24u {
            a = page_addr(bp, bw, x, y, 64u, 32u) + tables[T_OFF32 + (y & 31u) * 64u + (x & 63u)];
            shift = 24u;
            mask = 0xFu;
        }
        case 0x2Cu {
            a = page_addr(bp, bw, x, y, 64u, 32u) + tables[T_OFF32 + (y & 31u) * 64u + (x & 63u)];
            shift = 28u;
            mask = 0xFu;
        }
        default {
            a = page_addr(bp, bw, x, y, 64u, 32u) + tables[T_OFF32 + (y & 31u) * 64u + (x & 63u)];
        }
    }
    return Loc((a & 0x3FFFFFu) >> 2u, shift, mask);
}

struct Fmt {
    base: u32,
    per_row: u32,
    table: u32,
    bits: u32,
    mask: u32,
}

// The three formats of a setup (colour read by the texture, frame, depth) are worked out once per setup by the processor (fmt_words in gpu.cpp)
// and stored after the setup's 25 fields: worked out here they cost every tile pass the same long switch again.
fn fmt_at(at: u32) -> Fmt {
    return Fmt(data[at], data[at + 1u], data[at + 2u], data[at + 3u], data[at + 4u]);
}

fn addr(f: Fmt, x: u32, y: u32) -> Loc {
    let pws = f.bits & 15u;
    let phs = (f.bits >> 4u) & 15u;
    let amask = (f.bits >> 8u) & 3u;
    let nbit = (f.bits >> 10u) & 1u;
    let n = tables[f.table + ((y & ((1u << phs) - 1u)) << pws) + (x & ((1u << pws) - 1u))];
    let a = f.base + ((x >> pws) + (y >> phs) * f.per_row) * 8192u + (n >> nbit);
    return Loc((a & 0x3FFFFFu) >> 2u, (f.bits >> 11u) + (a & amask) * 8u + (n & nbit) * 4u, f.mask);
}

fn load_at(l: Loc, k: u32) -> u32 {
    return (atomicLoad(&vram[l.word * SCALE * SCALE + k]) >> l.shift) & l.mask;
}

fn read_sample(psm: u32, bp: u32, bw: u32, x: u32, y: u32, k: u32) -> u32 {
    let l = locate(psm, bp, bw, x, y);
    return (atomicLoad(&vram[l.word * SCALE * SCALE + k]) >> l.shift) & l.mask;
}

fn read_pixel(psm: u32, bp: u32, bw: u32, x: u32, y: u32) -> u32 {
    return read_sample(psm, bp, bw, x, y, 0u);
}

// Changes the bits of one pixel that is only part of a word (16-bit and 24-bit formats, 8- and 4-bit uploads) while the threads
// of its neighbours change theirs: `old` is what the pixel's bits are now (shifted down, as load_at gives them), `value` what they
// become. One atomic XOR flips exactly the bits that differ, whatever the neighbours do to their own bits in the meantime; the
// earlier atomic AND followed by an atomic OR cost two read-modify-write trips to memory (lane glow, docs/speed.md). Nothing is
// written when nothing changes.
fn store_diff(l: Loc, k: u32, old: u32, value: u32) {
    let flip = (old ^ value) & l.mask;
    if (flip != 0u) {
        atomicXor(&vram[l.word * SCALE * SCALE + k], flip << l.shift);
    }
}

fn store(l: Loc, k: u32, value: u32) {
    let w = l.word * SCALE * SCALE + k;
    if (l.mask == 0xFFFFFFFFu) {
        atomicStore(&vram[w], value);
        return;
    }
    store_diff(l, k, (atomicLoad(&vram[w]) >> l.shift) & l.mask, value);
}

fn write_sample(psm: u32, bp: u32, bw: u32, x: u32, y: u32, k: u32, value: u32) {
    store(locate(psm, bp, bw, x, y), k, value);
}

fn write_pixel(psm: u32, bp: u32, bw: u32, x: u32, y: u32, value: u32) {
    let l = locate(psm, bp, bw, x, y);
    for (var k = 0u; k < SCALE * SCALE; k = k + 1u) {
        store(l, k, value);
    }
}

fn bits_at(offset: u32, bit: u32, count: u32) -> u32 {
    let w = offset + bit / 32u;
    let s = bit % 32u;
    var v = data[w] >> s;
    if (s + count > 32u) {
        v = v | (data[w + 1u] << (32u - s));
    }
    if (count == 32u) {
        return v;
    }
    return v & ((1u << count) - 1u);
}

fn cache_bits_at(offset: u32, bit: u32, count: u32) -> u32 {
    let w = offset + bit / 32u;
    let s = bit % 32u;
    var v = cache[w] >> s;
    if (s + count > 32u) {
        v = v | (cache[w + 1u] << (32u - s));
    }
    if (count == 32u) {
        return v;
    }
    return v & ((1u << count) - 1u);
}


// One upload command: records of 12 words (prm(0) where, prm(1) how many), one thread per pixel in the order the pixels arrive. With prm(3) = 1
// (gpu.cpp emit_pre, PS2_GPU_UPLOAD_BLOCKS) the records have 16 words and each workgroup takes an 8 x 8 square of a record's rectangle instead:
// word 11 is the record's first square, 12 and 13 the column and row of its top-left square, 14 the squares per row. The same pixel gets the same
// value through the same write as before; only which thread does it changes. The squares make the threads that run side by side write
// neighbouring places of graphics memory (a 32-bit texture's 8 x 8 block is 256 bytes in a row), and the search for the record and the
// division of a pixel's number by the row width are done once per square instead of once per pixel.
@compute @workgroup_size(64)
fn upload(@builtin(global_invocation_id) gid: vec3<u32>, @builtin(workgroup_id) wid: vec3<u32>, @builtin(local_invocation_index) lid: u32) {
    let records = prm(0u);
    var r = 0u;
    var k = 0u;
    var x = 0u;
    var y = 0u;
    if (prm(3u) == 1u) {
        let g = wid.x + wid.y * 1024u;
        if (g >= prm(2u)) {
            return;
        }
        var lo = 0u;
        var hi = prm(1u);
        while (hi - lo > 1u) {
            let mid = (lo + hi) / 2u;
            if (data[records + mid * 16u + 11u] <= g) {
                lo = mid;
            } else {
                hi = mid;
            }
        }
        r = records + lo * 16u;
        let b = g - data[r + 11u];
        let across = data[r + 14u];
        let row = b / across;
        let ux = (data[r + 12u] + b - row * across) * 8u + (lid & 7u);
        let uy = (data[r + 13u] + row) * 8u + (lid >> 3u);
        let rrw = data[r + 5u];
        let dx = ux - data[r + 3u];
        let dy = uy - data[r + 4u];
        k = dy * rrw + dx - data[r + 6u];
        if (dx >= rrw || dy > 0x7FFu || k >= data[r + 7u]) {
            return;
        }
        x = ux & 0x7FFu;
        y = uy & 0x7FFu;
    } else {
    let i = gid.x + gid.y * 64u * 1024u;
    if (i >= prm(2u)) {
        return;
    }
    var lo = 0u;
    var hi = prm(1u);
    while (hi - lo > 1u) {
        let mid = (lo + hi) / 2u;
        if (data[records + mid * 12u + 11u] <= i) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    r = records + lo * 12u;
    k = i - data[r + 11u];
    let rrw = data[r + 5u];
    let p = data[r + 6u] + k;
    x = (data[r + 3u] + p % rrw) & 0x7FFu;
    y = (data[r + 4u] + p / rrw) & 0x7FFu;
    }
    let bpp = data[r + 10u] & 0xFFu;
    var v = 0u;
    if ((data[r + 10u] & 0x80000000u) != 0u) {
        v = cache_bits_at(data[r + 8u], data[r + 9u] + k * bpp, bpp);
    } else {
        v = bits_at(data[r + 8u], data[r + 9u] + k * bpp, bpp);
    }
    let psm = data[r + 2u];
    // A depth buffer that is put back as it was read (Digital Devil Saga reads its depth and writes it back in every frame)
    // keeps its finer samples: a read gives the first sample of each pixel, and a write of that same value would otherwise
    // replace the finer depth of a scaled picture with one value per pixel, and the shapes drawn against it afterwards (lights
    // a hair in front of a slanted ceiling) would fail in stripes. A changed value is written to every sample as before.
    if (SCALE > 1u && (psm == 0x30u || psm == 0x31u || psm == 0x32u || psm == 0x3Au)) {
        let l = locate(psm, data[r], data[r + 1u], x, y);
        if (((atomicLoad(&vram[l.word * SCALE * SCALE]) >> l.shift) & l.mask) == (v & l.mask)) {
            return;
        }
    }
    write_pixel(psm, data[r], data[r + 1u], x, y, v);
}

@compute @workgroup_size(64)
fn copy_read(@builtin(global_invocation_id) gid: vec3<u32>) {
    let i = gid.x + gid.y * 64u * 1024u;
    let w = prm(5u);
    let n = SCALE * SCALE;
    if (i >= w * prm(6u) * n) {
        return;
    }
    let pixel = i / n;
    let x = (prm(3u) + pixel % w) & 0x7FFu;
    let y = (prm(4u) + pixel / w) & 0x7FFu;
    // TRXREG allows up to 4095 x 4095 pixels, more than the copy area of `scratch` holds: such a copy keeps what fits (an explicit
    // bound, so the draw program needs no run-time checks from wgpu, gpu.cpp PS2_GPU_TRUSTED)
    if (i >= arrayLength(&scratch)) {
        return;
    }
    scratch[i] = read_sample(prm(2u), prm(0u), prm(1u), x, y, i % n);
}

@compute @workgroup_size(64)
fn copy_write(@builtin(global_invocation_id) gid: vec3<u32>) {
    let i = gid.x + gid.y * 64u * 1024u;
    let w = prm(5u);
    let h = prm(6u);
    let n = SCALE * SCALE;
    if (i >= w * h * n) {
        return;
    }
    let k = i % n;
    let x = (i / n) % w;
    let y = (i / n) / w;
    // TRXPOS.DIR (prm(7)) only sets the GS scan order for overlapping local-to-local transfers,
    // never mirroring or flipping coordinates; copy_read already snapshots the source into scratch.
    let src_at = (y * w + x) * n + k;
    if (src_at >= arrayLength(&scratch)) {
        return;
    }
    write_sample(prm(2u), prm(0u), prm(1u), (prm(3u) + x) & 0x7FFu, (prm(4u) + y) & 0x7FFu, k, scratch[src_at]);
}

// The colour palette load `k` of record `r` reads from graphics memory.
fn clut_read(r: u32, k: u32) -> u32 {
    let cbp = data[r + 2u];
    let cpsm = data[r + 3u];
    if (data[r + 4u] != 0u) {
        return read_pixel(cpsm, cbp, data[r + 7u], data[r + 8u] * 16u + k, data[r + 9u]);
    }
    var x = k & 7u;
    var y = k >> 3u;
    if (data[r + 6u] != 0u) {
        let j = (k & ~0x18u) | ((k & 0x08u) << 1u) | ((k & 0x10u) >> 1u);
        x = j & 15u;
        y = j >> 4u;
    }
    return read_pixel(cpsm, cbp, 1u, x, y);
}

// Which of its own entries a palette load with the slot entries `d` writes into slot entry j: 0 .. d >> 16 - 1, else d >> 16 or more. `d` is
// record word 10 (gpu.cpp, load_clut): the first slot entry it writes in the low half (CSA * 16 with CSM2, CSA's 16 of the low 256 with CSM1,
// 0 for 8-bit indices with CSM1) and how many it writes in the high half (16 for 4-bit indices, 256 for 8-bit); the entries wrap at 512.
fn clut_entry(d: u32, j: u32) -> u32 {
    return (j - (d & 0xFFFFu)) & 511u;
}

const CLUT_CHUNK: u32 = 16u;
const CLUT_NONE: u32 = 0xFFFFFFFFu;

// The palette loads of one command, records prm(0) on, prm(1) of them. Load n fills slot data[r + 1] with the slot before it (data[r]) and
// then its own 16 or 256 entries; the loads of a command use consecutive slots, each the one before's destination (gpu.cpp, load_clut), and
// no slot twice. One after another in one workgroup with a barrier between them, a command of a few hundred loads kept one part of the chip
// busy for most of a millisecond. Now every thread keeps two of the 512 entries in hand and writes them into each load's slot itself, so no
// load waits for the slot before it to land in memory, and the loads are cut into chunks of CLUT_CHUNK, one chunk per workgroup: a chunk's
// entries start from what the last earlier load that writes each entry read (looked for four loads at a time), else from the slot before the
// first load, which is what they held one by one. Graphics memory does not change during the command, so every read gives what it gave then.
@compute @workgroup_size(256)
fn load_clut(@builtin(local_invocation_index) k: u32, @builtin(workgroup_id) wid: vec3<u32>, @builtin(num_workgroups) groups: vec3<u32>) {
    let first = prm(0u);
    let count = prm(1u);
    let before = data[first] * CLUT_ENTRIES;
    let j0 = k;
    let j1 = k + 256u;
    for (var c = wid.x * CLUT_CHUNK; c < count; c = c + groups.x * CLUT_CHUNK) {
        var m0 = CLUT_NONE;
        var m1 = CLUT_NONE;
        var e0 = 0u;
        var e1 = 0u;
        var m = c;
        while (m > 0u && (m0 == CLUT_NONE || m1 == CLUT_NONE)) {
            var d = vec4<u32>(0u);  // 0: writes no entry
            d.x = data[first + (m - 1u) * 12u + 10u];
            if (m > 1u) {
                d.y = data[first + (m - 2u) * 12u + 10u];
            }
            if (m > 2u) {
                d.z = data[first + (m - 3u) * 12u + 10u];
            }
            if (m > 3u) {
                d.w = data[first + (m - 4u) * 12u + 10u];
            }
            for (var i = 0u; i < 4u; i = i + 1u) {
                let di = d[i];
                let a = clut_entry(di, j0);
                let b = clut_entry(di, j1);
                if (m0 == CLUT_NONE && a < (di >> 16u)) {
                    m0 = m - 1u - i;
                    e0 = a;
                }
                if (m1 == CLUT_NONE && b < (di >> 16u)) {
                    m1 = m - 1u - i;
                    e1 = b;
                }
            }
            m = m - min(m, 4u);
        }
        var v0 = 0u;
        var v1 = 0u;
        if (m0 != CLUT_NONE) {
            v0 = clut_read(first + m0 * 12u, e0);
        } else {
            v0 = clut[before + j0];
        }
        if (m1 != CLUT_NONE) {
            v1 = clut_read(first + m1 * 12u, e1);
        } else {
            v1 = clut[before + j1];
        }
        let end = min(c + CLUT_CHUNK, count);
        for (var n = c; n < end; n = n + 1u) {
            let r = first + n * 12u;
            let d = data[r + 10u];
            let a = clut_entry(d, j0);
            let b = clut_entry(d, j1);
            if (a < (d >> 16u)) {
                v0 = clut_read(r, a);
            }
            if (b < (d >> 16u)) {
                v1 = clut_read(r, b);
            }
            let dst = data[r + 1u] * CLUT_ENTRIES;
            clut[dst + j0] = v0;
            clut[dst + j1] = v1;
        }
    }
}

@compute @workgroup_size(8, 8)
fn display(@builtin(global_invocation_id) gid: vec3<u32>) {
    let w = prm(5u) * SCALE;
    let h = prm(6u) * SCALE;
    if (gid.x >= w || gid.y >= h) {
        return;
    }
    let psm = prm(2u);
    var sy = gid.y;
    if (prm(7u) != 0u) {
        sy = gid.y / 2u;
    }
    var c = read_sample(psm, prm(0u), prm(1u), prm(3u) + gid.x / SCALE, prm(4u) + sy / SCALE, (sy % SCALE) * SCALE + gid.x % SCALE);
    if (psm == PSMCT16 || psm == PSMCT16S) {
        c = ((c & 0x1Fu) << 3u) | ((c & 0x3E0u) << 6u) | ((c & 0x7C00u) << 9u);
    }
    c = c | 0xFF000000u;
    // The second read circuit (prm 9..18): its rectangle goes over the picture of the main one (PMODE ALP is 0xFF, all of it shows).
    if (prm(9u) != 0u) {
        let lx = i32(gid.x) - bitcast<i32>(prm(15u)) * i32(SCALE);
        let ly = i32(gid.y) - bitcast<i32>(prm(16u)) * i32(SCALE);
        if (lx >= 0 && ly >= 0 && u32(lx) < prm(17u) * SCALE && u32(ly) < prm(18u) * SCALE) {
            var oy = u32(ly);
            if (prm(7u) != 0u) {
                oy = oy / 2u;
            }
            let opsm = prm(12u);
            var o = read_sample(opsm, prm(10u), prm(11u), prm(13u) + u32(lx) / SCALE, prm(14u) + oy / SCALE, (oy % SCALE) * SCALE + u32(lx) % SCALE);
            if (opsm == PSMCT16 || opsm == PSMCT16S) {
                o = ((o & 0x1Fu) << 3u) | ((o & 0x3E0u) << 6u) | ((o & 0x7C00u) << 9u);
            }
            c = o | 0xFF000000u;
        }
    }
    // DISPLAY allows pictures up to 2048 x 2048, more than a field's area of `scratch` holds: never write past its end
    let at = prm(8u) + gid.y * w + gid.x;
    if (at < arrayLength(&scratch)) {
        scratch[at] = c;
    }
}

struct Setup {
    flags: u32,
    fbp: u32,
    fbw: u32,
    fpsm: u32,
    fbmsk: u32,
    zbp: u32,
    zpsm: u32,
    modes: u32,
    aref: u32,
    fix: u32,
    scax0: i32,
    scax1: i32,
    scay0: i32,
    scay1: i32,
    tbp: u32,
    tbw: u32,
    tpsm: u32,
    tw: u32,
    th: u32,
    cpsm: u32,
    csa: u32,
    minu: u32,
    maxu: u32,
    minv: u32,
    maxv: u32,
    ta0: u32,
    ta1: u32,
    fogcol: u32,
    clut: u32,
    zmax: u32,
    dec: u32,
    tf: Fmt,
    ff: Fmt,
    zf: Fmt,
    // Mipmapping (make_mip in gpu.cpp, docs/mipmap.md): 0 when the texture is sampled as before, else TEX1's fields; `mip_at` is where the
    // setup's table entry starts (word 0 is `mip`, words 1 to 6 the base pointer and buffer width of levels 1 to 6).
    mip: u32,
    mip_at: u32,
}

const F_IIP: u32 = 1u;
const F_TME: u32 = 2u;
const F_FGE: u32 = 4u;
const F_ABE: u32 = 8u;
const F_FST: u32 = 16u;
const F_ZMSK: u32 = 32u;
const F_ATE: u32 = 64u;
const F_DATE: u32 = 128u;
const F_DATM: u32 = 256u;
const F_ZTE: u32 = 512u;
const F_PABE: u32 = 1024u;
const F_COLCLAMP: u32 = 2048u;
const F_FBA: u32 = 4096u;
const F_TCC: u32 = 8192u;
const F_BILINEAR: u32 = 16384u;
const F_AEM: u32 = 32768u;

fn load_setup(at: u32) -> Setup {
    var s: Setup;
    s.flags = data[at];
    s.fbp = data[at + 1u];
    s.fbw = data[at + 2u];
    s.fpsm = data[at + 3u];
    s.fbmsk = data[at + 4u];
    s.zbp = data[at + 5u];
    s.zpsm = data[at + 6u];
    s.modes = data[at + 7u];
    s.aref = data[at + 8u];
    s.fix = data[at + 9u];
    s.scax0 = i32(data[at + 10u] & 0xFFFFu);
    s.scax1 = i32(data[at + 10u] >> 16u);
    s.scay0 = i32(data[at + 11u] & 0xFFFFu);
    s.scay1 = i32(data[at + 11u] >> 16u);
    s.tbp = data[at + 12u];
    s.tbw = data[at + 13u];
    s.tpsm = data[at + 14u];
    s.tw = data[at + 15u] & 0xFFu;
    s.th = data[at + 15u] >> 8u;
    s.cpsm = data[at + 16u];
    s.csa = data[at + 17u];
    s.minu = data[at + 18u] & 0xFFFFu;
    s.maxu = data[at + 18u] >> 16u;
    s.minv = data[at + 19u] & 0xFFFFu;
    s.maxv = data[at + 19u] >> 16u;
    s.ta0 = data[at + 20u] & 0xFFu;
    s.ta1 = (data[at + 20u] >> 8u) & 0xFFu;
    s.fogcol = data[at + 21u];
    s.clut = data[at + 22u];
    s.zmax = data[at + 23u];
    s.dec = data[at + 24u];
    s.tf = fmt_at(at + 25u);
    s.ff = fmt_at(at + 30u);
    s.zf = fmt_at(at + 35u);
    s.mip = 0u;
    s.mip_at = 0u;
    return s;
}

fn has(s: Setup, f: u32) -> bool {
    return (s.flags & f) != 0u;
}

fn mode(s: Setup, shift: u32, bits: u32) -> u32 {
    return (s.modes >> shift) & ((1u << bits) - 1u);
}

fn clamp255(v: i32) -> i32 {
    return clamp(v, 0, 255);
}

fn expand16(c: u32, s: Setup) -> u32 {
    let r = (c & 0x1Fu) << 3u;
    let g = ((c >> 5u) & 0x1Fu) << 3u;
    let b = ((c >> 10u) & 0x1Fu) << 3u;
    var a = s.ta0;
    if ((c & 0x8000u) != 0u) {
        a = s.ta1;
    } else if (has(s, F_AEM) && (c & 0x7FFFu) == 0u) {
        a = 0u;
    }
    return r | (g << 8u) | (b << 16u) | (a << 24u);
}

fn wrap_coord(v: i32, size: i32, m: u32, mn: u32, mx: u32) -> i32 {
    switch m {
        case 0u {
            return v & (size - 1);
        }
        case 1u {
            return clamp(v, 0, size - 1);
        }
        case 2u {
            return clamp(v, i32(mn), i32(mx));
        }
        default {
            return i32((u32(v) & mn) | mx);
        }
    }
}

fn texel_x(s: Setup, xi: i32) -> u32 {
    return u32(wrap_coord(xi, 1 << s.tw, mode(s, 24u, 2u), s.minu, s.maxu));
}

fn texel_y(s: Setup, yi: i32) -> u32 {
    return u32(wrap_coord(yi, 1 << s.th, mode(s, 26u, 2u), s.minv, s.maxv));
}

var<private> snapshot_lo: u32 = 0u;
var<private> snapshot_hi: u32 = 0u;
// The copy keeps `snapshot_run` words of every `snapshot_stride` (whole pages of a rectangle of the frame); between the runs it holds old data, never read.
var<private> snapshot_stride: u32 = 1u;
var<private> snapshot_run: u32 = 1u;
// A sprite that copies a rendered picture (a colour or depth format) at almost 1:1 but not exactly, with a slight zoom or a
// fractional offset, reads it on the inner-resolution grid (rt_copy, set per pixel in shade_at): texel X / SCALE and sub-sample
// X % SCALE on each axis. Read on the console's grid with the output pixel's own sub-sample, such a copy lands up to one console
// pixel off at SCALE > 1, and the picture blended over the frame draws a blocky fringe around everything with contrast. Digital
// Devil Saga blends the last frame, 0.2 % larger and half a pixel off, over each new one (an afterimage glow); exact 1:1 copies
// are unchanged.
var<private> rt_copy: bool = false;
// How s, t and q of a triangle change from one sample to the next, to the right and down, and whether they are known (FILTER)
var<private> slope_x: vec3<f32> = vec3<f32>(0.0);
var<private> slope_y: vec3<f32> = vec3<f32>(0.0);
var<private> slopes: bool = false;
// 1 / snapshot_stride, so that in_snapshot finds the place in a run without an integer division (the chip has none: it costs a long sequence)
var<private> snapshot_inv: f32 = 1.0;

// Whether graphics memory word `word` is in the batch's snapshot: inside its range and within one of its runs. The remainder by the stride
// comes from a float quotient that is at most one off for these numbers (word counts below 2^24), then put right: exactly what % gives.
fn in_snapshot(word: u32) -> bool {
    if (word < snapshot_lo || word >= snapshot_hi) {
        return false;
    }
    if (snapshot_run >= snapshot_stride) {
        return true;
    }
    let d = word - snapshot_lo;
    var r = i32(d) - i32(u32(f32(d) * snapshot_inv) * snapshot_stride);
    if (r < 0) {
        r = r + i32(snapshot_stride);
    }
    if (r >= i32(snapshot_stride)) {
        r = r - i32(snapshot_stride);
    }
    return u32(r) < snapshot_run;
}

fn load_texel(l: Loc, k: u32) -> u32 {
    if (in_snapshot(l.word)) {
        return (scratch[(l.word - snapshot_lo) * SCALE * SCALE + k] >> l.shift) & l.mask;
    }
    return load_at(l, k);
}

fn fetch_sub(s: Setup, xs: i32, ys: i32) -> u32 {
    let n = i32(SCALE);
    let tx = select(xs / n, (xs - n + 1) / n, xs < 0);
    let ty = select(ys / n, (ys - n + 1) / n, ys < 0);
    return fetch(s, tx, ty, u32(ys - ty * n) * SCALE + u32(xs - tx * n));
}

fn unpack4(c: u32) -> vec4<f32> {
    return vec4<f32>(vec4<u32>(c & 0xFFu, (c >> 8u) & 0xFFu, (c >> 16u) & 0xFFu, c >> 24u));
}

// The console's bilinear filter spreads over one console texel each way (a tent of half-width 1); on the inner grid that tent is
// exactly the sum of inner-grid bilinear reads at offsets m = -(SCALE-1)..SCALE-1 inner texels, weighted (SCALE - |m|) per axis
// (the tent is linear between multiples of 1/SCALE). So the copy keeps the inner resolution and the blur the game asked for: a
// narrower blur showed the previous frame's fine stripes crisp next to the current ones (flickering lines on striped lights).
// Those (2 SCALE - 1)^2 bilinear reads of four samples each only touch 2 SCALE by 2 SCALE samples, which lie in at most 3 by 3 console
// texels, and each sample's weight is a column's times a row's. So every texel is found once and every sample read once: at 4x 64 reads and 9
// addresses instead of 196 of both (a full-screen copy, Dynasty Warriors 4's soft focus, took 3.5 ms a picture on a fast card).
// The weight of sample j of the 2 SCALE, 0 to 2 SCALE - 1: up to the middle it rises, 1 - f, 2 - f ..., then it falls, ... 1 + f, f.
fn tent(j: i32, f: f32) -> f32 {
    return select(f32(2 * i32(SCALE) - 1 - j) + f, f32(j + 1) - f, j < i32(SCALE));
}

// The same copy from a picture already brought down to the console's own pixels (gpu.cpp, means_batch; each the mean of its SCALE by SCALE samples):
// the console's own filter between four of them. 4 reads instead of 64, and no fine stripes either, they went into the means.
var<private> mean_lo: u32 = 0u;
var<private> mean_hi: u32 = 0u;
var<private> mean_at: u32 = 0u;

fn mean_word(s: Setup, x: i32, y: i32) -> u32 {
    return addr(s.tf, texel_x(s, x), texel_y(s, y)).word - mean_lo;  // outside the means it is not below their number
}

fn sample_scaled(s: Setup, uin: f32, vin: f32) -> u32 {
    if (mean_hi > mean_lo && s.tpsm <= PSMCT24 && has(s, F_BILINEAR)) {
        let x = i32(floor(uin - 0.5));
        let y = i32(floor(vin - 0.5));
        let a = mean_word(s, x, y);
        let b = mean_word(s, x + 1, y);
        let c = mean_word(s, x, y + 1);
        let d = mean_word(s, x + 1, y + 1);
        if (max(max(a, b), max(c, d)) < mean_hi - mean_lo) {
            let bits = select(0xFFFFFFFFu, 0x00FFFFFFu, s.tpsm == PSMCT24);
            return blend4(convert(s, scratch[mean_at + a] & bits), convert(s, scratch[mean_at + b] & bits), convert(s, scratch[mean_at + c] & bits),
                          convert(s, scratch[mean_at + d] & bits), uin - 0.5 - f32(x), vin - 0.5 - f32(y));
        }
    }
    let nf = f32(SCALE);
    if (!has(s, F_BILINEAR)) {
        return fetch_sub(s, i32(floor(uin * nf)), i32(floor(vin * nf)));
    }
    let u = uin * nf - 0.5;
    let v = vin * nf - 0.5;
    let n = i32(SCALE);
    let x0 = i32(floor(u));
    let y0 = i32(floor(v));
    let fx = u - f32(x0);
    let fy = v - f32(y0);
    let bx = x0 + 1 - n;  // the first sample of the 2 SCALE each way
    let by = y0 + 1 - n;
    let tx = select(bx / n, (bx - n + 1) / n, bx < 0);  // and the console texel it is in
    let ty = select(by / n, (by - n + 1) / n, by < 0);
    var acc = vec4<f32>(0.0);
    for (var row = 0; row < 3; row = row + 1) {
        let top = (ty + row) * n - by;
        if (top >= 2 * n) {
            break;
        }
        let y = texel_y(s, ty + row);
        for (var column = 0; column < 3; column = column + 1) {
            let left = (tx + column) * n - bx;
            if (left >= 2 * n) {
                break;
            }
            let l = addr(s.tf, texel_x(s, tx + column), y);
            let copied = in_snapshot(l.word);
            let base = select(l.word, l.word - snapshot_lo, copied) * SCALE * SCALE;
            for (var r = max(0, -top); r < min(n, 2 * n - top); r = r + 1) {
                var part = vec4<f32>(0.0);
                for (var c = max(0, -left); c < min(n, 2 * n - left); c = c + 1) {
                    var raw = 0u;
                    if (copied) {
                        raw = scratch[base + u32(r * n + c)];
                    } else {
                        raw = atomicLoad(&vram[base + u32(r * n + c)]);
                    }
                    part = part + tent(left + c, fx) * unpack4(convert(s, (raw >> l.shift) & l.mask));
                }
                acc = acc + tent(top + r, fy) * part;
            }
        }
    }
    let o = vec4<u32>(clamp(acc / f32(n * n * n * n) + vec4<f32>(0.5), vec4<f32>(0.0), vec4<f32>(255.0)));
    return o.x | (o.y << 8u) | (o.z << 16u) | (o.w << 24u);
}

fn texel_x_hd(s: Setup, xi: i32, hd_shift: u32) -> u32 {
    return u32(wrap_coord(xi, 1 << (s.tw + hd_shift), mode(s, 24u, 2u), s.minu << hd_shift, ((s.maxu + 1u) << hd_shift) - 1u));
}

fn texel_y_hd(s: Setup, yi: i32, hd_shift: u32) -> u32 {
    return u32(wrap_coord(yi, 1 << (s.th + hd_shift), mode(s, 26u, 2u), s.minv << hd_shift, ((s.maxv + 1u) << hd_shift) - 1u));
}

fn fetch(s: Setup, xi: i32, yi: i32, k: u32) -> u32 {
    return fetch_at(s, texel_x(s, xi), texel_y(s, yi), k);
}

fn fetch_at(s: Setup, x: u32, y: u32, k: u32) -> u32 {
    if (s.dec != 0xFFFFFFFFu) {
        // plan_decodes (gpu.cpp) gives a decoded texture only to a setup whose clamp or repeat region lies inside it, so x and y stay inside the
        // texture; the bound keeps the index inside the buffer in any case (in place of wgpu's run-time check, PS2_GPU_TRUSTED)
        let hd_shift = (s.dec >> 28u) & 7u;
        let dec_base = s.dec & 0x0FFFFFFFu;
        return decoded[min(dec_base + (y << (s.tw + hd_shift)) + x, arrayLength(&decoded) - 1u)];
    }
    return convert(s, load_texel(addr(s.tf, x, y), k));
}

fn convert(s: Setup, raw: u32) -> u32 {
    switch s.tpsm {
        case 0x00u, 0x30u {
            return raw;
        }
        case 0x01u, 0x31u {
            var a = s.ta0;
            if (has(s, F_AEM) && (raw & 0xFFFFFFu) == 0u) {
                a = 0u;
            }
            return (raw & 0xFFFFFFu) | (a << 24u);
        }
        case 0x02u, 0x0Au, 0x32u, 0x3Au {
            return expand16(raw, s);
        }
        case 0x13u, 0x1Bu {
            let e = clut[s.clut * CLUT_ENTRIES + (raw & 255u)];
            if (s.cpsm == PSMCT32 || s.cpsm == PSMCT24) {
                return e;
            }
            return expand16(e, s);
        }
        case 0x14u, 0x24u, 0x2Cu {
            let e = clut[s.clut * CLUT_ENTRIES + (((s.csa & 15u) * 16u + (raw & 15u)) & 511u)];
            if (s.cpsm == PSMCT32 || s.cpsm == PSMCT24) {
                return e;
            }
            return expand16(e, s);
        }
        default {
            return raw;
        }
    }
}

fn spread_x(x: u32) -> u32 {
    return (x & 1u) | ((x & 6u) << 1u) | ((x & 8u) << 3u) | ((x & 16u) << 4u) | ((x & 32u) << 5u);
}

fn spread_y(y: u32) -> u32 {
    return ((y & 1u) << 1u) | ((y & 6u) << 3u) | ((y & 8u) << 4u) | ((y & 16u) << 5u);
}

fn tap32(s: Setup, page: u32, n: u32, k: u32) -> u32 {
    let word = ((page + (n << 2u)) & 0x3FFFFFu) >> 2u;
    var raw = 0u;
    if (in_snapshot(word)) {
        raw = scratch[(word - snapshot_lo) * SCALE * SCALE + k];
    } else {
        raw = atomicLoad(&vram[word * SCALE * SCALE + k]);
    }
    return convert(s, raw & s.tf.mask);
}

// The 2D art of a game (text, icons, menus) is mostly sprites that map one texel to one pixel at the PS2's resolution. Upscaled,
// bilinear filtering spreads every texel edge over SCALE pixels and the text looks soft. With SHARP set (PS2_SHARP_2D), such a
// sprite narrows the blend between two texels to the middle of the step: 1 to two upscaled pixels, 2 to one. Inside a texel the
// colour is the texel's own and the edges stay smooth. A sprite that copies an upscaled picture one to one gets closer to the
// picture's own samples too (plain bilinear blends each with the same sample of the neighbouring pixel).
override SHARP: u32 = 0u;
// A 2D piece drawn as two triangles reads its texture only within the native pixels it covers when upscaled, as a sprite does (shade_at;
// PS2_SCALE_EDGES=0 turns it off)
override EDGE_CLAMP: bool = true;
var<private> sharp_sprite: bool = false;
var<private> upscaled_source: bool = false;

fn sharpen(f: f32) -> f32 {
    return clamp((f - 0.5) * f32(SCALE) * 0.5 * f32(SHARP) + 0.5, 0.0, 1.0);
}

// One sample of an upscaled texture by its position in samples (SCALE per texel each way): the texel, then the sample in it.
fn tap_upscaled(s: Setup, hx: i32, hy: i32) -> u32 {
    let n = i32(SCALE);
    let tx = select(hx / n, (hx - n + 1) / n, hx < 0);
    let ty = select(hy / n, (hy - n + 1) / n, hy < 0);
    return fetch(s, tx, ty, u32(hy - ty * n) * SCALE + u32(hx - tx * n));
}

// Bilinear filtering of a texture the GS drew at the upscaled size (upscaled_source): between its own samples. Filtering between whole
// texels, each read at the sample the target pixel has, put the native pixel grid into copies that are not one to one (Urban
// Reign's knockout trail, a slightly zoomed copy of the last picture laid over the next, showed a mesh of dots and lines).
fn sample_upscaled(s: Setup, uin: f32, vin: f32) -> u32 {
    let u = uin * f32(SCALE) - 0.5;
    let v = vin * f32(SCALE) - 0.5;
    let x0 = i32(floor(u));
    let y0 = i32(floor(v));
    return blend4(tap_upscaled(s, x0, y0), tap_upscaled(s, x0 + 1, y0), tap_upscaled(s, x0, y0 + 1), tap_upscaled(s, x0 + 1, y0 + 1), u - f32(x0), v - f32(y0));
}

fn sample(s: Setup, uin: f32, vin: f32, k: u32) -> u32 {
    if (rt_copy) {
        return sample_scaled(s, uin, vin);
    }
    if (s.dec != 0xFFFFFFFFu) {
        let hd_shift = (s.dec >> 28u) & 7u;
        if (hd_shift > 0u) {
            let scale_f = f32(1u << hd_shift);
            let uhd = uin * scale_f;
            let vhd = vin * scale_f;
            if (!has(s, F_BILINEAR)) {
                return fetch_at(s, texel_x_hd(s, i32(floor(uhd)), hd_shift), texel_y_hd(s, i32(floor(vhd)), hd_shift), k);
            }
            let u = uhd - 0.5;
            let v = vhd - 0.5;
            let x0 = i32(floor(u));
            let y0 = i32(floor(v));
            let xa = texel_x_hd(s, x0, hd_shift);
            let xb = texel_x_hd(s, x0 + 1, hd_shift);
            let ya = texel_y_hd(s, y0, hd_shift);
            let yb = texel_y_hd(s, y0 + 1, hd_shift);
            return blend4(fetch_at(s, xa, ya, k), fetch_at(s, xb, ya, k), fetch_at(s, xa, yb, k), fetch_at(s, xb, yb, k), u - f32(x0), v - f32(y0));
        }
    }
    if (!has(s, F_BILINEAR)) {
        return fetch(s, i32(floor(uin)), i32(floor(vin)), k);
    }
    if (SCALE > 1u && upscaled_source) {
        return sample_upscaled(s, uin, vin);
    }
    let u = uin - 0.5;
    let v = vin - 0.5;
    let x0 = i32(floor(u));
    let y0 = i32(floor(v));
    var fx = u - f32(x0);
    var fy = v - f32(y0);
    if (sharp_sprite) {
        fx = sharpen(fx);
        fy = sharpen(fy);
    }
    let xa = texel_x(s, x0);
    let xb = texel_x(s, x0 + 1);
    let ya = texel_y(s, y0);
    let yb = texel_y(s, y0 + 1);
    if (flat_piece && by_alpha(s)) {
        return pack4x8unorm(blend_seen(unpack4x8unorm(fetch_at(s, xa, ya, k)), unpack4x8unorm(fetch_at(s, xb, ya, k)), unpack4x8unorm(fetch_at(s, xa, yb, k)), unpack4x8unorm(fetch_at(s, xb, yb, k)), fx, fy));
    }
    if (s.dec == 0xFFFFFFFFu && s.tpsm <= 1u) {
        // 32-bit colour: the page position and the position inside the page are separate sums of the x and the y part
        let pxa = (xa >> 6u) * 8192u + s.tf.base;
        let pxb = (xb >> 6u) * 8192u + s.tf.base;
        let pya = (ya >> 5u) * s.tf.per_row * 8192u;
        let pyb = (yb >> 5u) * s.tf.per_row * 8192u;
        let nxa = spread_x(xa);
        let nxb = spread_x(xb);
        let nya = spread_y(ya);
        let nyb = spread_y(yb);
        return blend4(tap32(s, pxa + pya, nxa | nya, k), tap32(s, pxb + pya, nxb | nya, k), tap32(s, pxa + pyb, nxa | nyb, k), tap32(s, pxb + pyb, nxb | nyb, k), fx, fy);
    }
    return blend4(fetch_at(s, xa, ya, k), fetch_at(s, xb, ya, k), fetch_at(s, xa, yb, k), fetch_at(s, xb, yb, k), fx, fy);
}

// Mip level n of the texture as a setup of its own (raster.cpp, level_setup): its base pointer and buffer width from the table, its size
// (TW and TH shifted by the level, at least one texel), the region of the clamp modes 2 and 3 shifted the same way, never the decoded copy.
fn level_setup(s: Setup, n: u32) -> Setup {
    var l = s;
    let w = data[s.mip_at + n];
    let bp = w & 0x3FFFu;
    let bw = (w >> 14u) & 0x3Fu;
    l.tbp = bp;
    l.tbw = bw;
    l.tf.base = bp * 256u;
    l.tf.per_row = max(1u, (bw * 64u) >> (s.tf.bits & 15u));
    l.tw = select(0u, s.tw - n, s.tw > n);
    l.th = select(0u, s.th - n, s.th > n);
    l.minu = s.minu >> n;
    l.maxu = s.maxu >> n;
    l.minv = s.minv >> n;
    l.maxv = s.maxv >> n;
    l.dec = 0xFFFFFFFFu;
    return l;
}

fn blend_levels(a: u32, b: u32, f: f32) -> u32 {
    let x = vec4<f32>(vec4<u32>(a & 0xFFu, (a >> 8u) & 0xFFu, (a >> 16u) & 0xFFu, a >> 24u));
    let y = vec4<f32>(vec4<u32>(b & 0xFFu, (b >> 8u) & 0xFFu, (b >> 16u) & 0xFFu, b >> 24u));
    let o = vec4<u32>(clamp(x + (y - x) * f + vec4<f32>(0.5), vec4<f32>(0.0), vec4<f32>(255.0)));
    return o.x | (o.y << 8u) | (o.z << 16u) | (o.w << 24u);
}

// Whether a setup's pixels can read a mip level above 0 (as mip_top_of in gpu.cpp): MXL > 0, a *_MIPMAP_* reduction filter, and with LCM = 1 a
// K above 0. A setup whose mipmap words only give reduction a filter of its own (MMIN 0 or 1, or MXL 0) reads level 0 like any other, and
// sprites keep the sampling of `point` (shade_at): Digital Devil Saga squeezes a 384-line picture into 160 lines with LCM = 1, K = 0, MMAG
// bilinear, MMIN nearest (so always MMAG, level 0); the finer rows of its last line must not blend in texture row 384, memory past the
// picture (a line along the bottom of its movies at 2x and 3x), which the clamp to the sprite's own pixels in shade_at prevents.
fn mip_levels(s: Setup) -> bool {
    if (!HAS_MIP || s.mip == 0u) {
        return false;
    }
    let mxl = (s.mip >> 1u) & 7u;
    let mmin = (s.mip >> 5u) & 7u;
    if (mxl == 0u || mmin < 2u) {
        return false;
    }
    if ((s.mip & 1u) != 0u) {
        return bitcast<i32>(((s.mip >> 16u) & 0xFFFu) << 20u) > 0;
    }
    return true;
}

struct Pick {
    level: u32,
    frac: f32,
    linear: u32,
}

// The GS's level of detail (GS User's Manual, TEX1; raster.cpp, pick_level): LOD = K with LCM = 1, else (log2(1/|Q|) << L) + K, K a signed
// 7.4 number. LOD <= 0 magnifies (MMAG, level 0); LOD > 0 reduces (MMIN): *_MIPMAP_NEAREST take the level nearest to LOD, *_MIPMAP_LINEAR
// blend the two levels around it by its fraction, never past MXL; NEAREST_* / LINEAR_* is the filter inside a level. Only the choice: the
// sampling stays in one place in plot(), because every copy of sample() makes the program longer to translate (FXC took minutes with six).
fn mip_pick(s: Setup, q: f32) -> Pick {
    let lk = f32(bitcast<i32>(((s.mip >> 16u) & 0xFFFu) << 20u) >> 20u) / 16.0;
    var lod = lk;
    if ((s.mip & 1u) == 0u) {
        lod = log2(1.0 / abs(q)) * f32(1u << ((s.mip >> 8u) & 3u)) + lk;
    }
    let mxl = (s.mip >> 1u) & 7u;
    let mmin = (s.mip >> 5u) & 7u;
    if (!(lod > 0.0)) {
        return Pick(0u, 0.0, (s.mip >> 4u) & 1u);
    }
    if (mmin < 2u) {
        return Pick(0u, 0.0, mmin & 1u);
    }
    let linear = select(0u, 1u, mmin >= 4u);
    if (mxl == 0u) {
        return Pick(0u, 0.0, linear);
    }
    if ((mmin & 1u) == 0u) {
        return Pick(u32(min(floor(lod + 0.5), f32(mxl))), 0.0, linear);
    }
    let whole = floor(lod);
    if (whole >= f32(mxl)) {
        return Pick(mxl, 0.0, linear);
    }
    return Pick(u32(whole), lod - whole, linear);
}

// What one sample of the picture covers on the texture: an ellipse. `along` is its long axis (as a part of the texture), `lod` the mipmap level at which
// a texel is as wide as each of the `taps` places read along it. `across` is its short axis, read at `rows` places: more than one only where the texture
// has no level small enough (thatched roofs far away had streaks that came and went with every step).
struct Foot {
    along: vec2<f32>,
    lod: f32,
    taps: u32,
    across: vec2<f32>,
    rows: u32,
}

fn footprint(s: Setup, nu: f32, nv: f32, q: f32, top: u32) -> Foot {
    let size = vec2<f32>(f32(1u << s.tw), f32(1u << s.th));
    let a = (slope_x.xy - vec2<f32>(nu, nv) * slope_x.z) / q * size;
    let b = (slope_y.xy - vec2<f32>(nu, nv) * slope_y.z) / q * size;
    let xx = a.x * a.x + b.x * b.x;
    let xy = a.x * a.y + b.x * b.y;
    let yy = a.y * a.y + b.y * b.y;
    let half = 0.5 * (xx - yy);
    let long2 = 0.5 * (xx + yy) + sqrt(half * half + xy * xy);
    // (also false for what is no number)
    if (!(long2 > 1.0 && long2 < 1e12)) {
        return Foot(vec2<f32>(0.0), 0.0, 1u, vec2<f32>(0.0), 1u);
    }
    let long = sqrt(long2);
    let most = f32(max(prm(20u), 1u));
    let short = max(abs(a.x * b.y - a.y * b.x) / long, long / most);
    let taps = clamp(ceil(long / max(short, 1.0) - 0.01), 1.0, most);
    // the axis: of the two ways to write it the one that cannot vanish
    var way = vec2<f32>(xy, long2 - xx);
    if (half > 0.0) {
        way = vec2<f32>(long2 - yy, xy);
    }
    let length2 = dot(way, way);
    if (!(length2 > 0.0)) {
        way = vec2<f32>(1.0, 0.0);
    } else {
        way = way / sqrt(length2);
    }
    let texel = f32(1u << top);
    if (short > texel) {
        // beyond the smallest level: its texels are counted both ways. A place that is read blends two by two of them; four places at most, however
        // much there would be (far trees and hills are many: with every texel Lu Bu's battle took 13 ms a picture instead of 5)
        let wide = max(abs(a.x * b.y - a.y * b.x) / long, texel);
        let count = min(0.25 * most, 4.0);
        let fewer = sqrt(max(0.25 * long * wide / (texel * texel) / max(count, 1.0), 1.0));
        let rows = clamp(ceil(0.5 * wide / texel / fewer - 0.25), 1.0, max(count, 1.0));
        let places = clamp(ceil(0.5 * long / texel / fewer - 0.25), 1.0, max(floor(count / rows), 1.0));
        return Foot(way * long / size, log2(short), u32(places), vec2<f32>(-way.y, way.x) * wide / size, u32(rows));
    }
    return Foot(select(way * long / size, vec2<f32>(0.0), taps <= 1.0), log2(short), u32(taps), vec2<f32>(0.0), 1u);
}

fn blend4(c00: u32, c10: u32, c01: u32, c11: u32, fx: f32, fy: f32) -> u32 {
    let a = vec4<f32>(vec4<u32>(c00 & 0xFFu, (c00 >> 8u) & 0xFFu, (c00 >> 16u) & 0xFFu, c00 >> 24u));
    let b = vec4<f32>(vec4<u32>(c10 & 0xFFu, (c10 >> 8u) & 0xFFu, (c10 >> 16u) & 0xFFu, c10 >> 24u));
    let c = vec4<f32>(vec4<u32>(c01 & 0xFFu, (c01 >> 8u) & 0xFFu, (c01 >> 16u) & 0xFFu, c01 >> 24u));
    let d = vec4<f32>(vec4<u32>(c11 & 0xFFu, (c11 >> 8u) & 0xFFu, (c11 >> 16u) & 0xFFu, c11 >> 24u));
    let top = lerp4(a, b, fx);
    let bottom = lerp4(c, d, fx);
    let o = vec4<u32>(clamp(lerp4(top, bottom, fy) + vec4<f32>(0.5), vec4<f32>(0.0), vec4<f32>(255.0)));
    return o.x | (o.y << 8u) | (o.z << 16u) | (o.w << 24u);
}

// Beside the edge of an icon or a letter its texture holds dots nobody is meant to see: alpha 0, but with a colour. The console reads 2D pieces dot for dot and never mixes the two;
// upscaled, the samples between them did, and a thin line of that hidden colour ran around the icons (item, buttons, words of the menus). So each dot counts as much as it is seen.
var<private> flat_piece: bool = false;  // a sprite or an upright rectangle
fn by_alpha(s: Setup) -> bool {
    return SCALE > 1u && EDGE_CLAMP && has(s, F_TCC) && ((has(s, F_ABE) && mode(s, 16u, 2u) == 0u) || (!has(s, F_ABE) && has(s, F_ATE)));
}
fn blend_seen(c00: vec4<f32>, c10: vec4<f32>, c01: vec4<f32>, c11: vec4<f32>, fx: f32, fy: f32) -> vec4<f32> {
    let part = vec4<f32>((1.0 - fx) * (1.0 - fy), fx * (1.0 - fy), (1.0 - fx) * fy, fx * fy);
    let seen = part * vec4<f32>(c00.w, c10.w, c01.w, c11.w);
    let all_ = seen.x + seen.y + seen.z + seen.w;
    let w = select(part, seen / max(all_, 1e-6), all_ > 1e-6);
    return vec4<f32>(c00.xyz * w.x + c10.xyz * w.y + c01.xyz * w.z + c11.xyz * w.w, all_);
}

fn read_frame(s: Setup, l: Loc, k: u32) -> u32 {
    let raw = load_at(l, k);
    switch s.fpsm {
        case 0x01u {
            return raw | 0x80000000u;
        }
        case 0x02u, 0x0Au {
            var a = 0u;
            if ((raw & 0x8000u) != 0u) {
                a = 0x80000000u;
            }
            return ((raw & 0x1Fu) << 3u) | (((raw >> 5u) & 0x1Fu) << 11u) | (((raw >> 10u) & 0x1Fu) << 19u) | a;
        }
        default {
            return raw;
        }
    }
}

fn pack16(v: u32) -> u32 {
    var a = 0u;
    if ((v & 0x80000000u) != 0u) {
        a = 0x8000u;
    }
    return ((v >> 3u) & 0x1Fu) | (((v >> 11u) & 0x1Fu) << 5u) | (((v >> 19u) & 0x1Fu) << 10u) | a;
}

fn write_frame(s: Setup, l: Loc, k: u32, c: u32, mask: u32) {
    switch s.fpsm {
        case 0x02u, 0x0Au {
            let old = load_at(l, k);
            var m16 = pack16(mask);
            if ((mask & 0x80000000u) != 0u) {
                m16 = m16 | 0x8000u;
            }
            store_diff(l, k, old, (pack16(c) & ~m16) | (old & m16));
        }
        case 0x01u {
            let l32 = Loc(l.word, 0u, 0xFFFFFFFFu);
            let old = load_at(l32, k);
            let m = mask | 0xFF000000u;
            store(l32, k, (c & ~m) | (old & m));
        }
        default {
            if (l.mask != 0xFFFFFFFFu) {
                let old = load_at(l, k);
                store_diff(l, k, old, (c & ~mask) | (old & mask));
                return;
            }
            var v = c;
            if (mask != 0u) {
                let old = load_at(l, k);
                v = (c & ~mask) | (old & mask);
            }
            store(l, k, v);
        }
    }
}

struct Attr {
    r: f32,
    g: f32,
    b: f32,
    a: f32,
    s: f32,
    t: f32,
    q: f32,
    f: f32,
    z: u32,
}

// The frame and depth places of this thread's pixel for the current set-up (raster, worked out again only when the set-up changes): they
// depend on nothing else, and working them out for every shape cost two table reads, each a trip to memory before the pixel's own.
var<private> pix_fl: Loc;
var<private> pix_zl: Loc;

// A batch whose frame and depth buffer share memory (prm 11, its serial, is not 0; gpu.cpp, flush_batch). The frame and depth formats lay out
// their blocks differently, so one pixel's colour can land in the word that holds another pixel's depth, and the two threads would write it in
// no fixed order (God of War's ship: a different picture every run). Here each thread keeps its pixel's depth to itself: it starts from the
// memory as it was before the batch (the batch copy, which then covers the shared words) and goes on with the depths this pixel's shapes write,
// so the depth test sees exactly what it would see alone. The depth is written to the batch's list in `scratch` (prm 10) instead of to memory,
// and zmerge writes it after all colours: where a word is both, the depth is written last, the same in every run.
var<private> alias_serial: u32 = 0u;
var<private> alias_z: u32 = 0u;
var<private> alias_have = false;
var<private> alias_written = false;

// The depth now at the pixel's depth place: memory, or in a shared batch the thread's own copy.
fn depth_at(k: u32) -> u32 {
    if (alias_serial == 0u) {
        return load_at(pix_zl, k);
    }
    if (!alias_have) {
        alias_have = true;
        if (in_snapshot(pix_zl.word)) {
            alias_z = (scratch[(pix_zl.word - snapshot_lo) * SCALE * SCALE + k] >> pix_zl.shift) & pix_zl.mask;
        } else {
            alias_z = load_at(pix_zl, k);
        }
    }
    return alias_z;
}

// The scissor, the scan mask and the depth test of a pixel, done by shade_at as soon as the shape's depth there is known, before its colour
// and texture coordinates are worked out (plot then skips them). They only read, so doing them first changes nothing drawn; but in the God of
// War fights every covered pixel of a third of the (shape, 8 x 2 group) pairs fails the depth test, and such a group now leaves before the
// attribute sums.
fn early(s: Setup, x: i32, y: i32, k: u32, zin: u32) -> bool {
    if (x < s.scax0 || x > s.scax1 || y < s.scay0 || y > s.scay1) {
        return false;
    }
    let scanmsk = mode(s, 28u, 2u);
    if (scanmsk == 2u && (y & 1) == 0) {
        return false;
    }
    if (scanmsk == 3u && (y & 1) != 0) {
        return false;
    }
    if (has(s, F_ZTE)) {
        let ztst = mode(s, 8u, 2u);
        if (ztst == 0u) {
            return false;
        }
        if (ztst != 1u) {
            let z = min(zin + select(0u, slack(zin), finer(s) && ztst == 2u), s.zmax);
            let old = depth_at(k) & s.zmax;
            if ((ztst == 2u && z < old) || (ztst == 3u && z <= old)) {
                return false;
            }
        }
    }
    return true;
}

// Fog by the real distance (ps2/enhance.hpp, SteadyFog; gpu.cpp, g_steady): the sample's place in the picture and its depth, which shade_at and quick_pixel put here
var<private> steady_at: vec3<f32>;

fn steady(s: Setup, f: i32) -> i32 {
    let table = prm(34u);
    if (table == 0u) {
        return f;
    }
    let t = table - 1u + (s.fogcol >> 24u) * 12u;
    let near = (steady_at.z - fat(t + 4u)) * fat(t + 5u);  // one through its depth
    if (near < 1.0e-6) {
        return f;
    }
    let w = 1.0 / near;
    let place = vec3<f32>((steady_at.xy - vec2<f32>(fat(t), fat(t + 1u))) * vec2<f32>(fat(t + 2u), fat(t + 3u)) * w, w);
    let away = length(place - vec3<f32>(fat(t + 6u), fat(t + 7u), fat(t + 8u))) + fat(t + 11u);
    return i32(clamp(fat(t + 9u) + fat(t + 10u) / max(away, 1.0), 0.0, 255.0));
}

fn plot(s: Setup, x: i32, y: i32, k: u32, at: Attr) {
    let ux = u32(x);
    let uy = u32(y);
    var z = min(at.z, s.zmax);
    let fl = pix_fl;
    var zl = Loc(0u, 0u, 0u);

    var dst = 0u;
    var have_dst = false;
    if (has(s, F_DATE)) {
        dst = read_frame(s, fl, k);
        have_dst = true;
        if (((dst & 0x80000000u) != 0u) != has(s, F_DATM)) {
            return;
        }
    }

    let zte = has(s, F_ZTE);
    if (zte) {
        zl = pix_zl;
    }

    var r = i32(at.r);
    var g = i32(at.g);
    var b = i32(at.b);
    var a = i32(at.a);
    if (has(s, F_TME)) {
        var u: f32;
        var v: f32;
        var q = 1.0;
        var nu = 0.0;
        var nv = 0.0;
        if (has(s, F_FST)) {
            u = at.s / 16.0;
            v = at.t / 16.0;
        } else {
            q = at.q;
            if (q == 0.0) {
                q = 1.0;
            }
            nu = at.s / q;
            nv = at.t / q;
            u = nu * f32(1u << s.tw);
            v = nv * f32(1u << s.th);
        }
        // One level (two when *_MIPMAP_LINEAR blends): without mipmap words that is level 0 with the setup as it is, as before.
        var base = s;
        var p = Pick(0u, 0.0, 0u);
        if (HAS_MIP && s.mip != 0u) {
            p = mip_pick(s, q);
            if (p.linear != 0u) {
                base.flags = base.flags | F_BILINEAR;
            } else {
                base.flags = base.flags & ~F_BILINEAR;
            }
        }
        var foot = Foot(vec2<f32>(0.0), 0.0, 1u, vec2<f32>(0.0), 1u);
        if (FILTER && slopes) {
            let own = mip_levels(s) && (s.mip & 1u) == 0u;  // we choose the level
            let top = select(p.level, (s.mip >> 1u) & 7u, own);
            foot = footprint(s, nu, nv, q, top);
            if (own) {
                p = Pick(0u, 0.0, 1u);
                if (foot.lod >= f32(top)) {
                    p.level = top;
                } else if (foot.lod > 0.0) {
                    p.level = u32(foot.lod);
                    p.frac = foot.lod - floor(foot.lod);
                }
                base.flags = base.flags | F_BILINEAR;
            }
        }
        let levels = select(1u, 2u, p.frac > 0.0);
        var t = 0u;
        var sum = vec4<f32>(0.0);
        for (var i = 0u; i < levels; i = i + 1u) {
            let n = p.level + i;
            var l = base;
            var lu = u;
            var lv = v;
            if (n != 0u) {
                l = level_setup(base, n);
                if (has(s, F_FST)) {
                    lu = u / f32(1u << n);
                    lv = v / f32(1u << n);
                } else {
                    lu = nu * f32(1u << l.tw);
                    lv = nv * f32(1u << l.th);
                }
            }
            if (FILTER) {
                // (the one place of this build that samples: along the slant, then the two levels by their share)
                let size = vec2<f32>(f32(1u << l.tw), f32(1u << l.th));
                let step = foot.along * size / f32(foot.taps);
                let down = foot.across * size / f32(foot.rows);
                let share = select(p.frac, 1.0 - p.frac, i == 0u) / f32(foot.taps * foot.rows);
                for (var j = 0u; j < foot.taps * foot.rows; j = j + 1u) {
                    let off = step * (f32(j % foot.taps) + 0.5 - 0.5 * f32(foot.taps)) + down * (f32(j / foot.taps) + 0.5 - 0.5 * f32(foot.rows));
                    sum = sum + unpack4(sample(l, lu + off.x, lv + off.y, k)) * share;
                }
            } else {
                let c = sample(l, lu, lv, k);
                if (i == 0u) {
                    t = c;
                } else {
                    t = blend_levels(t, c, p.frac);
                }
            }
        }
        if (FILTER) {
            let o = vec4<u32>(clamp(sum + vec4<f32>(0.5), vec4<f32>(0.0), vec4<f32>(255.0)));
            t = o.x | (o.y << 8u) | (o.z << 16u) | (o.w << 24u);
        }
        let tr = i32(t & 0xFFu);
        let tg = i32((t >> 8u) & 0xFFu);
        let tb = i32((t >> 16u) & 0xFFu);
        let ta = i32(t >> 24u);
        let tcc = has(s, F_TCC);
        switch mode(s, 20u, 2u) {
            case 0u {
                r = clamp255((tr * r) >> 7u);
                g = clamp255((tg * g) >> 7u);
                b = clamp255((tb * b) >> 7u);
                if (tcc) {
                    a = clamp255((ta * a) >> 7u);
                }
            }
            case 1u {
                r = tr;
                g = tg;
                b = tb;
                if (tcc) {
                    a = ta;
                }
            }
            case 2u {
                r = clamp255(((tr * r) >> 7u) + a);
                g = clamp255(((tg * g) >> 7u) + a);
                b = clamp255(((tb * b) >> 7u) + a);
                if (tcc) {
                    a = clamp255(ta + a);
                }
            }
            default {
                r = clamp255(((tr * r) >> 7u) + a);
                g = clamp255(((tg * g) >> 7u) + a);
                b = clamp255(((tb * b) >> 7u) + a);
                if (tcc) {
                    a = ta;
                }
            }
        }
    }
    if (has(s, F_FGE)) {
        var f = i32(at.f);
        if ((s.fogcol >> 24u) != 0u) {
            f = steady(s, f);
        }
        let fr = i32(s.fogcol & 0xFFu);
        let fg = i32((s.fogcol >> 8u) & 0xFFu);
        let fb = i32((s.fogcol >> 16u) & 0xFFu);
        r = (f * r + (255 - f) * fr) >> 8u;
        g = (f * g + (255 - f) * fg) >> 8u;
        b = (f * b + (255 - f) * fb) >> 8u;
    }

    var write_fb = true;
    var write_z = !has(s, F_ZMSK);
    var write_alpha = true;
    if (has(s, F_ATE)) {
        let av = u32(a);
        var ok = false;
        switch mode(s, 0u, 3u) {
            case 0u {
                ok = false;
            }
            case 1u {
                ok = true;
            }
            case 2u {
                ok = av < s.aref;
            }
            case 3u {
                ok = av <= s.aref;
            }
            case 4u {
                ok = av == s.aref;
            }
            case 5u {
                ok = av >= s.aref;
            }
            case 6u {
                ok = av > s.aref;
            }
            default {
                ok = av != s.aref;
            }
        }
        if (!ok) {
            switch mode(s, 4u, 2u) {
                case 0u {
                    return;
                }
                case 1u {
                    write_z = false;
                }
                case 2u {
                    write_fb = false;
                }
                default {
                    write_z = false;
                    write_alpha = false;
                }
            }
        }
    }

    if (write_fb) {
        let colclamp = has(s, F_COLCLAMP);
        if (has(s, F_ABE) && (!has(s, F_PABE) || (a & 0x80) != 0)) {
            if (!have_dst) {
                dst = read_frame(s, fl, k);
            }
            let cd = vec3<i32>(i32(dst & 0xFFu), i32((dst >> 8u) & 0xFFu), i32((dst >> 16u) & 0xFFu));
            let cs = vec3<i32>(r, g, b);
            let ad = i32(dst >> 24u);
            let ba = mode(s, 12u, 2u);
            let bb = mode(s, 14u, 2u);
            let bc = mode(s, 16u, 2u);
            let bd = mode(s, 18u, 2u);
            var cc = i32(s.fix);
            if (bc == 0u) {
                cc = a;
            } else if (bc == 1u) {
                cc = ad;
            }
            var av = vec3<i32>(0);
            var bv = vec3<i32>(0);
            var dv = vec3<i32>(0);
            if (ba == 0u) {
                av = cs;
            } else if (ba == 1u) {
                av = cd;
            }
            if (bb == 0u) {
                bv = cs;
            } else if (bb == 1u) {
                bv = cd;
            }
            if (bd == 0u) {
                dv = cs;
            } else if (bd == 1u) {
                dv = cd;
            }
            var o = (((av - bv) * cc) >> vec3<u32>(7u)) + dv;
            if (colclamp) {
                o = clamp(o, vec3<i32>(0), vec3<i32>(255));
            } else {
                o = o & vec3<i32>(0xFF);
            }
            r = o.x;
            g = o.y;
            b = o.z;
        } else if (!colclamp) {
            r = r & 0xFF;
            g = g & 0xFF;
            b = b & 0xFF;
        }
        var out_a = u32(a & 0xFF);
        if (has(s, F_FBA)) {
            out_a = out_a | 0x80u;
        }
        var mask = s.fbmsk;
        if (!write_alpha) {
            mask = mask | 0xFF000000u;
        }
        write_frame(s, fl, k, u32(r) | (u32(g) << 8u) | (u32(b) << 16u) | (out_a << 24u), mask);
    }
    if (write_z && zte) {
        if (finer(s) && z < 8192u && mode(s, 8u, 2u) == 2u) {
            z = max(z, depth_at(k));  // (slack) the front stays where it is
        }
        if (alias_serial != 0u) {
            alias_z = z & zl.mask;
            alias_have = true;
            alias_written = true;
        } else {
            store(zl, k, z);
        }
//G        if (write_fb) { marks[fl.word * SCALE * SCALE + k] = mark; }
    }
}

const PRIM_WORDS: u32 = 28u;
const SETUP_WORDS: u32 = 40u;
const MIP_WORDS: u32 = 8u;

fn fat(i: u32) -> f32 {
    return bitcast<f32>(data[i]);
}

fn vertex_attr(p: u32, n: u32) -> vec4<f32> {
    let c = data[p + 12u + n];
    return vec4<f32>(f32(c & 0xFFu), f32((c >> 8u) & 0xFFu), f32((c >> 16u) & 0xFFu), f32(c >> 24u));
}

fn vertex_tex(p: u32, n: u32) -> vec4<f32> {
    return vec4<f32>(fat(p + 15u + n * 3u), fat(p + 16u + n * 3u), fat(p + 17u + n * 3u), f32((data[p + 11u] >> (n * 8u)) & 0xFFu));
}

// Finer depth (ps2/video.hpp, set_fine_depth; prm 21). A 16-bit depth of the console has nearly all its steps right before the camera: from 9,000 units on
// one step is 20 of them, and roofs of two layers flicker. Drawn farther away than the console did, things need more. So below 1024 (farther than 3,700
// units) a step is an eighth; what the corners have below their whole numbers is there (Vertex::part). Nearer everything is as on the console, the steps
// one could spare lie between 40960 and 57344, a hand's breadth before the lens. The order of two depths never changes. gpu.cpp, whole_depth: back again.
fn finer(s: Setup) -> bool {
    return prm(21u) != 0u && s.zpsm == PSMZ16S;
}

fn deep(z: u32) -> u32 {
    if (z < 1024u) {
        return z * 8u;
    }
    if (z < 40960u) {
        return z + 7168u;
    }
    if (z < 57344u) {
        return 48128u + (z - 40960u) * 9u / 16u;
    }
    return min(z, 65535u);
}

// How far behind the surface before it something may lie and still be drawn over it, in finer steps: in whole steps many were as deep, and the later one was
// seen. Half a step where the finer ones begin, less and less farther off.
fn slack(z: u32) -> u32 {
    if (z < 8192u) {
        let far = f32(z) / 8.0 + 100.0;
        return u32(clamp(far * far * (8.0 / 2.5e6) + 0.5, 1.0, 4.0));
    }
    return 0u;
}

fn depth_of(s: Setup, z: u32) -> u32 {
    if (finer(s)) {
        return deep(z);
    }
    return z;
}

fn part_of(p: u32, n: u32) -> f32 {
    return f32((data[p + 27u] >> (8u + n * 4u)) & 15u) / 16.0;
}

fn z_at(p: u32, d: f32) -> u32 {
    let z0 = data[p + 24u];
    let step = floor(d);
    if (step >= 0.0) {
        return z0 + u32(min(step, f32(0xFFFFFFFFu - z0)));
    }
    return z0 - u32(min(-step, f32(z0)));
}

fn edge_in(w: f32, inclusive: u32) -> bool {
    return w > 0.0 || (w == 0.0 && inclusive != 0u);
}

// The edge from (ax, ay) to (bx, by) at (qx, qy), positive on its left, always worked out from the lower of its two corners. Two
// triangles that share an edge name its corners in opposite orders, and only the same operations in the same order give exactly
// opposite values there: a shader compiler may fuse a*b - c*d into one fma, and fma(a, b, -cd) is not -fma(c, d, -ab) in the last
// bit. A sample that lies on the shared edge (at 3x every few samples along the diagonal of a full-screen fade, whose vertices sit
// on whole pixels while the samples sit on thirds) then went to both halves (drawn twice, a dark dot in a fade) or to neither (a
// dot of the picture below showing through a black screen). Computed one way for both, it goes to exactly one, by the edge rule.
fn edge_at(ax: f32, ay: f32, bx: f32, by: f32, qx: f32, qy: f32) -> f32 {
    let swap = bx < ax || (bx == ax && by < ay);
    let lx = select(ax, bx, swap);
    let ly = select(ay, by, swap);
    let hx = select(bx, ax, swap);
    let hy = select(by, ay, swap);
    let w = cross2(lx - qx, hy - qy, hx - qx, ly - qy);
    return select(w, -w, swap);
}

// Upscaled: between which two places along one side a flat piece may be sampled, so that nothing beside its own texels shows. The piece reaches from `lo`
// to `hi` and reads texel t0 there and t1 here. Always from the corner of the first console pixel it covers to that of the last, as at native size. A piece
// that is drawn smaller than it is has more of its own texels before and after these places: up to the middles of its first and last one it goes on. Without
// that a letter of 16 x 20 texels on 14 x 9 pixels lost half of its first dots and had its last row four times (Dynasty Warriors 4's messages).
fn own_span(lo: f32, hi: f32, t0: f32, t1: f32) -> vec2<f32> {
    let corner = ceil(lo);
    return own_places(vec2<f32>(corner, max(corner, ceil(hi) - 1.0)), lo, hi, t0, t1);
}

// Up and down a flat piece goes to the half of a line, not to whole ones as across: a TV gets the picture in two halves, the second one half a line lower, and the window puts that back. With
// whole lines the edges of a piece at x.5 jumped a whole line from one half to the other while what is on it moved by half of one (bars and panels that tremble 30 times a second,
// Dynasty Warriors 4 Empires, up to 1.27).
fn half_line(y: f32) -> f32 {
    return ceil(y * 2.0) * 0.5;
}
fn line_of(py: f32) -> f32 {  // the half line a sample belongs to
    return floor((py + 0.5 / f32(SCALE)) * 2.0) * 0.5;
}
fn own_lines(lo: f32, hi: f32, t0: f32, t1: f32) -> vec2<f32> {
    let corner = half_line(lo);
    return own_places(vec2<f32>(corner, max(corner, half_line(hi) - 1.0)), lo, hi, t0, t1);
}

fn own_places(span: vec2<f32>, lo: f32, hi: f32, t0: f32, t1: f32) -> vec2<f32> {
    let first = floor(min(t0, t1) + 0.01) + 0.5;
    let last = ceil(max(t0, t1) - 0.51) - 0.5;
    if (abs(t1 - t0) <= hi - lo || last < first) {
        return span;
    }
    let step = (hi - lo) / (t1 - t0);
    let a = lo + (first - t0) * step;
    let b = lo + (last - t0) * step;
    return vec2<f32>(min(span.x, min(a, b)), max(span.y, max(a, b)));
}

fn shade_at(p: u32, s: Setup, x: i32, y: i32, k: u32, px: f32, py: f32) {
    rt_copy = false;
    // word 1: the kind of shape in the low byte, bit 8 when the texture is an upscaled picture the GS drew (gpu.cpp, kUpscaledSource)
    let kind = data[p + 1u] & 0xFFu;
    upscaled_source = (data[p + 1u] & 0x100u) != 0u;
    var at: Attr;
    sharp_sprite = false;
    flat_piece = false;
    if (FILTER) {
        slopes = false;
    }
    switch kind {
        case 0u {
            let x0 = fat(p + 4u);
            let y0 = fat(p + 5u);
            let x1 = fat(p + 6u);
            let y1 = fat(p + 7u);
            let x2 = fat(p + 8u);
            let y2 = fat(p + 9u);
            let inv = fat(p + 10u);
            let s0 = edge_at(x1, y1, x2, y2, px, py) * inv;
            let s1 = edge_at(x2, y2, x0, y0, px, py) * inv;
            let c2 = edge_at(x0, y0, x1, y1, px, py) * inv;
            let inclusive = data[p + 27u];
            // An edge that is exactly horizontal or vertical decides coverage at the console pixel's centre, as a sprite does
            // below: 2D pieces laid side by side for the console's grid (Digital Devil Saga's solar-noise dial is two
            // rectangles, x 27-56.5 and 57-86.5) leave a gap narrower than a pixel that covers no console pixel centre but
            // does cover the finer samples of a scaled picture (a seam). Slanted edges keep the finer samples.
            let cx = f32(x);
            let cy = line_of(py);
            // Only for half of an upright rectangle (one horizontal and one vertical edge) at one depth, i.e. a 2D piece: its
            // other half shares the slanted edge and tests it the same way. A triangle with a single straight edge next to other
            // triangles' slanted edges would decide that line differently from its neighbours (specks along the dial's inner
            // fan, drawn untextured), and small 3D triangles often have straight edges by chance on the 1/16-pixel grid (specks
            // in hair). So: textured, one depth, one horizontal and one vertical edge.
            let flat = y0 == y1 || y1 == y2 || y2 == y0;
            let upright = x0 == x1 || x1 == x2 || x2 == x0;
            let level = fat(p + 25u) == 0.0 && fat(p + 26u) == 0.0;
            let rect = SCALE > 1u && flat && upright && level && has(s, F_TME);
            flat_piece = rect;
            let a0 = rect && (x1 == x2 || y1 == y2);
            let a1 = rect && (x2 == x0 || y2 == y0);
            let a2 = rect && (x0 == x1 || y0 == y1);
            let ce0 = edge_at(x1, y1, x2, y2, cx, cy) * inv;
            let ce1 = edge_at(x2, y2, x0, y0, cx, cy) * inv;
            let ce2 = edge_at(x0, y0, x1, y1, cx, cy) * inv;
            // Such a half covers a sample only when the console pixel's centre lies in the whole rectangle, i.e. the triangle's
            // bounding box (left and top inclusive, as the edge rule): the half's own two straight edges are only two of the
            // rectangle's four. Tested on those two alone, the half below a diagonal took the samples next to its far corner whose
            // pixel centre is in the rectangle to its left or above, while that rectangle took them too (its pixel), and the
            // samples there that neither half wanted stayed empty: every shared edge of a mesh of 2D pieces drew a line, bright
            // where an added glow was drawn twice (Medal of Honor: Vanguard's muzzle flash at 4x, public #114).
            let rx0 = min(x0, min(x1, x2));
            let rx1 = max(x0, max(x1, x2));
            let ry0 = min(y0, min(y1, y2));
            let ry1 = max(y0, max(y1, y2));
            if (rect && (cx < rx0 || cx >= rx1 || cy < ry0 || cy >= ry1)) {
                return;
            }
            // Inside the rectangle the diagonal decides at the sample (the two halves meet there at the finer resolution); a sample
            // outside the rectangle (past its right or bottom edge, in a pixel whose centre is inside) belongs to the half that holds
            // the pixel's centre, as on the console, and takes its colour, texture coordinates and depth from that centre, not from
            // beyond the shape. Both halves see the same rectangle, so each such sample is taken by exactly one of them; a sliver
            // whose straight edge passes a pixel centre does not spread into the rows beyond it (lines along the rain ripples).
            let inside = px >= rx0 && px < rx1 && py >= ry0 && py < ry1;
            let at_s = !rect || inside;
            let in0 = a0 || edge_in(select(ce0, s0, at_s), inclusive & 1u);
            let in1 = a1 || edge_in(select(ce1, s1, at_s), inclusive & 2u);
            let in2 = a2 || edge_in(select(ce2, c2, at_s), inclusive & 4u);
            if (!in0 || !in1 || !in2) {
                return;
            }
            let extended = !at_s;
            var qx = select(px, cx, extended);
            var qy = select(py, cy, extended);
            // The finer samples of the last native pixel row and column lie past its corner (x + 1/SCALE ...), where a 2D piece's
            // texture coordinates run on beyond the texels the console reads: the neighbour on the texture sheet (another letter,
            // another icon, the sheet's border) shows as a thin line along the piece's right and bottom edges, filtered or not (lines
            // around text and in menus at 2x and up). As for sprites: the colour, texture coordinates and depth are taken within the
            // native pixels the rectangle covers, so its edges end on its own texels as at native size; inside it nothing changes.
            // Only the last native column and row move (the samples there all take the place of its corner, which the console reads);
            // at 1x `rect` is false. An upscaled picture read back by its own samples (a full-screen effect drawn in strips) is left
            // alone, as for sprites: its samples lie inside the native pixels it covers, and flattening them would make each strip's
            // last column blocky.
            if (rect && EDGE_CLAMP && !upscaled_source) {
                // where the texels run along the sides of the rectangle (or across them, a picture turned by a quarter)
                let v0 = vertex_tex(p, 0u);
                let v1 = vertex_tex(p, 1u);
                let v2 = vertex_tex(p, 2u);
                var size = vec2<f32>(0.0625);
                if (!has(s, F_FST)) {
                    size = vec2<f32>(f32(1u << s.tw), f32(1u << s.th)) / select(v0.z, 1.0, v0.z == 0.0);
                }
                let even = has(s, F_FST) || (v0.z == v1.z && v1.z == v2.z);
                let right = ((y1 - y2) * v0.xy + (y2 - y0) * v1.xy + (y0 - y1) * v2.xy) * inv * size;
                let down = ((x2 - x1) * v0.xy + (x0 - x2) * v1.xy + (x1 - x0) * v2.xy) * inv * size;
                let straight = abs(right.y) < 0.001 && abs(down.x) < 0.001;
                let turned = abs(right.x) < 0.001 && abs(down.y) < 0.001;
                var tx = vec2<f32>(0.0);
                var ty = vec2<f32>(0.0);
                if (even && straight) {
                    tx = v0.x * size.x + right.x * (vec2<f32>(rx0, rx1) - x0);
                    ty = v0.y * size.y + down.y * (vec2<f32>(ry0, ry1) - y0);
                } else if (even && turned) {
                    tx = v0.y * size.y + right.y * (vec2<f32>(rx0, rx1) - x0);
                    ty = v0.x * size.x + down.x * (vec2<f32>(ry0, ry1) - y0);
                }
                // a filtered piece: each sample stands for its own place in the pixel, as for sprites (`centre` below)
                if (has(s, F_BILINEAR) && at_s) {
                    qx = qx + 0.5 / f32(SCALE) - 0.5;
                    qy = qy + 0.5 / f32(SCALE) - 0.5;
                }
                let wide = own_span(rx0, rx1, tx.x, tx.y);
                let high = own_lines(ry0, ry1, ty.x, ty.y);
                qx = clamp(qx, wide.x, wide.y);
                qy = clamp(qy, high.x, high.y);
            }
            let w0 = cross2(x1 - qx, y2 - qy, x2 - qx, y1 - qy) * inv;
            let w1 = cross2(x2 - qx, y0 - qy, x0 - qx, y2 - qy) * inv;
            let w2 = 1.0 - w0 - w1;
            steady_at = vec3<f32>(px, py, f32(data[p + 24u]) + part_of(p, 0u) + (fat(p + 25u) + part_of(p, 1u) - part_of(p, 0u)) * w1 + (fat(p + 26u) + part_of(p, 2u) - part_of(p, 0u)) * w2);
            var tz = z_at(p, sum2(fat(p + 25u), fat(p + 26u), w1, w2));
            if (finer(s)) {
                let f0 = part_of(p, 0u);
                let whole = f32(data[p + 24u]) + f0 + (fat(p + 25u) + part_of(p, 1u) - f0) * w1 + (fat(p + 26u) + part_of(p, 2u) - f0) * w2;
                tz = select(deep(tz), u32(clamp(whole, 0.0, 1023.9) * 8.0), tz < 1024u);
            }
            if (!early(s, x, y, k, tz)) {
                return;
            }
            // Colour and fog as the first vertex's value plus weighted differences, like the depth: a value that is the same
            // at all vertices (flat shading) comes out exactly instead of a hair below, which truncation would turn into one
            // less (raster.cpp, lerp3).
            let c0 = vertex_attr(p, 0u);
            let c = bary4(c0, vertex_attr(p, 1u), vertex_attr(p, 2u), w1, w2);
            let t0 = vertex_tex(p, 0u);
            let t1 = vertex_tex(p, 1u);
            let t2 = vertex_tex(p, 2u);
            var t = weighted4(t0, t1, t2, w0, w1, w2);
            t.w = bary1(t0.w, t1.w, t2.w, w1, w2);
            if (FILTER && has(s, F_TME) && !has(s, F_FST) && !rect && !upscaled_source) {
                let by = inv / f32(SCALE);
                slope_x = ((y1 - y2) * t0.xyz + (y2 - y0) * t1.xyz + (y0 - y1) * t2.xyz) * by;
                slope_y = ((x2 - x1) * t0.xyz + (x0 - x2) * t1.xyz + (x1 - x0) * t2.xyz) * by;
                slopes = true;
            }
            at = Attr(c.x, c.y, c.z, c.w, t.x, t.y, t.z, t.w, tz);
        }
        case 1u {
            let x0 = fat(p + 4u);
            let y0 = fat(p + 5u);
            let dx = fat(p + 6u);
            let dy = fat(p + 7u);
            if (SCALE > 1u && (f32(x) < min(x0, x0 + dx) || f32(x) >= max(x0, x0 + dx) || line_of(py) < min(y0, y0 + dy) || line_of(py) >= max(y0, y0 + dy))) {
                return;
            }
            if (!early(s, x, y, k, depth_of(s, data[p + 24u]))) {
                return;
            }
            let a = vertex_tex(p, 0u);
            let b = vertex_tex(p, 1u);
            var du = b.x - a.x;
            var dv = b.y - a.y;
            if (has(s, F_FST)) {
                du = du / 16.0;
                dv = dv / 16.0;
            } else {
                var q = b.z;
                if (q == 0.0) {
                    q = 1.0;
                }
                du = du / q * f32(1u << s.tw);
                dv = dv / q * f32(1u << s.th);
            }
            // one texel to one pixel at the PS2's resolution (within 2 %): 2D art drawn at its own size
            flat_piece = true;
            sharp_sprite = SHARP != 0u && SCALE > 1u && abs(abs(du) - abs(dx)) <= abs(dx) * 0.02 && abs(abs(dv) - abs(dy)) <= abs(dy) * 0.02;
            // The GS samples a pixel at its top left corner, and 2D art is laid out for that: a sprite from x.5 with texels from u.5
            // puts every pixel on a texel centre. Upscaled, the samples x, x + 1/SCALE ... spread from that corner
            // across the pixel, so half of them fell between two texels and blended them: text was soft and half a pixel off. Each
            // sample stands for its own place in the pixel instead (its centre, less the half pixel the corner is from the middle).
            let centre = select(0.0, 0.5 / f32(SCALE) - 0.5, SCALE > 1u);
            var ux = px + centre;
            var uy = py + centre;
            let is_hd_override = s.dec != 0xFFFFFFFFu && ((s.dec >> 28u) & 7u) > 0u;
            let direct = s.tpsm == 0x00u || s.tpsm == 0x01u || s.tpsm == 0x02u || s.tpsm == 0x0Au || s.tpsm >= 0x30u;
            // (a bilinear read of an upscaled picture is exact one to one by itself: snapped, all its samples would read the same spot)
            let point = has(s, F_TME) && !is_hd_override && (!has(s, F_BILINEAR) || (direct && !upscaled_source)) && !mip_levels(s);
            let near_x = abs(abs(du) - abs(dx)) <= abs(dx) * 0.05;
            let near_y = abs(abs(dv) - abs(dy)) <= abs(dy) * 0.05;
            let exact = abs(du) >= abs(dx) * 0.999 && abs(dv) >= abs(dy) * 0.999;
            rt_copy = SCALE > 1u && has(s, F_TME) && direct && s.dec == 0xFFFFFFFFu && near_x && near_y && !exact;
            // A sprite drawn one texel to one pixel reads at the console pixel's corner, as at native size. A picture shrunk onto
            // the screen does not: snapped, every sample of a pixel read the same spot and the picture came out at the console's
            // resolution in blocks of SCALE x SCALE (Digital Devil Saga's movies, 384 lines squeezed into 160, at 4x). Its
            // samples keep their own places; the clamp below keeps them on the texels the sprite covers.
            if (point && near_x && abs(du) >= abs(dx) * 0.999) {
                ux = f32(x);
            }
            if (point && near_y && abs(dv) >= abs(dy) * 0.999) {
                let top = half_line(min(y0, y0 + dy));
                uy = select(f32(y), top + floor(line_of(py) - top), SCALE > 1u);
            }
            // A picture of 448 lines copied onto the 224 of a TV field, unfiltered, and over it once more half a line lower at half strength, against the
            // flicker of a TV (every menu of Dynasty Warriors 4). Read with the pixel's own sub-samples the finer rows come as 0, 1, 6, 7 of 8: a comb along
            // every slanted edge, stripes across faces. Here they come evenly, and the second copy gives the row beside each: the mean of both.
            let halving = SCALE > 1u && has(s, F_TME) && direct && s.dec == 0xFFFFFFFFu && !has(s, F_BILINEAR) && near_x && abs(abs(du) - abs(dx)) < 0.01 &&
                abs(abs(dv) - 2.0 * abs(dy)) < 0.01 && dy > 0.0 && dv > 0.0;
            if (halving) {
                rt_copy = true;
                ux = px + centre;
                uy = py + centre + select(0.0, 0.5 + 0.5 / f32(SCALE), has(s, F_ABE));
            }
            let cx = f32(x);
            let cy = line_of(py);
            if (SCALE > 1u && (cx < min(x0, x0 + dx) || cx >= max(x0, x0 + dx) || cy < min(y0, y0 + dy) || cy >= max(y0, y0 + dy))) {
                return;
            }
            // Upscaled, the extra samples of the last native pixel row and column sit past it (x + 1/3, x + 2/3 ...), so a bilinear
            // sprite reads up to most of a texel beyond the ones it covers at native size: the neighbour in the texture shows as a
            // line along that edge (button icons cut from a sheet get a dark line under them). Keep the sample within the native
            // pixels the sprite covers: inside it still blends smoothly, at its edges it ends on its own texels as at native size.
            // (An upscaled picture read by its own samples needs no such clamp: they lie inside the native pixels the sprite covers.)
            if (SCALE > 1u && !upscaled_source && !halving) {
                var start = a.xy / 16.0;
                if (!has(s, F_FST)) {
                    start = a.xy / select(b.z, 1.0, b.z == 0.0) * vec2<f32>(f32(1u << s.tw), f32(1u << s.th));
                }
                let left = dx < 0.0;
                let up = dy < 0.0;
                let wide = own_span(min(x0, x0 + dx), max(x0, x0 + dx), start.x + select(0.0, du, left), start.x + select(du, 0.0, left));
                let high = own_lines(min(y0, y0 + dy), max(y0, y0 + dy), start.y + select(0.0, dv, up), start.y + select(dv, 0.0, up));
                ux = clamp(ux, wide.x, wide.y);
                uy = clamp(uy, high.x, high.y);
            }
            var tx = 0.0;
            var ty = 0.0;
            if (dx != 0.0) {
                tx = (ux - x0) / dx;
            }
            if (dy != 0.0) {
                ty = (uy - y0) / dy;
            }
            let c = vertex_attr(p, 1u);
            steady_at = vec3<f32>(px, py, f32(data[p + 24u]));
            at = Attr(c.x, c.y, c.z, c.w, lerp1(a.x, b.x, tx), lerp1(a.y, b.y, ty), b.z, b.w, depth_of(s, data[p + 24u]));
        }
        case 2u {
            let x0 = fat(p + 4u);
            let y0 = fat(p + 5u);
            let x1 = fat(p + 6u);
            let y1 = fat(p + 7u);
            let steps = i32(data[p + 8u]);
            let count = max(steps, 1);
            var guess = 0;
            if (abs(x1 - x0) >= abs(y1 - y0)) {
                if (x1 != x0) {
                    guess = i32(round((px - x0) / (x1 - x0) * f32(steps)));
                }
            } else {
                guess = i32(round((py - y0) / (y1 - y0) * f32(steps)));
            }
            var hit = -1;
            for (var k = guess - 1; k <= guess + 1; k = k + 1) {
                if (k < 0 || k >= count || hit >= 0) {
                    continue;
                }
                var t = 0.0;
                if (steps != 0) {
                    t = f32(k) / f32(steps);
                }
                if (i32(round(x0 + (x1 - x0) * t)) == x && i32(round(y0 + (y1 - y0) * t)) == y) {
                    hit = k;
                }
            }
            if (hit < 0) {
                return;
            }
            var t = 0.0;
            if (steps != 0) {
                t = f32(hit) / f32(steps);
            }
            let lz = depth_of(s, z_at(p, fat(p + 25u) * t));
            if (!early(s, x, y, k, lz)) {
                return;
            }
            let c0 = vertex_attr(p, 0u);
            let c = lerp4(c0, vertex_attr(p, 1u), t);
            let e0 = vertex_tex(p, 0u);
            let e1 = vertex_tex(p, 1u);
            var tex = weighted2(e0, e1, t);
            tex.w = lerp1(e0.w, e1.w, t);
            at = Attr(c.x, c.y, c.z, c.w, tex.x, tex.y, tex.z, tex.w, lz);
        }
        default {
            if (x != i32(data[p + 4u]) || y != i32(data[p + 5u])) {
                return;
            }
            if (!early(s, x, y, k, depth_of(s, data[p + 24u]))) {
                return;
            }
            let c = vertex_attr(p, 0u);
            let t = vertex_tex(p, 0u);
            at = Attr(c.x, c.y, c.z, c.w, t.x, t.y, t.z, t.w, depth_of(s, data[p + 24u]));
        }
    }
    plot(s, x, y, k, at);
}

@compute @workgroup_size(64)
fn decode(@builtin(global_invocation_id) gid: vec3<u32>) {
    let i = gid.x + gid.y * 64u * 1024u;
    if (i >= prm(2u)) {
        return;
    }
    let s = load_setup(prm(0u));
    let x = i & ((1u << s.tw) - 1u);
    // prm(3u) is the starting texel row (0 for full/cached decodes; >= 0 for partial-row picture decodes).
    let y = prm(3u) + (i >> s.tw);
    decoded[prm(1u) + i] = convert(s, load_at(addr(s.tf, x, y), 0u));
}

@compute @workgroup_size(64)
fn snapshot(@builtin(global_invocation_id) gid: vec3<u32>) {
    let i = gid.x + gid.y * 64u * 1024u;
    if (i >= prm(1u)) {
        return;
    }
    if (prm(4u) != 0u) {  // the means of the samples of each word (sample_scaled)
        let n = SCALE * SCALE;
        var sum = vec4<u32>(n / 2u);
        for (var j = 0u; j < n; j = j + 1u) {
            let c = atomicLoad(&vram[(prm(0u) + i) * n + j]);
            sum = sum + vec4<u32>(c & 0xFFu, (c >> 8u) & 0xFFu, (c >> 16u) & 0xFFu, c >> 24u);
        }
        sum = sum / n;
        scratch[prm(5u) + i] = sum.x | (sum.y << 8u) | (sum.z << 16u) | (sum.w << 24u);
        return;
    }
    let run = prm(3u) * SCALE * SCALE;
    let at = (i / run) * prm(2u) * SCALE * SCALE + i % run;
    scratch[at] = atomicLoad(&vram[prm(0u) * SCALE * SCALE + at]);
}

// zmerge: the depths a shared batch kept back (raster, depth_at), written after its colours. prm 0 the batch's setups (its depth format words),
// 1 the list in `scratch` (two words per sample of the batch's box: depth, serial), 2 the batch's serial, 3 / 4 the box's first sample column and row,
// 5 its width and 6 its number of samples. With prm 2 = 0 (before the draw) it only clears the list's serials: a sample no shape reaches keeps
// what an earlier user of `scratch` left there, which must not pass for this batch's serial.
@compute @workgroup_size(64)
fn zmerge(@builtin(global_invocation_id) gid: vec3<u32>) {
    let i = gid.x + gid.y * 64u * 1024u;
    if (i >= prm(6u)) {
        return;
    }
    if (prm(2u) == 0u) {
        scratch[prm(1u) + i * 2u + 1u] = 0u;
        return;
    }
    if (scratch[prm(1u) + i * 2u + 1u] != prm(2u)) {
        return;
    }
    let sx = prm(3u) + i % prm(5u);
    let sy = prm(4u) + i / prm(5u);
    store(addr(fmt_at(prm(0u) + 35u), sx / SCALE, sy / SCALE), (sy % SCALE) * SCALE + sx % SCALE, scratch[prm(1u) + i * 2u]);
}

// probe: the smallest and largest depth of every 8 by 4 block of pixels of a box (gpu::depth_view). prm 0 depth format, 1 buffer, 2 its width, 3 to 6 the box
// (both ends included), 7 blocks in a row, 8 where the results go in `clut`. One sample of each pixel is enough here.
var<workgroup> probe_far: atomic<u32>;   // the smallest, as its distance from the largest number there is
var<workgroup> probe_near: atomic<u32>;

@compute @workgroup_size(8, 4)
fn probe(@builtin(workgroup_id) wid: vec3<u32>, @builtin(local_invocation_id) lid: vec3<u32>, @builtin(local_invocation_index) lane: u32) {
    let x = prm(3u) + wid.x * 8u + lid.x;
    let y = prm(4u) + wid.y * 4u + lid.y;
    if (lane == 0u) {  // the pipelines are made without clearing this memory first
        atomicStore(&probe_far, 0u);
        atomicStore(&probe_near, 0u);
    }
    workgroupBarrier();
    if (x <= prm(5u) && y <= prm(6u)) {
        let z = read_sample(prm(0u), prm(1u), prm(2u), x, y, 0u);
        atomicMax(&probe_far, 0xFFFFFFFFu - z);
        atomicMax(&probe_near, z);
    }
    workgroupBarrier();
    if (lane == 0u) {
        let at = prm(8u) + (wid.y * prm(7u) + wid.x) * 2u;
        clut[at] = 0xFFFFFFFFu - atomicLoad(&probe_far);
        clut[at + 1u] = atomicLoad(&probe_near);
    }
}

@compute @workgroup_size(64)
fn resolve(@builtin(global_invocation_id) gid: vec3<u32>) {
    let i = prm(0u) + gid.x + gid.y * 64u * 1024u;
    if (i >= 1048576u) {
        return;
    }
    scratch[i] = atomicLoad(&vram[i * SCALE * SCALE]);
}

@compute @workgroup_size(TILE, ROWS)
fn raster(@builtin(workgroup_id) wid: vec3<u32>, @builtin(local_invocation_id) lid: vec3<u32>) {
    let group = wid.x + wid.y * 1024u;
    // with STRIPS or SPLIT the workgroups are the strips, TILE / 2 per tile
    let split = STRIPS || SPLIT;
    let index = select(group, group / (TILE / 2u), split);
    let strip = select(0u, group % (TILE / 2u), split);
    if (index >= prm(3u)) {
        return;
    }
    // per tile: (x | y << 16, start of its list), the next entry's start ends it; with STRIPS: (x | y << 16, start of each strip's list, end of the last)
    let tile = prm(0u) + index * select(2u, TILE / 2u + 2u, STRIPS);
    let origin = data[tile];
    let at = tile + 1u + select(0u, strip, STRIPS);  // SPLIT: every strip walks its tile's one list
    let sx = (origin & 0xFFFFu) * TILE + lid.x;
    let sy = (origin >> 16u) * TILE + strip * 2u + lid.y;
    let x = i32(sx / SCALE);
    let y = i32(sy / SCALE);
    let k = (sy % SCALE) * SCALE + sx % SCALE;
    let px = f32(x) + f32(sx % SCALE) / f32(SCALE);
    let py = f32(y) + f32(sy % SCALE) / f32(SCALE);
    let first = data[at];
    let count = data[at + select(2u, 1u, STRIPS)] - first;
    let lists = prm(4u);
    let prims = prm(1u);
    let setups = prm(2u);
    snapshot_lo = prm(5u);
    snapshot_hi = prm(6u);
    snapshot_stride = max(prm(7u), 1u);
    snapshot_run = prm(8u);
    snapshot_inv = 1.0 / f32(snapshot_stride);
    mean_lo = prm(24u);
    mean_hi = prm(25u);
    mean_at = prm(26u);
    let mips = prm(9u);
    alias_serial = prm(11u);
    // Every set-up of a batch has the same frame and depth buffer: the batch key (gpu.cpp, cache.key) is FRAME's base, width and format and
    // ZBUF's base and format, the only inputs of a set-up's frame and depth format words (30 to 39, fmt_words). So the pixel's frame and depth
    // places are worked out once here, from the batch's first set-up, instead of on every change of set-up.
    pix_fl = addr(fmt_at(setups + 30u), u32(x), u32(y));
    pix_zl = addr(fmt_at(setups + 35u), u32(x), u32(y));
    // The pixel's place packed as a shape box is (x | y << 16): a box word minus it, or it minus a box word, has its bit 15 or 31 set exactly
    // when that side of the box excludes the pixel (all values are below 2048, a box is never empty, and a borrow out of the low half only
    // happens when the low half already says "outside").
    let xy = u32(x) | (u32(y) << 16u);
    for (var h = first; h < first + count; h = h + 1u) {
        let p = prims + ((data[lists + (h >> 1u)] >> ((h & 1u) * 16u)) & 0xFFFFu) * PRIM_WORDS;
        let lo = data[p + 2u];
        let hi = data[p + 3u];
        if ((((xy - lo) | (hi - xy)) & 0x80008000u) != 0u) {
            continue;
        }
        // The set-up is read again for every shape that reaches the pixel, not kept from the shape before: its words are the same for the whole
        // group of threads and come from the cache, while a set-up kept across the loop (with the index it belongs to) cost the Intel compiler
        // more than the reads (draw program 5 to 6 % faster in the God of War fights).
        let si = data[p];
        var s = load_setup(setups + si * SETUP_WORDS);
        if (HAS_MIP && mips != 0xFFFFFFFFu) {
            s.mip_at = mips + si * MIP_WORDS;
            s.mip = data[s.mip_at];
        }
//G        mark = select(0u, (p + 1u) | (prm(16u) << 24u), (data[p + 1u] & 0x200u) != 0u && p < 0xFFFFFFu);
        shade_at(p, s, x, y, k, px, py);
    }
    if (alias_written) {  // a shared batch (depth_at): the pixel's depth goes to the batch's list, zmerge writes it
        let cx = sx - prm(12u);
        let cy = sy - prm(13u);
        if (cx < prm(14u) && cy < prm(15u)) {
            let at = prm(10u) + (cy * prm(14u) + cx) * 2u;
            scratch[at] = alias_z;
            scratch[at + 1u] = alias_serial;
        }
    }
}
