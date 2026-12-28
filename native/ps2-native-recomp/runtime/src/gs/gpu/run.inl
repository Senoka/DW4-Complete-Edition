// A whole strip at once (part of gpu.cpp).
//
// draw() asks some thirty things about every shape: has the set-up changed, does the batch have to be cut, does the texture lie under what was drawn, which stage of the scene is it. Within a strip
// nothing of that changes, and every corner was read, moved and turned into numbers three times, once for each triangle it belongs to. In the largest battles (110,000 triangles a picture) that was
// half the time of the drawing thread. Here the questions are asked once (run_ready), every corner is worked out once, and what is written down for a triangle is word for word what draw() writes.
// Whatever is not plain goes through draw() as before, shape by shape. PS2_RUNS=0: everything.
const bool g_runs = os::env("PS2_RUNS") != "0";

struct RunFacts {  // what depends on the set-up and the box alone
    std::uint32_t serial = 0, box = 0;
    bool plain = false;
} g_run_facts;

bool run_plain(const SetupCache &cache) {  // for every shape of this set-up, wherever in the scissor box it lies
    const std::uint32_t *setup = cache.setup, flags = cache.flags;
    if (flags & 16u) return false;  // texture places in texels: displays
    const std::uint32_t atst = setup[7] & 7u, afail = (setup[7] >> 4) & 3u, ztst = (setup[7] >> 8) & 3u;
    const bool ate = flags & 64u, zte = flags & 512u, base_z = zte && !(flags & 32u), z_possible = !(zte && ztst == 0u), can_pass = !ate || atst != 0u, can_fail = ate && atst != 1u;
    if (z_possible && base_z && (can_pass || (can_fail && afail == 2u)) && g_box.shared) return false;
    if (!(flags & 2u)) return true;
    if (g_scale > 1 && !(flags & 16384u) && cache.mip[0] == 0) return false;  // may be a picture copied dot by dot (is_centred_1to1_rect_tri)
    const int x0 = static_cast<int>(setup[10] & 0xFFFFu), x1 = static_cast<int>(setup[10] >> 16), y0 = static_cast<int>(setup[11] & 0xFFFFu), y1 = static_cast<int>(setup[11] >> 16);
    if (x0 > x1 || y0 > y1 || x1 > 2047 || y1 > 2047) return false;
    const Range color = pages(setup[1], setup[2], setup[3], x0, y0, x1, y1), depth = pages(setup[5], setup[2], setup[6], x0, y0, x1, y1);
    const auto under = [&](const Range &t) { return t.overlaps(color.lo, color.hi) || t.overlaps(depth.lo, depth.hi); };
    for (std::uint32_t n = 0; n <= cache.mip_top; ++n)
        if (under(cache.mip_levels[n])) return false;
    return !under(cache.tex);
}

bool run_body(const std::uint32_t *setup, std::uint32_t flags) { return (flags & 2u) && (flags & 512u) && !(flags & 32u) && !((flags & 64u) && (setup[7] & 7u) == 0u); }  // as in enhance_watch

// The strip can go on without questions: draw() has taken a shape of this set-up into the open batch, and nothing has happened since
bool run_ready(const State &st) {
    const SetupCache &cache = g_setup_cache;
    const Batch &b = g_batch;
    std::uint64_t attr = st.prim;
    if (!(st.prmodecont & 1u)) attr = (st.prim & 7u) | (st.prmode & ~7ull);
    if (!setup_kept(st, attr) || b.setup_serial != cache.serial || b.prims.empty() || b.key != cache.key) return false;
    static const bool tests = !os::env("PS2_BATCH_LOG").empty() || !os::env("PS2_AFTER_LIST").empty();
    if (g_live || g_leaving_out || tests || stat::g_on || enhance::g_tracing || (g_image.active && !g_image.pending.empty()) || g_exact.pending_valid || g_exact.state == 1) [[unlikely]] return false;
    if (g_run_facts.serial != cache.serial || g_run_facts.box != g_box.serial) g_run_facts = {cache.serial, g_box.serial, run_plain(cache)};
    if (!g_run_facts.plain) return false;
    const std::uint32_t *setup = cache.setup, flags = cache.flags;
    if (setup[1] != g_picture_target) return false;
    if (g_scale > 1 && (flags & 2u) && (flags & 16384u) && (cache.drawn_seq != g_rendered_seq || cache.drawn)) return false;
    if (b.zwrite) {  // could it write colour without depth on pages that wait for depth? (as in draw())
        const std::uint32_t atst = setup[7] & 7u, afail = (setup[7] >> 4) & 3u;
        const bool ate = flags & 64u, zte = flags & 512u, base_z = zte && !(flags & 32u), can_pass = !ate || atst != 0u, can_fail = ate && atst != 1u;
        if (!(zte && ((setup[7] >> 8) & 3u) == 0u) && ((can_pass && !base_z) || (can_fail && (afail == 1u || afail == 3u)))) {
            if (g_box.alias_seq != b.zscissor_seq) g_box.alias_seq = b.zscissor_seq, g_box.alias = overlaps_pages(g_box.colour, b.zscissor);
            if (g_box.alias) return false;
        }
    }
    if (g_enhancing) {
        const Scene &sc = g_scene;
        if (!run_body(setup, flags) ? sc.stage != Scene::kNone && sc.stage != Scene::kLand : (sc.stage != Scene::kLand && sc.stage != Scene::kPeople) || setup[1] != sc.frame) return false;
    }
    return true;
}

#if defined(__SSE4_1__)
// Four triangles of a strip side by side, with the same sums as the loop in run() makes for one. PS2_RUN_FOUR=0: one at a time.
const bool g_run_four = os::env("PS2_RUN_FOUR") != "0";
std::uint64_t g_run_fours = 0, g_run_ones = 0;  // corners that went the one way and the other
#endif

struct RunCorner {
    prim_setup::vec::F4 at;   // x, y, x, y in pixels
    prim_setup::vec::F4 stq;  // s, t, q and one more
    std::int32_t x, y;        // in sixteenths, from the picture's corner
    std::uint32_t z, color;
    std::uint8_t f, part;
};

// `p`: `corners` corners as PACKED ST, RGBAQ and XYZF2 (`fogged`) or XYZ2. Takes as many as it can and leaves `st` as if each had been written by itself; 0: none
[[gnu::hot]] std::uint32_t run(State &st, const std::uint8_t *p, std::uint32_t corners, bool fogged) {
    PS2_SETUP_NO_FMA
    using prim_setup::vec::F4;
    using prim_setup::vec::I4;
    if (!g_runs || !run_ready(st)) return 0;
    const SetupCache &cache = g_setup_cache;
    Batch &b = g_batch;
    const std::uint32_t *setup = cache.setup, flags = cache.flags;
    const bool iip = flags & 1u, textured = flags & 2u;
    const Context &c = st.ctx[(cache.attr >> 9) & 1u];
    const int ofx = static_cast<int>(c.xyoffset & 0xFFFFu), ofy = static_cast<int>((c.xyoffset >> 32) & 0xFFFFu);
    const int bias = prim_setup::first_bias(g_scale);
    if (bias < 0 || (st.queue[0].x | st.queue[0].y | st.queue[1].x | st.queue[1].y) >> 16) return 0;
    const I4 low = {static_cast<int>(setup[10] & 0xFFFFu), static_cast<int>(setup[11] & 0xFFFFu), INT32_MIN, INT32_MIN};
    const I4 high = {INT32_MAX, INT32_MAX, std::min(static_cast<int>(setup[10] >> 16), 2047), std::min(static_cast<int>(setup[11] >> 16), 2047)};
    const int right = static_cast<int>(setup[10] >> 16), bottom = static_cast<int>(setup[11] >> 16);
    const I4 biases = {bias, bias, -1, -1};
    const F4 off = {static_cast<float>(ofx), static_cast<float>(ofy), static_cast<float>(ofx), static_cast<float>(ofy)}, sixteenth = {0.0625f, 0.0625f, 0.0625f, 0.0625f};
    const std::uint32_t index = static_cast<std::uint32_t>(b.setups.size() / kSetupWords) - 1u;
    const bool watched = g_enhancing && (g_scene.stage == Scene::kLand || g_scene.stage == Scene::kPeople), in_scene = watched && run_body(setup, flags), parts = g_fine;
    const std::uint32_t scene = enhance::kInScene | (g_scene.stage == Scene::kPeople ? enhance::kPeople : 0u) | (static_cast<std::uint32_t>(g_scene_setups.size()) << enhance::kBatchShift);
    const bool levels = textured && cache.mip_top && static_cast<std::uint8_t>(b.setup_mip_mask + 1u) != static_cast<std::uint8_t>(1u << (cache.mip_top + 1u));  // not all of its levels are noted yet

    RunCorner ring[3];
    const auto place = [&](RunCorner &k, std::uint32_t x, std::uint32_t y) {
        k.x = static_cast<std::int32_t>(x) - ofx, k.y = static_cast<std::int32_t>(y) - ofy;
        const I4 i = {static_cast<std::int32_t>(x), static_cast<std::int32_t>(y), static_cast<std::int32_t>(x), static_cast<std::int32_t>(y)};
        k.at = (__builtin_convertvector(i, F4) - off) * sixteenth;  // (exact: the same as dividing by 16)
    };
    for (int i = 0; i < 2; ++i) {
        const Vertex &v = st.queue[i];
        place(ring[i], v.x, v.y);
        ring[i].stq = F4{v.s, v.t, v.q, 0.0f}, ring[i].z = v.z, ring[i].f = v.f, ring[i].part = v.part;
        std::memcpy(&ring[i].color, &v.r, 4);
    }
    RunCorner *one = &ring[0], *two = &ring[1], *three = &ring[2];
    const std::uint8_t fixed_fog = static_cast<std::uint8_t>(st.fog >> 56);
    tiles::Words &words = b.prims.words;
    if (words.used + static_cast<std::size_t>(corners) * kPrimWords > words.capacity) b.prims.grow(static_cast<std::size_t>(corners) * kPrimWords);
    const std::uint32_t room = (tiles::kStreamStep - 1u) - (b.shape_count & (tiles::kStreamStep - 1u));  // what comes then is draw()'s business (lists begun early, batches that are full)
    std::uint32_t *rec = words.words.get() + words.used;
    std::uint32_t made = 0, n = 0, drawn = 0;
    int minx = b.minx, miny = b.miny, maxx = b.maxx, maxy = b.maxy;
#if defined(__SSE4_1__)
    if (g_run_four && corners >= 3u) {
        using I = __m128i;
        using F = __m128;
        const auto f = [](I v) { return _mm_castsi128_ps(v); };
        const auto i = [](F v) { return _mm_castps_si128(v); };
        const auto all = [](int v) { return _mm_set1_epi32(v); };
        const auto pick = [](I no, I yes, I mask) { return _mm_blendv_epi8(no, yes, mask); };
        struct Lanes {
            I x, y;
            F px, py;
            I z, color, f, part;
        };
        const I move_x = all(ofx), move_y = all(ofy), word = all(0xFFFF), byte = all(0xFF), nothing = _mm_setzero_si128(), first = all(bias), less = all(-1);
        const F off_x = _mm_set1_ps(static_cast<float>(ofx)), off_y = _mm_set1_ps(static_cast<float>(ofy)), part_of = _mm_set1_ps(0.0625f), one_ = _mm_set1_ps(1.0f);
        const I left = all(low[0]), top = all(low[1]), last_x = all(high[2]), last_y = all(high[3]), end_x = all(right), end_y = all(bottom);
        const I gather = _mm_setr_epi8(0, 4, 8, 12, 0, 4, 8, 12, 0, 4, 8, 12, 0, 4, 8, 12), index_of = all(static_cast<int>(index)), scene_of = all(static_cast<int>(scene));
        const I perspective = all(static_cast<int>(enhance::kPerspective)), odd = all(static_cast<int>(enhance::kOdd)), exact = all(static_cast<int>(kKindMask | kUpscaledSource)), tiny = all(static_cast<int>(g_card_tiny));
        Lanes was;  // its upper two lanes: the two corners before
        {
            const RunCorner &g = ring[0], &h = ring[1];
            was.x = _mm_setr_epi32(0, 0, g.x, h.x), was.y = _mm_setr_epi32(0, 0, g.y, h.y);
            was.px = _mm_setr_ps(0, 0, g.at[0], h.at[0]), was.py = _mm_setr_ps(0, 0, g.at[1], h.at[1]);
            was.z = _mm_setr_epi32(0, 0, static_cast<int>(g.z), static_cast<int>(h.z)), was.color = _mm_setr_epi32(0, 0, static_cast<int>(g.color), static_cast<int>(h.color));
            was.f = _mm_setr_epi32(0, 0, g.f, h.f), was.part = _mm_setr_epi32(0, 0, g.part, h.part);
        }
        F stq[6];
        stq[4] = (F)ring[0].stq, stq[5] = (F)ring[1].stq;
        while (n + 3u <= corners && made + 4u <= room) {
            const std::uint32_t m = std::min(4u, corners - n);
            const auto row = [&](std::uint32_t k, int at) { return _mm_loadu_si128(reinterpret_cast<const I *>(p + 48u * std::min(k, m - 1u) + at)); };
            Lanes now;
            stq[0] = stq[4], stq[1] = stq[5];
            for (std::uint32_t k = 0; k < 4; ++k) stq[2 + k] = f(row(k, 0));
            const I c01 = _mm_unpacklo_epi32(_mm_shuffle_epi8(row(0, 16), gather), _mm_shuffle_epi8(row(1, 16), gather)), c23 = _mm_unpacklo_epi32(_mm_shuffle_epi8(row(2, 16), gather), _mm_shuffle_epi8(row(3, 16), gather));
            now.color = _mm_unpacklo_epi64(c01, c23);
            const I r0 = row(0, 32), r1 = row(1, 32), r2 = row(2, 32), r3 = row(3, 32);
            const I xy01 = _mm_unpacklo_epi32(r0, r1), xy23 = _mm_unpacklo_epi32(r2, r3), zw01 = _mm_unpackhi_epi32(r0, r1), zw23 = _mm_unpackhi_epi32(r2, r3);
            const I rx = _mm_and_si128(_mm_unpacklo_epi64(xy01, xy23), word), ry = _mm_and_si128(_mm_unpackhi_epi64(xy01, xy23), word), rz = _mm_unpacklo_epi64(zw01, zw23), rw = _mm_unpackhi_epi64(zw01, zw23);
            now.x = _mm_sub_epi32(rx, move_x), now.y = _mm_sub_epi32(ry, move_y);
            now.px = _mm_mul_ps(_mm_sub_ps(_mm_cvtepi32_ps(rx), off_x), part_of), now.py = _mm_mul_ps(_mm_sub_ps(_mm_cvtepi32_ps(ry), off_y), part_of);
            now.z = fogged ? _mm_and_si128(_mm_srli_epi32(rz, 4), all(0xFFFFFF)) : rz;
            now.f = fogged ? _mm_and_si128(_mm_srli_epi32(rw, 4), byte) : all(fixed_fog);
            now.part = fogged ? _mm_and_si128(rz, all(15)) : nothing;
            const unsigned wanted = ~static_cast<unsigned>(_mm_movemask_ps(f(_mm_slli_epi32(rw, 16)))) & ((1u << m) - 1u);  // which of them are drawn at all
            // a, b, c: the three corners of each; c is `now`
            const auto a_of = [](I w, I v) { return _mm_alignr_epi8(v, w, 8); };
            const auto b_of = [](I w, I v) { return _mm_alignr_epi8(v, w, 12); };
            const F ax = f(a_of(i(was.px), i(now.px))), ay = f(a_of(i(was.py), i(now.py))), bx = f(b_of(i(was.px), i(now.px))), by = f(b_of(i(was.py), i(now.py)));
            const F area = _mm_sub_ps(_mm_mul_ps(_mm_sub_ps(bx, ax), _mm_sub_ps(now.py, ay)), _mm_mul_ps(_mm_sub_ps(by, ay), _mm_sub_ps(now.px, ax)));
            const unsigned empty = static_cast<unsigned>(_mm_movemask_ps(_mm_cmpeq_ps(area, _mm_setzero_ps()))) & wanted;
            unsigned some = wanted & ~empty;
            const I iax = a_of(was.x, now.x), iay = a_of(was.y, now.y), ibx = b_of(was.x, now.x), iby = b_of(was.y, now.y);
            const auto least = [&](I a, I b, I c, I edge) { return _mm_max_epi32(_mm_srai_epi32(_mm_add_epi32(_mm_min_epi32(_mm_min_epi32(a, b), c), first), 4), edge); };
            const auto most = [&](I a, I b, I c, I edge) { return _mm_min_epi32(_mm_srai_epi32(_mm_add_epi32(_mm_max_epi32(_mm_max_epi32(a, b), c), less), 4), edge); };
            I x0 = least(iax, ibx, now.x, left), y0 = least(iay, iby, now.y, top), x1 = most(iax, ibx, now.x, last_x), y1 = most(iay, iby, now.y, last_y);
            const I out = _mm_or_si128(_mm_cmpgt_epi32(x0, x1), _mm_cmpgt_epi32(y0, y1));
            const unsigned beside = static_cast<unsigned>(_mm_movemask_ps(f(out))) & some;
            const I az = a_of(was.z, now.z), bz = b_of(was.z, now.z), depths = _mm_or_si128(_mm_or_si128(az, bz), now.z);
            if (_mm_movemask_ps(f(depths))) [[unlikely]] {  // depths of 32 bits: their difference does not go into 32
                stq[4] = stq[0], stq[5] = stq[1];
                break;
            }
            I is = nothing;
            if (in_scene) {
                const F q01 = _mm_unpackhi_ps(stq[0], stq[1]), q23 = _mm_unpackhi_ps(stq[2], stq[3]), q45 = _mm_unpackhi_ps(stq[4], stq[5]);  // q in the lower two
                const F qa = _mm_cmpeq_ps(_mm_movelh_ps(q01, q23), one_), qc = _mm_cmpeq_ps(_mm_movelh_ps(q23, q45), one_), qb = _mm_shuffle_ps(qa, qc, _MM_SHUFFLE(2, 1, 2, 1));
                const I flat = i(_mm_and_ps(_mm_and_ps(qa, qb), qc)), ground = _mm_cmpeq_epi32(depths, nothing);
                const I turn = (g_corners + n + 1u) & 1u ? _mm_setr_epi32(0, -1, 0, -1) : _mm_setr_epi32(-1, 0, -1, 0);
                is = _mm_andnot_si128(_mm_and_si128(flat, ground), _mm_or_si128(_mm_or_si128(scene_of, _mm_andnot_si128(flat, perspective)), _mm_and_si128(turn, odd)));
            }
            const unsigned seen = ~static_cast<unsigned>(_mm_movemask_ps(f(_mm_cmpeq_epi32(is, nothing))));  // part of the scene
            some &= ~beside | seen;
            if (some) {
                if (beside) {  // it goes along with an empty box; the batch's own box still grows to the edge there, as below
                    x0 = pick(x0, _mm_min_epi32(_mm_max_epi32(x0, left), end_x), out), x1 = pick(x1, x0, out);
                    y0 = pick(y0, _mm_min_epi32(_mm_max_epi32(y0, top), end_y), out), y1 = pick(y1, y0, out);
                }
                alignas(16) std::uint32_t spare[kPrimWords];  // where those go that are not drawn
                std::uint32_t *to[4], count = 0;
                for (unsigned k = 0; k < 4; ++k) to[k] = some >> k & 1u ? rec + kPrimWords * count++ : spare;
                const auto put = [&](int at, I c0, I c1, I c2, I c3) {
                    const I t0 = _mm_unpacklo_epi32(c0, c1), t1 = _mm_unpackhi_epi32(c0, c1), t2 = _mm_unpacklo_epi32(c2, c3), t3 = _mm_unpackhi_epi32(c2, c3);
                    _mm_storeu_si128(reinterpret_cast<I *>(to[0] + at), _mm_unpacklo_epi64(t0, t2)), _mm_storeu_si128(reinterpret_cast<I *>(to[1] + at), _mm_unpackhi_epi64(t0, t2));
                    _mm_storeu_si128(reinterpret_cast<I *>(to[2] + at), _mm_unpacklo_epi64(t1, t3)), _mm_storeu_si128(reinterpret_cast<I *>(to[3] + at), _mm_unpackhi_epi64(t1, t3));
                };
                put(0, index_of, is, pick(_mm_or_si128(x0, _mm_slli_epi32(y0, 16)), all(0x7FFF7FFF), out), pick(_mm_or_si128(x1, _mm_slli_epi32(y1, 16)), nothing, out));
                put(4, i(ax), i(ay), i(bx), i(by));
                put(8, i(now.px), i(now.py), i(_mm_div_ps(one_, area)), _mm_or_si128(_mm_or_si128(a_of(was.f, now.f), _mm_slli_epi32(b_of(was.f, now.f), 8)), _mm_slli_epi32(now.f, 16)));
                const I ca = iip ? a_of(was.color, now.color) : now.color, cb = iip ? b_of(was.color, now.color) : now.color;
                put(12, ca, cb, now.color, nothing);
                for (unsigned k = 0; k < 4; ++k)  // (each fourth is written over by what follows)
                    _mm_storeu_ps(reinterpret_cast<float *>(to[k] + 15), stq[k]), _mm_storeu_ps(reinterpret_cast<float *>(to[k] + 18), stq[k + 1]), _mm_storeu_ps(reinterpret_cast<float *>(to[k] + 21), stq[k + 2]);
                const I step_b = i(_mm_cvtepi32_ps(_mm_sub_epi32(bz, az))), step_c = i(_mm_cvtepi32_ps(_mm_sub_epi32(now.z, az)));
                // the edge rule of prim_setup::triangle, in whole sixteenths: turned round for the other winding
                const I wound = i(_mm_cmpgt_ps(area, _mm_setzero_ps()));
                const auto inclusive = [&](I fx, I fy, I tx, I ty) {
                    const I down = _mm_sub_epi32(fy, ty), across = _mm_sub_epi32(tx, fx);
                    const I gx = pick(_mm_sub_epi32(nothing, down), down, wound), gy = pick(_mm_sub_epi32(nothing, across), across, wound);
                    return _mm_or_si128(_mm_cmpgt_epi32(gx, nothing), _mm_and_si128(_mm_cmpeq_epi32(gx, nothing), _mm_cmpgt_epi32(gy, nothing)));
                };
                I edges = _mm_or_si128(_mm_or_si128(_mm_and_si128(inclusive(ibx, iby, now.x, now.y), all(1)), _mm_and_si128(inclusive(now.x, now.y, iax, iay), all(2))), _mm_and_si128(inclusive(iax, iay, ibx, iby), all(4)));
                if (in_scene || parts) {
                    const I theirs = _mm_or_si128(_mm_or_si128(_mm_slli_epi32(a_of(was.part, now.part), 8), _mm_slli_epi32(b_of(was.part, now.part), 12)), _mm_slli_epi32(now.part, 16));
                    edges = _mm_or_si128(edges, parts ? theirs : _mm_andnot_si128(_mm_cmpeq_epi32(is, nothing), theirs));
                }
                put(24, az, step_b, step_c, edges);
                if (levels) {
                    bool fresh = false;
                    for (std::uint32_t k = 0; k < count && !fresh; ++k) {
                        std::uint32_t lo = 0, hi = 0;
                        levels_read(cache.mip, rec + kPrimWords * k, lo, hi);
                        fresh = ((1u << (hi + 1u)) - 1u) & ~((1u << lo) - 1u) & ~static_cast<std::uint32_t>(b.setup_mip_mask);
                    }
                    if (fresh) {  // the loop below finds which, and stops there
                        stq[4] = stq[0], stq[5] = stq[1];
                        break;
                    }
                }
                // brief_of() for the four
                const I across = _mm_sub_epi32(x1, x0), down = _mm_sub_epi32(y1, y0), little = _mm_and_si128(_mm_cmpgt_epi32(tiny, across), _mm_cmpgt_epi32(tiny, down));
                I brief = _mm_andnot_si128(_mm_cmpeq_epi32(_mm_and_si128(is, exact), nothing), all(static_cast<int>(kBriefExact)));
                brief = _mm_or_si128(brief, _mm_and_si128(_mm_cmpeq_epi32(_mm_slli_epi32(_mm_or_si128(step_b, step_c), 1), nothing), all(static_cast<int>(kBriefLevel))));
                brief = _mm_or_si128(brief, pick(_mm_and_si128(little, all(static_cast<int>(kBriefTiny))), all(static_cast<int>(kBriefBeside)), out));
                brief = _mm_or_si128(brief, _mm_slli_epi32(_mm_srli_epi32(_mm_min_epu32(_mm_min_epu32(ca, cb), now.color), 24), 8));
                alignas(16) std::uint32_t brief_[4], b_x0[4], b_y0[4], b_x1[4], b_y1[4];
                _mm_store_si128(reinterpret_cast<I *>(brief_), brief), _mm_store_si128(reinterpret_cast<I *>(b_x0), x0), _mm_store_si128(reinterpret_cast<I *>(b_y0), y0);
                _mm_store_si128(reinterpret_cast<I *>(b_x1), x1), _mm_store_si128(reinterpret_cast<I *>(b_y1), y1);
                for (unsigned rest = some; rest; rest &= rest - 1u) {
                    const unsigned k = static_cast<unsigned>(std::countr_zero(rest));
                    b.briefs.push_back((static_cast<std::uint64_t>(index) << 32) | brief_[k]);
                    minx = std::min(minx, static_cast<int>(b_x0[k])), miny = std::min(miny, static_cast<int>(b_y0[k]));
                    maxx = std::max(maxx, static_cast<int>(b_x1[k])), maxy = std::max(maxy, static_cast<int>(b_y1[k]));
                }
                rec += kPrimWords * count, made += count;
            }
            g_corner_tell[8] += static_cast<unsigned>(std::popcount(empty)), g_corner_tell[7] += static_cast<unsigned>(std::popcount(beside));
            g_packet_beside += static_cast<unsigned>(std::popcount(empty | beside));
            drawn += static_cast<std::uint32_t>(std::popcount(wanted));
            if (m == 3u) {  // the last two of the three into the upper lanes
                const auto up = [](I v) { return _mm_slli_si128(v, 4); };
                now = {up(now.x), up(now.y), f(up(i(now.px))), f(up(i(now.py))), up(now.z), up(now.color), up(now.f), up(now.part)};
                stq[5] = stq[4], stq[4] = stq[3];
            }
            was = now, n += m, p += 48u * m;
        }
        if (n) {
            g_run_fours += n;
            const auto back = [&](RunCorner &k, bool upper) {
                const auto of = [&](I v) { return static_cast<std::uint32_t>(upper ? _mm_extract_epi32(v, 3) : _mm_extract_epi32(v, 2)); };
                place(k, of(was.x) + static_cast<std::uint32_t>(ofx), of(was.y) + static_cast<std::uint32_t>(ofy));
                k.z = of(was.z), k.color = of(was.color), k.f = static_cast<std::uint8_t>(of(was.f)), k.part = static_cast<std::uint8_t>(of(was.part));
            };
            back(ring[0], false), back(ring[1], true);
            ring[0].stq = (F4)stq[4], ring[1].stq = (F4)stq[5];
        }
        g_run_ones += corners - n;
    }
#endif
    for (; n < corners && made < room; ++n, p += 48) {
        std::uint32_t w[12];
        std::memcpy(w, p, 48);
        RunCorner &k = *three;
        place(k, w[8] & 0xFFFFu, w[9] & 0xFFFFu);
        std::memcpy(&k.stq, p, 16);
        k.color = (w[4] & 0xFFu) | ((w[5] & 0xFFu) << 8) | ((w[6] & 0xFFu) << 16) | (w[7] << 24);
        k.z = fogged ? (w[10] >> 4) & 0xFFFFFFu : w[10];
        k.f = fogged ? static_cast<std::uint8_t>(w[11] >> 4) : fixed_fog;
        k.part = fogged ? static_cast<std::uint8_t>(w[10] & 0xFu) : 0;
        if (!((w[11] >> 15) & 1u)) {
            const F4 a = __builtin_shufflevector(one->at, two->at, 0, 1, 4, 5), e = k.at;
            const F4 d = __builtin_shufflevector(a, e, 2, 3, 4, 5) - one->at;
            const F4 pr = d * __builtin_shufflevector(d, d, 3, 2, 1, 0);
            const float area = pr[0] - pr[1];
            if (area == 0.0f) {
                ++g_corner_tell[8], ++g_packet_beside;
            } else {
                const int lx = std::min(std::min(one->x, two->x), k.x), ly = std::min(std::min(one->y, two->y), k.y);
                const int hx = std::max(std::max(one->x, two->x), k.x), hy = std::max(std::max(one->y, two->y), k.y);
                const I4 box = prim_setup::vec::imin4(prim_setup::vec::imax4((I4{lx, ly, hx, hy} + biases) >> 4, low), high);
                int bx0 = box[0], by0 = box[1], bx1 = box[2], by1 = box[3];
                std::uint32_t is = 0;
                const bool beside = bx0 > bx1 || by0 > by1;
                if (beside) {
                    ++g_corner_tell[7], ++g_packet_beside;
                    bx0 = bx1 = std::clamp(bx0, low[0], right), by0 = by1 = std::clamp(by0, low[1], bottom);
                }
                if (!beside || in_scene) {
                    if (in_scene) {
                        const bool flat = one->stq[2] == 1.0f && two->stq[2] == 1.0f && k.stq[2] == 1.0f;
                        if (!(flat && !(one->z | two->z | k.z))) is = scene | (flat ? 0u : enhance::kPerspective) | ((g_corners + n + 1u) & 1u ? 0u : enhance::kOdd);
                    }
                    // (what lies beside the picture may throw a shadow into it: it goes along with an empty box, as in draw())
                    if (!beside || is) {
                    rec[0] = index;
                    rec[1] = is;
                    rec[2] = static_cast<std::uint32_t>(bx0) | (static_cast<std::uint32_t>(by0) << 16);
                    rec[3] = static_cast<std::uint32_t>(bx1) | (static_cast<std::uint32_t>(by1) << 16);
                    if (beside) rec[2] = 0x7FFF7FFFu, rec[3] = 0;
                    std::memcpy(rec + 4, &a, 16);
                    std::memcpy(rec + 8, &e, 8);
                    rec[10] = f2u(1.0f / area);
                    rec[11] = static_cast<std::uint32_t>(one->f) | (static_cast<std::uint32_t>(two->f) << 8) | (static_cast<std::uint32_t>(k.f) << 16);
                    rec[12] = iip ? one->color : k.color, rec[13] = iip ? two->color : k.color, rec[14] = k.color;
                    std::memcpy(rec + 15, &one->stq, 16), std::memcpy(rec + 18, &two->stq, 16), std::memcpy(rec + 21, &k.stq, 16);  // (each fourth is written over by what follows)
                    rec[24] = one->z;
                    rec[25] = f2u(static_cast<float>(static_cast<std::int64_t>(two->z) - static_cast<std::int64_t>(one->z)));
                    rec[26] = f2u(static_cast<float>(static_cast<std::int64_t>(k.z) - static_cast<std::int64_t>(one->z)));
                    // the edge rule of prim_setup::triangle, in whole sixteenths
                    const auto inclusive = [&](const RunCorner &from, const RunCorner &to) {
                        const int gx = area > 0.0f ? from.y - to.y : to.y - from.y, gy = area > 0.0f ? to.x - from.x : from.x - to.x;
                        return static_cast<std::uint32_t>((gx > 0) | ((gx == 0) & (gy > 0)));
                    };
                    std::uint32_t edges = inclusive(*two, k) | (inclusive(k, *one) << 1) | (inclusive(*one, *two) << 2);
                    if (is || parts) edges |= (static_cast<std::uint32_t>(one->part) << 8) | (static_cast<std::uint32_t>(two->part) << 12) | (static_cast<std::uint32_t>(k.part) << 16);
                    rec[27] = edges;
                    if (levels) {
                        std::uint32_t lo = 0, hi = 0;
                        levels_read(cache.mip, rec, lo, hi);
                        if (((1u << (hi + 1u)) - 1u) & ~((1u << lo) - 1u) & ~static_cast<std::uint32_t>(b.setup_mip_mask)) break;  // one more: draw() notes it
                    }
                    b.briefs.push_back(brief_of(rec));
                    rec += kPrimWords;
                    ++made;
                    minx = std::min(minx, bx0), miny = std::min(miny, by0), maxx = std::max(maxx, bx1), maxy = std::max(maxy, by1);
                    }
                }
            }
            ++drawn;
        }
        RunCorner *const spare = one;
        one = two, two = three, three = spare;
    }
    if (!n) return 0;
    words.used += static_cast<std::size_t>(made) * kPrimWords;
    b.shape_count += made;
    b.minx = minx, b.miny = miny, b.maxx = maxx, b.maxy = maxy;
    if (cache.mip[0]) (cache.mip_top ? g_mip_shapes : g_filter_shapes) += made;
    // the registers, and the two corners the next triangle begins with
    g_corners += n;
    for (std::uint32_t i = 0; i < 2; ++i) {
        const RunCorner &k = i ? *two : *one;
        Vertex &v = st.queue[i];
        v.x = static_cast<std::uint32_t>(k.x + ofx), v.y = static_cast<std::uint32_t>(k.y + ofy), v.z = k.z;
        std::memcpy(&v.r, &k.color, 4);
        v.s = k.stq[0], v.t = k.stq[1], v.q = k.stq[2], v.f = k.f, v.part = k.part;
        v.u = static_cast<std::uint32_t>(st.uv) & 0x3FFFu, v.v = static_cast<std::uint32_t>(st.uv >> 16) & 0x3FFFu;
    }
    std::uint32_t qbits;
    std::memcpy(&st.st, p - 48, 8);
    std::memcpy(&qbits, p - 40, 4);
    std::memcpy(&st.q, &qbits, 4);
    st.rgbaq = static_cast<std::uint64_t>(two->color) | (static_cast<std::uint64_t>(qbits) << 32);
    g_run_drawn = drawn;
    return n;
}
