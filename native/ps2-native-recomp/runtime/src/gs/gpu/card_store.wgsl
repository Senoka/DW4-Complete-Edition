
// What the card drew goes back into the console's memory (card.inl; the rest of this program is gs.wgsl)
@group(1) @binding(0) var card_color: texture_2d<f32>;
@group(1) @binding(1) var card_depth: texture_depth_2d;

// (card.wgsl, card_whole, the other way)
fn card_deep(z: f32) -> u32 {
    if (prm(21u) == 0u) {
        return u32(z + 0.5);
    }
    if (z < 1024.0) {
        return u32(z * 8.0 + 0.01);
    }
    return deep(u32(z + 0.01));
}

@compute @workgroup_size(8, 8)
fn card_store(@builtin(global_invocation_id) gid: vec3<u32>) {
    if (gid.x >= prm(14u) || gid.y >= prm(15u)) {
        return;
    }
    let sx = prm(12u) + gid.x;
    let sy = prm(13u) + gid.y;
    let s = load_setup(prm(2u));
    let k = (sy % SCALE) * SCALE + sx % SCALE;
    write_frame(s, addr(s.ff, sx / SCALE, sy / SCALE), k, pack4x8unorm(textureLoad(card_color, vec2<u32>(sx, sy), 0)), 0u);
    if (prm(10u) != 0u) {
        store(addr(s.zf, sx / SCALE, sy / SCALE), k, card_deep(textureLoad(card_depth, vec2<u32>(sx, sy), 0) * 16777216.0));
    }
}

// ... and the marks (what nothing was drawn on keeps the one it has)
@group(1) @binding(2) var card_marks: texture_2d<u32>;
@group(1) @binding(3) var<storage, read_write> marks_kept: array<u32>;

@compute @workgroup_size(8, 8)
fn card_store_marks(@builtin(global_invocation_id) gid: vec3<u32>) {
    if (gid.x >= prm(14u) || gid.y >= prm(15u)) {
        return;
    }
    let sx = prm(12u) + gid.x;
    let sy = prm(13u) + gid.y;
    let mark = textureLoad(card_marks, vec2<u32>(sx, sy), 0).x;
    if (mark != 1u) {
        let at = addr(fmt_at(prm(2u) + 30u), sx / SCALE, sy / SCALE);
        marks_kept[at.word * SCALE * SCALE + (sy % SCALE) * SCALE + sx % SCALE] = mark;
    }
}
