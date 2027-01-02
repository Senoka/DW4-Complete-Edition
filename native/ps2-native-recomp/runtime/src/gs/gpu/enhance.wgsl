
// Enhanced graphics (enhance.cpp). This text follows gs.wgsl and uses its functions; names of its own begin with e_ or are entry points.
//
// Units: a "sample" is a dot of the picture as it is kept (SCALE x SCALE for each of the console's pixels), a "distance" is what the game divides by.

struct EnhanceView {
    size: vec4<u32>,         // samples across, down; the scene's first shape record in `data`, how many
    area: vec4<u32>,         // the picture of this view in samples: from x, y to x, y (not included)
    frame: vec4<u32>,        // where the picture lies: Fmt's base, per_row, table, bits
    more: vec4<u32>,         // Fmt's mask; the serial of this submit; what to show instead (tests); the number of the picture
    eye: vec4<f32>,          // where the camera stands; w: the depth value of what is endlessly far away
    ray_x: vec4<f32>,        // a point = eye + distance * (ray_x * x + ray_y * y + ray_0), x and y in pixels; w: depth value = eye.w + ray_x.w / distance
    ray_y: vec4<f32>,
    ray_0: vec4<f32>,
    to_x: vec4<f32>,         // and back: dot(to_x, point) = x * distance, dot(to_w, point) = distance
    to_y: vec4<f32>,
    to_w: vec4<f32>,
    sun: vec4<f32>,          // the way to the sun; w: the height of a person
    sun_colour: vec4<f32>,   // w: how bright flat ground in the sun is on average (for the balance)
    sky_colour: vec4<f32>,   // w: samples of a shadow map
    up: vec4<f32>,
    reach: vec4<f32>,        // how far away each shadow map ends; the fourth is there only when one sees further than the third, else it ends there too
    texel: vec4<f32>,        // how large a dot of each map is in the world
    shadow: vec4<f32>,       // how dark; softness; taps; reach of the short search in the picture
    ambient: vec4<f32>,      // how dark; radius; slices; steps
    light: vec4<f32>,        // strength of sun and sky; of highlights; of light that comes back; of the edge light
    relief: vec4<f32>,
    glow: vec4<f32>,         // strength; from which brightness on; width; rays
    tone: vec4<f32>,         // contrast; saturation; warmth; how much of it
    finish: vec4<f32>,       // sharpness; smooth edges
    sun_at: vec4<f32>,       // where the sun is in the picture, in parts of it; w: how far it is in front of the camera
    light_more: vec4<f32>,   // the balance: what shadows and dark corners take away, everything gets back a little of; w: rows this picture lies lower (e_row)
    maps: array<mat4x4<f32>, 4>,
    // The maps are kept from picture to picture (e_map_moves): across, down and toward the sun in the world, w of the first: how deep a map is
    map_side: vec4<f32>,
    map_over: vec4<f32>,
    map_area: array<vec4<f32>, 4>,  // of each: its middle across and down, half its width, where its depth 0 lies
    map_move: array<vec4<f32>, 4>,  // since the last picture: dots across, down, depth; w: 1 begin anew
    field: vec4<f32>,        // the map of the grass: its middle, how large a cell is, the height its heights are counted from
    field_x: vec4<f32>,      // its sides in the world; w: how much of the sun the grass takes, and of the sky
    field_y: vec4<f32>,
    lens: vec4<f32>,         // depth of field: from how far away on; the largest spot, in rows of dots; how much wider than high a dot is; places looked at
    steady: vec4<f32>,       // fog by the real distance (gs.wgsl, steady): from where in the world, and w + steady_by.x / (distance + steady_by.y) is the curve; steady_by.x 0: the corners' own fog
    steady_by: vec4<f32>,
}

@group(0) @binding(8) var<storage, read_write> e_marks: array<u32>;         // see "//G" in gs.wgsl
@group(0) @binding(9) var<storage, read_write> e_weld: array<atomic<u32>>;  // corners that lie in one place, and the directions of all surfaces that meet there
@group(0) @binding(10) var<storage, read> e_setups: array<u32>;             // of each batch of the scene: where its set-ups start in `data`

@group(1) @binding(0) var<uniform> e: EnhanceView;
@group(1) @binding(1) var e_surface_out: texture_storage_2d<rgba16float, write>;  // xyz the way a surface faces, w: 1 no fog .. 0, and 2 more for people
@group(1) @binding(2) var e_distance_out: texture_storage_2d<r32float, write>;    // 0: nothing of the scene
@group(1) @binding(3) var e_colour_out: texture_storage_2d<rgba16float, write>;
@group(1) @binding(22) var e_blocks_out: texture_storage_2d<r32float, write>;   // the distance again, but 0 where grass stands: what can stand in the light of a place
@group(1) @binding(23) var e_blocks: texture_2d<f32>;
@group(1) @binding(4) var e_surface: texture_2d<f32>;
@group(1) @binding(5) var e_distance: texture_2d<f32>;
@group(1) @binding(6) var e_colour: texture_2d<f32>;
@group(1) @binding(7) var e_ambient: texture_2d<f32>;
@group(1) @binding(8) var e_maps: texture_depth_2d_array;
@group(1) @binding(9) var e_compare: sampler_comparison;
@group(1) @binding(10) var e_smooth: sampler;
@group(1) @binding(11) var e_glow: texture_2d<f32>;

const E_IN_SCENE: u32 = 0x200u;
const E_PEOPLE: u32 = 0x400u;
const E_PERSPECTIVE: u32 = 0x800u;
const E_ODD: u32 = 0x1000u;
const E_WELDS: u32 = 1048576u;  // places, four words each: whose it is, and the sum of the directions; behind all else a fifth: how much meets there (E_WELD_ALL)

fn e_place(px: f32, py: f32, distance: f32) -> vec3<f32> {
    return e.eye.xyz + distance * (e.ray_x.xyz * px + e.ray_y.xyz * py + e.ray_0.xyz);
}

fn e_z(p: u32, n: u32) -> f32 {
    var z = f32(data[p + 24u]);
    if (n > 0u) {
        z = z + fat(p + 24u + n);
    }
    return z + f32((data[p + 27u] >> (8u + n * 4u)) & 15u) / 16.0;  // (Vertex::part)
}

// One through the distance of a corner of the shape at p, exactly where the game tells it, else from its depth value
fn e_near(p: u32, n: u32) -> f32 {
    if ((data[p + 1u] & E_PERSPECTIVE) != 0u) {
        return fat(p + 17u + n * 3u);
    }
    return max((e_z(p, n) - e.eye.w) / e.ray_x.w, 1.0e-7);
}

fn e_corner(p: u32, n: u32) -> vec3<f32> {
    return e_place(fat(p + 4u + n * 2u), fat(p + 5u + n * 2u), 1.0 / e_near(p, n));
}

fn e_frame_fmt() -> Fmt {
    return Fmt(e.frame.x, e.frame.y, e.frame.z, e.frame.w, e.more.x);
}

// ---------------------------------------------------------------- smooth directions

fn e_corner_key(p: u32, n: u32) -> u32 {
    let x = u32(i32(fat(p + 4u + n * 2u) * 16.0) + 65536);
    let y = u32(i32(fat(p + 5u + n * 2u) * 16.0) + 65536);
    var h = x * 0x9E3779B1u ^ (y * 0x85EBCA77u + (y >> 7u));
    h = (h ^ (h >> 15u)) * 0xC2B2AE3Du + u32(e_z(p, n) * 16.0);
    h = (h ^ (h >> 13u)) * 0x27D4EB2Fu;
    return max(h ^ (h >> 16u), 1u);
}

fn e_turned(p: u32, a: vec3<f32>, b: vec3<f32>, c: vec3<f32>) -> vec3<f32> {
    var n = cross(b - a, c - a);
    let l = length(n);
    if (l < 1.0e-9) {
        return vec3<f32>(0.0);
    }
    n = n / l;
    if ((data[p + 1u] & E_ODD) != 0u) {
        n = -n;
    }
    return n;
}

@compute @workgroup_size(64)
fn e_weld_clear(@builtin(global_invocation_id) gid: vec3<u32>) {
    let i = gid.x + gid.y * 64u * 1024u;
    if (i < arrayLength(&e_weld)) {
        atomicStore(&e_weld[i], 0u);
    }
}

// Every corner adds the direction of its triangle, weighted by its angle there, to the place it lies in
@compute @workgroup_size(64)
fn e_weld_add(@builtin(global_invocation_id) gid: vec3<u32>) {
    let i = gid.x + gid.y * 64u * 1024u;
    if (i >= e.size.w) {
        return;
    }
    let p = e.size.z + i * PRIM_WORDS;
    if ((data[p + 1u] & (E_IN_SCENE | 0xFFu)) != E_IN_SCENE) {
        return;
    }
    let a = e_corner(p, 0u);
    let b = e_corner(p, 1u);
    let c = e_corner(p, 2u);
    let n = e_turned(p, a, b, c);
    if (dot(n, n) < 0.5) {
        return;
    }
    let ab = normalize(b - a);
    let bc = normalize(c - b);
    let ca = normalize(a - c);
    let angles = acos(clamp(vec3<f32>(-dot(ab, ca), -dot(bc, ab), -dot(ca, bc)), vec3<f32>(-1.0), vec3<f32>(1.0)));
    for (var k = 0u; k < 3u; k = k + 1u) {
        let key = e_corner_key(p, k);
        var at = key & (E_WELDS - 1u);
        for (var tries = 0u; tries < 12u; tries = tries + 1u) {
            let was = atomicCompareExchangeWeak(&e_weld[at * 4u], 0u, key);
            if (was.exchanged || was.old_value == key) {
                let v = vec3<i32>(round(n * angles[k] * 4096.0));
                atomicAdd(&e_weld[at * 4u + 1u], bitcast<u32>(v.x));
                atomicAdd(&e_weld[at * 4u + 2u], bitcast<u32>(v.y));
                atomicAdd(&e_weld[at * 4u + 3u], bitcast<u32>(v.z));
                atomicAdd(&e_weld[E_WELD_ALL + at], u32(round(angles[k] * 4096.0)));
                break;
            }
            if (was.old_value != 0u) {  // (a weak exchange may fail for no reason: the same place again)
                at = (at + 1u) & (E_WELDS - 1u);
            }
        }
    }
}

// The way the surface faces at a corner: smooth, or the triangle's own at a sharp edge
fn e_smooth_at(p: u32, k: u32, own: vec3<f32>) -> vec3<f32> {
    let key = e_corner_key(p, k);
    var at = key & (E_WELDS - 1u);
    for (var tries = 0u; tries < 12u; tries = tries + 1u) {
        let who = atomicLoad(&e_weld[at * 4u]);
        if (who == key) {
            let v = vec3<f32>(f32(bitcast<i32>(atomicLoad(&e_weld[at * 4u + 1u]))), f32(bitcast<i32>(atomicLoad(&e_weld[at * 4u + 2u]))), f32(bitcast<i32>(atomicLoad(&e_weld[at * 4u + 3u]))));
            let l = length(v);
            if (l < 1.0) {
                return own;
            }
            let n = v / l;
            var round_ = smoothstep(0.35, 0.65, dot(n, own));
            if ((data[p + 1u] & E_PEOPLE) == 0u) {
                // Land and buildings: where the directions that meet point apart there is an edge, and a flat wall stays flat up to it. It used to be bent toward the top of the
                // wall and the next tower, and got darker or lighter for single pictures when one of those was not drawn (at the edges of the picture)
                round_ = min(round_, smoothstep(0.86, 0.93, l / max(f32(atomicLoad(&e_weld[E_WELD_ALL + at])), 1.0)));
            }
            return normalize(mix(own, n, round_));
        }
        if (who == 0u) {
            return own;
        }
        at = (at + 1u) & (E_WELDS - 1u);
    }
    return own;
}

// ---------------------------------------------------------------- grass

// The game's grass is upright cards in rows, with blades painted on them. Taken for what they are, each throws the shadow of a board, a straight stripe,
// and stands in that of the next one. So grass is told from everything else, and the maps of the sun leave it out. Where how much of it stands goes into
// a map of the ground instead: that gives the soft shade below it, and the blades get darker toward their roots.
//
// Behind the places of e_weld: a bit for each shape of the scene (it is grass), then the map: for each cell how much grass, and that times where its
// roots are and how high it stands
const E_GRASS_BITS: u32 = E_WELDS * 4u;
const E_GRASS_SHAPES: u32 = 262144u;
const E_FIELD: u32 = E_GRASS_BITS + E_GRASS_SHAPES / 32u;
const E_WELD_ALL: u32 = E_FIELD + E_FIELD_SIZE * E_FIELD_SIZE * 3u;
const E_FIELD_SIZE: u32 = 512u;

@group(0) @binding(11) var<storage, read> e_grass_bits: array<u32>;   // e_weld again, for the steps that only look
@group(1) @binding(18) var e_field: texture_2d<f32>;
@group(1) @binding(19) var e_field_out: texture_storage_2d<rgba16float, write>;

fn e_grass_marked(what: vec4<f32>) -> bool {  // of what e_surfaces found for a sample
    return what.w > 3.5;
}

// The way a sample's surface faces. Grass has none of its own: it gets the light of the ground
fn e_way(what: vec4<f32>) -> vec3<f32> {
    return select(what.xyz, e.up.xyz, e_grass_marked(what));
}

fn e_solid(setup: u32, at: vec2<f32>) -> f32 {
    let size = data[setup + 15u];
    let tw = size & 0xFFu;
    let th = size >> 8u;
    let modes = data[setup + 7u];
    let us = data[setup + 18u];
    let vs = data[setup + 19u];
    let x = u32(wrap_coord(i32(floor(at.x * f32(1u << tw))), 1 << tw, (modes >> 24u) & 3u, us & 0xFFFFu, us >> 16u));
    let y = u32(wrap_coord(i32(floor(at.y * f32(1u << th))), 1 << th, (modes >> 26u) & 3u, vs & 0xFFFFu, vs >> 16u));
    let texel = decoded[min((data[setup + 24u] & 0x0FFFFFFFu) + (y << tw) + x, arrayLength(&decoded) - 1u)];
    return select(0.0, 1.0, (texel >> 24u) >= 72u);
}

// Is the shape at p a card of grass? 0: no, 1: it looks like one, but its picture is not known yet, else 1 + how much of it the blades cover.
// It stands upright and is not much higher than a person. In its picture nothing is at the top, the most at the bottom, and there are many thin blades
// side by side: that is so for no fence, no branch and no edge of a roof.
fn e_is_grass(p: u32, a: vec3<f32>, b: vec3<f32>, c: vec3<f32>) -> f32 {
    let what = data[p + 1u];
    if ((what & E_PEOPLE) != 0u) {
        return 0.0;
    }
    let setup = e_setups[what >> 16u] + data[p] * SETUP_WORDS;
    if ((data[setup] & (F_TME | F_ATE | F_FST)) != (F_TME | F_ATE)) {
        return 0.0;
    }
    let up = e.up.xyz;
    let h = vec3<f32>(dot(a, up), dot(b, up), dot(c, up));
    let high = max(h.x, max(h.y, h.z)) - min(h.x, min(h.y, h.z));
    if (high < e.sun.w * 0.12 || high > e.sun.w * 2.2) {
        return 0.0;
    }
    let n = cross(b - a, c - a);
    let l = length(n);
    if (l < 1.0e-6 || abs(dot(n, up)) > l * 0.4) {
        return 0.0;
    }
    let q = vec3<f32>(fat(p + 17u), fat(p + 20u), fat(p + 23u));
    if (any(q == vec3<f32>(0.0))) {
        return 0.0;
    }
    let v = vec3<f32>(fat(p + 16u), fat(p + 19u), fat(p + 22u)) / q;
    let top = min(v.x, min(v.y, v.z));
    let deep = max(v.x, max(v.y, v.z)) - top;
    // the picture stands upright: down in it is down in the world
    let middle_h = (h.x + h.y + h.z) / 3.0;
    let middle_v = (v.x + v.y + v.z) / 3.0;
    if (deep < 0.7 || deep > 1.05 || dot(h - middle_h, v - middle_v) >= 0.0) {
        return 0.0;
    }
    // a card has an upper and a lower edge: two corners at one end, the third at the other
    let part = (v - top) / deep;
    if (any(min(part, 1.0 - part) > vec3<f32>(0.06))) {
        return 0.0;
    }
    if (data[setup + 24u] == 0xFFFFFFFFu) {
        return 1.0;
    }
    var solid = array<f32, 6>(0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
    var most = 0.0;
    var blades = 0.0;
    for (var row = 0u; row < 6u; row = row + 1u) {
        let y = (f32(row) + 0.5) / 6.0;  // the whole picture, so that all that has it is grass or nothing is
        var was = e_solid(setup, vec2<f32>(0.0, y));
        var sum = 0.0;
        var changes = 0.0;
        for (var i = 0u; i < 96u; i = i + 1u) {
            let s = e_solid(setup, vec2<f32>((f32(i) + 0.5) / 96.0, y));
            sum = sum + s;
            changes = changes + abs(s - was);
            was = s;
        }
        solid[row] = sum / 96.0;
        most = max(most, solid[row]);
        blades = max(blades, changes);
    }
    let low = solid[5];
    if (low < 0.1 || solid[0] > 0.2 || solid[0] > low * 0.45 || low < most * 0.75 || solid[1] > solid[3] || blades < 13.0) {
        return 0.0;
    }
    return 1.0 + (solid[1] + solid[2] + solid[3] + solid[4]) * 0.25;
}

fn e_field_of(p: vec3<f32>) -> vec2<f32> {  // the place in the map of the ground, in cells
    return (vec2<f32>(dot(p, e.field_x.xyz), dot(p, e.field_y.xyz)) - e.field.xy) / e.field.z + f32(E_FIELD_SIZE) * 0.5;
}

@compute @workgroup_size(64)
fn e_grass(@builtin(global_invocation_id) gid: vec3<u32>) {
    let i = gid.x + gid.y * 64u * 1024u;
    if (i >= e.size.w || i >= E_GRASS_SHAPES) {
        return;
    }
    let p = e.size.z + i * PRIM_WORDS;
    if ((data[p + 1u] & (E_IN_SCENE | 0xFFu)) != E_IN_SCENE) {
        return;
    }
    let a = e_corner(p, 0u);
    let b = e_corner(p, 1u);
    let c = e_corner(p, 2u);
    let grass = e_is_grass(p, a, b, c);
    if (grass <= 0.0) {
        return;
    }
    atomicOr(&e_weld[E_GRASS_BITS + (i >> 5u)], 1u << (i & 31u));
    // from end to end of the card, by its longest side as seen from above
    let fa = e_field_of(a);
    let fb = e_field_of(b);
    let fc = e_field_of(c);
    let ab = length(fb - fa);
    let bc = length(fc - fb);
    let ca = length(fa - fc);
    var from_ = fa;
    var to = fb;
    if (bc >= ab && bc >= ca) {
        from_ = fb;
        to = fc;
    } else if (ca >= ab) {
        from_ = fc;
        to = fa;
    }
    let long = length(to - from_);
    let steps = clamp(u32(ceil(long * 2.0)), 1u, 64u);
    let h = vec3<f32>(dot(a, e.up.xyz), dot(b, e.up.xyz), dot(c, e.up.xyz));
    let low = min(h.x, min(h.y, h.z));
    let high = max(h.x, max(h.y, h.z)) - low;
    // the area of its blades over a cell of ground; a card is two triangles, each does half
    let area = (grass - 1.0) * long / f32(steps) * (high / e.field.z) * 0.5 * 1024.0;
    let root = clamp((low - e.field.w) / e.sun.w, -200.0, 200.0);
    for (var k = 0u; k < steps; k = k + 1u) {
        let at = vec2<i32>(floor(mix(from_, to, (f32(k) + 0.5) / f32(steps))));
        if (any(at < vec2<i32>(0)) || any(at >= vec2<i32>(i32(E_FIELD_SIZE)))) {
            continue;
        }
        let cell = E_FIELD + (u32(at.y) * E_FIELD_SIZE + u32(at.x)) * 3u;
        atomicAdd(&e_weld[cell], u32(area));
        atomicAdd(&e_weld[cell + 1u], bitcast<u32>(i32(area * root)));
        atomicAdd(&e_weld[cell + 2u], u32(area * high / e.sun.w));
    }
}

// Softly from cell to cell: the rows are gone. x: how much grass, y: where its roots are, z: how high it stands (both in persons)
@compute @workgroup_size(8, 8)
fn e_field_blur(@builtin(global_invocation_id) gid: vec3<u32>) {
    var sum = vec3<f32>(0.0);
    var all = 0.0;
    for (var y = -2; y <= 2; y = y + 1) {
        for (var x = -2; x <= 2; x = x + 1) {
            let at = vec2<i32>(gid.xy) + vec2<i32>(x, y);
            let w = f32((3 - abs(x)) * (3 - abs(y)));
            all = all + w;
            if (any(at < vec2<i32>(0)) || any(at >= vec2<i32>(i32(E_FIELD_SIZE)))) {
                continue;
            }
            let cell = E_FIELD + (u32(at.y) * E_FIELD_SIZE + u32(at.x)) * 3u;
            sum = sum + w * vec3<f32>(f32(atomicLoad(&e_weld[cell])), f32(bitcast<i32>(atomicLoad(&e_weld[cell + 1u]))), f32(atomicLoad(&e_weld[cell + 2u])));
        }
    }
    var o = vec4<f32>(0.0);
    if (sum.x > 0.0) {
        o = vec4<f32>(sum.x / all / 1024.0, sum.y / sum.x, sum.z / sum.x, 1.0);
    }
    textureStore(e_field_out, gid.xy, o);
}

// How much grass is above a point, toward the light: what gets through of the sun (x) and of the sky (y). rise: how far up a blade it is, or -1
fn e_through_grass(p: vec3<f32>, rise: f32) -> vec2<f32> {
    let at = e_field_of(p) / f32(E_FIELD_SIZE);
    let edge = max(abs(at.x - 0.5), abs(at.y - 0.5));
    if (edge > 0.49) {
        return vec2<f32>(1.0);
    }
    let here = textureSampleLevel(e_field, e_smooth, at, 0.0);
    if (here.x <= 0.0) {
        return vec2<f32>(1.0);
    }
    var up = rise;
    var much = here.x * (1.0 - smoothstep(0.40, 0.49, edge));
    if (rise < 0.0) {
        let over = (dot(p, e.up.xyz) - e.field.w) / e.sun.w - here.y;  // above the roots, in persons
        up = clamp(over / max(here.z, 0.05), 0.0, 1.0);
        much = much * (1.0 - smoothstep(0.7, 1.4, -over));  // a river bed below a field has nothing of it
    }
    let above = much * (1.0 - up);
    return exp(-above * vec2<f32>(e.field_x.w, e.field_y.w));
}

// ---------------------------------------------------------------- what every sample of the picture shows

@compute @workgroup_size(8, 8)
fn e_surfaces(@builtin(global_invocation_id) gid: vec3<u32>) {
    let at = gid.xy + e.area.xy;
    if (at.x >= e.area.z || at.y >= e.area.w) {
        return;
    }
    let x = at.x / SCALE;
    let y = at.y / SCALE;
    let k = (at.y % SCALE) * SCALE + at.x % SCALE;
    let word = addr(e_frame_fmt(), x, y).word * SCALE * SCALE + k;
    let raw = atomicLoad(&vram[word]);
    let colour = vec3<f32>(f32(raw & 0xFFu), f32((raw >> 8u) & 0xFFu), f32((raw >> 16u) & 0xFFu)) / 255.0;
    textureStore(e_colour_out, at, vec4<f32>(colour, 1.0));
    let mark = e_marks[word];
    if (mark == 0u || (mark >> 24u) != e.more.y) {
        textureStore(e_distance_out, at, vec4<f32>(0.0));
        textureStore(e_blocks_out, at, vec4<f32>(0.0));
        textureStore(e_surface_out, at, vec4<f32>(0.0));
        return;
    }
    let p = (mark & 0xFFFFFFu) - 1u;
    let px = f32(x) + f32(at.x % SCALE) / f32(SCALE);
    let py = f32(y) + f32(at.y % SCALE) / f32(SCALE);
    let x0 = fat(p + 4u);
    let y0 = fat(p + 5u);
    let x1 = fat(p + 6u);
    let y1 = fat(p + 7u);
    let x2 = fat(p + 8u);
    let y2 = fat(p + 9u);
    let inv = fat(p + 10u);
    let w0 = ((x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)) * inv;
    let w1 = ((x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)) * inv;
    let w = vec3<f32>(w0, w1, 1.0 - w0 - w1);
    let near = vec3<f32>(e_near(p, 0u), e_near(p, 1u), e_near(p, 2u));
    let one = max(dot(near, w), 1.0e-7);
    let a = e_place(x0, y0, 1.0 / near.x);
    let b = e_place(x1, y1, 1.0 / near.y);
    let c = e_place(x2, y2, 1.0 / near.z);
    let own = e_turned(p, a, b, c);
    let true_w = clamp(w * near / one, vec3<f32>(0.0), vec3<f32>(1.0));
    var n = e_smooth_at(p, 0u, own) * true_w.x + e_smooth_at(p, 1u, own) * true_w.y + e_smooth_at(p, 2u, own) * true_w.z;
    n = normalize(n + own * 1.0e-4);
    let to_eye = e.eye.xyz - e_place(px, py, 1.0 / one);
    let fogs = data[p + 11u];
    var fog = clamp(dot(vec3<f32>(f32(fogs & 0xFFu), f32((fogs >> 8u) & 0xFFu), f32((fogs >> 16u) & 0xFFu)), w) / 255.0, 0.0, 1.0);
    if (e.steady_by.x != 0.0) {
        fog = clamp((e.steady.w + e.steady_by.x / max(distance(e_place(px, py, 1.0 / one), e.steady.xyz) + e.steady_by.y, 1.0)) / 255.0, 0.0, 1.0);
    }
    var info = fog;
    if ((data[p + 1u] & E_PEOPLE) != 0u) {
        info = info + 2.0;
    }
    if (e.more.z == 9u) {  // test: which side the triangles show
        n = select(vec3<f32>(1.0, 0.0, 0.0), vec3<f32>(0.0, 1.0, 0.0), dot(own, to_eye) > 0.0);
    } else if (dot(own, to_eye) < 0.0) {  // seen from behind: a leaf, a cloth
        n = -n;
    }
    textureStore(e_distance_out, at, vec4<f32>(1.0 / one));
    let shape = (p - e.size.z) / PRIM_WORDS;
    if (shape < E_GRASS_SHAPES && (atomicLoad(&e_weld[E_GRASS_BITS + (shape >> 5u)]) >> (shape & 31u) & 1u) != 0u) {
        // of grass: how far up the blade
        let v = vec3<f32>(fat(p + 16u), fat(p + 19u), fat(p + 22u)) / vec3<f32>(fat(p + 17u), fat(p + 20u), fat(p + 23u));
        let top = min(v.x, min(v.y, v.z));
        let deep = max(v.x, max(v.y, v.z)) - top;
        textureStore(e_blocks_out, at, vec4<f32>(0.0));
        textureStore(e_surface_out, at, vec4<f32>(clamp(1.0 - (dot(v, true_w) - top) / max(deep, 1.0e-3), 0.0, 1.0), 0.0, 0.0, fog + 4.0));
        return;
    }
    textureStore(e_blocks_out, at, vec4<f32>(1.0 / one));
    textureStore(e_surface_out, at, vec4<f32>(n, info));
}

// ---------------------------------------------------------------- what the sun sees

struct ShadowCorner {
    @builtin(position) place: vec4<f32>,
    @location(0) uv: vec2<f32>,
    @location(1) @interpolate(flat) holes: u32,  // where the set-up of a texture with holes is, or ~0
}

@vertex
fn e_shadow_corner(@builtin(vertex_index) i: u32, @builtin(instance_index) map: u32) -> ShadowCorner {
    var o: ShadowCorner;
    o.place = vec4<f32>(0.0, 0.0, -1.0, 1.0);
    o.uv = vec2<f32>(0.0);
    o.holes = 0xFFFFFFFFu;
    let p = e.size.z + (i / 3u) * PRIM_WORDS;
    let what = data[p + 1u];
    if ((what & (E_IN_SCENE | 0xFFu)) != E_IN_SCENE) {
        return o;
    }
    let shape = i / 3u;
    if (shape < E_GRASS_SHAPES && (e_grass_bits[E_GRASS_BITS + (shape >> 5u)] >> (shape & 31u) & 1u) != 0u) {
        return o;  // grass: e_through_grass
    }
    let k = i % 3u;
    let point = e_corner(p, k);
    o.place = e.maps[map] * vec4<f32>(point, 1.0);
    let setup = e_setups[what >> 16u] + data[p] * SETUP_WORDS;
    let flags = data[setup];
    if ((what & E_PEOPLE) == 0u && (flags & (F_TME | F_ATE)) == (F_TME | F_ATE) && data[setup + 24u] == 0xFFFFFFFFu) {
        // a leaf or a fence whose holes are not known yet: no shadow is better than that of a board, and the map remembers it from other pictures
        o.place = vec4<f32>(0.0, 0.0, -1.0, 1.0);
        return o;
    }
    if ((flags & (F_TME | F_ATE | F_FST)) == (F_TME | F_ATE) && data[setup + 24u] != 0xFFFFFFFFu) {
        o.holes = setup;
        let q = fat(p + 17u + k * 3u);
        o.uv = vec2<f32>(fat(p + 15u + k * 3u), fat(p + 16u + k * 3u)) / select(q, 1.0, q == 0.0);
    }
    return o;
}

// The land stands still, but the game sends only what it takes to be in the picture, and a wall beside it comes and goes with every step. So the maps
// of the land are kept: they lie around the camera, move along with it by whole dots, and what was once seen stays. It goes when the camera looks
// through the place where it was: a gate that was opened, a tower that fell.
@group(1) @binding(17) var e_land: texture_depth_2d_array;

struct MovedCorner {
    @builtin(position) place: vec4<f32>,
    @location(0) @interpolate(flat) map: u32,
}

@vertex
fn e_map_corner(@builtin(vertex_index) i: u32, @builtin(instance_index) map: u32) -> MovedCorner {
    var o: MovedCorner;
    o.place = vec4<f32>(select(-1.0, 3.0, i == 1u), select(-1.0, 3.0, i == 2u), 0.0, 1.0);
    o.map = map;
    return o;
}

@fragment
fn e_map_moves(in: MovedCorner) -> @builtin(frag_depth) f32 {
    let moved = e.map_move[in.map];
    if (moved.w > 0.5) {
        return 1.0;
    }
    let at = vec2<i32>(floor(in.place.xy));
    let from_ = at + vec2<i32>(round(moved.xy));
    let size = i32(e.sky_colour.w);
    if (any(from_ < vec2<i32>(0)) || any(from_ >= vec2<i32>(size))) {
        return 1.0;
    }
    var d = textureLoad(e_land, from_, in.map, 0);
    if (d >= 1.0) {
        return 1.0;
    }
    d = d + moved.z;
    let area = e.map_area[in.map];
    let uv = (vec2<f32>(at) + 0.5) / f32(size) * 2.0 - 1.0;
    let p = e.map_side.xyz * (area.x + uv.x * area.z) + e.map_over.xyz * (area.y - uv.y * area.z) + e.sun.xyz * (area.w - d * e.map_side.w);
    let q = vec4<f32>(p, 1.0);
    let w = dot(e.to_w, q);
    if (w > e.sun.w * 0.3) {
        let c = vec2<i32>(floor(vec2<f32>(dot(e.to_x, q), dot(e.to_y, q)) / w * f32(SCALE)));
        if (all(c >= vec2<i32>(e.area.xy)) && all(c < vec2<i32>(e.area.zw))) {
            let seen = textureLoad(e_distance, c, 0).x;
            if (seen <= 0.0 || seen > w * 1.02 + e.sun.w * 0.08 + e.texel[in.map] * 2.0) {
                return 1.0;
            }
        }
    }
    return clamp(d, 0.0, 1.0);
}

@fragment
fn e_shadow_holes(in: ShadowCorner) {
    if (in.holes == 0xFFFFFFFFu) {
        return;
    }
    let size = data[in.holes + 15u];
    let tw = size & 0xFFu;
    let th = size >> 8u;
    let modes = data[in.holes + 7u];
    let us = data[in.holes + 18u];
    let vs = data[in.holes + 19u];
    // between the four dots around the place, as the picture itself is drawn: a leaf's dots are large in the world
    let place = in.uv * vec2<f32>(f32(1u << tw), f32(1u << th)) - 0.5;
    let first = floor(place);
    let part = place - first;
    let xy = vec2<i32>(first);
    var solid = 0.0;
    for (var i = 0; i < 4; i = i + 1) {
        let step = vec2<i32>(i & 1, i >> 1u);
        let x = u32(wrap_coord(xy.x + step.x, 1 << tw, (modes >> 24u) & 3u, us & 0xFFFFu, us >> 16u));
        let y = u32(wrap_coord(xy.y + step.y, 1 << th, (modes >> 26u) & 3u, vs & 0xFFFFu, vs >> 16u));
        let texel = decoded[min((data[in.holes + 24u] & 0x0FFFFFFFu) + (y << tw) + x, arrayLength(&decoded) - 1u)];
        let w = select(1.0 - part.x, part.x, step.x == 1) * select(1.0 - part.y, part.y, step.y == 1);
        solid = solid + f32(texel >> 24u) * w;
    }
    if (solid < 72.0) {
        discard;
    }
}

// ---------------------------------------------------------------- light that does not get in, and light that comes back

@group(1) @binding(12) var e_ambient_out: texture_storage_2d<rgba16float, write>;  // xyz light from what is near, w: how open the place is

const E_PI: f32 = 3.14159265;

// The middle of a sample in the record's pixels
fn e_pixel(at: vec2<f32>) -> vec2<f32> {
    return at / f32(SCALE);
}

fn e_point(at: vec2<f32>, distance: f32) -> vec3<f32> {
    let p = e_pixel(at);
    return e_place(p.x, p.y, distance);
}

// The game shows every second line in turn: one picture in two is taken half a line lower, and the window puts it back. A pattern that stays where it
// is on the screen lies differently on the world then, 30 times a second, and what decides by small differences (e_smooth_edges) makes it large: specks
// on the castle walls (until 1.10). So every pattern goes by the row counted in the world, not in the picture
fn e_row(y: u32) -> u32 {
    return y + u32(e.light_more.w);
}

// A number between 0 and 1 for every dot, without a pattern the eye finds
fn e_grain(at: vec2<u32>, more: f32) -> f32 {
    return fract(52.9829189 * fract(dot(vec2<f32>(f32(at.x), f32(e_row(at.y))) + more, vec2<f32>(0.06711056, 0.00583715))));
}

// A number between 0 and 1 for each place of a 4 by 4 square, all different: the blur over 4 by 4 dots takes the pattern out again
fn e_pattern(at: vec2<u32>) -> f32 {
    let x = at.x & 3u;
    let y = at.y & 3u;
    let v = ((x ^ y) & 1u) << 3u | (y & 1u) << 2u | ((x ^ y) >> 1u) << 1u | (y >> 1u);
    return (f32(v) + 0.5) / 16.0;
}

// How much of the sky a place sees, by the parts of the half circle around it that something near stands in (32 of them, one bit each), looked up in
// the picture itself along some lines. What stands in the way is taken to be as thick as a body, so light gets in behind a spear or a leg. And what
// stands there is as bright as it is: that comes back as light.
@compute @workgroup_size(8, 8)
fn e_occlusion(@builtin(global_invocation_id) gid: vec3<u32>) {
    let half = vec2<u32>(gid.x * 2u + (e_row(gid.y + e.area.y) & 1u), gid.y);  // half as fine across: the console's picture has only half as many lines
    let at = half + e.area.xy;
    if (at.x >= e.area.z || at.y >= e.area.w) {
        return;
    }
    let distance = textureLoad(e_distance, at, 0).x;
    let info = textureLoad(e_surface, at, 0);
    let to = vec2<u32>(e.area.x / 2u, e.area.y) + gid.xy;
    if (distance <= 0.0 || e_grass_marked(info)) {
        textureStore(e_ambient_out, to, vec4<f32>(0.0, 0.0, 0.0, 1.0));
        return;
    }
    let person = e.sun.w;
    let n = info.xyz;
    let middle = vec2<f32>(at) + 0.5;
    let p = e_point(vec2<f32>(at), distance) + n * distance * 0.0015;
    let view = normalize(e.eye.xyz - p);
    let across = normalize(e.ray_x.xyz);
    let down = normalize(e.ray_y.xyz);
    let radius = person * e.ambient.y;
    // how many samples the radius is wide here, across and down
    let wide = vec2<f32>(radius / (length(e.ray_x.xyz) * distance), radius / (length(e.ray_y.xyz) * distance)) * f32(SCALE);
    let most = vec2<f32>(e.area.zw - e.area.xy) * 0.25;
    let r = min(wide, most);
    let slices = u32(e.ambient.z);
    let steps = u32(e.ambient.w);
    let noise = e_pattern(vec2<u32>(gid.x, e_row(gid.y)));
    let noise2 = fract(noise * 7.0 + 0.37);
    let thick = person * 0.35;
    var open = 0.0;
    var back = vec3<f32>(0.0);
    for (var i = 0u; i < slices; i = i + 1u) {
        let phi = (f32(i) + noise) * E_PI / f32(slices);
        let turn = vec2<f32>(cos(phi), sin(phi));
        let line = across * turn.x + down * turn.y;
        let side = normalize(cross(line, view));
        let flat_n = n - side * dot(n, side);
        let flat_l = max(length(flat_n), 1.0e-4);
        let ahead = cross(view, side);
        let angle = -sign(dot(flat_n, ahead)) * acos(clamp(dot(flat_n / flat_l, view), -1.0, 1.0));
        var taken = 0u;
        for (var s = 0u; s < 2u; s = s + 1u) {
            let way = select(-1.0, 1.0, s == 1u);
            for (var j = 0u; j < steps; j = j + 1u) {
                let t = (f32(j) + noise2) / f32(steps);
                let there = middle + turn * r * way * (t * t + 0.004) + turn * way;
                let q = vec2<i32>(floor(there));
                if (q.x < i32(e.area.x) || q.y < i32(e.area.y) || q.x >= i32(e.area.z) || q.y >= i32(e.area.w)) {
                    break;
                }
                let d = textureLoad(e_blocks, q, 0).x;  // one picture is read here and no more: this line runs up to 56 times for every place
                if (d <= 0.0) {
                    continue;
                }
                let delta = e_point(vec2<f32>(q), d) - p;
                let l = length(delta);
                if (l > radius * 1.5 || l < 1.0e-3) {
                    continue;
                }
                let front = acos(clamp(dot(delta / l, view), -1.0, 1.0));
                let behind = delta - view * thick;
                let rear = acos(clamp(dot(normalize(behind), view), -1.0, 1.0));
                var span = clamp((vec2<f32>(front, rear) * way + angle + E_PI * 0.5) / E_PI, vec2<f32>(0.0), vec2<f32>(1.0));
                if (span.x > span.y) {
                    span = span.yx;
                }
                let first = u32(span.x * 32.0);
                let count = u32(ceil((span.y - span.x) * 32.0));
                var bits = 0u;
                if (count > 0u && first < 32u) {
                    bits = (0xFFFFFFFFu >> (32u - min(count, 32u))) << first;
                }
                let fresh = bits & ~taken;
                if (fresh != 0u && e.light.z > 0.0) {
                    let toward = dot(n, delta / l);
                    if (toward > 0.0) {
                        let fall = toward * clamp(0.3 - dot(textureLoad(e_surface, q, 0).xyz, delta / l), 0.0, 1.0);
                        if (fall > 0.0) {
                            let c = textureLoad(e_colour, q, 0).xyz;
                            back = back + c * c * fall * f32(countOneBits(fresh)) / 32.0;
                        }
                    }
                }
                taken = taken | bits;
            }
        }
        open = open + 1.0 - f32(countOneBits(taken)) / 32.0;
    }
    open = open / f32(slices);
    // far away and in the fog it fades out
    let fade = clamp(min(wide.x, wide.y * 2.0) / 6.0, 0.0, 1.0);
    textureStore(e_ambient_out, to, vec4<f32>(back / f32(slices) * fade, mix(1.0, open, fade)));
}

// The pattern goes: the mean over 4 by 4 dots that lie on the same surface
@compute @workgroup_size(8, 8)
fn e_occlusion_blur(@builtin(global_invocation_id) gid: vec3<u32>) {
    let low = vec2<u32>(e.area.x / 2u, e.area.y);
    let to = low + gid.xy;
    if (to.x >= e.area.z / 2u || to.y >= e.area.w) {
        return;
    }
    let mine = vec2<u32>(min(to.x * 2u + (e_row(to.y) & 1u), e.area.z - 1u), to.y);
    let distance = textureLoad(e_distance, mine, 0).x;
    if (distance <= 0.0 || e_grass_marked(textureLoad(e_surface, mine, 0))) {
        textureStore(e_ambient_out, to, vec4<f32>(0.0, 0.0, 0.0, 1.0));
        return;
    }
    let n = textureLoad(e_surface, mine, 0).xyz;
    let p = e_point(vec2<f32>(mine), distance);
    var sum = vec4<f32>(0.0);
    var weight = 0.0;
    for (var y = -2; y <= 2; y = y + 1) {
        for (var x = -2; x <= 2; x = x + 1) {
            let q = vec2<i32>(to) + vec2<i32>(x, y);
            if (q.x < i32(low.x) || q.y < i32(low.y) || q.x >= i32(e.area.z / 2u) || q.y >= i32(e.area.w)) {
                continue;
            }
            let there = vec2<i32>(min(q.x * 2 + i32(e_row(u32(q.y)) & 1u), i32(e.area.z) - 1), q.y);
            let d = textureLoad(e_distance, there, 0).x;
            if (d <= 0.0) {
                continue;
            }
            let off = abs(dot(e_point(vec2<f32>(there), d) - p, n)) / (distance * 0.006 + e.sun.w * 0.01);
            let there_is = textureLoad(e_surface, there, 0);
            if (e_grass_marked(there_is)) {
                continue;
            }
            let turn = max(dot(there_is.xyz, n), 0.0);
            var w = max(1.0 - off, 0.0) * turn * turn;
            w = w * select(1.0, 0.5, abs(x) == 2) * select(1.0, 0.5, abs(y) == 2);
            sum = sum + textureLoad(e_ambient, q, 0) * w;
            weight = weight + w;
        }
    }
    if (weight < 1.0e-3) {
        textureStore(e_ambient_out, to, textureLoad(e_ambient, to, 0));
        return;
    }
    textureStore(e_ambient_out, to, sum / weight);
}

// Back to the full size, from the dots that lie on the same surface
fn e_ambient_at(at: vec2<u32>, distance: f32, n: vec3<f32>) -> vec4<f32> {
    let p = e_point(vec2<f32>(at), distance);
    let first = vec2<i32>((i32(at.x) - 1) >> 1u, i32(at.y));
    var sum = vec4<f32>(0.0);
    var weight = 0.0;
    for (var y = -1; y <= 1; y = y + 1) {
        for (var x = 0; x <= 1; x = x + 1) {
            let q = vec2<i32>(clamp(first.x + x, i32(e.area.x / 2u), i32(e.area.z / 2u) - 1), clamp(first.y + y, i32(e.area.y), i32(e.area.w) - 1));
            let there = vec2<i32>(min(q.x * 2 + i32(e_row(u32(q.y)) & 1u), i32(e.area.z) - 1), q.y);
            let d = textureLoad(e_distance, there, 0).x;
            if (d <= 0.0) {
                continue;
            }
            let off = abs(dot(e_point(vec2<f32>(there), d) - p, n)) / (distance * 0.004 + e.sun.w * 0.005);
            let there_is = textureLoad(e_surface, there, 0);
            if (e_grass_marked(there_is)) {
                continue;
            }
            let w = max(1.0 - off, 0.0) * max(dot(there_is.xyz, n), 0.02) * select(1.0, 0.4, y != 0) + 1.0e-4;
            sum = sum + textureLoad(e_ambient, q, 0) * w;
            weight = weight + w;
        }
    }
    return select(vec4<f32>(0.0, 0.0, 0.0, 1.0), sum / weight, weight > 0.0);
}

// ---------------------------------------------------------------- the sun

fn e_map_of(distance: f32) -> u32 {
    if (distance < e.reach.x) {
        return 0u;
    }
    return select(select(3u, 2u, distance < e.reach.z), 1u, distance < e.reach.y);
}

// How much of the sun a point gets: the mean of many looks at the shadow map, spread over a disc
fn e_sunlit(p: vec3<f32>, n: vec3<f32>, at: vec2<u32>) -> f32 {
    let distance = length(p - e.eye.xyz);  // the maps lie around the camera
    if (distance >= e.reach.w) {
        return 1.0;
    }
    var map = e_map_of(distance);
    // where two maps meet, neighbouring dots take the one or the other, so no line shows
    let noise = e_grain(at, 0.0);
    if (map < 2u || (map == 2u && e.reach.w > e.reach.z)) {
        let end = e.reach[map];
        if (distance > end * (0.9 + 0.1 * noise)) {
            map = map + 1u;
        }
    }
    let texel = e.texel[map];
    let turned = clamp(dot(n, e.sun.xyz), 0.08, 1.0);
    let steep = min(sqrt(1.0 - turned * turned) / turned, 6.0);
    let wide = max(e.shadow.y, texel);  // how far a look goes to the side; on a slanted surface it needs so much more room
    let q = e.maps[map] * vec4<f32>(p + n * texel * 0.7 + e.sun.xyz * (wide * steep * 0.8 + texel), 1.0);
    let uv = vec2<f32>(q.x * 0.5 + 0.5, 0.5 - q.y * 0.5);
    if (any(uv < vec2<f32>(0.0)) || any(uv > vec2<f32>(1.0))) {
        return 1.0;
    }
    let taps = u32(e.shadow.z);
    let spread = wide / texel / e.sky_colour.w;  // as soft in the world in every map
    var sum = 0.0;
    let start = noise * 6.2831853;
    for (var i = 0u; i < taps; i = i + 1u) {
        let r = sqrt((f32(i) + 0.5) / f32(taps)) * spread;
        let a = f32(i) * 2.3999632 + start;
        sum = sum + textureSampleCompareLevel(e_maps, e_compare, uv + vec2<f32>(cos(a), sin(a)) * r, map, q.z);
    }
    let lit = sum / f32(taps);
    // at the end of the last map it fades
    return mix(lit, 1.0, smoothstep(0.8, 1.0, distance / e.reach.w));
}

// Fine shadows close to what throws them (feet, hands, weapons), looked for in the picture along the way to the sun
fn e_sunlit_near(p: vec3<f32>, n: vec3<f32>, distance: f32, at: vec2<u32>) -> f32 {
    let reach = e.sun.w * e.shadow.w;
    let steps = 12u;
    let noise = e_grain(at, 5.588238);
    let from_ = p + n * distance * 0.001;
    let thick = e.sun.w * 0.12;
    for (var i = 0u; i < steps; i = i + 1u) {
        let t = (f32(i) + 0.3 + 0.7 * noise) / f32(steps);
        let q = vec4<f32>(from_ + e.sun.xyz * reach * t * t, 1.0);
        let w = dot(e.to_w, q);
        if (w <= 1.0) {
            break;
        }
        let s = vec2<f32>(dot(e.to_x, q), dot(e.to_y, q)) / w * f32(SCALE);
        let c = vec2<i32>(floor(s));
        if (c.x < i32(e.area.x) || c.y < i32(e.area.y) || c.x >= i32(e.area.z) || c.y >= i32(e.area.w)) {
            break;
        }
        let d = textureLoad(e_distance, c, 0).x;
        let deeper = w - d;
        if (d > 0.0 && deeper > distance * 0.0025 && deeper < thick && !e_grass_marked(textureLoad(e_surface, c, 0))) {
            return smoothstep(0.5, 1.0, t);
        }
    }
    return 1.0;
}

fn e_linear(c: vec3<f32>) -> vec3<f32> {
    return pow(max(c, vec3<f32>(0.0)), vec3<f32>(2.2));
}

fn e_shown(c: vec3<f32>) -> vec3<f32> {
    return pow(max(c, vec3<f32>(0.0)), vec3<f32>(1.0 / 2.2));
}

fn e_bright(c: vec3<f32>) -> f32 {
    return dot(c, vec3<f32>(0.2126, 0.7152, 0.0722));
}

fn e_write(at: vec2<u32>, colour: vec3<f32>) {
    let k = (at.y % SCALE) * SCALE + at.x % SCALE;
    let word = addr(e_frame_fmt(), at.x / SCALE, at.y / SCALE).word * SCALE * SCALE + k;
    // half a step of noise, so that soft gradients do not show the steps of eight bits
    let noise = e_grain(at, 0.0) - 0.5;
    let c = vec3<u32>(clamp(colour * 255.0 + 0.5 + noise * 0.9, vec3<f32>(0.0), vec3<f32>(255.0)));
    let old = atomicLoad(&vram[word]);
    atomicStore(&vram[word], (old & 0xFF000000u) | c.x | (c.y << 8u) | (c.z << 16u));
}

// The structure of a surface, read off its picture: what is bright stands out a little. The way it faces is tilted by how the brightness changes
// from dot to dot (after Mikkelsen's surface gradients); w: how much brighter than its surroundings the dot is
fn e_structure(at: vec2<u32>, n: vec3<f32>, distance: f32, people: bool) -> vec4<f32> {
    let step = vec2<i32>(max(i32(SCALE) / 2, 1), 1);
    let q = vec2<i32>(at);
    let low = vec2<i32>(e.area.xy);
    let high = vec2<i32>(e.area.zw) - 1;
    let a = clamp(q - vec2<i32>(step.x, 0), low, high);
    let b = clamp(q + vec2<i32>(step.x, 0), low, high);
    let c = clamp(q - vec2<i32>(0, step.y), low, high);
    let d = clamp(q + vec2<i32>(0, step.y), low, high);
    let far = vec4<f32>(textureLoad(e_distance, a, 0).x, textureLoad(e_distance, b, 0).x, textureLoad(e_distance, c, 0).x, textureLoad(e_distance, d, 0).x);
    if (any(abs(far - distance) > vec4<f32>(distance * 0.03 + 2.0))) {  // the edge of something
        return vec4<f32>(n, 0.0);
    }
    let h = vec4<f32>(e_bright(textureLoad(e_colour, a, 0).xyz), e_bright(textureLoad(e_colour, b, 0).xyz), e_bright(textureLoad(e_colour, c, 0).xyz), e_bright(textureLoad(e_colour, d, 0).xyz));
    let mine = e_bright(textureLoad(e_colour, at, 0).xyz);
    let px = e_point(vec2<f32>(b), far.y) - e_point(vec2<f32>(a), far.x);
    let py = e_point(vec2<f32>(d), far.w) - e_point(vec2<f32>(c), far.z);
    let r1 = cross(py, n);
    let r2 = cross(n, px);
    let det = dot(px, r1);
    let amount = select(e.relief.y, e.relief.x, people) * e.sun.w / (0.12 + mine);  // as much for a dark cloth as for a bright one
    let fade = 1.0 - smoothstep(0.35, 1.0, distance / e.reach.y);
    let turned = normalize(abs(det) * n - sign(det) * amount * fade * ((h.y - h.x) * r1 + (h.w - h.z) * r2) + n * 1.0e-6);
    return vec4<f32>(normalize(mix(n, turned, 0.85)), (mine - dot(h, vec4<f32>(0.25))) * fade);
}

fn e_air_at(at: vec2<u32>) -> vec3<f32> {
    if (e.glow.w <= 0.0) {
        return vec3<f32>(0.0);
    }
    let uv = (vec2<f32>(at) + 0.5) / (vec2<f32>(textureDimensions(e_air)) * vec2<f32>(4.0, 2.0));
    return textureSampleLevel(e_air, e_smooth, uv, 0.0).x * e.glow.w * e_linear(e.sun_colour.xyz * 0.9);
}

// The finished land and people get their light. The game gives every corner the colour of the shade plus the sun's by the way the surface faces, and
// multiplies the texture with it. So in a shadow the sun's part has to go again, and where little light gets in some of the shade's: that is what
// the first factor does, in the console's own numbers (not linear ones), and where nothing stands in the way it is one. The rest is added to it.
@compute @workgroup_size(8, 8)
fn e_light(@builtin(global_invocation_id) gid: vec3<u32>) {
    let at = gid.xy + e.area.xy;
    if (at.x >= e.area.z || at.y >= e.area.w) {
        return;
    }
    let distance = textureLoad(e_distance, at, 0).x;
    let shown = e.more.z;
    if (distance <= 0.0) {
        if (shown != 0u) {
            e_write(at, vec3<f32>(0.0));
        } else if (e.glow.w > 0.0) {
            e_write(at, e_shown(e_linear(textureLoad(e_colour, at, 0).xyz) + e_air_at(at)));
        }
        return;
    }
    let info = textureLoad(e_surface, at, 0);
    let grass = e_grass_marked(info);
    let people = info.w >= 1.5 && !grass;
    let fog = select(select(info.w, info.w - 2.0, people), info.w - 4.0, grass);
    let n = e_way(info);
    let p = e_point(vec2<f32>(at), distance);
    let view = normalize(e.eye.xyz - p);
    let was = textureLoad(e_colour, at, 0).xyz;

    let facing = dot(n, e.sun.xyz);
    var sun = 1.0;
    if (e.shadow.x > 0.0 && facing > 0.0) {
        sun = e_sunlit(p, n, at);
        if (sun > 0.02 && e.shadow.w > 0.0 && distance < e.reach.y && !grass) {
            sun = min(sun, e_sunlit_near(p, n, distance, at));
        }
    }
    var around = vec4<f32>(0.0, 0.0, 0.0, 1.0);
    if ((e.ambient.x > 0.0 || e.light.z > 0.0) && !grass) {
        around = e_ambient_at(at, distance, n);
    }
    let through = e_through_grass(p, select(-1.0, info.x, grass));
    sun = sun * through.x;
    around.w = around.w * through.y;
    let open = mix(1.0, pow(around.w, 1.35), e.ambient.x);

    let shade = e.sky_colour.xyz;
    let ray = e.sun_colour.xyz;
    let direct = clamp(facing, 0.0, 1.0);
    let had = shade + ray * direct;  // what the game gave
    var fine = vec4<f32>(n, 0.0);
    if (e.relief.x > 0.0 && !grass) {
        fine = e_structure(at, n, distance, people);
    }
    let tilted = clamp(dot(fine.xyz, e.sun.xyz), 0.0, 1.0);
    var get_shade = shade * open * (1.0 + clamp(fine.w * e.relief.z, -0.35, 0.35) + 0.25 * dot(fine.xyz - n, e.up.xyz));
    var get_sun = ray * mix(direct, tilted, smoothstep(0.0, 0.15, facing)) * mix(1.0, sun, e.shadow.x);
    if (e.light.x > 0.0) {
        // more from the sky above, cooler; less from below, warmer; and the sun with more contrast
        let up = dot(n, e.up.xyz);
        let sky = vec3<f32>(1.0) + vec3<f32>(0.10, 0.13, 0.20) * up * e.light.x - vec3<f32>(0.10, 0.12, 0.16) * e.light.x;
        get_shade = get_shade * sky;
        get_sun = get_sun * (1.0 + 0.30 * e.light.x * smoothstep(0.1, 0.9, direct));
    }
    let m = (get_shade + get_sun) / max(had, vec3<f32>(0.05)) * e.light_more.x;
    var c = was * m;
    // what is added is added in light, not in the console's numbers
    var more = vec3<f32>(0.0);
    let base = e_linear(was);
    more = more + base * around.xyz * e.light.z * 2.5;
    if (e.light.y > 0.0) {
        let h = normalize(view + e.sun.xyz);
        let grain = e_bright(base);
        let grey = 1.0 - clamp((max(max(was.x, was.y), was.z) - min(min(was.x, was.y), was.z)) * 3.0, 0.0, 1.0);
        // People get no shine and no light along their edges: their bodies are made of so few triangles that both showed them one by one, on faces above all (the owner, 2026-12-29)
        let shine = select(select(0.04, 0.0, grass), 0.0, people);
        let rough = select(14.0, mix(18.0, 60.0, grey), people);
        let fresnel = 0.04 + 0.96 * pow(1.0 - max(dot(view, h), 0.0), 5.0);
        let spec = pow(max(dot(fine.xyz, h), 0.0), rough) * (rough + 8.0) / 25.0 * (0.25 + fresnel);
        more = more + ray * spec * shine * smoothstep(0.0, 0.2, facing) * sun * e.light.y;
        let edge = pow(1.0 - max(dot(n, view), 0.0), 3.5) * open * smoothstep(-0.4, 0.4, dot(n, e.up.xyz) + 0.3);
        if (grass) {
            // blades let light through: toward their tips, and most where one looks toward the sun
            let toward = 0.5 + 0.5 * max(-dot(view, e.sun.xyz), 0.0);
            more = more + base * ray * vec3<f32>(1.10, 1.0, 0.62) * smoothstep(0.15, 1.0, info.x) * (0.6 + toward) * mix(1.0, sun, e.shadow.x) * e.light.x * 1.3;
        } else {
            more = more + shade * edge * e.light.w * select(0.05, 0.0, people) * (0.04 + base);
        }
    }
    c = e_shown(e_linear(c) + more);
    var o = mix(was, c, fog);
    if (e.glow.w > 0.0) {
        o = e_shown(e_linear(o) + e_air_at(at));
    }

    if (shown == 1u) {
        o = n * 0.5 + 0.5;
    } else if (shown == 2u) {
        o = vec3<f32>(fract(distance / 500.0), fract(distance / 5000.0), select(0.0, 1.0, people));
    } else if (shown == 3u) {
        o = vec3<f32>(sun);
    } else if (shown == 4u) {
        o = vec3<f32>(around.w);
    } else if (shown == 5u) {
        o = e_shown(around.xyz * 3.0);
    } else if (shown == 6u) {
        o = m * 0.5;
    } else if (shown == 7u) {
        o = e_shown(more * 3.0);
    } else if (shown == 8u) {
        o = fine.xyz * 0.5 + 0.5;
    } else if (shown == 9u) {
        o = n;
    } else if (shown == 10u) {
        o = e_air_at(at) * 5.0;
    } else if (shown == 11u) {
        o = vec3<f32>(select(0.0, 1.0, grass), through);
    }
    e_write(at, o);
}

// ---------------------------------------------------------------- the sun in the air

@group(1) @binding(13) var e_air: texture_2d<f32>;
@group(1) @binding(14) var e_small_out: texture_storage_2d<rgba16float, write>;  // pictures of a quarter of the width and half the height, and smaller ones

// Dust and mist in the air are lit where the sun gets to them: the way from the camera to what a dot shows is walked through the shadow maps
@compute @workgroup_size(8, 8)
fn e_air_light(@builtin(global_invocation_id) gid: vec3<u32>) {
    let to = vec2<u32>(e.area.x / 4u, e.area.y / 2u) + gid.xy;
    let at = min(vec2<u32>(to.x * 4u + 1u, to.y * 2u), e.area.zw - vec2<u32>(1u));
    if (to.x * 4u >= e.area.z || to.y * 2u >= e.area.w) {
        return;
    }
    let distance = textureLoad(e_distance, at, 0).x;
    let most = e.reach.z * 0.95;
    let end = select(most, min(distance, most), distance > 0.0);
    let pixel = e_pixel(vec2<f32>(at));
    let along = e.ray_x.xyz * pixel.x + e.ray_y.xyz * pixel.y + e.ray_0.xyz;
    let steps = 24u;
    let noise = e_pattern(vec2<u32>(gid.x, gid.y + u32(e.light_more.w) / 2u));  // its rows are two high
    let person = e.sun.w;
    var sum = 0.0;
    var before = 0.0;
    for (var i = 0u; i < steps; i = i + 1u) {
        let t = (f32(i) + noise) / f32(steps);
        let d = end * t * t;
        let next = f32(i + 1u) / f32(steps);
        let far = end * next * next;
        let p = e.eye.xyz + along * d;
        let map = e_map_of(length(p - e.eye.xyz));
        let q = e.maps[map] * vec4<f32>(p, 1.0);
        let uv = vec2<f32>(q.x * 0.5 + 0.5, 0.5 - q.y * 0.5);
        var lit = 1.0;
        if (all(uv > vec2<f32>(0.0)) && all(uv < vec2<f32>(1.0))) {
            lit = textureSampleCompareLevel(e_maps, e_compare, uv, map, q.z);
        }
        // thicker near the ground: the camera stands two men high
        let high = max(dot(p - e.eye.xyz, e.up.xyz) + 2.0 * person, 0.0) / person;
        // and none right before the camera: a face in a duel stays clear
        sum = sum + lit * (far - before) * exp(-high * 0.22) * exp(-d / (30.0 * person)) * smoothstep(3.0 * person, 16.0 * person, d);
        before = far;
    }
    let view = normalize(along);
    let toward = max(dot(view, e.sun.xyz), 0.0);
    // Seen where one looks toward the sun. (Up to 1.21 four tenths of it lay over everything, whichever way one looked: a grey veil that took the colour from dark slopes and from people far
    // away. The owner, 2026-12-29: "this weird grey coloring in the background")
    let phase = 0.05 + 0.65 * pow(toward, 3.0) + 1.0 * pow(toward, 12.0);
    textureStore(e_small_out, to, vec4<f32>(vec3<f32>(sum / (30.0 * person) * phase), 1.0));
}

@compute @workgroup_size(8, 8)
fn e_air_blur(@builtin(global_invocation_id) gid: vec3<u32>) {
    let low = vec2<i32>(i32(e.area.x / 4u), i32(e.area.y / 2u));
    let high = vec2<i32>(i32(e.area.z / 4u) - 1, i32(e.area.w / 2u) - 1);
    let to = low + vec2<i32>(gid.xy);
    if (any(to > high)) {
        return;
    }
    var sum = vec4<f32>(0.0);
    var weight = 0.0;
    for (var y = -2; y <= 2; y = y + 1) {
        for (var x = -2; x <= 2; x = x + 1) {
            let w = select(1.0, 0.5, abs(x) == 2) * select(1.0, 0.5, abs(y) == 2);
            sum = sum + textureLoad(e_air, clamp(to + vec2<i32>(x, y), low, high), 0) * w;
            weight = weight + w;
        }
    }
    textureStore(e_small_out, to, sum / weight);
}

// ---------------------------------------------------------------- the finish: behind the effects, before the displays

@group(1) @binding(15) var e_small: texture_2d<f32>;
@group(1) @binding(16) var e_smaller: texture_2d<f32>;

// The picture as it is now, for the steps that look at neighbours
@compute @workgroup_size(8, 8)
fn e_finish_read(@builtin(global_invocation_id) gid: vec3<u32>) {
    let at = gid.xy + e.area.xy;
    if (at.x >= e.area.z || at.y >= e.area.w) {
        return;
    }
    let k = (at.y % SCALE) * SCALE + at.x % SCALE;
    let raw = atomicLoad(&vram[addr(e_frame_fmt(), at.x / SCALE, at.y / SCALE).word * SCALE * SCALE + k]);
    let c = vec3<f32>(f32(raw & 0xFFu), f32((raw >> 8u) & 0xFFu), f32((raw >> 16u) & 0xFFu)) / 255.0;
    textureStore(e_colour_out, at, vec4<f32>(c, e_bright(c)));
}

// What is bright enough to glow, a quarter as wide and half as high
@compute @workgroup_size(8, 8)
fn e_glow_first(@builtin(global_invocation_id) gid: vec3<u32>) {
    let to = vec2<u32>(e.area.x / 4u, e.area.y / 2u) + gid.xy;
    if (to.x * 4u >= e.area.z || to.y * 2u >= e.area.w) {
        return;
    }
    var sum = vec3<f32>(0.0);
    var weight = 0.0;
    for (var y = 0u; y < 2u; y = y + 1u) {
        for (var x = 0u; x < 4u; x = x + 1u) {
            let c = e_linear(textureLoad(e_colour, min(vec2<u32>(to.x * 4u + x, to.y * 2u + y), e.area.zw - vec2<u32>(1u)), 0).xyz);
            let w = 1.0 / (1.0 + e_bright(c));  // one very bright dot must not flicker
            sum = sum + c * w;
            weight = weight + w;
        }
    }
    let c = sum / weight;
    let l = max(max(c.x, c.y), c.z);
    let knee = e.glow.y * 0.6;
    let soft = clamp(l - e.glow.y + knee, 0.0, 2.0 * knee);
    let part = max(soft * soft / (4.0 * knee + 1.0e-4), l - e.glow.y) / max(l, 1.0e-4);
    textureStore(e_small_out, to, vec4<f32>(c * max(part, 0.0), 1.0));
}

fn e_size(t: texture_2d<f32>) -> vec2<f32> {
    return vec2<f32>(textureDimensions(t));
}

@compute @workgroup_size(8, 8)
fn e_glow_down(@builtin(global_invocation_id) gid: vec3<u32>) {
    let size = textureDimensions(e_small_out);
    if (any(gid.xy >= size)) {
        return;
    }
    let uv = (vec2<f32>(gid.xy) + 0.5) / vec2<f32>(size);
    let d = 1.0 / e_size(e_small);
    var c = textureSampleLevel(e_small, e_smooth, uv, 0.0) * 4.0;
    c = c + textureSampleLevel(e_small, e_smooth, uv + d * vec2<f32>(-1.0, -1.0), 0.0);
    c = c + textureSampleLevel(e_small, e_smooth, uv + d * vec2<f32>(1.0, -1.0), 0.0);
    c = c + textureSampleLevel(e_small, e_smooth, uv + d * vec2<f32>(-1.0, 1.0), 0.0);
    c = c + textureSampleLevel(e_small, e_smooth, uv + d * vec2<f32>(1.0, 1.0), 0.0);
    textureStore(e_small_out, gid.xy, c / 8.0);
}

@compute @workgroup_size(8, 8)
fn e_glow_up(@builtin(global_invocation_id) gid: vec3<u32>) {
    let size = textureDimensions(e_small_out);
    if (any(gid.xy >= size)) {
        return;
    }
    let uv = (vec2<f32>(gid.xy) + 0.5) / vec2<f32>(size);
    let d = 1.0 / e_size(e_smaller);
    var c = textureSampleLevel(e_smaller, e_smooth, uv, 0.0) * 4.0;
    for (var i = 0u; i < 4u; i = i + 1u) {
        let s = vec2<f32>(select(-1.0, 1.0, (i & 1u) == 1u), select(-1.0, 1.0, i >= 2u));
        c = c + textureSampleLevel(e_smaller, e_smooth, uv + d * s, 0.0);
        c = c + textureSampleLevel(e_smaller, e_smooth, uv + d * select(vec2<f32>(s.x, 0.0), vec2<f32>(0.0, s.x), i >= 2u), 0.0) * 2.0;
    }
    var o = textureLoad(e_small, gid.xy, 0) + c / 16.0 * e.glow.z;
    if (size.x * 4u >= e.area.z) {
        // The last step, a quarter as wide as the picture. A lamp, a fire, the sky between trees glow; where half the picture is bright, the light sand of an open field, all of it gave light to all of
        // it and lay over everything as a veil (up to 1.25). So the more of the picture is bright, the less: how much there is on average, asked at 24 places of the blurred one
        let low = vec2<f32>(e.area.xy) / (vec2<f32>(size) * vec2<f32>(4.0, 2.0));
        let high = vec2<f32>(e.area.zw) / (vec2<f32>(size) * vec2<f32>(4.0, 2.0));
        var all_of_it = 0.0;
        for (var y = 0u; y < 4u; y = y + 1u) {
            for (var x = 0u; x < 6u; x = x + 1u) {
                let g = textureSampleLevel(e_smaller, e_smooth, mix(low, high, (vec2<f32>(f32(x), f32(y)) + 0.5) / vec2<f32>(6.0, 4.0)), 0.0).xyz;
                all_of_it = all_of_it + max(max(g.x, g.y), g.z) / 24.0;
            }
        }
        o = o / (1.0 + max(all_of_it - 0.10, 0.0) * 6.0);
    }
    textureStore(e_small_out, gid.xy, o);
}

fn e_at(at: vec2<i32>) -> vec4<f32> {
    return textureLoad(e_colour, clamp(at, vec2<i32>(e.area.xy), vec2<i32>(e.area.zw) - 1), 0);
}

fn e_between(at: vec2<f32>) -> vec4<f32> {
    let low = vec2<f32>(e.area.xy) + 0.5;
    return textureSampleLevel(e_colour, e_smooth, clamp(at, low, vec2<f32>(e.area.zw) - 0.5) / e_size(e_colour), 0.0);
}

// Smooth edges, by the brightness (after Timothy Lottes' FXAA): along an edge its two ends are looked for, and how near the closer one is says how far
// the dot is moved over the edge
// (three steps: 1 looks only a little way along an edge, 3 further and at fainter ones)
fn e_smooth_edges(at: vec2<i32>) -> vec4<f32> {
    let fine = e.finish.y > 2.5;
    let looks = select(select(10, 5, e.finish.y < 1.5), 20, fine);
    let m = e_at(at);
    let n = e_at(at + vec2<i32>(0, -1)).w;
    let s = e_at(at + vec2<i32>(0, 1)).w;
    let w = e_at(at + vec2<i32>(-1, 0)).w;
    let o = e_at(at + vec2<i32>(1, 0)).w;
    let high = max(m.w, max(max(n, s), max(w, o)));
    let low = min(m.w, min(min(n, s), min(w, o)));
    let range = high - low;
    if (range < select(max(0.03, high * 0.10), max(0.018, high * 0.055), fine)) {
        return m;
    }
    let nw = e_at(at + vec2<i32>(-1, -1)).w;
    let no = e_at(at + vec2<i32>(1, -1)).w;
    let sw = e_at(at + vec2<i32>(-1, 1)).w;
    let so = e_at(at + vec2<i32>(1, 1)).w;
    let level = abs(nw + sw - 2.0 * w) + 2.0 * abs(n + s - 2.0 * m.w) + abs(no + so - 2.0 * o);
    let upright = abs(nw + no - 2.0 * n) + 2.0 * abs(w + o - 2.0 * m.w) + abs(sw + so - 2.0 * s);
    let flat_edge = level >= upright;
    let a = select(w, n, flat_edge);
    let b = select(o, s, flat_edge);
    let ga = abs(a - m.w);
    let gb = abs(b - m.w);
    let first = ga >= gb;
    let across = select(vec2<f32>(1.0, 0.0), vec2<f32>(0.0, 1.0), flat_edge) * select(1.0, -1.0, first);
    let along = select(vec2<f32>(0.0, 1.0), vec2<f32>(1.0, 0.0), flat_edge);
    let mean = 0.5 * (m.w + select(b, a, first));
    let steep = 0.25 * max(ga, gb);
    let here = vec2<f32>(at) + 0.5;
    let start = here + across * 0.5;
    var da = 1.0;
    var db = 1.0;
    var ea = 0.0;
    var eb = 0.0;
    var fa = false;
    var fb = false;
    var step = 1.0;
    for (var i = 0; i < looks; i = i + 1) {
        if (!fa) {
            ea = e_between(start - along * da).w - mean;
            fa = abs(ea) >= steep;
        }
        if (!fb) {
            eb = e_between(start + along * db).w - mean;
            fb = abs(eb) >= steep;
        }
        if (fa && fb) {
            break;
        }
        step = select(1.0, 2.0, i > select(3, 9, fine));
        if (!fa) {
            da = da + step;
        }
        if (!fb) {
            db = db + step;
        }
    }
    let near_a = da < db;
    let right = (select(eb, ea, near_a) < 0.0) != (m.w - mean < 0.0);
    var shift = select(0.0, 0.5 - min(da, db) / (da + db), right);
    let all_round = (2.0 * (n + s + w + o) + nw + no + sw + so) / 12.0;
    let single = smoothstep(0.0, 1.0, clamp(abs(all_round - m.w) / range, 0.0, 1.0));
    shift = max(shift, single * single * select(0.6, 0.8, fine));
    return e_between(here + across * shift);
}

// How much of the way from one sample to a neighbour lies in the triangle that the mark names: where the line between them leaves it, 0 to 1
fn e_leaves(mark: u32, from_: vec2<f32>, to: vec2<f32>) -> f32 {
    let p = (mark & 0xFFFFFFu) - 1u;
    let a = vec2<f32>(fat(p + 4u), fat(p + 5u));
    let b = vec2<f32>(fat(p + 6u), fat(p + 7u));
    let c = vec2<f32>(fat(p + 8u), fat(p + 9u));
    let inv = fat(p + 10u);
    let s = from_ / f32(SCALE);
    let u = to / f32(SCALE);
    let ws = vec3<f32>((b.x - s.x) * (c.y - s.y) - (c.x - s.x) * (b.y - s.y), (c.x - s.x) * (a.y - s.y) - (a.x - s.x) * (c.y - s.y), (a.x - s.x) * (b.y - s.y) - (b.x - s.x) * (a.y - s.y)) * inv;
    let wu = vec3<f32>((b.x - u.x) * (c.y - u.y) - (c.x - u.x) * (b.y - u.y), (c.x - u.x) * (a.y - u.y) - (a.x - u.x) * (c.y - u.y), (a.x - u.x) * (b.y - u.y) - (b.x - u.x) * (a.y - u.y)) * inv;
    var leaves = 1.0;
    for (var i = 0u; i < 3u; i = i + 1u) {
        if (wu[i] < 0.0 && ws[i] >= 0.0) {
            leaves = min(leaves, ws[i] / (ws[i] - wu[i]));
        }
    }
    return leaves;
}

fn e_mark_at(at: vec2<i32>) -> u32 {
    let u = vec2<u32>(at);
    let mark = e_marks[addr(e_frame_fmt(), u.x / SCALE, u.y / SCALE).word * SCALE * SCALE + (u.y % SCALE) * SCALE + u.x % SCALE];
    return select(0u, mark, (mark >> 24u) == e.more.y && (mark & 0xFFFFFFu) != 0u);
}

// The outline of things, exactly: where something nearer ends between two samples, its triangle says where. A sample is as large as the way half to
// its neighbours, so what is missing or too much of that is mixed in. xy: to which neighbour, z: how much
fn e_outline(at: vec2<i32>) -> vec3<f32> {
    let mine = textureLoad(e_distance, at, 0).x;
    var best = vec3<f32>(0.0);
    for (var i = 0u; i < 4u; i = i + 1u) {
        let way = vec2<i32>(select(0, select(1, -1, i == 1u), i < 2u), select(0, select(1, -1, i == 3u), i >= 2u));
        let q = at + way;
        if (any(q < vec2<i32>(e.area.xy)) || any(q >= vec2<i32>(e.area.zw))) {
            continue;
        }
        let other = textureLoad(e_distance, q, 0).x;
        let sky = (mine <= 0.0) != (other <= 0.0);
        if (!sky && (mine <= 0.0 || abs(mine - other) < min(mine, other) * 0.012 + 2.0)) {
            continue;
        }
        var amount = 0.0;
        if (mine > 0.0 && (other <= 0.0 || mine < other)) {  // it is this sample's own thing that ends
            let mark = e_mark_at(at);
            if (mark != 0u) {
                amount = 0.5 - e_leaves(mark, vec2<f32>(at), vec2<f32>(q));
            }
        } else {
            let mark = e_mark_at(q);
            if (mark != 0u) {
                amount = e_leaves(mark, vec2<f32>(q), vec2<f32>(at)) - 0.5;
            }
        }
        if (amount > best.z) {
            best = vec3<f32>(vec2<f32>(way), amount);
        }
    }
    return best;
}

@compute @workgroup_size(8, 8)
fn e_finish(@builtin(global_invocation_id) gid: vec3<u32>) {
    let at = gid.xy + e.area.xy;
    if (at.x >= e.area.z || at.y >= e.area.w) {
        return;
    }
    let q = vec2<i32>(at);
    var c = e_at(q).xyz;
    if (e.finish.y > 0.0) {
        c = e_smooth_edges(q).xyz;
        var outline = vec3<f32>(0.0);
        if (e.finish.y > 1.5) {
            outline = e_outline(q);
        }
        if (outline.z > 0.0) {
            c = mix(e_at(q).xyz, e_at(q + vec2<i32>(outline.xy)).xyz, outline.z);
        }
    }
    if (e.finish.x > 0.0) {  // a little crisper, never beyond what is around
        let n = e_at(q + vec2<i32>(0, -1)).xyz;
        let s = e_at(q + vec2<i32>(0, 1)).xyz;
        let w = e_at(q + vec2<i32>(-1, 0)).xyz;
        let o = e_at(q + vec2<i32>(1, 0)).xyz;
        let low = min(c, min(min(n, s), min(w, o)));
        let high = max(c, max(max(n, s), max(w, o)));
        let room = sqrt(clamp(min(low, 1.0 - high) / max(high, vec3<f32>(1.0e-3)), vec3<f32>(0.0), vec3<f32>(1.0)));
        let k = room * -0.125 * e.finish.x;
        c = clamp((c + (n + s + w + o) * k) / (1.0 + 4.0 * k), vec3<f32>(0.0), vec3<f32>(1.0));
    }
    var l = e_linear(c);
    if (e.glow.x > 0.0) {
        let uv = (vec2<f32>(at) + 0.5) / (e_size(e_small) * vec2<f32>(4.0, 2.0));
        let g = textureSampleLevel(e_small, e_smooth, uv, 0.0).xyz * e.glow.x;
        l = l + g * (1.0 - clamp(l, vec3<f32>(0.0), vec3<f32>(1.0)) * 0.7);
    }
    if (e.tone.w > 0.0) {
        l = l * e.finish.z;
        let warm = e.tone.z;
        l = l * vec3<f32>(1.0 + 0.06 * warm, 1.0, 1.0 - 0.07 * warm);
        let grey = e_bright(l);
        l = max(mix(vec3<f32>(grey), l, e.tone.y), vec3<f32>(0.0));
        var s = e_shown(l);
        // the bright end is rounded off, the middle gets a gentle S
        s = select(s, 0.85 + 0.15 * (1.0 - exp(-(s - 0.85) / 0.15)), s > vec3<f32>(0.85));
        let curve = s * s * (3.0 - 2.0 * s);
        s = mix(s, curve, e.tone.x);
        if (e.finish.w > 0.0) {  // film: cool shades, warm lights, darker corners
            let b = e_bright(s);
            s = s + vec3<f32>(-0.025, 0.004, 0.035) * (1.0 - smoothstep(0.0, 0.5, b)) + vec3<f32>(0.035, 0.012, -0.03) * smoothstep(0.4, 1.0, b);
            let v = (vec2<f32>(at - e.area.xy) + 0.5) / vec2<f32>(e.area.zw - e.area.xy) - 0.5;
            s = s * (1.0 - 0.42 * dot(v, v));
        }
        e_write(at, s);
        return;
    }
    e_write(at, e_shown(l));
}

// ---------------------------------------------------------------- how far away every sample is, and nothing else

// What e_surfaces finds out about distances, for pictures whose effects need no light: their weld, grass and lighting are left out
@compute @workgroup_size(8, 8)
fn e_distances(@builtin(global_invocation_id) gid: vec3<u32>) {
    let at = gid.xy + e.area.xy;
    if (at.x >= e.area.z || at.y >= e.area.w) {
        return;
    }
    let mark = e_mark_at(vec2<i32>(at));
    if (mark == 0u) {
        textureStore(e_distance_out, at, vec4<f32>(0.0));
        return;
    }
    let p = (mark & 0xFFFFFFu) - 1u;
    let s = vec2<f32>(at) / f32(SCALE);
    let a = vec2<f32>(fat(p + 4u), fat(p + 5u));
    let b = vec2<f32>(fat(p + 6u), fat(p + 7u));
    let c = vec2<f32>(fat(p + 8u), fat(p + 9u));
    let inv = fat(p + 10u);
    let w0 = ((b.x - s.x) * (c.y - s.y) - (c.x - s.x) * (b.y - s.y)) * inv;
    let w1 = ((c.x - s.x) * (a.y - s.y) - (a.x - s.x) * (c.y - s.y)) * inv;
    let near = vec3<f32>(e_near(p, 0u), e_near(p, 1u), e_near(p, 2u));
    textureStore(e_distance_out, at, vec4<f32>(1.0 / max(dot(near, vec3<f32>(w0, w1, 1.0 - w0 - w1)), 1.0e-7)));
}

// The distances of a finished picture are kept until it is shown: by then the next one is being drawn (depth_share.cpp)
@compute @workgroup_size(8, 8)
fn e_keep(@builtin(global_invocation_id) gid: vec3<u32>) {
    let at = gid.xy + e.area.xy;
    if (at.x >= e.area.z || at.y >= e.area.w) {
        return;
    }
    textureStore(e_distance_out, at, vec4<f32>(textureLoad(e_distance, at, 0).x));
}

// ---------------------------------------------------------------- depth of field

// Only what lies far behind the fight gets soft, as in the later games of the series: people one can reach are always sharp. Worked out on dots half as
// wide as a sample's row is high (they are nearly square). All colours here are light, multiplied with how blurred they are: what is sharp has no
// part in what surrounds it, so nobody has a halo, and an outline stays an outline.

// How much of the strongest blur something at this distance gets: nothing up to e.lens.x, all from about four times that on, and in the sky
fn e_blur_of(distance: f32) -> f32 {
    if (distance <= 0.0) {
        return 1.0;
    }
    let x = clamp((1.0 - e.lens.x / distance) * 1.3, 0.0, 1.0);
    return x * x * (3.0 - 2.0 * x);
}

fn e_lens_place(gid: vec2<u32>) -> vec2<u32> {
    return vec2<u32>(e.area.x / 2u, e.area.y) + gid;
}

@compute @workgroup_size(8, 8)
fn e_lens_first(@builtin(global_invocation_id) gid: vec3<u32>) {
    let to = e_lens_place(gid.xy);
    if (to.x * 2u >= e.area.z || to.y >= e.area.w) {
        return;
    }
    var sum = vec4<f32>(0.0);
    var most = 0.0;
    for (var i = 0u; i < 2u; i = i + 1u) {
        let at = vec2<u32>(min(to.x * 2u + i, e.area.z - 1u), to.y);
        let b = e_blur_of(textureLoad(e_distance, at, 0).x);
        sum = sum + vec4<f32>(e_linear(textureLoad(e_colour, at, 0).xyz) * b, b);
        most = max(most, b);
    }
    textureStore(e_small_out, to, vec4<f32>(sum.xyz / max(sum.w, 1.0e-4) * most, most));
}

fn e_lens_at(at: vec2<f32>) -> vec4<f32> {
    let low = vec2<f32>(f32(e.area.x / 2u), f32(e.area.y)) + 0.5;
    let high = vec2<f32>(f32((e.area.z + 1u) / 2u), f32(e.area.w)) - 0.5;
    return textureSampleLevel(e_small, e_smooth, clamp(at, low, high) / e_size(e_small), 0.0);
}

// The blur itself: places on a spiral that fills a round spot evenly (each turned by the golden angle from the one before)
@compute @workgroup_size(8, 8)
fn e_lens_blur(@builtin(global_invocation_id) gid: vec3<u32>) {
    let to = e_lens_place(gid.xy);
    if (to.x * 2u >= e.area.z || to.y >= e.area.w) {
        return;
    }
    let own = textureLoad(e_small, to, 0);
    if (own.w <= 0.004) {
        textureStore(e_small_out, to, vec4<f32>(0.0));
        return;
    }
    let here = vec2<f32>(to) + 0.5;
    let radius = own.w * e.lens.y;
    let count = u32(e.lens.w);
    var way = vec2<f32>(1.0, 0.0);
    var sum = vec4<f32>(own.xyz / own.w, 1.0);
    for (var i = 0u; i < count; i = i + 1u) {
        way = vec2<f32>(way.x * -0.7373688 - way.y * 0.6754903, way.x * 0.6754903 + way.y * -0.7373688);
        let r = sqrt((f32(i) + 0.5) / f32(count)) * radius;
        let s = e_lens_at(here + way * vec2<f32>(e.lens.z, 1.0) * r);
        // a place that is less blurred itself (it is nearer) does not reach as far as here
        let w = clamp(s.w * e.lens.y - r + 1.0, 0.0, 1.0) * min(s.w * 16.0, 1.0);
        sum = sum + vec4<f32>(s.xyz / max(s.w, 1.0e-3), 1.0) * w;
    }
    textureStore(e_small_out, to, vec4<f32>(sum.xyz / sum.w, 1.0));
}

// The gaps between those places are closed, and the first dots inside an outline get the colour behind it, for the last step's looks between the dots
@compute @workgroup_size(8, 8)
fn e_lens_fill(@builtin(global_invocation_id) gid: vec3<u32>) {
    let to = e_lens_place(gid.xy);
    if (to.x * 2u >= e.area.z || to.y >= e.area.w) {
        return;
    }
    let low = vec2<i32>(e_lens_place(vec2<u32>(0u)));
    let high = vec2<i32>(i32((e.area.z + 1u) / 2u), i32(e.area.w)) - 1;
    var sum = vec4<f32>(0.0);
    for (var y = -1; y <= 1; y = y + 1) {
        for (var x = -1; x <= 1; x = x + 1) {
            sum = sum + textureLoad(e_small, clamp(vec2<i32>(to) + vec2<i32>(x, y), low, high), 0) * select(1.0, 0.7, x != 0 && y != 0);
        }
    }
    textureStore(e_small_out, to, select(vec4<f32>(0.0), vec4<f32>(sum.xyz / max(sum.w, 1.0e-4), 1.0), sum.w > 0.0));
}

@compute @workgroup_size(8, 8)
fn e_lens_mix(@builtin(global_invocation_id) gid: vec3<u32>) {
    let at = gid.xy + e.area.xy;
    if (at.x >= e.area.z || at.y >= e.area.w) {
        return;
    }
    let part = smoothstep(0.2, 1.1, e_blur_of(textureLoad(e_distance, at, 0).x) * e.lens.y);
    if (part <= 0.0) {
        return;  // it stays what it is, to the last bit
    }
    let s = e_lens_at((vec2<f32>(at) + 0.5) * vec2<f32>(0.5, 1.0));
    if (s.w > 0.01) {
        e_write(at, e_shown(mix(e_linear(textureLoad(e_colour, at, 0).xyz), s.xyz / s.w, part)));
    }
}

// What the game draws over the land and the people: dust, fire, trails, water, names and life bars. It leaves no depth behind, but its corners have one.
// So the card draws them once more into a picture of their own (e_veil, card.wgsl): how much of a place they cover, and how blurred that is. What they
// changed is what the picture has now and did not have before them (e_before); that gets the blur and is added again, however it was mixed in.
@group(1) @binding(20) var e_before: texture_2d<f32>;
@group(1) @binding(21) var e_veil: texture_2d<f32>;  // x: e_blur_of times w; w: how much is covered

fn e_veil_part(veil: vec4<f32>) -> f32 {
    return smoothstep(0.2, 1.1, veil.x / max(veil.w, 1.0e-3) * e.lens.y);
}

// What the effects changed, without what is sharp; w: how wide its spot is, in rows of dots, or less than 0: how much of the place something sharp has
@compute @workgroup_size(8, 8)
fn e_veil_first(@builtin(global_invocation_id) gid: vec3<u32>) {
    let to = e_lens_place(gid.xy);
    if (to.x * 2u >= e.area.z || to.y >= e.area.w) {
        return;
    }
    var sum = vec3<f32>(0.0);
    var wide = 0.0;
    var sharp = 0.0;
    for (var i = 0u; i < 2u; i = i + 1u) {
        let at = vec2<u32>(min(to.x * 2u + i, e.area.z - 1u), to.y);
        let veil = textureLoad(e_veil, at, 0);
        let part = e_veil_part(veil);
        if (veil.w > 0.004 && part > 0.0) {
            sum = sum + (e_linear(textureLoad(e_colour, at, 0).xyz) - e_linear(textureLoad(e_before, at, 0).xyz)) * min(part * 4.0, 1.0);
            wide = max(wide, veil.x / max(veil.w, 1.0e-3) * e.lens.y);
        }
        let seen = textureLoad(e_distance, at, 0).x;
        sharp = sharp + max(veil.w * (1.0 - part), select(0.0, 1.0, seen > 0.0 && e_blur_of(seen) * e.lens.y < 0.2)) * 0.5;
    }
    textureStore(e_small_out, to, vec4<f32>(sum * 0.5, select(-sharp, max(wide, 0.5), wide > 0.0)));
}

// Every dot of it is spread over its spot: seen from the place it falls on, the sum of all whose spot reaches here, each as thin as its spot is large.
// w: how much of the surroundings has something soft. Where something sharp stands in front, what is behind it is not known; it is left out, or a wide thing like water would get a dark rim there.
@compute @workgroup_size(8, 8)
fn e_veil_blur(@builtin(global_invocation_id) gid: vec3<u32>) {
    let to = e_lens_place(gid.xy);
    if (to.x * 2u >= e.area.z || to.y >= e.area.w) {
        return;
    }
    let low = vec2<i32>(e_lens_place(vec2<u32>(0u)));
    let high = vec2<i32>(i32((e.area.z + 1u) / 2u), i32(e.area.w)) - 1;
    let own = textureLoad(e_small, to, 0);
    var reach = max(own.w, 0.0);
    for (var i = 0u; i < 16u; i = i + 1u) {  // does anything around reach as far as here
        let r = select(0.5, 1.0, (i & 1u) == 1u) * e.lens.y;
        let turn = f32(i) * E_PI * 0.125;
        let s = textureLoad(e_small, clamp(vec2<i32>(to) + vec2<i32>(round(vec2<f32>(cos(turn) * e.lens.z, sin(turn)) * r)), low, high), 0).w;
        reach = max(reach, select(0.0, s, s + 1.0 >= r));
    }
    if (reach <= 0.0) {
        textureStore(e_small_out, to, vec4<f32>(0.0));
        return;
    }
    let count = u32(e.lens.w);
    let all = f32(count + 1u);
    var way = vec2<f32>(1.0, 0.0);
    var sum = vec4<f32>(own.xyz, 1.0) * select(0.0, min(reach * reach / max(own.w * own.w, 1.0), f32(count)), own.w > 0.0);
    var hidden = 0.0;
    for (var i = 0u; i < count; i = i + 1u) {
        way = vec2<f32>(way.x * -0.7373688 - way.y * 0.6754903, way.x * 0.6754903 + way.y * -0.7373688);
        let r = sqrt((f32(i) + 0.5) / f32(count)) * reach;
        let s = textureLoad(e_small, clamp(vec2<i32>(to) + vec2<i32>(round(way * vec2<f32>(e.lens.z, 1.0) * r)), low, high), 0);
        if (s.w > 0.0) {
            if (r <= s.w + 0.5) {
                sum = sum + vec4<f32>(s.xyz, 1.0) * (reach * reach / max(s.w * s.w, 1.0));
            }
        } else if (own.w > 0.0 && r <= own.w + 0.5) {
            hidden = hidden - s.w * (reach * reach / max(own.w * own.w, 1.0));
        }
    }
    textureStore(e_small_out, to, sum / max(all - hidden, all * 0.1));
}

// The gaps between those places are closed
@compute @workgroup_size(8, 8)
fn e_veil_fill(@builtin(global_invocation_id) gid: vec3<u32>) {
    let to = e_lens_place(gid.xy);
    if (to.x * 2u >= e.area.z || to.y >= e.area.w) {
        return;
    }
    let low = vec2<i32>(e_lens_place(vec2<u32>(0u)));
    let high = vec2<i32>(i32((e.area.z + 1u) / 2u), i32(e.area.w)) - 1;
    var sum = vec4<f32>(0.0);
    for (var y = -1; y <= 1; y = y + 1) {
        for (var x = -1; x <= 1; x = x + 1) {
            sum = sum + textureLoad(e_small, clamp(vec2<i32>(to) + vec2<i32>(x, y), low, high), 0) * select(1.0, 0.7, x != 0 && y != 0);
        }
    }
    textureStore(e_small_out, to, sum / 7.8);
}

@compute @workgroup_size(8, 8)
fn e_veil_mix(@builtin(global_invocation_id) gid: vec3<u32>) {
    let at = gid.xy + e.area.xy;
    if (at.x >= e.area.z || at.y >= e.area.w) {
        return;
    }
    let veil = textureLoad(e_veil, at, 0);
    // Of what the effects changed here the sharp part stays. What gets soft comes from all around, as much as this place is out of focus itself: what covers
    // it, and as far as that does not, the land or the people there. So nothing falls on what is sharp and in front.
    let own = select(0.0, e_veil_part(veil), veil.w > 0.004);
    let part = mix(smoothstep(0.2, 1.1, e_blur_of(textureLoad(e_distance, at, 0).x) * e.lens.y), own, veil.w);
    let soft = e_lens_at((vec2<f32>(at) + 0.5) * vec2<f32>(0.5, 1.0)) * part;
    if (own <= 0.0 && all(abs(soft.xyz) < vec3<f32>(2.0e-4))) {
        return;  // it stays what it is, to the last bit
    }
    let before = e_linear(textureLoad(e_before, at, 0).xyz);
    let changed = e_linear(textureLoad(e_colour, at, 0).xyz) - before;
    // (a gap in something soft, reeds before the water: what is thin and in front of both is in what comes from around already)
    e_write(at, e_shown(before + changed * (1.0 - max(own, min(soft.w, 1.0))) + soft.xyz));
}
