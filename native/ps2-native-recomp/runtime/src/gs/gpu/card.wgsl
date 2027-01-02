// The parts of the card's drawing program that are its own (card.inl puts them together with the functions of gs.wgsl: texture, colour,
// fog and edges are the painter's own code, so both draw the same). The card finds the pixels of a shape, tests and writes the depth and
// blends; nothing is sorted into tiles.
override SOFT: u32 = 0u;     // 1: only the pixels whose alpha test fails and that then give colour without depth (drawn after the others of their run)

var<private> card_c: vec4<i32>;
var<private> card_z: u32 = 0u;
var<private> card_hit: bool = false;

// The card tests the depth; the scissor is all that is left of gs.wgsl's early()
fn early(s: Setup, x: i32, y: i32, k: u32, zin: u32) -> bool {
    return !(x < s.scax0 || x > s.scax1 || y < s.scay0 || y > s.scay1);
}

struct CardCorner {
    @builtin(position) at: vec4<f32>,
    @location(0) @interpolate(flat) p: u32,
}

fn card_place(x: f32, y: f32, z: f32) -> vec4<f32> {
    return vec4<f32>(x / f32(prm(28u)) * 2.0 - 1.0, 1.0 - y / f32(prm(29u)) * 2.0, min(1.0, (z + 2.0) / 16777216.0), 1.0);
}

// Six corners a shape. A triangle uses three: its samples lie at the top left of the card's (0.5 further on), and its corners stay exact.
// A sprite, and the half of an upright rectangle (shade_at decides such ones by the console's pixels), is its box; shade_at throws away
// what does not belong to it.
// A shape of which nothing is left within the game's scissor (its box ends before it begins): a menu that waits beside the screen, say. The painter puts it into no tile. Here it would go
// through the card in its full size, with every sample thrown away again: 119 ms of 121 in the menu of Xtreme Mode (1.7).
fn card_hidden(p: u32) -> bool {
    let lo = data[p + 2u];
    let hi = data[p + 3u];
    return (hi & 0xFFFFu) < (lo & 0xFFFFu) || (hi >> 16u) < (lo >> 16u);
}

@vertex
fn vs_card(@builtin(vertex_index) i: u32) -> CardCorner {
    let p = prm(1u) + i / 6u * PRIM_WORDS;
    let n = i % 6u;
    var out: CardCorner;
    out.p = p;
    if (card_hidden(p)) {
        out.at = vec4<f32>(-2.0, -2.0, 0.5, 1.0);
        return out;
    }
    var x = array<f32, 3>(fat(p + 4u), fat(p + 6u), fat(p + 8u));
    var y = array<f32, 3>(fat(p + 5u), fat(p + 7u), fat(p + 9u));
    let flags = data[prm(2u) + data[p] * SETUP_WORDS];
    let upright = SCALE > 1u && (flags & F_TME) != 0u && fat(p + 25u) == 0.0 && fat(p + 26u) == 0.0 &&
        (y[0] == y[1] || y[1] == y[2] || y[2] == y[0]) && (x[0] == x[1] || x[1] == x[2] || x[2] == x[0]);
    if ((data[p + 1u] & 0xFFu) == 0u && !upright) {
        let c = select(n, 0u, n > 2u);
        out.at = card_place(x[c] * f32(SCALE) + 0.5, y[c] * f32(SCALE) + 0.5, f32(data[p + 24u]) + select(0.0, fat(p + 24u + c), c != 0u));
        return out;
    }
    let lo = data[p + 2u];
    let hi = data[p + 3u];
    let right = n == 1u || n == 2u || n == 4u;
    let low = n == 2u || n == 4u || n == 5u;
    out.at = card_place(f32(select(lo & 0xFFFFu, (hi & 0xFFFFu) + 1u, right) * SCALE), f32(select(lo >> 16u, (hi >> 16u) + 1u, low) * SCALE), f32(data[p + 24u]));
    return out;
}


// Finer depth (gs.wgsl, deep): the console's memory has it in steps of an eighth far away. In the card's own depth it is the console's number with its fraction, a straight line as the card wants it.
fn card_whole(z: u32) -> f32 {
    if (prm(21u) == 0u) {
        return f32(z);
    }
    if (z < 8192u) {
        return f32(z) / 8.0;
    }
    if (z < 48128u) {
        return f32(z) - 7168.0;
    }
    if (z < 57344u) {
        return 40960.0 + ceil(f32(z - 48128u) * 16.0 / 9.0);
    }
    return f32(z);
}

// The depth a pixel is tested with and leaves behind
fn card_depth_of(z: f32) -> f32 {
    if (prm(21u) != 0u && z < 1024.0) {
        return floor(z * 8.0) / 8.0;
    }
    return floor(z);
}

// ---- Triangles with a texture the card keeps as one of its own (card.inl, "The game's textures"). Everything a pixel needs comes from the corners, nothing is looked up in memory.
@group(1) @binding(0) var card_smooth: sampler;
@group(1) @binding(1) var card_64: texture_2d_array<f32>;
@group(1) @binding(2) var card_128: texture_2d_array<f32>;
@group(1) @binding(3) var card_256: texture_2d_array<f32>;
@group(1) @binding(4) var card_512: texture_2d_array<f32>;
@group(1) @binding(5) var card_1024: texture_2d_array<f32>;

struct QuickCorner {
    @builtin(position) at: vec4<f32>,
    @location(0) @interpolate(linear) color: vec4<f32>,
    @location(1) @interpolate(linear) tex: vec4<f32>,
    @location(2) @interpolate(linear) z: f32,
    @location(3) @interpolate(flat) a: vec4<u32>,  // flags and alpha reference and fix, modes, fog colour, texture (the top bit: nothing of the shape can fail the alpha test)
    @location(4) @interpolate(flat) b: vec4<u32>,  // clamping across and down, scissor across and down
    @location(5) @interpolate(flat) mip: u32,      // how a level is chosen (make_mip in gpu.cpp), 0: there is only one
    @location(7) @interpolate(flat) p: u32,
    @location(6) @interpolate(flat) own: vec4<f32>,  // the half of an upright rectangle: the texels that are its own, across and down
}

@vertex
fn vs_quick(@builtin(vertex_index) i: u32) -> QuickCorner {
    let p = prm(1u) + i / 6u * PRIM_WORDS;
    let c = select(i % 6u, 0u, i % 6u > 2u);
    let s = prm(2u) + data[p] * SETUP_WORDS;
    if (card_hidden(p)) {
        var none: QuickCorner;
        none.at = vec4<f32>(-2.0, -2.0, 0.5, 1.0);
        return none;
    }
    var z = f32(data[p + 24u]) + select(0.0, fat(p + 24u + c), c != 0u);
    if (prm(21u) != 0u) {
        z = z + part_of(p, c);
    }
    var out: QuickCorner;
    out.at = card_place(fat(p + 4u + c * 2u) * f32(SCALE) + 0.5, fat(p + 5u + c * 2u) * f32(SCALE) + 0.5, z);
    out.p = p;
    out.color = vertex_attr(p, c);
    out.tex = vertex_tex(p, c);
    out.z = z;
    out.a = vec4<u32>((data[s] & 0xFFFFu) | (data[s + 8u] << 16u) | (data[s + 9u] << 24u), data[s + 7u], data[s + 21u], data[prm(26u) + data[p]] | ((data[p + 27u] & 8u) << 28u) | select(0u, 0x80000000u, (data[s] & 64u) == 0u || (data[s + 7u] & 7u) == 1u));
    out.b = vec4<u32>(data[s + 18u], data[s + 19u], data[s + 10u], data[s + 11u]);
    out.mip = 0u;
    if (prm(9u) != 0xFFFFFFFFu) {
        out.mip = data[prm(9u) + data[p] * MIP_WORDS];
    }
    out.own = vec4<f32>(-1e9, 1e9, -1e9, 1e9);
    // The half of an upright rectangle at one depth, a piece of a 2D picture: shade_at in gs.wgsl says why it is drawn by the console's whole pixels and reads nothing beside its own texels. Here the
    // same is done at the corners: they go to the whole pixels, and what they carry along with them.
    var x = array<f32, 3>(fat(p + 4u), fat(p + 6u), fat(p + 8u));
    var y = array<f32, 3>(fat(p + 5u), fat(p + 7u), fat(p + 9u));
    let flags = data[s];
    if (SCALE > 1u && (data[p + 1u] & 0x2000u) == 0u && (flags & F_TME) != 0u && fat(p + 25u) == 0.0 && fat(p + 26u) == 0.0 &&
        (y[0] == y[1] || y[1] == y[2] || y[2] == y[0]) && (x[0] == x[1] || x[1] == x[2] || x[2] == x[0])) {
        let inv = fat(p + 10u);
        let v0 = vertex_tex(p, 0u);
        let v1 = vertex_tex(p, 1u);
        let v2 = vertex_tex(p, 2u);
        let right = ((y[1] - y[2]) * v0 + (y[2] - y[0]) * v1 + (y[0] - y[1]) * v2) * inv;
        let down = ((x[2] - x[1]) * v0 + (x[0] - x[2]) * v1 + (x[1] - x[0]) * v2) * inv;
        let whole = vec2<f32>(ceil(x[c]), half_line(y[c]));
        out.at = card_place(whole.x * f32(SCALE), whole.y * f32(SCALE), z);
        var bilinear = (flags & F_BILINEAR) != 0u;
        // a sample is worked out at its top left, one that is read smoothly at its own place in the console's pixel
        let place = whole - vec2<f32>(x[c], y[c]) - 0.5 / f32(SCALE) + select(0.0, 0.5 / f32(SCALE) - 0.5, bilinear);
        out.tex = out.tex + right * place.x + down * place.y;
        var size = vec2<f32>(0.0625);
        if ((flags & F_FST) == 0u) {
            size = vec2<f32>(f32(1u << (data[s + 15u] & 0xFFu)), f32(1u << (data[s + 15u] >> 8u))) / select(v0.z, 1.0, v0.z == 0.0);
        }
        if (EDGE_CLAMP) {
            let rx = vec2<f32>(min(x[0], min(x[1], x[2])), max(x[0], max(x[1], x[2])));
            let ry = vec2<f32>(min(y[0], min(y[1], y[2])), max(y[0], max(y[1], y[2])));
            let du = right.xy * size;
            let dv = down.xy * size;
            if (abs(du.y) < 0.001 && abs(dv.x) < 0.001) {
                let tx = v0.x * size.x + du.x * (rx - x[0]);
                let ty = v0.y * size.y + dv.y * (ry - y[0]);
                let wide = own_span(rx.x, rx.y, tx.x, tx.y);
                let high = own_lines(ry.x, ry.y, ty.x, ty.y);
                let a = v0.x * size.x + du.x * (wide - x[0]);
                let b = v0.y * size.y + dv.y * (high - y[0]);
                out.own = vec4<f32>(min(a.x, a.y), max(a.x, a.y), min(b.x, b.y), max(b.x, b.y));
            } else {  // a picture turned by a quarter: its texels run the other way
                let tx = v0.y * size.y + du.y * (rx - x[0]);
                let ty = v0.x * size.x + dv.x * (ry - y[0]);
                let wide = own_span(rx.x, rx.y, tx.x, tx.y);
                let high = own_lines(ry.x, ry.y, ty.x, ty.y);
                let a = v0.y * size.y + du.y * (wide - x[0]);
                let b = v0.x * size.x + dv.x * (high - y[0]);
                out.own = vec4<f32>(min(b.x, b.y), max(b.x, b.y), min(a.x, a.y), max(a.x, a.y));
            }
        }
    }
    return out;
}

var<private> quick: vec4<u32>;  // texture, clamping across, down
var<private> quick_own: vec4<f32>;
var<private> quick_dx: vec2<f32>;  // how far the place on the texture (as a part of it) moves from one sample to the next
var<private> quick_dy: vec2<f32>;

fn quick_load(class_: u32, layer: u32, x: i32, y: i32) -> vec4<f32> {
    switch class_ {
        case 0u { return textureLoad(card_64, vec2<i32>(x, y), layer, 0); }
        case 1u { return textureLoad(card_128, vec2<i32>(x, y), layer, 0); }
        case 2u { return textureLoad(card_256, vec2<i32>(x, y), layer, 0); }
        case 3u { return textureLoad(card_512, vec2<i32>(x, y), layer, 0); }
        default { return textureLoad(card_1024, vec2<i32>(x, y), layer, 0); }
    }
}

// A texture of which a part repeats (soldiers): the card cannot go round within a part, so the four texels are found one by one
fn quick_part(s: Setup, at: vec2<f32>, class_: u32, layer: u32, mu: u32, mv: u32) -> u32 {
    let smooth_ = has(s, F_BILINEAR);
    let place = select(at, at - 0.5, smooth_);
    let first = floor(place);
    let x = wrap_coord(i32(first.x), 1 << s.tw, mu, quick.y & 0xFFFFu, quick.y >> 16u);
    let y = wrap_coord(i32(first.y), 1 << s.th, mv, quick.z & 0xFFFFu, quick.z >> 16u);
    if (!smooth_) {
        return pack4x8unorm(quick_load(class_, layer, x, y));
    }
    let x1 = wrap_coord(i32(first.x) + 1, 1 << s.tw, mu, quick.y & 0xFFFFu, quick.y >> 16u);
    let y1 = wrap_coord(i32(first.y) + 1, 1 << s.th, mv, quick.z & 0xFFFFu, quick.z >> 16u);
    let f = place - first;
    if (quick_own.x > -1e8 && by_alpha(s)) {
        return pack4x8unorm(blend_seen(quick_load(class_, layer, x, y), quick_load(class_, layer, x1, y), quick_load(class_, layer, x, y1), quick_load(class_, layer, x1, y1), f.x, f.y));
    }
    return pack4x8unorm(mix(mix(quick_load(class_, layer, x, y), quick_load(class_, layer, x1, y), f.x), mix(quick_load(class_, layer, x, y1), quick_load(class_, layer, x1, y1), f.x), f.y));
}

fn quick_texel(s: Setup, u_in: f32, v_in: f32, q: f32) -> u32 {
    let what = quick.x;
    let layer = what & 0x3FFu;
    let class_ = (what >> 10u) & 7u;
    let size = f32(64u << class_);
    var at = clamp(vec2<f32>(u_in, v_in), quick_own.xz, quick_own.yw);
    var smooth_ = has(s, F_BILINEAR);
    let mu = mode(s, 24u, 2u);
    let mv = mode(s, 26u, 2u);
    if (mu == 3u || mv == 3u || (quick_own.x > -1e8 && smooth_ && s.mip == 0u && by_alpha(s))) {  // (a 2D piece: blend_seen in gs.wgsl)
        return quick_part(s, at, class_, layer, mu, mv);
    }
    var lod = 0.0;
    if (s.mip != 0u) {
        let p = mip_pick(s, q);
        lod = f32(p.level) + p.frac;
        smooth_ = p.linear != 0u;
    }
    let step = exp2(ceil(lod));  // a texel of the smaller level that is read, in texels of the largest
    let whole = vec2<f32>(f32(1u << ((what >> 16u) & 15u)), f32(1u << ((what >> 20u) & 15u)));
    if (!smooth_) {
        at = (floor(at / step) + 0.5) * step;
    }
    if (mu == 1u) {
        at.x = clamp(at.x, 0.5 * step, max(whole.x - 0.5 * step, 0.5 * step));
    } else if (mu == 2u) {
        at.x = clamp(at.x, f32(quick.y & 0xFFFFu) + 0.5, f32(quick.y >> 16u) + 0.5);
    }
    if (mv == 1u) {
        at.y = clamp(at.y, 0.5 * step, max(whole.y - 0.5 * step, 0.5 * step));
    } else if (mv == 2u) {
        at.y = clamp(at.y, f32(quick.z & 0xFFFFu) + 0.5, f32(quick.z >> 16u) + 0.5);
    }
    var c: vec4<f32>;
    let uv = at / size;
    if (prm(20u) != 0u && quick_own.x < -1e8) {  // the texture filter of today: the card finds the level and reads along the slant
        let dx = quick_dx * whole / size;
        let dy = quick_dy * whole / size;
        switch class_ {
            case 0u { c = textureSampleGrad(card_64, card_smooth, uv, layer, dx, dy); }
            case 1u { c = textureSampleGrad(card_128, card_smooth, uv, layer, dx, dy); }
            case 2u { c = textureSampleGrad(card_256, card_smooth, uv, layer, dx, dy); }
            case 3u { c = textureSampleGrad(card_512, card_smooth, uv, layer, dx, dy); }
            default { c = textureSampleGrad(card_1024, card_smooth, uv, layer, dx, dy); }
        }
        return pack4x8unorm(c);
    }
    switch class_ {
        case 0u { c = textureSampleLevel(card_64, card_smooth, uv, layer, lod); }
        case 1u { c = textureSampleLevel(card_128, card_smooth, uv, layer, lod); }
        case 2u { c = textureSampleLevel(card_256, card_smooth, uv, layer, lod); }
        case 3u { c = textureSampleLevel(card_512, card_smooth, uv, layer, lod); }
        default { c = textureSampleLevel(card_1024, card_smooth, uv, layer, lod); }
    }
    return pack4x8unorm(c);
}

struct CardPixel {
    @location(0) @blend_src(0) color: vec4<f32>,
    @location(0) @blend_src(1) under: vec4<f32>,
    @builtin(frag_depth) depth: f32,
}

// What gs.wgsl's plot (here plot_quick: its texture comes from quick_texel) needs of a set-up
@fragment
fn fs_quick(in: QuickCorner) -> CardPixel {
    return quick_pixel(in);
}

fn quick_pixel(in: QuickCorner) -> CardPixel {
    var s: Setup;
    let size = vec2<f32>(f32(16u << ((in.a.w >> 16u) & 15u)), f32(16u << ((in.a.w >> 20u) & 15u)));
    let spot = select(in.tex.xy / in.tex.z, in.tex.xy / size, (in.a.x & F_FST) != 0u);
    quick_dx = dpdx(spot);
    quick_dy = dpdy(spot);
    s.flags = in.a.x & 0xFFFFu;
    s.aref = (in.a.x >> 16u) & 0xFFu;
    s.fix = in.a.x >> 24u;
    s.modes = in.a.y;
    s.fogcol = in.a.z;
    s.tw = (in.a.w >> 16u) & 15u;
    s.th = (in.a.w >> 20u) & 15u;
    s.zmax = prm(27u);
    s.mip = in.mip;
    quick = vec4<u32>(in.a.w, in.b.x, in.b.y, 0u);
    quick_own = in.own;
    let x = u32(in.at.x) / SCALE;
    let y = u32(in.at.y) / SCALE;
    if (x < (in.b.z & 0xFFFFu) || x > (in.b.z >> 16u) || y < (in.b.w & 0xFFFFu) || y > (in.b.w >> 16u)) {
        discard;
    }
    // (a hair more before what the card interpolated is cut to whole numbers: a value that is the same at every corner must not become the one below)
    let c = in.color + 0.002;
    steady_at = vec3<f32>((in.at.xy - 0.5) / f32(SCALE), in.z);
    plot_quick(s, 0, 0, 0u, Attr(c.x, c.y, c.z, c.w, in.tex.x, in.tex.y, in.tex.z, in.tex.w + 0.002, 0u));
    if (!card_hit) {
        discard;
    }
    return card_blend(s, card_depth_of(min(max(in.z + 0.002, 0.0), f32(s.zmax))));
}

@fragment
fn fs_card(in: CardCorner) -> CardPixel {
    return card_pixel(in);
}

fn card_pixel(in: CardCorner) -> CardPixel {
    let sx = u32(in.at.x);
    let sy = u32(in.at.y);
    let x = i32(sx / SCALE);
    let y = i32(sy / SCALE);
    let si = data[in.p];
    var s = load_setup(prm(2u) + si * SETUP_WORDS);
    if (HAS_MIP && prm(9u) != 0xFFFFFFFFu) {
        s.mip_at = prm(9u) + si * MIP_WORDS;
        s.mip = data[s.mip_at];
    }
    shade_at(in.p, s, x, y, (sy % SCALE) * SCALE + sx % SCALE, f32(x) + f32(sx % SCALE) / f32(SCALE), f32(y) + f32(sy % SCALE) / f32(SCALE));
    if (!card_hit) {
        discard;
    }
    return card_blend(s, card_whole(card_z));
}

// ---- What is drawn over the land and the people, once more for the depth of field (e_veil_first in enhance.wgsl): how much of a place it covers, and how blurred it is there.
// And the displays, for programs like ReShade (depth_share.cpp): how much of a place they cover. Only what lies from a depth on (prm 33) counts
struct CardVeil {
    @location(0) veil: vec4<f32>,
    @builtin(frag_depth) depth: f32,
}

fn card_veil(p: CardPixel) -> CardVeil {
    let light = max(p.color.x, max(p.color.y, p.color.z));  // of what only adds to what is there: as much as it is bright
    let cover = clamp(max(1.0 - p.under.x, light * p.under.x), 0.0, 1.0);
    let z = p.depth * 16777216.0;
    if (z < f32(prm(33u))) {
        discard;
    }
    let near = (z - bitcast<f32>(prm(30u))) / bitcast<f32>(prm(31u));  // one through its distance
    var blur = 0.0;
    if (near > 1.0e-7) {
        let x = clamp((1.0 - bitcast<f32>(prm(32u)) * near) * 1.3, 0.0, 1.0);  // (e_blur_of)
        blur = x * x * (3.0 - 2.0 * x);
    }
    return CardVeil(vec4<f32>(blur * cover, 0.0, 0.0, cover), p.depth);
}

@fragment
fn fs_quick_veil(in: QuickCorner) -> CardVeil {
    return card_veil(quick_pixel(in));
}

@fragment
fn fs_card_veil(in: CardCorner) -> CardVeil {
    return card_veil(card_pixel(in));
}

// ---- Which shape every sample shows, for the enhanced graphics (enhance.cpp): the shapes that wrote depth once more, against the depth they left behind
struct CardMark {
    @location(0) mark: u32,
    @builtin(frag_depth) depth: f32,
}

@fragment
fn fs_quick_marks(in: QuickCorner) -> CardMark {
    let x = u32(in.at.x) / SCALE;
    let y = u32(in.at.y) / SCALE;
    if (x < (in.b.z & 0xFFFFu) || x > (in.b.z >> 16u) || y < (in.b.w & 0xFFFFu) || y > (in.b.w >> 16u)) {
        discard;
    }
    var s: Setup;
    s.zmax = prm(27u);
    let size = vec2<f32>(f32(16u << ((in.a.w >> 16u) & 15u)), f32(16u << ((in.a.w >> 20u) & 15u)));
    let spot = select(in.tex.xy / in.tex.z, in.tex.xy / size, (in.a.x & F_FST) != 0u);
    quick_dx = dpdx(spot);
    quick_dy = dpdy(spot);
    if ((in.a.w & 0x80000000u) == 0u) {  // (else: nothing of it can fail the alpha test, card_batch knows. Then what it looks like does not matter here)
        s.flags = in.a.x & 0xFFFFu;
        s.aref = (in.a.x >> 16u) & 0xFFu;
        s.fix = in.a.x >> 24u;
        s.modes = in.a.y;
        s.fogcol = in.a.z;
        s.tw = (in.a.w >> 16u) & 15u;
        s.th = (in.a.w >> 20u) & 15u;
        s.mip = in.mip;
        quick = vec4<u32>(in.a.w, in.b.x, in.b.y, 0u);
        quick_own = in.own;
        // (a hair more before what the card interpolated is cut to whole numbers: a value that is the same at every corner must not become the one below)
        let c = in.color + 0.002;
        plot_quick(s, 0, 0, 0u, Attr(c.x, c.y, c.z, c.w, in.tex.x, in.tex.y, in.tex.z, in.tex.w + 0.002, 0u));
        if (!card_hit) {
            discard;
        }
    }
    var mark = 0u;
    if ((data[in.p + 1u] & 0x200u) != 0u && in.p < 0xFFFFFFu) {
        mark = (in.p + 1u) | (prm(16u) << 24u);
    }
    return CardMark(mark, card_depth_of(min(max(in.z + 0.002, 0.0), f32(s.zmax))) / 16777216.0);
}

@fragment
fn fs_card_marks(in: CardCorner) -> CardMark {
    let sx = u32(in.at.x);
    let sy = u32(in.at.y);
    let x = i32(sx / SCALE);
    let y = i32(sy / SCALE);
    let si = data[in.p];
    var s = load_setup(prm(2u) + si * SETUP_WORDS);
    if (HAS_MIP && prm(9u) != 0xFFFFFFFFu) {
        s.mip_at = prm(9u) + si * MIP_WORDS;
        s.mip = data[s.mip_at];
    }
    shade_at(in.p, s, x, y, (sy % SCALE) * SCALE + sx % SCALE, f32(x) + f32(sx % SCALE) / f32(SCALE), f32(y) + f32(sy % SCALE) / f32(SCALE));
    if (!card_hit) {
        discard;
    }
    var mark = 0u;
    if ((data[in.p + 1u] & 0x200u) != 0u && in.p < 0xFFFFFFu) {
        mark = (in.p + 1u) | (prm(16u) << 24u);
    }
    return CardMark(mark, card_whole(card_z) / 16777216.0);
}

fn card_blend(s: Setup, depth: f32) -> CardPixel {
    // The console's sum is ((A - B) * C >> 7) + D, the card's: color (plus or minus) under * what is there. Where all or nothing of what is
    // there comes in, the whole number is made here, as the console does; for a share of it the card rounds to the nearest, and half a
    // step less makes that the number below.
    var c = vec3<f32>(card_c.xyz & vec3<i32>(255));
    var under = 0.0;
    if (has(s, F_ABE) && mode(s, 12u, 2u) != mode(s, 14u, 2u)) {
        let a = mode(s, 12u, 2u);
        let b = mode(s, 14u, 2u);
        let d = mode(s, 18u, 2u);
        let share = select(f32(card_c.w), f32(s.fix), mode(s, 16u, 2u) != 0u) / 128.0;
        if (a == 0u && b == 1u) {         // (Cs - Cd) * C + Cd
            c = c * share - 0.35;
            under = 1.0 - share;
        } else if (a == 1u && b == 0u) {  // (Cd - Cs) * C + Cs
            c = c * (1.0 - share) - 0.35;
            under = share;
        } else {
            under = select(0.0, 1.0, d == 1u);
            if (a == 2u) {                // Cd - Cs * C
                c = ceil(c * share);
            } else {                      // Cs * C, and that + Cd
                c = floor(c * share);
            }
        }
    }
    return CardPixel(vec4<f32>(c, f32(card_c.w & 255)) / 255.0, vec4<f32>(under), depth / 16777216.0);
}

struct CardLoaded {
    @location(0) color: vec4<f32>,
    @builtin(frag_depth) depth: f32,
}

@vertex
fn vs_card_load(@builtin(vertex_index) i: u32) -> @builtin(position) vec4<f32> {
    return vec4<f32>(select(-1.0, 3.0, i == 1u), select(-1.0, 3.0, i == 2u), 0.5, 1.0);
}

@fragment
fn fs_card_load(@builtin(position) at: vec4<f32>) -> CardLoaded {
    let sx = u32(at.x);
    let sy = u32(at.y);
    let k = (sy % SCALE) * SCALE + sx % SCALE;
    let c = load_at(addr(fmt_at(prm(2u) + 30u), sx / SCALE, sy / SCALE), k);
    let z = load_at(addr(fmt_at(prm(2u) + 35u), sx / SCALE, sy / SCALE), k);
    return CardLoaded(unpack4x8unorm(c), card_whole(z) / 16777216.0);
}
