
// One of the game's textures becomes one of the card's own (card.inl; the rest of this program is gs.wgsl). A texture that is not a square, or smaller than the 64 of the smallest kind, is there
// several times side by side, so going round at its edges is what the card does by itself.
// It is written into a buffer (prm 3: from which word, prm 4: words a row, prm 9: how wide and high) and copied from there into its layer
@group(1) @binding(0) var<storage, read_write> card_into: array<u32>;

@compute @workgroup_size(8, 8)
fn card_unpack(@builtin(global_invocation_id) gid: vec3<u32>) {
    if (gid.x >= prm(9u) || gid.y >= prm(9u)) {
        return;
    }
    let place = prm(3u) + gid.y * prm(4u) + gid.x;
    // A level the texture does not have (prm 7): the mean of the four texels of the one before (prm 12: where that one is, prm 13: words a row). Only the texture filter reads such ones
    if (prm(7u) != 0u) {
        let from_ = prm(12u) + gid.y * 2u * prm(13u) + gid.x * 2u;
        let row = prm(13u);
        let sum = unpack4x8unorm(card_into[from_]) + unpack4x8unorm(card_into[from_ + 1u]) + unpack4x8unorm(card_into[from_ + row]) + unpack4x8unorm(card_into[from_ + row + 1u]);
        card_into[place] = pack4x8unorm(sum * 0.25);
        return;
    }
    var s = load_setup(prm(2u));
    if (prm(5u) != 0u) {  // a smaller level of it: with a place, a width and a size of its own
        s.mip_at = prm(6u);
        s = level_setup(s, prm(5u));
    }
    var row_ = gid.y & ((1u << s.th) - 1u);
    if (prm(14u) != 0u) {  // below these rows lies something else: the last of them goes on
        row_ = min(row_, prm(14u) - 1u);
    }
    let c = fetch_at(s, gid.x & ((1u << s.tw) - 1u), row_, 0u);
    card_into[place] = c;
}
