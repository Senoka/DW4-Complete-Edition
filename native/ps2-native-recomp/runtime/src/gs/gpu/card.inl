// Batches drawn by the graphics card's own triangle hardware (part of gpu.cpp; the programs are card.wgsl and card_store.wgsl).
//
// The painter (gs.wgsl, raster) sorts every shape into tiles on the processor and then goes through each tile's list for every sample, in a compute program. That is exact for anything the console
// can do, and it was what held the game back: 95 % of the time of a picture on the fastest card there is, in menus too. Nearly all a game draws are plain triangles and sprites, though: a depth
// test, a texture, the usual blending. Those the card finds, tests and blends by itself. The picture and the depth under a batch are copied out of the console's memory into two textures, the
// shapes drawn over them in their order, and the textures copied back, so whatever comes before and after needs to know nothing of it.
//
// Texture, colour, fog, the alpha test and the edges of upright rectangles are the painter's own functions, taken from gs.wgsl as it is built in. What can differ is the last bit of a blended colour.
// Anything else (card_wants) stays with the painter. PS2_CARD=0: all of it.


struct CardRun {
    std::uint32_t first, count;  // shapes
    std::uint32_t key;           // CardKey
    std::uint32_t index = 0, corners = 0;  // where the numbers of its corners lie, and how many there are
    bool threes = false;                   // they lie in g_card_threes, not in g_data
};
struct CardJob {
    std::uint32_t param = 0, width = 0, height = 0;    // the target, in samples
    std::uint32_t x = 0, y = 0, w = 0, h = 0;          // the batch's box in it
    std::uint32_t fbp = 0, fbw = 0, fpsm = 0, zbp = 0, zpsm = 0;
    bool zwrite = false, depth = false;                // it writes the depth, looks at it or writes it
    bool marks = false, first_marks = false, last_marks = false;  // the enhanced graphics want to know what was drawn where
    bool veil = false;                                 // for the depth of field of what leaves no depth
    int hud = -1;                                      // displays: which of g_card_hud notes how much they cover
    bool hud_first = false;
    bool load = true, store = true;                    // the picture comes from the console's memory before it, goes back after it (card_plan)
    std::uint32_t frame = 0, back = 0;                 // the parameters the first and the last of these go by
    std::uint32_t lx = 0, ly = 0, lw = 0, lh = 0;      // what of it comes
    std::vector<CardRun> runs;
};
// A pipeline: depth test (2 bits), depth written, minus, alpha kept, pixels without depth afterwards, mipmaps
enum CardKey : std::uint32_t { kCardZTest = 3, kCardZWrite = 4, kCardMinus = 8, kCardKeepAlpha = 16, kCardSoft = 32, kCardMip = 64, kCardQuick = 128, kCardKeepColor = 256, kCardKeys = 512, kCardNever = 512, kCardFail = 3u << 10 };
constexpr std::uint32_t kCardNo = ~0u;
// Behind those pipelines, those that say how much a shape covers and how blurred it is (card_veil in card.wgsl)
constexpr std::uint32_t kCardVeil = 512, kCardVeilKey = kCardZTest | kCardSoft | kCardMip | kCardQuick, kCardAll = kCardVeil + 256;

bool g_card_on = false, g_card_group_stale = true;
std::vector<CardJob> g_card_jobs;  // of the submit being built
WGPUBindGroupLayout g_card_layout = nullptr, g_card_store_layout = nullptr;
WGPUPipelineLayout g_card_pipeline_layout = nullptr;
WGPUBindGroupLayout g_card_textures_layout = nullptr, g_card_unpack_layout = nullptr;
WGPUComputePipeline g_card_unpack = nullptr, g_card_find_holes = nullptr;
WGPUBindGroup g_card_textures_group[5] = {};  // for reading 1, 2, 4, 8 and 16 places along a slant
WGPUBindGroup g_card_group = nullptr, g_card_store_group = nullptr;
WGPUShaderModule g_card_module = nullptr;
WGPURenderPipeline g_card_load = nullptr;
WGPUComputePipeline g_card_store = nullptr;
std::atomic<WGPURenderPipeline> g_card_pipelines[kCardAll] = {};
std::atomic<bool> g_card_ready{false};
WGPURenderPipeline g_card_mark[3] = {};  // quick; others; those with mipmaps
WGPUComputePipeline g_card_store_marks = nullptr;
WGPUBindGroupLayout g_card_marks_layout = nullptr;
WGPUBindGroup g_card_marks_group = nullptr;
WGPUBuffer g_card_marks_of = nullptr;
WGPUTexture g_card_marks = nullptr;
WGPUTextureView g_card_marks_view = nullptr;
std::uint32_t g_card_marks_width = 0, g_card_marks_height = 0;
WGPUTexture g_card_color = nullptr, g_card_depth = nullptr;
// What a second look at some shapes notes: how much of a place they cover (alpha), and how blurred it is there. As large as the picture they are drawn into
struct CardCover {
    WGPUTexture texture = nullptr;
    WGPUTextureView view = nullptr;
    std::uint32_t width = 0, height = 0;
    bool renew();  // it was made anew: nothing is in it
} g_card_veil, g_card_hud[2];
bool g_card_veil_begun = false;  // something of the scene that is being drawn is in it
bool g_hud_there = false;  // the picture being drawn has displays, in g_card_hud[g_kept_next]
int g_hud_shown = -1;      // where those of the picture on the screen are, -1: it has none
WGPUTextureView g_card_color_view = nullptr, g_card_depth_view = nullptr;
std::uint32_t g_card_width = 0, g_card_height = 0;
bool g_card_fma = false;
std::uint64_t g_card_batches = 0, g_card_shapes = 0;
const char *g_card_why = "";  // what kept the last batch from the card (PS2_CARD_STAT)

// ---- The game's textures
// The painter unpacks every texel where it is read: its place in the console's scrambled memory, the palette, four of them for a smooth one, for every pixel. Half the time of a picture went there.
// Here a texture is unpacked once, into a layer of one of five of the card's own (by its longer side), and stays until its bytes or its palette are others: the names the decode cache gives to
// them (texture_id, palette_id) say so. Pictures the game drew itself, textures with levels and those that repeat a part of themselves are read as before.
constexpr std::uint32_t kCardClasses = 5;
constexpr std::uint32_t kCardLayers[kCardClasses] = {256, 256, 160, 64, 16};  // at most: 5, 21, 53, 85 and 85 MB
constexpr std::uint32_t kCardFirst[kCardClasses] = {64, 64, 32, 8, 2};         // at first: 39 MB together, twice as many whenever one has to go that is still wanted (card_grow)
std::uint32_t g_card_made[kCardClasses] = {};  // so many layers the card has; g_card_kept may be ahead of it until the next submit
struct CardTexture {
    std::uint64_t name = 0, used = 0;
    bool again = false;  // drawn with in a later submit as well: worth keeping
};
std::vector<CardTexture> g_card_kept[kCardClasses];

// Where such a texture has holes. The game draws people with an alpha test: what is hardly there (hair, the edge of a cloth) leaves no depth, so the card draws a shape twice, first what passes, then
// what fails. Nearly all of a person is solid, though. Whoever knows where the holes are can leave the second time out for a shape that touches none, and nothing changes in the picture.
// The card looks when it unpacks a texture and tells some pictures later (card_holes_collect); until then everything is drawn twice as before.
struct CardHoles {
    enum : std::uint8_t { kUnknown, kAsked, kKnown } state = kUnknown;
    std::uint8_t lowest = 0;
    std::uint32_t need = 0, rows[32] = {};  // which pieces have an alpha below `need`, a bit each
    std::uint8_t cells[1024] = {};
    void ask(std::uint32_t least) {
        need = least;
        for (std::uint32_t y = 0; y < 32; ++y) {
            rows[y] = 0;
            for (std::uint32_t x = 0; x < 32; ++x) rows[y] |= static_cast<std::uint32_t>(cells[y * 32 + x] < least) << x;
        }
    }
};
std::vector<CardHoles> g_card_holes[kCardClasses];
struct CardHolesAsked {
    std::uint32_t kind, layer, at;  // `at`: where in g_card_sheet
    std::uint64_t name;
};
std::vector<CardHolesAsked> g_card_holes_asked;  // by the submit being built
constexpr std::size_t kHoleSheet = 64;           // textures a buffer has room for
struct CardHolesRead {
    enum { kFree, kCopied, kMapping, kReady } state = kFree;
    WGPUBuffer buffer = nullptr;
    std::vector<CardHolesAsked> what;
};
WGPUBuffer g_card_sheet = nullptr;  // where textures are unpacked (below)
std::deque<CardHolesRead> g_card_holes_read;  // (their places stay)

WGPUBuffer make_buffer(std::uint64_t size, WGPUBufferUsage usage);

void card_holes_copy(WGPUCommandEncoder enc) {
    for (std::size_t from = 0; from < g_card_holes_asked.size(); from += kHoleSheet) {
        CardHolesRead *to = nullptr;
        for (CardHolesRead &r : g_card_holes_read)
            if (r.state == CardHolesRead::kFree) to = &r;
        if (!to && g_card_holes_read.size() < 32) to = &g_card_holes_read.emplace_back();
        const std::size_t end = std::min(g_card_holes_asked.size(), from + kHoleSheet);
        if (!to) {  // the next batch that wants to know asks again
            for (std::size_t i = from; i < end; ++i) g_card_holes[g_card_holes_asked[i].kind][g_card_holes_asked[i].layer].state = CardHoles::kUnknown;
            continue;
        }
        if (!to->buffer) to->buffer = make_buffer(kHoleSheet * 1024, WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst);
        to->what.assign(g_card_holes_asked.begin() + static_cast<std::ptrdiff_t>(from), g_card_holes_asked.begin() + static_cast<std::ptrdiff_t>(end));
        for (std::size_t i = from; i < end; ++i) wgpuCommandEncoderCopyBufferToBuffer(enc, g_card_sheet, static_cast<std::uint64_t>(g_card_holes_asked[i].at) * 4, to->buffer, (i - from) * 1024, 1024);
        to->state = CardHolesRead::kCopied;
    }
    g_card_holes_asked.clear();
}

// After a submit has reached the queue (as probes_collect in gpu.cpp)
void card_holes_collect() {
    for (CardHolesRead &r : g_card_holes_read) {
        const std::size_t size = r.what.size() * 1024;
        if (r.state == CardHolesRead::kCopied) {
            r.state = CardHolesRead::kMapping;
            WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
            cb.mode = WGPUCallbackMode_AllowProcessEvents;
            cb.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void *read, void *) {
                static_cast<CardHolesRead *>(read)->state = status == WGPUMapAsyncStatus_Success ? CardHolesRead::kReady : CardHolesRead::kFree;
            };
            cb.userdata1 = &r;
            wgpuBufferMapAsync(r.buffer, WGPUMapMode_Read, 0, size, cb);
        } else if (r.state == CardHolesRead::kReady) {
            const auto *bytes = static_cast<const std::uint8_t *>(wgpuBufferGetConstMappedRange(r.buffer, 0, size));
            for (std::size_t i = 0; i < r.what.size(); ++i) {
                const CardHolesAsked &a = r.what[i];
                if (g_card_kept[a.kind][a.layer].name != a.name) continue;  // another texture lies there by now
                CardHoles &h = g_card_holes[a.kind][a.layer];
                h.state = bytes ? CardHoles::kKnown : CardHoles::kUnknown;
                if (!bytes) continue;
                std::memcpy(h.cells, bytes + i * 1024, 1024);
                h.lowest = *std::min_element(std::begin(h.cells), std::end(h.cells)), h.need = 0;
            }
            wgpuBufferUnmap(r.buffer);
            r.state = CardHolesRead::kFree;
        }
    }
}

// PS2_CARD_HOLES_LIST=<frame>: what is known of every texture by then
void card_holes_list() {
    static const std::uint64_t at = static_cast<std::uint64_t>(std::atoll(os::env("PS2_CARD_HOLES_LIST").c_str()));
    if (static bool told = false; !at || told || frame_count() < at) return;
    else told = true;
    for (std::uint32_t kind = 0; kind < kCardClasses; ++kind)
        for (std::size_t layer = 0; layer < g_card_holes[kind].size(); ++layer) {
            const CardHoles &h = g_card_holes[kind][layer];
            if (h.state != CardHoles::kKnown) continue;
            std::fprintf(stderr, "[holes] %u %zu lowest %u need %u name %llx rows", kind, layer, h.lowest, h.need, static_cast<unsigned long long>(g_card_kept[kind][layer].name));
            for (const std::uint32_t r : h.rows) std::fprintf(stderr, " %08x", r);
            std::fprintf(stderr, "\n");
        }
}

// Whether no pixel of this triangle can read a texel with an alpha below `need`. `word`: its texture (card_texture)
bool card_solid(const std::uint32_t *rec, const std::uint32_t *s, std::uint32_t word, std::uint32_t need, bool filtered) {
    const std::uint32_t kind = (word >> 10) & 7u;
    CardHoles &h = g_card_holes[kind][word & 1023u];
    if (h.lowest >= need) return true;
    if (h.need != need) h.ask(need);
    float f[20];  // words 4 to 23: the corners' places, 1 / area, fog and colours, then what they have of the texture
    std::memcpy(f, rec + 4, sizeof f);
    const float *t = f + 11;
    const float wide = s[0] & 16u ? 0.0625f : static_cast<float>(1u << (s[15] & 0xFFu)), high = s[0] & 16u ? 0.0625f : static_cast<float>(1u << (s[15] >> 8));
    float u[3], v[3], least_q = t[2], most_q = t[2];
    for (int c = 0; c < 3; ++c) {
        const float q = t[c * 3 + 2];
        if (!(q > 0.0f)) return false;
        u[c] = t[c * 3] / q * wide, v[c] = t[c * 3 + 1] / q * high;  // (between the corners it lies between theirs, all of them being before the eye)
        least_q = std::min(least_q, q), most_q = std::max(most_q, q);
    }
    float more = 0.75f;  // a smooth one reads half a texel further
    if (filtered) {
        // Along a slant and in the smaller levels a pixel reads further: about as far as the place moves from one sample to the next. That comes from the corners; where the depth changes much
        // within the triangle it is not the same everywhere, and the triangle is drawn twice as before.
        if (!(most_q < least_q * 1.25f)) return false;
        const auto turn = [&](int k, float &across, float &down) {
            across = ((f[3] - f[5]) * t[k] + (f[5] - f[1]) * t[3 + k] + (f[1] - f[3]) * t[6 + k]) * f[6];
            down = ((f[4] - f[2]) * t[k] + (f[0] - f[4]) * t[3 + k] + (f[2] - f[0]) * t[6 + k]) * f[6];
        };
        float sx, sy, tx, ty, qx, qy;
        turn(0, sx, sy), turn(1, tx, ty), turn(2, qx, qy);
        const float beside = least_q - (std::fabs(qx) + std::fabs(qy));
        if (!(beside > least_q * 0.5f)) return false;
        const float far_u = std::max({std::fabs(u[0]), std::fabs(u[1]), std::fabs(u[2])}), far_v = std::max({std::fabs(v[0]), std::fabs(v[1]), std::fabs(v[2])});
        const float move = std::max(((std::fabs(sx) + std::fabs(sy)) * wide + far_u * (std::fabs(qx) + std::fabs(qy))), ((std::fabs(tx) + std::fabs(ty)) * high + far_v * (std::fabs(qx) + std::fabs(qy)))) / beside /
                           static_cast<float>(g_scale);
        static const float reach = os::env("PS2_CARD_REACH").empty() ? 6.0f : static_cast<float>(std::atof(os::env("PS2_CARD_REACH").c_str()));
        more = 1.5f + reach * move;
    }
    float lo[2] = {std::min({u[0], u[1], u[2]}), std::min({v[0], v[1], v[2]})}, hi[2] = {std::max({u[0], u[1], u[2]}), std::max({v[0], v[1], v[2]})};
    const float size = static_cast<float>(64u << kind);
    std::uint32_t first[2], count[2];
    for (int k = 0; k < 2; ++k) {
        const std::uint32_t mode = (s[7] >> (24 + 2 * k)) & 3u, region = s[18 + k], length = 1u << (k ? s[15] >> 8 : s[15] & 0xFFu);
        if (mode == 3) return false;
        if (!filtered) lo[k] -= more, hi[k] += more;
        if (mode) {
            const float a = mode == 1 ? 0.0f : static_cast<float>(region & 0xFFFFu), b = mode == 1 ? static_cast<float>(length - 1) : static_cast<float>(region >> 16);
            lo[k] = std::clamp(lo[k], a, std::max(a, b)), hi[k] = std::clamp(hi[k], a, std::max(a, b));
        }
        if (filtered) lo[k] -= more, hi[k] += more;  // (the pixel's own place stays within the texture, but what the card reads around it goes on at the other side)
        if (!(hi[k] - lo[k] < size) || !(std::fabs(lo[k]) < 1e6f)) return false;
        const int a = static_cast<int>(std::floor(lo[k])) >> (kind + 1), b = static_cast<int>(std::floor(hi[k])) >> (kind + 1);
        first[k] = static_cast<std::uint32_t>(a), count[k] = std::min(32u, static_cast<std::uint32_t>(b - a + 1));
    }
    const std::uint32_t across = count[0] >= 32 ? ~0u : std::rotl((1u << count[0]) - 1u, static_cast<int>(first[0] & 31u));
    for (std::uint32_t y = 0; y < count[1]; ++y)
        if (h.rows[(first[1] + y) & 31u] & across) return false;
    return true;
}

// The same for many triangles of one set-up, all steps for both directions at once. A place is kept as (across, down, -across, -down), so one minimum gives where the triangle begins and ends.
struct CardSieve {
    enum : std::uint8_t { kNothing, kEverything, kThin, kHoles } how = kEverything;  // which shapes may fail: none, all, those with a corner thinner than `thin`, those and what touches a hole
    std::uint32_t thin = 256;
#if defined(__SSE4_1__)
    const std::uint32_t *rows = nullptr;
    __m128 scale, low, high;
    float size = 0;
    int shift = 0;
    // `word`: the texture (card_texture)
    void holes(const std::uint32_t *s, std::uint32_t word, std::uint32_t need) {
        const std::uint32_t kind = (word >> 10) & 7u;
        CardHoles &h = g_card_holes[kind][word & 1023u];
        if (h.state != CardHoles::kKnown) return;
        if (h.lowest >= need) {
            how = kThin, thin = 128;
            return;
        }
        float lo[2], hi[2], much[2];
        for (int k = 0; k < 2; ++k) {
            const std::uint32_t mode = (s[7] >> (24 + 2 * k)) & 3u, region = s[18 + k], bits = k ? s[15] >> 8 : s[15] & 0xFFu;
            if (mode == 3) return;
            const float a = mode == 0 ? -1e30f : mode == 1 ? 0.0f : static_cast<float>(region & 0xFFFFu), b = mode == 0 ? 1e30f : mode == 1 ? static_cast<float>((1u << bits) - 1) : static_cast<float>(region >> 16);
            lo[k] = a, hi[k] = std::max(a, b), much[k] = s[0] & 16u ? 0.0625f : static_cast<float>(1u << bits);
        }
        if (h.need != need) h.ask(need);
        how = kHoles, rows = h.rows, size = static_cast<float>(64u << kind), shift = static_cast<int>(kind) + 1;
        scale = _mm_setr_ps(much[0], much[1], -much[0], -much[1]), low = _mm_setr_ps(lo[0], lo[1], -hi[0], -hi[1]), high = _mm_setr_ps(hi[0], hi[1], -lo[0], -lo[1]);
    }
    template <bool filtered> bool solid(const std::uint32_t *rec) const {
        const float *f = reinterpret_cast<const float *>(rec);
        // s, t, q of each corner, and q once more: behind the last one lies the depth, a whole number. Taken as a fraction it is so small that the processor needs 150 steps for every sum with it
        const auto corner = [&](int at) { const __m128 v = _mm_loadu_ps(f + at); return _mm_shuffle_ps(v, v, _MM_SHUFFLE(2, 2, 1, 0)); };
        const __m128 a = corner(15), b = corner(18), c = corner(21);
        const __m128 q = _mm_shuffle_ps(_mm_unpackhi_ps(a, b), c, _MM_SHUFFLE(2, 2, 1, 0));  // of the three corners, and the last once more
        if (_mm_movemask_ps(_mm_cmpgt_ps(q, _mm_setzero_ps())) != 15) return false;
        const __m128 one = _mm_div_ps(_mm_set1_ps(1.0f), q);
        const auto place = [&](__m128 v, __m128 by) { return _mm_mul_ps(_mm_mul_ps(_mm_movelh_ps(v, v), by), scale); };
        __m128 at = _mm_min_ps(_mm_min_ps(place(a, _mm_shuffle_ps(one, one, 0x00)), place(b, _mm_shuffle_ps(one, one, 0x55))), place(c, _mm_shuffle_ps(one, one, 0xAA)));
        const __m128 sign = _mm_set1_ps(-0.0f);
        if constexpr (filtered) {
            // (card_solid says why)
            const __m128 least = _mm_min_ps(_mm_min_ps(q, _mm_shuffle_ps(q, q, 0x55)), _mm_shuffle_ps(q, q, 0xAA)), most = _mm_max_ps(_mm_max_ps(q, _mm_shuffle_ps(q, q, 0x55)), _mm_shuffle_ps(q, q, 0xAA));
            const float smallest = _mm_cvtss_f32(least);
            if (!(_mm_cvtss_f32(most) < smallest * 1.25f)) return false;
            const auto turn = [&](float x, float y, float z) { return _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_set1_ps(x), a), _mm_mul_ps(_mm_set1_ps(y), b)), _mm_mul_ps(_mm_set1_ps(z), c)); };
            const __m128 across = _mm_andnot_ps(sign, turn(f[7] - f[9], f[9] - f[5], f[5] - f[7])), down = _mm_andnot_ps(sign, turn(f[8] - f[6], f[4] - f[8], f[6] - f[4]));
            const __m128 steps = _mm_mul_ps(_mm_add_ps(across, down), _mm_andnot_ps(sign, _mm_set1_ps(f[10])));  // of s, t and q, from one of the console's pixels to the next
            const __m128 step_q = _mm_shuffle_ps(steps, steps, 0xAA);
            const float beside = smallest - _mm_cvtss_f32(step_q);
            if (!(beside > smallest * 0.5f)) return false;
            const __m128 around = _mm_andnot_ps(sign, at), far = _mm_max_ps(around, _mm_movehl_ps(around, around));
            const __m128 move = _mm_add_ps(_mm_mul_ps(steps, scale), _mm_mul_ps(far, step_q));
            static const float reach = os::env("PS2_CARD_REACH").empty() ? 6.0f : static_cast<float>(std::atof(os::env("PS2_CARD_REACH").c_str()));
            const float more = 1.5f + reach * _mm_cvtss_f32(_mm_max_ss(move, _mm_shuffle_ps(move, move, 0x55))) / (beside * static_cast<float>(g_scale));
            at = _mm_sub_ps(_mm_min_ps(_mm_max_ps(at, low), high), _mm_set1_ps(more));
        } else at = _mm_min_ps(_mm_max_ps(_mm_sub_ps(at, _mm_set1_ps(0.75f)), low), high);  // a smooth one reads half a texel further
        const __m128 length = _mm_add_ps(at, _mm_movehl_ps(at, at));  // less than nothing
        if ((_mm_movemask_ps(_mm_and_ps(_mm_cmpgt_ps(length, _mm_set1_ps(-size)), _mm_cmplt_ps(_mm_andnot_ps(sign, at), _mm_set1_ps(1e6f)))) & 3) != 3) return false;
        const __m128i by = _mm_cvtsi32_si128(shift), from = _mm_sra_epi32(_mm_cvttps_epi32(_mm_floor_ps(at)), by), to = _mm_sra_epi32(_mm_cvttps_epi32(_mm_floor_ps(_mm_xor_ps(at, sign))), by);
        const std::uint32_t x = static_cast<std::uint32_t>(_mm_cvtsi128_si32(from)), y = static_cast<std::uint32_t>(_mm_extract_epi32(from, 1));
        const std::uint32_t wide = static_cast<std::uint32_t>(_mm_extract_epi32(to, 2)) - x + 1, tall = std::min(static_cast<std::uint32_t>(_mm_extract_epi32(to, 3)) - y + 1, 32u);
        const std::uint32_t over = wide >= 32 ? ~0u : std::rotl((1u << wide) - 1u, static_cast<int>(x & 31u));
        std::uint32_t touched = 0;
        for (std::uint32_t n = 0; n < tall; ++n) touched |= rows[(y + n) & 31u];
        return !(touched & over);
    }
#endif
};

// The corners 0 1 2, 6 7 8, 12 13 14 and so on: the numbers in the shaders are six for a shape, and a run of triangles needs the first three of each
WGPUBuffer g_card_threes = nullptr;
std::uint32_t g_card_threes_size = 0;  // shapes
void card_threes(std::uint32_t shapes) {
    if (shapes <= g_card_threes_size) return;
    if (g_card_threes) wgpuBufferRelease(g_card_threes);
    WGPUBufferDescriptor d = WGPU_BUFFER_DESCRIPTOR_INIT;
    d.usage = WGPUBufferUsage_Index, d.size = static_cast<std::uint64_t>(g_card_threes_size = std::max(65536u, std::bit_ceil(shapes))) * 12, d.mappedAtCreation = true;
    g_card_threes = wgpuDeviceCreateBuffer(g_device, &d);
    auto *to = static_cast<std::uint32_t *>(wgpuBufferGetMappedRange(g_card_threes, 0, WGPU_WHOLE_MAP_SIZE));
    for (std::uint32_t i = 0; i < g_card_threes_size; ++i) *to++ = i * 6, *to++ = i * 6 + 1, *to++ = i * 6 + 2;
    wgpuBufferUnmap(g_card_threes);
}

std::unordered_map<std::uint64_t, std::uint32_t> g_card_index;  // name: layer | class << 10
constexpr std::uint32_t kCardLevels = 7;
WGPUTexture g_card_textures[kCardClasses] = {};
// They are unpacked into this buffer and copied from there, each into its layer. (Written into the layers by the program itself, every one of them had wgpu look after all layers and levels of its
// kind again, and keep the lists: with the texture filter a menu with a film behind it took a gigabyte of memory a second.)
constexpr std::uint32_t kCardSheetWords = 8u << 20;  // at most
std::uint32_t g_card_sheet_words = 2u << 20, g_card_sheet_made = 0;  // wanted now, and what the buffer has
WGPUBindGroup g_card_into = nullptr;
std::uint32_t g_card_sheet_used = 0;
std::uint64_t g_card_sheet_serial = ~0ull;  // the submit g_card_sheet_used is of
std::vector<std::uint32_t> g_card_copies;    // the parameters of those unpacked and not copied yet
std::uint64_t g_card_unpacked = 0;

std::map<std::string, std::uint64_t> g_card_no_texture;  // PS2_CARD_STAT: why textures were not unpacked
std::uint32_t card_no_texture(const char *why) {
    static const bool stat = !os::env("PS2_CARD_STAT").empty();
    if (stat) ++g_card_no_texture[why];
    return kCardNo;
}
// The word a corner gets for this set-up's texture (vs_quick), or kCardNo; a texture that is not there yet is unpacked by a command before the batch
// (reach: the lowest row of the texture its shapes read, asked for only when something is drawn further down in it)
bool sheet_has(std::uint32_t words) {  // room for so many more in this submit
    while (g_card_sheet_used + words > g_card_sheet_words && g_card_sheet_words < kCardSheetWords) g_card_sheet_words *= 2;
    return g_card_sheet_used + words <= g_card_sheet_words;
}
template <typename Reach> std::uint32_t card_texture(const std::uint32_t *w, std::uint32_t setup_at, const std::uint32_t *mip, std::uint32_t mip_at, bool filtered, bool holes, Reach &&reach) {
    if (!(w[0] & 2u)) return 0;
    const std::uint32_t tw = w[15] & 0xFFu, th = w[15] >> 8, bigger = std::max(tw, th);
    if (bigger > 10) return card_no_texture("too large");
    // (a part of it that repeats: quick_part puts its texels together, when all of the part lies in the texture)
    const bool part = ((w[7] >> 24) & 3u) == 3u || ((w[7] >> 26) & 3u) == 3u;
    static const bool parts = os::env("PS2_CARD_PARTS") != "0";
    if (part) {
        const auto beside = [&](std::uint32_t shift, std::uint32_t region, std::uint32_t size) { return ((w[7] >> shift) & 3u) == 3u && ((region & 0xFFFFu) | (region >> 16)) >> size; };
        if (!parts || (mip && mip[0]) || beside(24, w[18], tw) || beside(26, w[19], th)) return card_no_texture("repeats a part of itself");
        filtered = false;
    }
    std::uint64_t ident;
    std::uint32_t rows = 0;  // so many are there, 0: all
    static const bool tops = os::env("PS2_CARD_TOPS") != "0";
    if (!texture_id(w, ident)) {
        if (!tops || part || (mip && mip[0]) || !((w[7] >> 26) & 3u) || !(rows = texture_top(w, ident)) || reach() >= rows) return card_no_texture("no name for its bytes");
    }
    if (g_scale > 1 && rendered(pages(w[12], w[13], w[14], 0, 0, (1 << tw) - 1, (rows ? static_cast<int>(rows) : 1 << th) - 1))) return card_no_texture("drawn by the game");
    std::uint32_t key[8];
    key_of(w, key);
    std::uint64_t name = kept_hash(key, palette_id(w), ident);
    const std::uint32_t top = mip && mip[0] ? mip_top_of(mip) : 0;
    for (std::uint32_t n = 1; n <= top; ++n) {  // each level lies somewhere else, and any of them may have changed
        std::uint32_t level[kSetupWords];
        std::memcpy(level, w, sizeof level);
        const std::uint32_t lw = tw > n ? tw - n : 0u, lh = th > n ? th - n : 0u;
        level[12] = mip[n] & 0x3FFFu, level[13] = (mip[n] >> 14) & 0x3Fu, level[15] = lw | lh << 8;
        fmt_words(level[14], level[12], level[13], level + 25);
        if (!texture_id(level, ident) || (g_scale > 1 && rendered(pages(level[12], level[13], level[14], 0, 0, (1 << lw) - 1, (1 << lh) - 1)))) return card_no_texture("a level without a name or drawn by the game");
        name = mix64(mix64(name, ident), level[15]);
    }
    if (filtered) name = mix64(name, 0xF117E5ull);  // with all smaller levels
    name |= 1;
    const std::uint32_t kind = bigger > 6 ? bigger - 6 : 0, rest = tw << 16 | th << 20;
    std::vector<CardTexture> &kept = g_card_kept[kind];
    const auto look = [&](std::uint32_t layer, std::uint32_t from, std::uint32_t row) {  // for its holes, in what was just unpacked
        g_card_holes_asked.push_back({kind, layer, g_card_sheet_used, name});
        g_commands.push_back({kUnpack, 1, 4, push_params({0, 0, 0, from, row, 0, 0, 0, 0, 64u << kind, 0, 0, g_card_sheet_used, 0, 0, 1})});
        g_card_sheet_used += 256;
        g_card_holes[kind][layer].state = CardHoles::kAsked;
    };
    if (g_card_sheet_serial != g_serial) g_card_sheet_serial = g_serial, g_card_sheet_used = 0;
    if (const auto it = g_card_index.find(name); it != g_card_index.end()) {
        const std::uint32_t layer = it->second & 1023u, size = 64u << kind;
        kept[layer].again |= kept[layer].used != g_serial;
        kept[layer].used = g_serial;
        if (holes && g_card_holes[kind][layer].state == CardHoles::kUnknown && sheet_has(size * size + 256)) {  // it was unpacked for something else: once more
            g_commands.push_back({kUnpack, 8u << kind, 8u << kind, push_params({0, 0, setup_at, g_card_sheet_used, size, 0, mip_at, 0, 0, size, layer, kind, 0, 0, rows})});
            const std::uint32_t from = g_card_sheet_used;
            g_card_sheet_used += size * size;
            look(layer, from, size);
        }
        return it->second | rest;
    }
    static const bool all = full_from_the_start('t');  // tests: as up to 1.29.1
    if (kept.empty()) kept.resize((all ? kCardLayers : kCardFirst)[kind]), g_card_holes[kind].resize(kept.size());
    std::uint32_t layer = 0;
    for (std::uint32_t i = 1; i < kept.size() && kept[layer].name; ++i)
        if (!kept[i].name || kept[i].used < kept[layer].used) layer = i;
    const bool back = g_gone_textures.back(name);
    if (kept[layer].name && kept.size() < kCardLayers[kind] && (back || kept[layer].used == g_serial || (kept[layer].again && kept[layer].used + kStillWanted > g_serial))) {
        layer = static_cast<std::uint32_t>(kept.size());
        kept.resize(std::min<std::size_t>(kept.size() * 2, kCardLayers[kind])), g_card_holes[kind].resize(kept.size());
    }
    if (kept[layer].name && kept[layer].used == g_serial) return card_no_texture("no layer free");  // all of them are wanted by this very submit
    const std::uint32_t levels = filtered ? kCardLevels : top + 1;
    std::uint32_t words = 0;
    for (std::uint32_t n = 0; n < levels; ++n) words += std::max(64u, 64u << kind >> n) * (64u << kind >> n);
    if (!sheet_has(words + 256)) return card_no_texture("the sheet is full");
    if (kept[layer].name) g_card_index.erase(kept[layer].name), g_gone_textures.note(kept[layer].name);
    kept[layer] = {name, g_serial};
    g_card_holes[kind][layer].state = CardHoles::kUnknown;
    g_card_index.emplace(name, layer | kind << 10);
    ++g_card_unpacked;
    std::uint32_t before = 0, before_row = 0;
    const std::uint32_t base = g_card_sheet_used;
    for (std::uint32_t n = 0; n < levels; ++n) {
        const std::uint32_t size = 64u << kind >> n, row = std::max(64u, size);  // (a row of a copy has 256 bytes at least)
        const std::uint32_t groups = std::max(1u, (8u << kind) >> n);
        g_commands.push_back({kUnpack, groups, groups, push_params({0, 0, setup_at, g_card_sheet_used, row, std::min(n, top), mip_at, n > top, n, size, layer, kind, before, before_row, rows})});
        before = g_card_sheet_used, before_row = row;
        g_card_sheet_used += row * size;
    }
    if (holes) look(layer, base, 64u << kind);
    return layer | kind << 10 | rest;
}

void card_unpack(WGPUComputePassEncoder pass, const Command &c) {
    const std::uint32_t offset = c.param * kParamStride;
    const bool holes = g_param_records[c.param][15] != 0;
    wgpuComputePassEncoderSetPipeline(pass, holes ? g_card_find_holes : g_card_unpack);
    wgpuComputePassEncoderSetBindGroup(pass, 0, g_group, 1, &offset);
    wgpuComputePassEncoderSetBindGroup(pass, 1, g_card_into, 0, nullptr);
    wgpuComputePassEncoderDispatchWorkgroups(pass, c.x, c.y, 1);
    if (!holes) g_card_copies.push_back(c.param);
}

// What was unpacked goes to its place, before the next batch (no pass is open)
void card_copy(WGPUCommandEncoder enc) {
    for (const std::uint32_t param : g_card_copies) {
        const auto &p = g_param_records[param];
        WGPUTexelCopyBufferInfo from = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
        from.buffer = g_card_sheet, from.layout.offset = static_cast<std::uint64_t>(p[3]) * 4, from.layout.bytesPerRow = p[4] * 4, from.layout.rowsPerImage = p[9];
        WGPUTexelCopyTextureInfo to = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
        to.texture = g_card_textures[p[11]], to.mipLevel = p[8], to.origin = {0, 0, p[10]};
        const WGPUExtent3D size = {p[9], p[9], 1};
        wgpuCommandEncoderCopyBufferToTexture(enc, &from, &to, &size);
    }
    g_card_copies.clear();
}

// What the textures need more than they have, before a submit is worked out: larger ones, with what the old ones hold. Called once at the start too, when there is nothing to keep
void card_grow() {
    // A battle that begins unpacks nearly everything at once, and then hardly anything: half the room goes back when a quarter was enough for some ten seconds
    static std::uint32_t most = 0;
    static std::uint64_t since = 0;
    static const bool all = full_from_the_start('t');
    most = std::max(most, g_card_sheet_used);
    if (g_serial > since + 2000) {
        if (!all && g_card_sheet_made > (2u << 20) && g_card_sheet_words == g_card_sheet_made && most <= g_card_sheet_made / 4) g_card_sheet_words = g_card_sheet_made / 2;
        most = 0, since = g_serial;
    }
    bool more = g_card_sheet_words != g_card_sheet_made;
    std::uint32_t wanted[kCardClasses];
    for (std::uint32_t i = 0; i < kCardClasses; ++i) {
        wanted[i] = std::max<std::uint32_t>({1u, g_card_made[i], static_cast<std::uint32_t>(g_card_kept[i].size())});
        more |= wanted[i] > g_card_made[i];
    }
    if (!more || !g_card_textures_layout) return;
    WGPUCommandEncoder enc = nullptr;
    const auto keep = [&] { return enc ? enc : enc = wgpuDeviceCreateCommandEncoder(g_device, nullptr); };
    if (g_card_sheet_words != g_card_sheet_made) {  // (what lies there may still be asked for: card_holes_copy)
        WGPUBuffer old = g_card_sheet;
        g_card_sheet = make_buffer(static_cast<std::uint64_t>(g_card_sheet_words) * 4, WGPUBufferUsage_Storage | WGPUBufferUsage_CopySrc | WGPUBufferUsage_CopyDst);
        if (old) wgpuCommandEncoderCopyBufferToBuffer(keep(), old, 0, g_card_sheet, 0, static_cast<std::uint64_t>(std::min(g_card_sheet_made, g_card_sheet_words)) * 4), wgpuBufferRelease(old);
        g_card_sheet_made = g_card_sheet_words;
        WGPUBindGroupEntry into = WGPU_BIND_GROUP_ENTRY_INIT;
        into.binding = 0, into.buffer = g_card_sheet, into.size = WGPU_WHOLE_SIZE;
        WGPUBindGroupDescriptor id = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        id.layout = g_card_unpack_layout, id.entryCount = 1, id.entries = &into;
        if (g_card_into) wgpuBindGroupRelease(g_card_into);
        g_card_into = wgpuDeviceCreateBindGroup(g_device, &id);
    }
    static WGPUTextureView views[kCardClasses] = {};
    static WGPUSampler samplers[5] = {};
    for (std::uint32_t i = 0; i < kCardClasses; ++i) {
        if (wanted[i] <= g_card_made[i]) continue;
        WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
        td.usage = WGPUTextureUsage_CopyDst | WGPUTextureUsage_CopySrc | WGPUTextureUsage_TextureBinding;
        td.size = {64u << i, 64u << i, wanted[i]};
        td.format = WGPUTextureFormat_RGBA8Unorm;
        td.mipLevelCount = kCardLevels;
        WGPUTexture now = wgpuDeviceCreateTexture(g_device, &td), old = g_card_textures[i];
        for (std::uint32_t n = 0; old && n < kCardLevels; ++n) {
            WGPUTexelCopyTextureInfo from = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT, to = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
            from.texture = old, to.texture = now, from.mipLevel = to.mipLevel = n;
            const WGPUExtent3D size = {64u << i >> n, 64u << i >> n, g_card_made[i]};
            wgpuCommandEncoderCopyTextureToTexture(keep(), &from, &to, &size);
        }
        if (views[i]) wgpuTextureViewRelease(views[i]);
        if (old) wgpuTextureRelease(old);
        WGPUTextureViewDescriptor vd = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
        vd.dimension = WGPUTextureViewDimension_2DArray;
        g_card_textures[i] = now, views[i] = wgpuTextureCreateView(now, &vd), g_card_made[i] = wanted[i];
    }
    if (enc) {
        post::drain();
        WGPUCommandBuffer done = wgpuCommandEncoderFinish(enc, nullptr);
        wgpuQueueSubmit(g_queue, 1, &done);
        wgpuCommandBufferRelease(done), wgpuCommandEncoderRelease(enc);
        std::fprintf(stderr, "[card] textures kept now: %u %u %u %u %u, %u MB to unpack them\n", g_card_made[0], g_card_made[1], g_card_made[2], g_card_made[3], g_card_made[4], g_card_sheet_made >> 18);
    }
    WGPUBindGroupEntry e[6];
    for (auto &x : e) x = WGPU_BIND_GROUP_ENTRY_INIT;
    for (std::uint32_t i = 0; i < kCardClasses; ++i) e[1 + i].binding = 1 + i, e[1 + i].textureView = views[i];
    WGPUSamplerDescriptor sd = WGPU_SAMPLER_DESCRIPTOR_INIT;
    sd.addressModeU = sd.addressModeV = WGPUAddressMode_Repeat;
    sd.magFilter = sd.minFilter = WGPUFilterMode_Linear;
    sd.mipmapFilter = WGPUMipmapFilterMode_Linear;
    WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    d.layout = g_card_textures_layout, d.entryCount = 6, d.entries = e;
    for (std::uint32_t i = 0; i < 5; ++i) {
        sd.maxAnisotropy = static_cast<std::uint16_t>(1u << i);
        if (!samplers[i]) samplers[i] = wgpuDeviceCreateSampler(g_device, &sd);
        e[0].binding = 0, e[0].sampler = samplers[i];
        if (g_card_textures_group[i]) wgpuBindGroupRelease(g_card_textures_group[i]);
        g_card_textures_group[i] = wgpuDeviceCreateBindGroup(g_device, &d);
    }
}

// The functions of gs.wgsl a pixel needs, one top-level piece after the other: no compute programs, nothing that writes. early() is another one here, and plot() ends after the alpha test.
std::string card_source() {
    const std::string all = kGsShader;
    std::string out = "enable dual_source_blending;\n", piece;
    int depth = 0;
    for (std::size_t at = 0; at < all.size();) {
        const std::size_t end = std::min(all.find('\n', at), all.size() - 1);
        const std::string line = all.substr(at, end + 1 - at);
        at = end + 1;
        if (piece.empty() && (line.size() < 2 || line.starts_with("//"))) continue;
        piece += line;
        const std::string code = line.substr(0, line.find("//"));
        for (const char c : code) depth += c == '{' ? 1 : c == '}' ? -1 : 0;
        const std::size_t last = code.find_last_not_of(" \n\r\t");
        if (depth || last == std::string::npos || (code[last] != ';' && code[last] != '}')) continue;
        const auto has = [&](const char *what) { return piece.find(what) != std::string::npos; };
        const auto swap = [&](const char *from, const char *to) {
            for (std::size_t p; (p = piece.find(from)) != std::string::npos;) piece.replace(p, std::strlen(from), to);
        };
        if (has("@compute") || has("var<workgroup>") || has("fn store") || has("fn write_") || has("fn early(") || has("fn depth_at(") || has("override ROWS") || has("override TILE")) {
            piece.clear();
            continue;
        }
        swap("var<storage, read_write>", "var<storage, read>");
        swap("array<atomic<u32>>", "array<u32>");
        swap("atomicLoad(&", "(");
        if (has("fn plot(")) {
            const std::size_t cut = piece.find("        if (!ok) {");
            if (cut == std::string::npos) return {};
            piece.resize(cut);
            piece += "        let fail = mode(s, 4u, 2u);\n        let bare = !ok && fail != 0u;  // it gives something all the same\n"
                     "        if ((!ok && !bare) || (bare && (!has(s, F_ZMSK) || fail != 1u || mode(s, 0u, 3u) == 0u)) != (SOFT != 0u)) {\n            return;\n        }\n"
                     "    } else if (SOFT != 0u) {\n        return;\n    }\n"
                     "    card_c = vec4<i32>(r, g, b, a);\n    card_z = z;\n    card_hit = true;\n}\n";
            // once more with the card's own textures
            std::string quick = piece;
            const std::size_t from = quick.find("        // One level (two when"), to = quick.find("        let tr = i32(t & 0xFFu);");
            if (from == std::string::npos || to == std::string::npos) return {};
            quick.replace(from, to - from, "        let t = quick_texel(s, u, v, q);\n");
            quick.replace(quick.find("fn plot("), 8, "fn plot_quick(");
            // (nothing of this shape touches a hole, card_batch says: then no pixel is thrown away either, should a card's filter reach further than we allow for)
            if (const std::size_t test = quick.find("        let fail = mode(s, 4u, 2u);"); test != std::string::npos) quick.insert(test, "        ok = ok || (quick.x & 0x80000000u) != 0u;\n");
            out += quick;
        }
        out += piece;
        piece.clear();
    }
    return out + kCardShader;
}

std::size_t card_constants(WGPUConstantEntry *constants, std::uint32_t key, bool load) {
    std::size_t n = 0;
    const auto set = [&](const char *name, double value) { constants[n] = WGPU_CONSTANT_ENTRY_INIT, constants[n].key = view(name), constants[n++].value = value; };
    set("SCALE", static_cast<double>(g_scale));
    if (load) return n;
    set("EXPLICIT_FMA", g_card_fma ? 1.0 : 0.0);
    set("SHARP", static_cast<double>(g_sharp_2d));
    set("EDGE_CLAMP", g_scale_edges ? 1.0 : 0.0);
    set("HAS_MIP", key & kCardMip ? 1.0 : 0.0);
    set("SOFT", key & kCardSoft ? 1.0 : 0.0);
    return n;
}

std::mutex &g_card_mutex = *new std::mutex;
std::condition_variable &g_card_wake = *new std::condition_variable;
std::vector<std::uint32_t> &g_card_wanted = *new std::vector<std::uint32_t>;
std::uint32_t g_card_asked[kCardAll] = {};
std::uint32_t g_card_edition = 0;  // counts the resolutions there have been: the programs are made for one (under g_card_mutex)

WGPURenderPipeline card_make(std::uint32_t key, bool load, bool marks = false);

// Whether the pipeline is there; if not, it is asked for
bool card_has(std::uint32_t key) {
    if (g_card_pipelines[key].load(std::memory_order_acquire)) return true;
    static const bool wait = os::env("PS2_CARD_WAIT") == "1";
    if (wait) {  // (for comparisons)
        g_card_pipelines[key].store(card_make(key, false), std::memory_order_release);
        return true;
    }
    if (!g_card_asked[key]) {
        g_card_asked[key] = 1;
        if (!os::env("PS2_CARD_STAT").empty()) std::fprintf(stderr, "[card] asked for %u\n", key);
        const std::lock_guard lock(g_card_mutex);
        g_card_wanted.push_back(key);
        g_card_wake.notify_one();
    }
    return false;
}

// The pipelines a shape with this key is drawn with: one, or two when what fails the alpha test gives something as well
int card_passes(std::uint32_t key, std::uint32_t *pass) {
    const std::uint32_t plain = key & (kCardKeys - 1), fail = (key & kCardFail) >> 10;
    int n = 0;
    pass[n++] = key & kCardNever ? plain | kCardSoft : plain & ~static_cast<std::uint32_t>(kCardSoft);
    if (key & kCardSoft) {
        if (fail == 2) {
            if (plain & kCardZWrite) pass[n++] = (plain & ~static_cast<std::uint32_t>(kCardMinus)) | kCardKeepAlpha | kCardKeepColor;  // depth only
        } else pass[n++] = (plain & ~static_cast<std::uint32_t>(kCardZWrite)) | (fail == 3 ? kCardKeepAlpha : 0);
    }
    return n;
}

bool card_likely() { return g_card_on && g_card_ready.load(std::memory_order_acquire); }

WGPURenderPipeline card_make(std::uint32_t key, bool load, bool marks) {
    const bool veil = !load && !marks && key >= kCardVeil;
    WGPUConstantEntry constants[8], scale = WGPU_CONSTANT_ENTRY_INIT;
    scale.key = view("SCALE"), scale.value = static_cast<double>(g_scale);
    WGPUBlendState blend = WGPU_BLEND_STATE_INIT;
    blend.color.operation = key & kCardMinus ? WGPUBlendOperation_ReverseSubtract : WGPUBlendOperation_Add;
    blend.color.srcFactor = WGPUBlendFactor_One, blend.color.dstFactor = WGPUBlendFactor_Src1;
    blend.alpha.operation = WGPUBlendOperation_Add, blend.alpha.srcFactor = WGPUBlendFactor_One, blend.alpha.dstFactor = WGPUBlendFactor_Zero;
    WGPUColorTargetState color = WGPU_COLOR_TARGET_STATE_INIT;
    color.format = WGPUTextureFormat_RGBA8Unorm;
    if (!load && !marks) color.blend = &blend;
    if (marks) color.format = WGPUTextureFormat_R32Uint;
    if (veil) {  // one over the other, as in the picture
        color.format = WGPUTextureFormat_RGBA8Unorm;
        blend.color.operation = blend.alpha.operation = WGPUBlendOperation_Add;
        blend.color.srcFactor = blend.alpha.srcFactor = WGPUBlendFactor_One, blend.color.dstFactor = blend.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
    }
    if (key & kCardKeepAlpha) color.writeMask &= ~WGPUColorWriteMask_Alpha;
    if (key & kCardKeepColor) color.writeMask &= WGPUColorWriteMask_Alpha;
    WGPUDepthStencilState depth = WGPU_DEPTH_STENCIL_STATE_INIT;
    depth.format = WGPUTextureFormat_Depth32Float;
    const std::uint32_t test = key & kCardZTest;
    depth.depthWriteEnabled = load || (key & kCardZWrite && !marks) ? WGPUOptionalBool_True : WGPUOptionalBool_False;
    depth.depthCompare = load || test == 1 ? WGPUCompareFunction_Always : test == 2 ? WGPUCompareFunction_GreaterEqual : WGPUCompareFunction_Greater;
    WGPUFragmentState fragment = WGPU_FRAGMENT_STATE_INIT;
    fragment.module = g_card_module;
    fragment.entryPoint = view(load ? "fs_card_load" : key & kCardQuick ? (marks ? "fs_quick_marks" : veil ? "fs_quick_veil" : "fs_quick") : marks ? "fs_card_marks" : veil ? "fs_card_veil" : "fs_card");
    fragment.constantCount = card_constants(constants, key, load), fragment.constants = constants;
    fragment.targetCount = 1, fragment.targets = &color;
    WGPURenderPipelineDescriptor rd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rd.layout = g_card_pipeline_layout;
    rd.vertex.module = g_card_module;
    rd.vertex.entryPoint = view(load ? "vs_card_load" : key & kCardQuick ? "vs_quick" : "vs_card");
    if (!load) rd.vertex.constantCount = 1, rd.vertex.constants = &scale;
    rd.depthStencil = &depth;
    rd.fragment = &fragment;
    return wgpuDeviceCreateRenderPipeline(g_device, &rd);
}

// In a thread beside the start of the game: until the programs are there the painter draws
void card_begin(bool fma, bool trusted) {
    if (os::env("PS2_CARD") == "0" || hw::enabled() || !wgpuDeviceHasFeature(g_device, WGPUFeatureName_DualSourceBlending)) return;
    g_card_fma = fma;
    if (g_card_layout) {  // another resolution: all programs once more, by the thread there is; until then the painter draws
        g_card_ready.store(false, std::memory_order_release);
        for (auto &p : g_card_pipelines) p.store(nullptr, std::memory_order_release);
        std::fill(std::begin(g_card_asked), std::end(g_card_asked), 0u);
        const std::lock_guard lock(g_card_mutex);
        g_card_wanted.clear();
        ++g_card_edition;
        g_card_wake.notify_one();
        return;
    }
    WGPUBindGroupLayoutEntry e[8] = {};
    for (int i = 0; i < 8; ++i) {
        e[i] = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        e[i].binding = static_cast<std::uint32_t>(i);
        e[i].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        e[i].buffer.type = i == 2 ? WGPUBufferBindingType_Uniform : WGPUBufferBindingType_ReadOnlyStorage;
        e[i].buffer.hasDynamicOffset = i == 2;
        e[i].buffer.minBindingSize = i == 2 ? kParamStride : 0;
    }
    WGPUBindGroupLayoutDescriptor ld = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
    ld.entryCount = 8, ld.entries = e;
    g_card_layout = wgpuDeviceCreateBindGroupLayout(g_device, &ld);
    WGPUPipelineLayoutDescriptor pld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    WGPUBindGroupLayoutEntry own[6];
    for (std::uint32_t i = 0; i < 6; ++i) {
        own[i] = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        own[i].binding = i, own[i].visibility = WGPUShaderStage_Fragment;
        if (i) own[i].texture.sampleType = WGPUTextureSampleType_Float, own[i].texture.viewDimension = WGPUTextureViewDimension_2DArray;
        else own[i].sampler.type = WGPUSamplerBindingType_Filtering;
    }
    ld.entryCount = 6, ld.entries = own;
    g_card_textures_layout = wgpuDeviceCreateBindGroupLayout(g_device, &ld);
    WGPUBindGroupLayoutEntry into = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
    into.binding = 0, into.visibility = WGPUShaderStage_Compute;
    into.buffer.type = WGPUBufferBindingType_Storage;
    ld.entryCount = 1, ld.entries = &into;
    g_card_unpack_layout = wgpuDeviceCreateBindGroupLayout(g_device, &ld);
    const WGPUBindGroupLayout both[2] = {g_card_layout, g_card_textures_layout};
    pld.bindGroupLayoutCount = 2, pld.bindGroupLayouts = both;
    g_card_pipeline_layout = wgpuDeviceCreatePipelineLayout(g_device, &pld);
    if (full_from_the_start('t')) g_card_sheet_words = kCardSheetWords;
    card_grow();
    WGPUBindGroupLayoutEntry t[2] = {WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT};
    for (std::uint32_t i = 0; i < 2; ++i) {
        t[i].binding = i, t[i].visibility = WGPUShaderStage_Compute;
        t[i].texture.sampleType = i ? WGPUTextureSampleType_Depth : WGPUTextureSampleType_UnfilterableFloat;
        t[i].texture.viewDimension = WGPUTextureViewDimension_2D;
    }
    ld.entryCount = 2, ld.entries = t;
    g_card_store_layout = wgpuDeviceCreateBindGroupLayout(g_device, &ld);
    new std::thread([trusted] {  // never joined or destroyed: the program may end while it works
      std::uint32_t edition;
      {
          const std::lock_guard lock(g_card_mutex);
          edition = g_card_edition;
      }
      for (;;) {
        const auto start = std::chrono::steady_clock::now();
        const auto module_of = [trusted](const std::string &text) {
            WGPUShaderSourceWGSL source = WGPU_SHADER_SOURCE_WGSL_INIT;
            source.code = WGPUStringView{text.data(), text.size()};
            WGPUShaderModuleDescriptor md = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
            md.nextInChain = &source.chain;
            return trusted ? wgpuDeviceCreateShaderModuleTrusted(g_device, &md, WGPUShaderRuntimeChecks_None) : wgpuDeviceCreateShaderModule(g_device, &md);
        };
        std::string text = card_source();
        if (g_early_depth)  // a pixel lies no nearer than its corners say: what is hidden is left out before it is worked out
            for (const char *name : {"fs_quick", "fs_card", "fs_quick_veil", "fs_card_veil", "fs_quick_marks", "fs_card_marks"})
                if (const std::size_t at = text.find("@fragment\nfn " + std::string(name) + "("); at != std::string::npos) text.insert(at, "@early_depth_test(less_equal) ");
        if (const std::string test = os::env("PS2_CARD_TEST"); !test.empty()) {  // what the parts of a pixel cost: 1 no texture, 2 nothing at all but its place, 3 and no depth of its own
            const auto put = [&](const char *from, const char *to) { if (const std::size_t at = text.find(from); at != std::string::npos) text.replace(at, std::strlen(from), to); };
            if (test == "1") put("        let t = quick_texel(s, u, v, q);", "        let t = 0x80808080u;");
            if (test == "2") put("    var s: Setup;\n    s.flags = in.a.x", "    if (in.z >= 0.0) { return CardPixel(vec4<f32>(0.5), vec4<f32>(0.0), in.at.z); }\n    var s: Setup;\n    s.flags = in.a.x");
            if (test == "4" || test == "5") {  // a pixel that fails the alpha test though card_batch says nothing of its shape can: red as its alpha, green as its smaller level, blue full
                put("    plot_quick(s, 0, 0, 0u, Attr(c.x, c.y, c.z, c.w, in.tex.x, in.tex.y, in.tex.z, in.tex.w + 0.002, 0u));\n    if (!card_hit) {\n        discard;\n    }\n    return card_blend",
                    "    plot_quick(s, 0, 0, 0u, Attr(c.x, c.y, c.z, c.w, in.tex.x, in.tex.y, in.tex.z, in.tex.w + 0.002, 0u));\n    if (!card_hit) {\n        if ((in.a.w & 0x80000000u) != 0u && SOFT == 0u) {\n"
                    "            let u_ = quick_dx * f32(1u << s.tw);\n            let v_ = quick_dy * f32(1u << s.th);\n            let big_ = max(max(abs(u_.x), abs(u_.y)), max(abs(v_.x), abs(v_.y)));\n"
                    "            return CardPixel(vec4<f32>(f32(card_seen) / 255.0, big_ / 255.0, 1.0, 1.0), vec4<f32>(0.0), 1.0);\n        }\n        discard;\n    }\n    return card_blend");
                put("        ok = ok || (quick.x & 0x80000000u) != 0u;\n", "");
                put("        let t = quick_texel(s, u, v, q);", "        let t = quick_texel(s, u, v, q);\n        card_seen = t >> 24u;");
                text += "\nvar<private> card_seen: u32 = 0u;\n";
                if (test == "5") put("return CardPixel(vec4<f32>(f32(card_seen) / 255.0, big_ / 255.0, 1.0, 1.0)", "let at_ = fract(spot * vec2<f32>(f32(1u << s.tw), f32(1u << s.th)) / f32(64u << ((in.a.w >> 10u) & 7u)));\n            return CardPixel(vec4<f32>(floor(at_.x * 32.0) / 255.0, floor(at_.y * 32.0) / 255.0, f32((in.a.w & 63u) * 4u + ((in.a.w >> 10u) & 3u)) / 255.0, 1.0)");
            }
            if (test == "3") put("    @builtin(frag_depth) depth: f32,\n}\n\n// What gs.wgsl's plot", "}\n\n// What gs.wgsl's plot"), put(", f32(card_z) / 16777216.0);\n}", ");\n}");
        }
        const std::string store = std::string(kGsShader) + kCardStoreShader;
        if (const std::string path = os::env("PS2_CARD_SOURCE"); !path.empty())
            if (std::FILE *f = os::open(path.c_str(), "wb")) std::fwrite(text.data(), 1, text.size(), f), std::fclose(f);
        g_card_module = module_of(text);
        WGPUShaderModule store_module = module_of(store);
        if (!g_card_module || !store_module) return;
        g_card_load = card_make(0, true);
        const WGPUBindGroupLayout groups[2] = {g_layout, g_card_store_layout};
        WGPUPipelineLayoutDescriptor sl = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
        sl.bindGroupLayoutCount = 2, sl.bindGroupLayouts = groups;
        WGPUComputePipelineDescriptor cd = WGPU_COMPUTE_PIPELINE_DESCRIPTOR_INIT;
        WGPUConstantEntry scale = WGPU_CONSTANT_ENTRY_INIT;
        scale.key = view("SCALE"), scale.value = static_cast<double>(g_scale);
        cd.layout = wgpuDeviceCreatePipelineLayout(g_device, &sl);
        cd.compute.module = store_module, cd.compute.entryPoint = view("card_store"), cd.compute.constantCount = 1, cd.compute.constants = &scale;
        g_card_store = wgpuDeviceCreateComputePipeline(g_device, &cd);
        const std::string unpack = std::string(kGsShader) + kCardUnpackShader;
        WGPUShaderModule unpack_module = module_of(unpack);
        const WGPUBindGroupLayout unpack_groups[2] = {g_layout, g_card_unpack_layout};
        sl.bindGroupLayouts = unpack_groups;
        cd.layout = wgpuDeviceCreatePipelineLayout(g_device, &sl);
        cd.compute.module = unpack_module, cd.compute.entryPoint = view("card_unpack");
        if (unpack_module) g_card_unpack = wgpuDeviceCreateComputePipeline(g_device, &cd);
        cd.compute.entryPoint = view("card_holes");
        if (unpack_module) g_card_find_holes = wgpuDeviceCreateComputePipeline(g_device, &cd);
        if (!g_card_load || !g_card_store || !g_card_unpack || !g_card_find_holes) return;
        // the marks of the enhanced graphics
        WGPUBindGroupLayoutEntry m[2] = {WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT};
        m[0].binding = 2, m[0].visibility = m[1].visibility = WGPUShaderStage_Compute, m[1].binding = 3;
        m[0].texture.sampleType = WGPUTextureSampleType_Uint, m[0].texture.viewDimension = WGPUTextureViewDimension_2D;
        m[1].buffer.type = WGPUBufferBindingType_Storage;
        WGPUBindGroupLayoutDescriptor ml = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        ml.entryCount = 2, ml.entries = m;
        g_card_marks_layout = wgpuDeviceCreateBindGroupLayout(g_device, &ml);
        const WGPUBindGroupLayout mark_groups[2] = {g_layout, g_card_marks_layout};
        sl.bindGroupLayouts = mark_groups;
        cd.layout = wgpuDeviceCreatePipelineLayout(g_device, &sl);
        cd.compute.module = store_module, cd.compute.entryPoint = view("card_store_marks");
        g_card_store_marks = wgpuDeviceCreateComputePipeline(g_device, &cd);
        int made = 0;
        for (const std::uint32_t k : {static_cast<std::uint32_t>(kCardQuick), 0u, static_cast<std::uint32_t>(kCardMip)}) g_card_mark[made++] = card_make(k | 2u, false, true);
        if (!g_card_store_marks || !g_card_mark[0] || !g_card_mark[1] || !g_card_mark[2]) return;
        // Those that nearly every picture wants; a rarer one is made when a batch first asks for it (card_has), and the painter draws that batch until it is there
        static constexpr std::uint16_t kCommon[] = {134, 6, 1, 133, 129, 162, 34, 5, 161, 33, 290, 418, 289, 417, 70};
        for (const std::uint16_t k : kCommon) {
            WGPURenderPipeline p = card_make(k, false);
            if (!p) return;
            {
                const std::lock_guard lock(g_card_mutex);
                if (g_card_edition != edition) break;
                g_card_pipelines[k].store(p, std::memory_order_release), ++made;
            }
            if (made == 6 && g_card_edition == edition) g_card_ready.store(true, std::memory_order_release);  // with the first three (and those of the marks) most can be drawn
        }
        {
            const std::lock_guard lock(g_card_mutex);
            if (g_card_edition == edition) g_card_ready.store(true, std::memory_order_release);
        }
        std::fprintf(stderr, "[card] %d drawing programs for the card's triangle hardware ready in %.0f ms\n", made, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        for (;;) {
            std::uint32_t key;
            {
                std::unique_lock lock(g_card_mutex);
                g_card_wake.wait(lock, [&] { return !g_card_wanted.empty() || g_card_edition != edition; });
                if (g_card_edition != edition) {
                    edition = g_card_edition;
                    break;
                }
                key = g_card_wanted.back();
                g_card_wanted.pop_back();
            }
            WGPURenderPipeline p = card_make(key, false);
            const std::lock_guard lock(g_card_mutex);
            if (g_card_edition == edition) g_card_pipelines[key].store(p, std::memory_order_release);
        }
      }
    });
    g_card_on = true;
    if (os::env("PS2_CARD_WAIT") == "1")  // for comparisons: from the first picture on
        for (int i = 0; i < 3000 && !g_card_ready.load(std::memory_order_acquire); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

// How the card draws what this set-up says, or kCardNo
std::uint32_t card_key(const std::uint32_t *s) {
    const std::uint32_t f = s[0], m = s[7];
    const auto no = [](const char *why) { g_card_why = why; return kCardNo; };
    if (f & (128u | 1024u | 4096u)) return no("a test or a change of the alpha that is there");
    if (!(f & 2048u) && (f & 8u)) return no("colours that wrap around");
    if ((m >> 28) & 2u) return no("every second line");
    if (s[4] != 0 && s[4] != 0xFF000000u) return no("some bits of the colour kept");
    std::uint32_t key = 0;
    if (s[4]) key |= kCardKeepAlpha;
    if (f & 512u) {
        const std::uint32_t test = (m >> 8) & 3u;
        if (!test) return no("nothing passes the depth test");
        key |= test | (f & 32u ? 0u : static_cast<std::uint32_t>(kCardZWrite));
    } else key |= 1;
    if ((f & 64u) && (m & 7u) != 1u) {
        const std::uint32_t fail = (m >> 4) & 3u;
        if (fail > 1) key |= kCardSoft | fail << 10;  // drawn twice: what fails keeps the alpha and the depth, or the whole colour
        if (fail == 1 && (key & kCardZWrite)) {
            if (m & 7u) key |= kCardSoft;                              // (here: drawn twice)
            else key = (key & ~static_cast<std::uint32_t>(kCardZWrite)) | kCardNever;  // none passes: all of it gives colour without depth
        } else if (fail == 1 && !(m & 7u)) key |= kCardNever;
    }
    if (f & 8u) {
        const std::uint32_t a = (m >> 12) & 3u, b = (m >> 14) & 3u, c = (m >> 16) & 3u, d = (m >> 18) & 3u;
        if (c == 1) return no("blending by the alpha that is there");
        const bool mix = (a == 0 && b == 1 && d == 1) || (a == 1 && b == 0 && d == 0), plus = a == 0 && b >= 2 && d != 0, minus = a >= 2 && b == 0 && d == 1;
        if (!mix && !plus && !minus && !(a == b && d < 2)) {  // ((Cs - Cs) * C + Cs is no blending)
            static char text[64];
            std::snprintf(text, sizeof text, "blending %u %u %u %u fix %u", a, b, c, d, s[9]);
            return no(text);
        }
        if (minus) key |= kCardMinus;
        if (a == b && d == 1) key |= kCardKeepColor;  // nothing + Cd: only the alpha
    }
    return key;
}

// Two upright halves of one rectangle: the same box, and the corner that each lacks is opposite
bool card_halves(const std::uint32_t *a, const std::uint32_t *b) {
    if (a[0] != b[0] || (b[1] & kKindMask) || a[24] != b[24] || (b[25] | b[26]) << 1) return false;
    float box[2][4];
    int lacks[2] = {};
    for (int k = 0; k < 2; ++k) {
        float f[6];
        std::memcpy(f, (k ? b : a) + 4, sizeof f);
        box[k][0] = std::min({f[0], f[2], f[4]}), box[k][1] = std::min({f[1], f[3], f[5]}), box[k][2] = std::max({f[0], f[2], f[4]}), box[k][3] = std::max({f[1], f[3], f[5]});
        int has = 0;
        for (int c = 0; c < 6; c += 2) {
            const bool left = f[c] == box[k][0], right = f[c] == box[k][2], up = f[c + 1] == box[k][1], low = f[c + 1] == box[k][3];
            if (!(left || right) || !(up || low)) return false;
            has |= 1 << ((right ? 1 : 0) + (low ? 2 : 0));
        }
        lacks[k] = 15 & ~has;
    }
    return !std::memcmp(box[0], box[1], sizeof box[0]) && std::popcount(static_cast<unsigned>(lacks[0])) == 1 && std::popcount(static_cast<unsigned>(lacks[1])) == 1 &&
           ((lacks[0] | lacks[1]) == 9 || (lacks[0] | lacks[1]) == 6);
}

// PS2_CARD_RUNS=<file>: for every picture how many draw calls it took, for how many shapes, and why one ended: 0 a shape the quick way cannot do, 1 a texture that is not the card's own,
// 2 another way of blending or testing, 3 another set-up where what fails the alpha test is drawn as well
std::uint64_t *g_card_tell = nullptr;

// PS2_CARD_CORNERS=<file>: for every picture the shapes that came to the card, the corners it went through for them and would have without the choice in card_batch; how many shapes are not there at
// all (beside the picture, kept for their shadow; between two samples); how many were drawn a second time and would have been; what draw() had left out before (beside the picture, no area); and the corners the enhanced graphics or ReShade want once more (card_encode, marks)
std::uint64_t g_corner_tell[10] = {};
void corner_tell() {
    static std::FILE *out = os::open(os::env("PS2_CARD_CORNERS").c_str(), "w");
    static std::uint64_t frame = 0;
    if (frame_count() == frame) return;
    if (out && g_corner_tell[0]) {
        std::fprintf(out, "%llu", static_cast<unsigned long long>(frame));
        for (const std::uint64_t n : g_corner_tell) std::fprintf(out, " %llu", static_cast<unsigned long long>(n));
        std::fputc('\n', out), std::fflush(out);
    }
    frame = frame_count();
    std::fill(std::begin(g_corner_tell), std::end(g_corner_tell), 0);
}
void card_tell(std::size_t runs, std::uint32_t shapes) {
    static std::FILE *out = os::open(os::env("PS2_CARD_RUNS").c_str(), "w");
    static std::uint64_t frame = 0, sum[7] = {};
    if (frame_count() != frame) {
        if (out) std::fprintf(out, "%llu batches %llu calls %llu shapes %llu ends %llu %llu %llu %llu\n", static_cast<unsigned long long>(frame), static_cast<unsigned long long>(sum[0]), static_cast<unsigned long long>(sum[1]),
                              static_cast<unsigned long long>(sum[2]), static_cast<unsigned long long>(sum[3]), static_cast<unsigned long long>(sum[4]), static_cast<unsigned long long>(sum[5]), static_cast<unsigned long long>(sum[6])), std::fflush(out);
        frame = frame_count();
        std::fill(std::begin(sum), std::end(sum), 0);
    }
    ++sum[0], sum[1] += runs, sum[2] += shapes;
    for (int i = 0; i < 4; ++i) sum[3 + i] += g_card_tell[i], g_card_tell[i] = 0;
}

// The open batch goes to the card, or not (false)
bool card_batch(std::uint32_t prims) {
    Batch &b = g_batch;
    static std::uint64_t told[4] = {};
    static const bool tell = g_card_tell = os::env("PS2_CARD_RUNS").empty() ? nullptr : told;
    static_cast<void>(tell);
    if (!g_card_on || (g_enhancing && !enhance::marks()) || !g_card_ready.load(std::memory_order_acquire)) return false;
    static const bool stat = !os::env("PS2_CARD_STAT").empty();
    static std::map<std::string, std::uint64_t> kept;
    const auto no = [&](const char *why) {
        if (stat) kept[why] += prims;
        return false;
    };
    if (stat && g_card_batches && frame_count() % 300 == 0) {
        static std::uint64_t told = 0;
        if (told != frame_count()) {
            told = frame_count();
            std::fprintf(stderr, "[card] %llu batches with %llu shapes so far, %llu cut, %llu textures unpacked;", static_cast<unsigned long long>(g_card_batches), static_cast<unsigned long long>(g_card_shapes), static_cast<unsigned long long>(g_card_cuts), static_cast<unsigned long long>(g_card_unpacked));
            for (const auto &[why, n] : kept) std::fprintf(stderr, " %s: %llu;", why.c_str(), static_cast<unsigned long long>(n));
            std::fprintf(stderr, " textures not unpacked:");
            for (const auto &[why, n] : g_card_no_texture) std::fprintf(stderr, " %s: %llu;", why.c_str(), static_cast<unsigned long long>(n));
            std::fprintf(stderr, "\n");
        }
    }
    if (b.fpsm > PSMCT24 || !b.fbw) return no("a picture with 16 bits");
    if (b.zpsm == 0x30u && b.zte) return no("a depth of 32 bits");
    if (b.maxx >= static_cast<int>(b.fbw * 64)) return no("wider than its buffer");
    const Range fb = pages(b.fbp, b.fbw, b.fpsm, b.minx, b.miny, b.maxx, b.maxy), z = pages(b.zbp, b.fbw, b.zpsm, b.minx, b.miny, b.maxx, b.maxy);
    if (b.zte && fb.overlaps(z.lo, z.hi)) return no("picture and depth in one place");
    for (const Range &t : g_batch_reads)
        if (t.overlaps(fb.lo, fb.hi) || (b.zwrite && t.overlaps(z.lo, z.hi))) return no("reads what it draws");
    const std::size_t setups = b.setups.size() / kSetupWords;
    static std::vector<std::uint32_t> keys;
    keys.resize(setups);
    const std::uint32_t mip = b.any_mip && b.mips.size() / kMipWords == setups ? kCardMip : 0;
    for (std::size_t i = 0; i < setups; ++i) {
        keys[i] = card_key(b.setups.data() + i * kSetupWords);
        if (keys[i] == kCardNo) return no(g_card_why);
        keys[i] |= mip;
        std::uint32_t pass[2];
        bool all = true;
        for (const std::uint32_t k : {keys[i], (keys[i] & ~static_cast<std::uint32_t>(kCardMip)) | kCardQuick})
            for (int j = 0, n = card_passes(k, pass); j < n; ++j) all = card_has(pass[j]) && all;
        if (!all) return no("its program is being made");
    }
    // Whether a triangle touches a hole of its texture is looked at from three pixels on (CardSieve): 7 % less for the card in a usual battle. With hundreds of
    // soldiers nearly all are small and touch one, and the processor is what everybody waits for: from 50,000 shapes on nobody looks (a tenth less on the
    // drawing thread). The picture is the same either way.
    static const int tiny = os::env("PS2_CARD_TINY").empty() ? 0 : std::atoi(os::env("PS2_CARD_TINY").c_str());
    static std::uint64_t picture = 0, shapes_of_it = 0, crowd = 0;  // (crowd: fades, not every tick of the console draws a picture)
    if (picture != frame_count()) {
        picture = frame_count(), crowd = std::max(shapes_of_it, crowd / 2), shapes_of_it = 0;
        g_card_tiny = tiny ? static_cast<std::uint32_t>(tiny) : 3u;
    }
    shapes_of_it += prims;
    while (b.briefs.size() < prims) b.briefs.push_back(brief_of(b.prims.data() + b.briefs.size() * kPrimWords));  // (a shape that did not come through draw())
    const std::uint64_t *const briefs = b.briefs.data();
    std::uint32_t any = 0;
    for (std::uint32_t i = 0; i < prims; ++i) any |= static_cast<std::uint32_t>(briefs[i]);
    if (any & kBriefOdd) return no("lines and points");
    // Which way each shape goes, if its texture is one of the card's: triangles the quick way, upright rectangles (vs_card) too when vs_quick can do them, sprites never. A texture no quick shape
    // reads is not unpacked, and one that only rectangles read gets no smaller levels: menus with a film behind them have dozens of new ones for every picture.
    enum Way : std::uint8_t { kExact, kRectangle, kTriangle };
    // Where a palette has no entry that fails the alpha test, what fails is nothing: such shapes need no second time, and their set-ups can share one draw call (most of the land).
    // Where it has one, it depends on the texels a shape reads (card_solid): `needs` is the alpha they must have at least, with solid corners; 0: that way does not go.
    static std::vector<std::uint32_t> solid;  // the lowest alpha of a corner with which nothing fails, 256: never
    static std::vector<std::uint32_t> needs;
    static std::vector<std::uint8_t> tests;  // there is a test that can fail; not all of them give a second time
    solid.assign(setups, 256), needs.assign(setups, 0), tests.assign(setups, 0);
    static const bool cull = os::env("PS2_CARD_CULL") != "0", solids = os::env("PS2_CARD_SOLID") != "0", look = cull && os::env("PS2_CARD_HOLES") != "0";
    const bool holes = look && (crowd <= 50000 || tiny);
    for (std::size_t i = 0; i < setups; ++i) {
        const std::uint32_t *w = b.setups.data() + i * kSetupWords, test = w[7] & 7u, function = (w[7] >> 20) & 3u;
        tests[i] = (w[0] & 64u) && test != 1;
        if (!tests[i] || !solids || !g_dec_on || (!(keys[i] & kCardSoft) && !g_enhancing) || (keys[i] & kCardNever) || (test != 5 && test != 6 && (test != 7 || w[8]))) continue;
        const std::uint32_t least = w[8] + (test == 5 ? 0 : 1);
        if (!(w[0] & 2u) || !(w[0] & 8192u)) solid[i] = least + 1;  // the corners' own alpha (one more than needed, here and below: what lies between two corners or texels may be rounded down)
        else if (const std::uint32_t a = palette_alpha(w); a > least && function < 2) solid[i] = function ? 0 : ((least + 1) * 128 + a - 1) / a;
        else if (holes && !function && least < 255 && !(mip && b.mips[i * kMipWords])) needs[i] = least + 1;
    }
    static std::vector<std::uint8_t> ways, uses;
    ways.resize(prims), uses.assign(setups, 0);
    static const bool chance = os::env("PS2_CARD_CHANCE") != "0";
    for (std::uint32_t i = 0; i < prims; ++i) {
        const std::uint32_t is = static_cast<std::uint32_t>(briefs[i]), setup = static_cast<std::uint32_t>(briefs[i] >> 32);
        std::uint32_t *rec = b.prims.data() + i * kPrimWords;
        const std::uint32_t *s = b.setups.data() + setup * kSetupWords;
        const auto same = [&](int x, int y) { return rec[x] == rec[y]; };
        Way way = kTriangle;
        if (is & kBriefExact) way = kExact;
        else if ((is & kBriefLevel) && g_scale > 1 && (s[0] & 2u) && (same(5, 7) || same(7, 9) || same(9, 5)) && (same(4, 6) || same(6, 8) || same(8, 4))) {
            // (vs_quick does these when their texels run along the sides, all at one distance)
            float f[24];
            std::memcpy(f, rec + 4, sizeof f);
            const auto along = [&](int v) { return std::fabs(((f[3] - f[5]) * f[11 + v] + (f[5] - f[1]) * f[14 + v] + (f[1] - f[3]) * f[17 + v]) * f[6]); };
            const auto across = [&](int v) { return std::fabs(((f[4] - f[2]) * f[11 + v] + (f[0] - f[4]) * f[14 + v] + (f[2] - f[0]) * f[17 + v]) * f[6]); };
            const float w = s[0] & 16u ? 0.0625f : static_cast<float>(1u << (s[15] & 0xFFu)), h = s[0] & 16u ? 0.0625f : static_cast<float>(1u << (s[15] >> 8));
            const bool even = s[0] & 16u || (same(17, 20) && same(20, 23) && f[13] == 1.0f), straight = along(1) * h < 0.001f && across(0) * w < 0.001f, turned = along(0) * w < 0.001f && across(1) * h < 0.001f;
            way = !even || (!straight && !turned) || (mip && b.mips[rec[0] * kMipWords]) ? kExact : kRectangle;
            // A soldier far away is made of triangles of a pixel or two: their corners stand in line by chance, and at one depth. Every such triangle ended a draw call and the next one began
            // another (45,000 for one picture with everything at its largest). Half of a rectangle is only what has its other half beside it.
            const bool small = std::max({f[0], f[2], f[4]}) - std::min({f[0], f[2], f[4]}) < 3.0f && std::max({f[1], f[3], f[5]}) - std::min({f[1], f[3], f[5]}) < 3.0f;  // (two of them side by side are no rarity)
            if (way == kExact && chance && (small || (!(i && card_halves(rec, rec - kPrimWords)) && !(i + 1 < prims && card_halves(rec, rec + kPrimWords))))) way = kTriangle, rec[1] |= kByChance;
        }
        ways[i] = way;
        uses[setup] = std::max<std::uint8_t>(uses[setup], way);
    }
    drop_stream();
    finish_tiles(false);
    if (g_enhancing) {  // (enhance.wgsl reads the textures of the land in one piece, for the holes in the shadows of its leaves)
        g_want_decodes = g_scene.stage == Scene::kLand && b.key != ~0ull;
        plan_decodes(prims);
    }
    const std::uint32_t setup_offset = arena_append(b.setups.data(), b.setups.size() * 4);
    const std::uint32_t mip_offset = mip ? arena_append(b.mips.data(), b.mips.size() * 4) : 0xFFFFFFFFu;
    if (g_enhancing) {
        for (const Decode &d : g_decodes) dispatch_linear(kDecode, d.words, push_params({setup_offset + d.setup * kSetupWords, d.offset, d.words, d.v0}));
        if (g_scene.stage == Scene::kLand || g_scene.stage == Scene::kPeople) g_scene_setups.push_back(setup_offset);
    }
    static std::vector<std::uint32_t> textures;
    textures.resize(setups);
    static const bool own = os::env("PS2_CARD_TEXTURES") != "0";
    static std::vector<float> reaches;  // of every set-up, once one of them is asked for
    reaches.clear();
    const auto reach_of = [&](std::size_t setup) {
        if (reaches.empty()) {
            reaches.assign(setups, 0.0f);
            for (std::uint32_t i = 0; i < prims; ++i) {
                const std::uint32_t *rec = b.prims.data() + i * kPrimWords, *s = b.setups.data() + rec[0] * kSetupWords;
                if (ways[i] == kExact || !(s[0] & 2u)) continue;
                float f[9];
                std::memcpy(f, rec + 15, sizeof f);
                float &most = reaches[rec[0]];
                for (int c = 0; c < 9; c += 3) {
                    const float v = s[0] & 16u ? f[c + 1] / 16.0f : f[c + 2] > 0.0f ? f[c + 1] / f[c + 2] * static_cast<float>(1u << (s[15] >> 8)) : 1e9f;
                    most = v < 1e9f ? std::max(most, v) : 1e9f;  // (also what is no number)
                }
            }
        }
        return static_cast<std::uint32_t>(std::min(reaches[setup], 1e6f)) + 2u;  // a smooth one reads the row after it
    };
    for (std::size_t i = 0; i < setups; ++i)
        textures[i] = !own || !g_dec_on || uses[i] == kExact ? kCardNo : card_texture(b.setups.data() + i * kSetupWords, setup_offset + static_cast<std::uint32_t>(i * kSetupWords),
                                                                     mip ? b.mips.data() + i * kMipWords : nullptr, mip_offset + static_cast<std::uint32_t>(i * kMipWords), g_filter && uses[i] == kTriangle, needs[i] != 0, [&] { return reach_of(i); });
    const std::uint32_t textures_offset = arena_append(textures.data(), textures.size() * 4);
    const auto key_of_shape = [&](std::uint32_t i) {
        const std::uint32_t setup = static_cast<std::uint32_t>(briefs[i] >> 32), key = keys[setup];
        return ways[i] == kExact || textures[setup] == kCardNo ? key : (key & ~static_cast<std::uint32_t>(kCardMip)) | kCardQuick;
    };
    // Which corners the card goes through: three for a triangle, six for a rectangle. (Until 1.12 it was six for every shape, the second half of a triangle without area, and all of a run went
    // through a second time when one shape of it could fail the alpha test. A tester counted two to four times the corners that PCSX2 has.) Runs of triangles use a list that is always there
    // (card_threes); only rectangles the slow way, and what comes a second time, are written down.
    //
    // The runs: in each first all of it that passes the alpha test, then what fails. Another set-up joins while nothing before it can fail: else what fails there would be drawn after what passes here.
    static std::vector<std::uint32_t> order, again;
    order.clear(), again.clear();
    const bool marks = g_enhancing && b.zwrite;
    CardJob job;
    if (cull) card_threes(prims);
    std::uint32_t *const records = b.prims.data();
    const std::uint32_t *const words = b.setups.data();
    const auto exact = [&](std::uint32_t i, std::uint32_t key) { return !cull || (!(key & kCardQuick) && ways[i] != kTriangle); };  // six corners: vs_card draws sprites and the halves of upright rectangles as a box
    std::uint64_t twice = 0, twice_before = 0;
    for (std::uint32_t i = 0; i < prims;) {
        const std::uint32_t from = i, tall = static_cast<std::uint32_t>(again.size()), wide = static_cast<std::uint32_t>(order.size());
        std::uint32_t program = kCardNo, later = kCardNo, last = 0;
        bool sixes = false;
        while (i < prims) {
            const std::uint32_t setup = static_cast<std::uint32_t>(briefs[i] >> 32), key = key_of_shape(i);
            const std::uint8_t way = ways[i];
            std::uint32_t pass[2];
            const std::uint32_t then = card_passes(key, pass) > 1 ? pass[1] : kCardNo;
            if (program == kCardNo) program = pass[0];
            else if (pass[0] != program || (later != kCardNo && setup != last)) break;
            last = setup;
            const bool six = exact(i, key), soft = (keys[setup] & kCardSoft) != 0;
            sixes = sixes || six;
            // (tests: something may fail. Whether it does is asked only when somebody wants to know: for the second time, or for the marks)
            CardSieve sieve;
            if (!cull) sieve.how = soft ? CardSieve::kEverything : CardSieve::kNothing;
            else if (!tests[setup]) sieve.how = CardSieve::kNothing;
            else if ((soft || marks) && way != kExact) {
                if (solid[setup] < 256) sieve.how = CardSieve::kThin, sieve.thin = solid[setup];
#if defined(__SSE4_1__)
                if (needs[setup] && textures[setup] != kCardNo && way == kTriangle) sieve.holes(words + setup * kSetupWords, textures[setup], needs[setup]);
#endif
            }
            const auto shapes = [&](bool looked, auto &&fails) {
                for (; i < prims; ++i) {
                    if (static_cast<std::uint32_t>(briefs[i] >> 32) != setup || ways[i] != way) return;
                    if (!fails(i)) {
                        if (looked && !six) records[i * kPrimWords + 27] |= 8u;  // (vs_quick; without a test it knows by itself)
                        continue;
                    }
                    if (then == kCardNo) continue;
                    later = then, ++twice;
                    for (std::uint32_t c = 0; c < (six ? 6u : 3u); ++c) again.push_back(i * 6 + c);
                }
            };
            const std::uint32_t begin = i;
            const auto thin = [&](std::uint32_t k) { return ((briefs[k] >> 8) & 0xFFu) < sieve.thin; };
            switch (sieve.how) {
            case CardSieve::kNothing: shapes(false, [](std::uint32_t) { return false; }); break;
            case CardSieve::kEverything: shapes(false, [](std::uint32_t) { return true; }); break;
            case CardSieve::kThin: shapes(true, thin); break;
            case CardSieve::kHoles:
#if defined(__SSE4_1__)
                if (static const bool check = !os::env("PS2_CARD_SIEVE_CHECK").empty(); check) [[unlikely]] {
                    static std::uint64_t all = 0, both = 0, bold = 0;  // `bold`: solid for the quick way alone
                    for (std::uint32_t k = i; k < prims && records[k * kPrimWords] == setup && ways[k] == way; ++k) {
                        const std::uint32_t *rec = records + k * kPrimWords;
                        const bool slow = card_solid(rec, words + setup * kSetupWords, textures[setup], needs[setup], g_filter != 0), quick_ = g_filter ? sieve.solid<true>(rec) : sieve.solid<false>(rec);
                        ++all, both += slow == quick_, bold += quick_ && !slow;
                    }
                    if (static std::uint64_t told = 0; all > told + 200000) told = all, std::fprintf(stderr, "[sieve] %llu triangles, %llu the same, %llu solid for the quick way alone\n", static_cast<unsigned long long>(all), static_cast<unsigned long long>(both), static_cast<unsigned long long>(bold));
                }
                {
                    // A small one, a soldier far away, is sooner drawn twice than looked at (g_card_tiny)
                    const auto may = [&](std::uint32_t k, auto &&solid_) {
                        const std::uint32_t is = static_cast<std::uint32_t>(briefs[k]);
                        if (is & kBriefBeside) return false;  // it is there for its shadow only
                        if ((is & (kBriefTiny | 0x8000u)) != 0x8000u) return true;
                        const std::uint32_t *rec = records + k * kPrimWords;
                        _mm_prefetch(reinterpret_cast<const char *>(rec + 6 * kPrimWords + 4), _MM_HINT_T0), _mm_prefetch(reinterpret_cast<const char *>(rec + 6 * kPrimWords + 20), _MM_HINT_T0);  // (one that lies behind the last is no harm)
                        return !solid_(rec);
                    };
                    if (g_filter) shapes(true, [&](std::uint32_t k) { return may(k, [&](const std::uint32_t *rec) { return sieve.solid<true>(rec); }); });
                    else shapes(true, [&](std::uint32_t k) { return may(k, [&](const std::uint32_t *rec) { return sieve.solid<false>(rec); }); });
                }
#endif
                break;
            }
            if (soft) twice_before += i - begin;
        }
        CardRun run{from, i - from, program, from * 3, (i - from) * 3, true};
        if (sixes) {
            for (std::uint32_t k = from; k < i; ++k)
                for (std::uint32_t c = 0; c < (exact(k, program) ? 6u : 3u); ++c) order.push_back(k * 6 + c);
            run.index = wide, run.corners = static_cast<std::uint32_t>(order.size()) - wide, run.threes = false;
        }
        job.runs.push_back(run);
        if (again.size() != tall) job.runs.push_back({from, i - from, later, tall | 0x80000000u, static_cast<std::uint32_t>(again.size()) - tall, false});
        g_corner_tell[1] += run.corners + again.size() - tall;
        if (g_card_tell && i < prims) {  // why it ends here
            std::uint32_t pass[2];
            const std::uint32_t next = key_of_shape(i), key = key_of_shape(from);
            card_passes(next, pass);
            ++g_card_tell[pass[0] == program ? 3 : ((next ^ key) & ~static_cast<std::uint32_t>(kCardQuick | kCardMip | kCardSoft | kCardFail)) ? 2 : ways[i] == kExact || ways[from] == kExact ? 0 : 1];
        }
    }
    if (const std::size_t first = order.size(); first + again.size()) {
        order.insert(order.end(), again.begin(), again.end());
        const std::uint32_t at = arena_append(order.data(), order.size() * 4);
        for (CardRun &r : job.runs)
            if (!r.threes) r.index = at + (r.index & 0x80000000u ? static_cast<std::uint32_t>(first) + (r.index & 0x7FFFFFFFu) : r.index);
    }
    g_corner_tell[2] += (static_cast<std::uint64_t>(prims) + twice_before) * 6, g_corner_tell[5] += twice, g_corner_tell[6] += twice_before;
    if (g_enhancing && b.zwrite)
        for (const CardRun &r : job.runs)
            if ((r.key & kCardZWrite) && (r.key & (kCardKeepAlpha | kCardKeepColor)) != (kCardKeepAlpha | kCardKeepColor)) g_corner_tell[9] += r.corners;
    g_corner_tell[0] += prims;
    static const bool tell_corners = !os::env("PS2_CARD_CORNERS").empty();
    if (tell_corners) corner_tell();
    card_holes_list();
    if (g_card_tell) card_tell(job.runs.size(), prims);
    job.width = b.fbw * 64 * g_scale, job.height = (b.maxy < 512 ? 512u : 2048u) * g_scale;
    job.x = static_cast<std::uint32_t>(b.minx) * g_scale, job.y = static_cast<std::uint32_t>(b.miny) * g_scale;
    job.w = static_cast<std::uint32_t>(b.maxx - b.minx + 1) * g_scale, job.h = static_cast<std::uint32_t>(b.maxy - b.miny + 1) * g_scale;
    job.param = push_params({0, static_cast<std::uint32_t>(b.prims.begin), setup_offset, 0, 0, 0, 0, 0, 0, mip_offset, b.zwrite ? 1u : 0u, 0, job.x, job.y, job.w, job.h});
    g_param_records[job.param][34] = steady_table(b.setups.data(), b.setups.size() / kSetupWords);
    g_param_records[job.param][28] = job.width, g_param_records[job.param][29] = job.height;
    if (g_enhancing) g_param_records[job.param][16] = static_cast<std::uint32_t>(g_serial) & 0xFFu;
    job.marks = g_enhancing && b.zwrite;
    if (g_enhancing && g_scene.stage == Scene::kLit && g_scene.veil && b.setups[1] == g_scene.frame) {
        job.veil = true;
        for (int i = 0; i < 3; ++i) g_param_records[job.param][30 + static_cast<std::size_t>(i)] = std::bit_cast<std::uint32_t>(g_scene.lens[i]);
        for (const CardRun &r : job.runs) card_has(kCardVeil | (r.key & kCardVeilKey));
    } else if (g_enhancing && g_scene.stage == Scene::kDone && g_scene.job.settings.distances && b.setups[1] == g_scene.frame) {
        bool any = false;
        for (std::uint32_t i = 0; i < prims && !any; ++i) any = b.prims.data()[i * kPrimWords + 24] >= kCardDisplays;
        if (any) {
            job.hud = g_kept_next, job.hud_first = !g_hud_there, g_hud_there = true;
            g_param_records[job.param][31] = g_param_records[job.param][32] = std::bit_cast<std::uint32_t>(1.0f), g_param_records[job.param][33] = kCardDisplays;
            for (const CardRun &r : job.runs) card_has(kCardVeil | (r.key & kCardVeilKey));
        }
    }
    g_param_records[job.param][20] = g_filter, g_param_records[job.param][21] = g_fine && b.zpsm == 0x3Au;
    g_param_records[job.param][26] = textures_offset, g_param_records[job.param][27] = b.setups[23];
    g_shape_params.push_back(job.param);
    note_raster(prims, 0, 0, 0);
    static const std::size_t over = static_cast<std::size_t>(std::atoll(os::env("PS2_CARD_LIST_OVER").c_str()));
    if (static const std::uint64_t at = static_cast<std::uint64_t>(std::atoll(os::env("PS2_CARD_LIST").c_str())); (at && frame_count() == at) || (over && job.runs.size() > over)) {  // one line for each kind of run of a batch, in one picture or (PS2_CARD_LIST_OVER) whenever there are more runs than so many
        std::fprintf(stderr, "[card] batch of %u shapes, %zu set-ups, %zu runs, box %u x %u\n", prims, setups, job.runs.size(), job.w, job.h);
        std::map<std::string, std::array<std::uint64_t, 3>> kinds;
        for (const CardRun &r : job.runs) {
            const std::uint32_t *rec = b.prims.data() + r.first * kPrimWords, *s = b.setups.data() + rec[0] * kSetupWords;
            char text[240];
            std::snprintf(text, sizeof text, "%s, key %02X alpha test %u ref %u fail %u%s, blend %u%u%u%u%s fix %u, texture %u, lowest alpha %u function %u tcc %u corners %u", (rec[1] & kKindMask) == 1u ? "sprite" : ways[r.first] == kExact ? "exact" : textures[rec[0]] == kCardNo ? "no texture" : "quick", r.key, s[7] & 7, s[8], (s[7] >> 4) & 3, s[0] & 64 ? "" : " (off)", (s[7] >> 12) & 3, (s[7] >> 14) & 3, (s[7] >> 16) & 3,
                          (s[7] >> 18) & 3, s[0] & 8 ? "" : " (off)", s[9], s[14], palette_alpha(s), (s[7] >> 20) & 3, s[0] & 8192 ? 1 : 0, rec[12] >> 24);
            auto &k = kinds[text];
            ++k[0], k[1] += r.count;
            for (std::uint32_t i = r.first; i < r.first + r.count; ++i) {
                const std::uint32_t *q = b.prims.data() + i * kPrimWords;
                const int wide = static_cast<int>(q[3] & 0xFFFFu) - static_cast<int>(q[2] & 0xFFFFu) + 1, high = static_cast<int>(q[3] >> 16) - static_cast<int>(q[2] >> 16) + 1;  // (none: it lies between two pixels)
                if (wide > 0 && high > 0) k[2] += static_cast<std::uint64_t>(wide) * static_cast<std::uint64_t>(high);
            }
        }
        for (const auto &[text, k] : kinds) std::fprintf(stderr, "[card]   %5llu runs %6llu shapes, boxes %.1f pictures: %s\n", static_cast<unsigned long long>(k[0]), static_cast<unsigned long long>(k[1]), static_cast<double>(k[2]) / (640.0 * 448.0), text.c_str());
    }
    ++g_card_batches, g_card_shapes += prims;
    g_commands.push_back({kCard, static_cast<std::uint32_t>(g_card_jobs.size()), 0, job.param});
    job.fbp = b.fbp, job.fbw = b.fbw, job.fpsm = b.fpsm, job.zbp = b.zbp, job.zpsm = b.zpsm, job.zwrite = b.zwrite, job.depth = b.zte;
    g_card_jobs.push_back(std::move(job));
    mark_rendered(fb);
    if (b.zwrite) mark_rendered(z);
    if (g_dec_on) {
        stamp_pages(fb, true);
        if (b.zwrite) stamp_pages(z, true);
    }
    b.prims.commit();
    reset_batch();
    // One command list has room for so many passes only (wgpu: "Not enough memory left"); a film with hundreds of pieces that read what was drawn came past it
    static const std::size_t most = os::env("PS2_CARD_MOST").empty() ? 96 : static_cast<std::size_t>(std::atoi(os::env("PS2_CARD_MOST").c_str()));
    static std::size_t largest = 0;
    if (stat && g_card_jobs.size() > largest) largest = g_card_jobs.size(), std::fprintf(stderr, "[card] %zu batches in one submit, frame %llu\n", largest, static_cast<unsigned long long>(frame_count()));
    if (g_card_jobs.size() >= most && !scene_open()) submit();
    return true;
}

// Which batches of a submit find the picture still on the card, from the batch before: nothing in between touched its place in memory. Only what is new to it has to be brought there, and it goes
// back once, after the last one.
void card_plan(bool together) {
    if (static const std::uint64_t from = static_cast<std::uint64_t>(std::atoll(os::env("PS2_CARD_SUBMITS").c_str())); from && frame_count() >= from) {  // what a submit holds
        std::map<int, int> kinds;
        for (const Command &c : g_commands) ++kinds[c.pipeline];
        std::fprintf(stderr, "[card] submit in frame %llu: %zu commands (", static_cast<unsigned long long>(frame_count()), g_commands.size());
        for (const auto &[k, n] : kinds) std::fprintf(stderr, "%d: %d, ", k, n);
        std::fprintf(stderr, ") arena %zu shapes %zu words, targets", g_arena.size(), g_shapes.begin);
        for (const CardJob &j : g_card_jobs) std::fprintf(stderr, " %ux%u at %u,%u %ux%u %zu runs;", j.width, j.height, j.x, j.y, j.w, j.h, j.runs.size());
        std::fprintf(stderr, "\n"), std::fflush(stderr);
    }
    if (g_card_jobs.empty()) return;
    const auto same = [](const CardJob &a, const CardJob &b) { return a.fbp == b.fbp && a.fbw == b.fbw && a.fpsm == b.fpsm && (!a.depth || !b.depth || (a.zbp == b.zbp && a.zpsm == b.zpsm)); };
    std::vector<std::uint32_t> group;
    std::uint32_t lead = 0;  // the one whose depth buffer counts
    std::uint32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool zwrite = false;
    const auto box = [&](const CardJob &j) { x0 = std::min(x0, j.x), y0 = std::min(y0, j.y), x1 = std::max(x1, j.x + j.w), y1 = std::max(y1, j.y + j.h); };
    const auto finish = [&] {
        if (group.empty()) return;
        std::uint32_t height = 0;
        for (const std::uint32_t i : group) height = std::max(height, g_card_jobs[i].height);
        for (const std::uint32_t i : group) {
            CardJob &j = g_card_jobs[i];
            j.load = i == group.front(), j.store = i == group.back(), j.height = height;
            j.lx = x0, j.ly = y0, j.lw = x1 - x0, j.lh = y1 - y0;
            if (j.load) j.frame = g_card_jobs[lead].param;
            if (j.store) j.back = g_card_jobs[lead].param;
            g_param_records[j.param][29] = height;
        }
        std::uint32_t first = kCardNo, end = kCardNo;
        for (const std::uint32_t i : group) {
            CardJob &j = g_card_jobs[i];
            j.first_marks = j.last_marks = false;
            if (j.marks) first = first == kCardNo ? i : first, end = i;
        }
        if (first != kCardNo) g_card_jobs[first].first_marks = true, g_card_jobs[end].last_marks = true, g_card_jobs[end].back = g_card_jobs[lead].param;
        auto &last = g_param_records[g_card_jobs[lead].param];
        last[10] = zwrite, last[12] = x0, last[13] = y0, last[14] = x1 - x0, last[15] = y1 - y0;
        group.clear();
    };
    for (std::size_t at = 0; at < g_commands.size(); ++at) {
        const Command &c = g_commands[at];
        if (c.pipeline == kCard) {
            const CardJob &j = g_card_jobs[c.x];
            if (!group.empty() && (!together || !same(g_card_jobs[lead], j))) finish();
            if (group.empty()) x0 = j.x, y0 = j.y, x1 = j.x + j.w, y1 = j.y + j.h, zwrite = false, lead = c.x;
            else if (j.depth && !g_card_jobs[lead].depth) lead = c.x;
            box(j), zwrite = zwrite || j.zwrite;
            group.push_back(c.x);
            continue;
        }
        if (group.empty() || c.pipeline == kUnpack || c.pipeline == kDecode) continue;  // (a texture of the card's own is never made from a picture)
        if (c.pipeline == kUpload || c.pipeline == kLoadClut) {  // harmless when it lies beside the picture and its depth, as far as any batch still to come draws on them
            const CardJob &j = g_card_jobs[lead];
            std::uint32_t right = x1, low = y1;
            for (std::size_t k = at + 1; k < g_commands.size(); ++k)
                if (g_commands[k].pipeline == kCard && same(j, g_card_jobs[g_commands[k].x])) right = std::max(right, g_card_jobs[g_commands[k].x].x + g_card_jobs[g_commands[k].x].w), low = std::max(low, g_card_jobs[g_commands[k].x].y + g_card_jobs[g_commands[k].x].h);
            const Range place{static_cast<std::uint64_t>(c.lo) << 13, static_cast<std::uint64_t>(c.hi) << 13};
            const Range picture = pages(j.fbp, j.fbw, j.fpsm, 0, 0, static_cast<int>((right - 1) / g_scale), static_cast<int>((low - 1) / g_scale));
            const Range depth = pages(j.zbp, j.fbw, j.zpsm, 0, 0, static_cast<int>((right - 1) / g_scale), static_cast<int>((low - 1) / g_scale));
            if (!place.overlaps(picture.lo, picture.hi) && !place.overlaps(depth.lo, depth.hi) && picture.hi <= kMemorySize && depth.hi <= kMemorySize) continue;
        }
        finish();
    }
    finish();
}

void card_targets(std::uint32_t width, std::uint32_t height) {
    if (g_card_color && width <= g_card_width && height <= g_card_height && !share::mistaken(g_card_width, g_card_height)) return;
    if (g_card_color) {
        wgpuTextureViewRelease(g_card_color_view), wgpuTextureViewRelease(g_card_depth_view), wgpuTextureRelease(g_card_color), wgpuTextureRelease(g_card_depth);
        wgpuBindGroupRelease(g_card_store_group);
    }
    g_card_width = std::max(g_card_width, width), g_card_height = std::max(g_card_height, height);
    while (share::mistaken(g_card_width, g_card_height)) g_card_height += g_card_height / 4;
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
    td.size = {g_card_width, g_card_height, 1};
    td.format = WGPUTextureFormat_RGBA8Unorm;
    g_card_color = wgpuDeviceCreateTexture(g_device, &td), g_card_color_view = wgpuTextureCreateView(g_card_color, nullptr);
    td.format = WGPUTextureFormat_Depth32Float;
    g_card_depth = wgpuDeviceCreateTexture(g_device, &td), g_card_depth_view = wgpuTextureCreateView(g_card_depth, nullptr);
    WGPUBindGroupEntry e[2] = {WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT};
    e[0].binding = 0, e[0].textureView = g_card_color_view, e[1].binding = 1, e[1].textureView = g_card_depth_view;
    WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    d.layout = g_card_store_layout, d.entryCount = 2, d.entries = e;
    g_card_store_group = wgpuDeviceCreateBindGroup(g_device, &d);
}

bool CardCover::renew() {
    if (texture && width == g_card_width && height == g_card_height) return false;
    if (texture) wgpuTextureViewRelease(view), wgpuTextureRelease(texture);
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
    td.size = {width = g_card_width, height = g_card_height, 1};
    td.format = WGPUTextureFormat_RGBA8Unorm;
    texture = wgpuDeviceCreateTexture(g_device, &td), view = wgpuTextureCreateView(texture, nullptr);
    return true;
}

void card_encode(WGPUCommandEncoder enc, const CardJob &job, int stamp = -1) {
    card_targets(job.width, job.height);
    if (g_card_group_stale) {
        if (g_card_group) wgpuBindGroupRelease(g_card_group);
        WGPUBindGroupEntry e[8] = {};
        const WGPUBuffer buffers[8] = {g_vram, g_tables, g_params, g_data, g_clut, g_scratch, g_cache, g_decoded};
        for (std::uint32_t i = 0; i < 8; ++i) e[i] = WGPU_BIND_GROUP_ENTRY_INIT, e[i].binding = i, e[i].buffer = buffers[i], e[i].size = i == 2 ? kParamStride : WGPU_WHOLE_SIZE;
        WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        d.layout = g_card_layout, d.entryCount = 8, d.entries = e;
        g_card_group = wgpuDeviceCreateBindGroup(g_device, &d);
        g_card_group_stale = false;
    }
    WGPURenderPassColorAttachment color = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    color.view = g_card_color_view, color.loadOp = job.load ? WGPULoadOp_Clear : WGPULoadOp_Load, color.storeOp = WGPUStoreOp_Store;
    WGPURenderPassDepthStencilAttachment depth = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
    depth.view = g_card_depth_view, depth.depthLoadOp = job.load ? WGPULoadOp_Clear : WGPULoadOp_Load, depth.depthStoreOp = WGPUStoreOp_Store, depth.depthClearValue = 0.0f;
    WGPUPassTimestampWrites begin = WGPU_PASS_TIMESTAMP_WRITES_INIT, end = WGPU_PASS_TIMESTAMP_WRITES_INIT;
    begin.querySet = end.querySet = g_profile_queries;
    begin.beginningOfPassWriteIndex = static_cast<std::uint32_t>(stamp), begin.endOfPassWriteIndex = WGPU_QUERY_SET_INDEX_UNDEFINED;
    end.beginningOfPassWriteIndex = WGPU_QUERY_SET_INDEX_UNDEFINED, end.endOfPassWriteIndex = static_cast<std::uint32_t>(stamp + 1);
    WGPURenderPassDescriptor rd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rd.colorAttachmentCount = 1, rd.colorAttachments = &color, rd.depthStencilAttachment = &depth;
    if (stamp >= 0 && !job.store) begin.endOfPassWriteIndex = static_cast<std::uint32_t>(stamp + 1);
    if (stamp >= 0) rd.timestampWrites = &begin;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(enc, &rd);
    wgpuRenderPassEncoderSetViewport(pass, 0.0f, 0.0f, static_cast<float>(job.width), static_cast<float>(job.height), 0.0f, 1.0f);
    if (job.load) wgpuRenderPassEncoderSetScissorRect(pass, job.lx, job.ly, job.lw, job.lh);
    const std::uint32_t offset = job.param * kParamStride;
    wgpuRenderPassEncoderSetBindGroup(pass, 0, g_card_group, 1, &offset);
    wgpuRenderPassEncoderSetBindGroup(pass, 1, g_card_textures_group[std::min(4, std::bit_width(std::max(1u, g_param_records[job.param][20])) - 1)], 0, nullptr);
    if (job.load) {
        const std::uint32_t from = job.frame * kParamStride;
        wgpuRenderPassEncoderSetPipeline(pass, g_card_load);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, g_card_group, 1, &from);
        wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, g_card_group, 1, &offset);
    }
    wgpuRenderPassEncoderSetScissorRect(pass, job.x, job.y, job.w, job.h);
    int list = -1;  // the list of corners set by now
    const auto corners_of = [&](bool threes) {
        if (list != static_cast<int>(threes)) wgpuRenderPassEncoderSetIndexBuffer(pass, threes ? g_card_threes : g_data, WGPUIndexFormat_Uint32, 0, WGPU_WHOLE_SIZE), list = threes;
    };
    std::uint32_t key = kCardNo;
    for (const CardRun &r : job.runs) {
        if (r.key != key) wgpuRenderPassEncoderSetPipeline(pass, g_card_pipelines[key = r.key].load(std::memory_order_relaxed));
        corners_of(r.threes);
        wgpuRenderPassEncoderDrawIndexed(pass, r.corners, 1, r.index, 0, 0);
    }
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
    if (job.marks) {
        if (!g_card_marks || g_card_marks_width < g_card_width || g_card_marks_height < g_card_height || g_card_marks_of != enhance::marks()) {
            if (g_card_marks) wgpuTextureViewRelease(g_card_marks_view), wgpuTextureRelease(g_card_marks), wgpuBindGroupRelease(g_card_marks_group);
            WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
            td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
            td.size = {g_card_marks_width = g_card_width, g_card_marks_height = g_card_height, 1};
            td.format = WGPUTextureFormat_R32Uint;
            g_card_marks = wgpuDeviceCreateTexture(g_device, &td), g_card_marks_view = wgpuTextureCreateView(g_card_marks, nullptr);
            WGPUBindGroupEntry e[2] = {WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT};
            e[0].binding = 2, e[0].textureView = g_card_marks_view, e[1].binding = 3, e[1].buffer = g_card_marks_of = enhance::marks(), e[1].size = WGPU_WHOLE_SIZE;
            WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
            d.layout = g_card_marks_layout, d.entryCount = 2, d.entries = e;
            g_card_marks_group = wgpuDeviceCreateBindGroup(g_device, &d);
        }
        color.view = g_card_marks_view, color.loadOp = job.first_marks ? WGPULoadOp_Clear : WGPULoadOp_Load;
        color.clearValue = {1.0, 0, 0, 0};  // "nothing drawn": no shape has this number. (The largest number there is does not survive: Direct3D takes it as a float)
        depth.depthLoadOp = WGPULoadOp_Load;
        rd.timestampWrites = nullptr;
        pass = wgpuCommandEncoderBeginRenderPass(enc, &rd);
        wgpuRenderPassEncoderSetViewport(pass, 0.0f, 0.0f, static_cast<float>(job.width), static_cast<float>(job.height), 0.0f, 1.0f);
        wgpuRenderPassEncoderSetScissorRect(pass, job.x, job.y, job.w, job.h);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, g_card_group, 1, &offset);
        wgpuRenderPassEncoderSetBindGroup(pass, 1, g_card_textures_group[0], 0, nullptr);
        list = -1;
        int current = -1;
        bool threes = false;
        std::uint32_t first = 0, count = 0;  // (what passed of one set-up and of the next is one piece here: what failed in between is left out)
        const auto draw = [&] {
            if (count) corners_of(threes), wgpuRenderPassEncoderDrawIndexed(pass, count, 1, first, 0, 0);
            count = 0;
        };
        for (const CardRun &r : job.runs) {
            if (!(r.key & kCardZWrite) || (r.key & (kCardKeepAlpha | kCardKeepColor)) == (kCardKeepAlpha | kCardKeepColor)) continue;
            const int want = r.key & kCardQuick ? 0 : r.key & kCardMip ? 2 : 1;
            if (want == current && count && r.threes == threes && r.index == first + count) {
                count += r.corners;
                continue;
            }
            draw();
            if (want != current) wgpuRenderPassEncoderSetPipeline(pass, g_card_mark[current = want]);
            first = r.index, count = r.corners, threes = r.threes;
        }
        draw();
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);
        if (job.last_marks) {
            const std::uint32_t to = job.back * kParamStride;
            WGPUComputePassEncoder keep = wgpuCommandEncoderBeginComputePass(enc, nullptr);
            wgpuComputePassEncoderSetPipeline(keep, g_card_store_marks);
            wgpuComputePassEncoderSetBindGroup(keep, 0, g_group, 1, &to);
            wgpuComputePassEncoderSetBindGroup(keep, 1, g_card_marks_group, 0, nullptr);
            wgpuComputePassEncoderDispatchWorkgroups(keep, (job.lw + 7) / 8, (job.lh + 7) / 8, 1);
            wgpuComputePassEncoderEnd(keep);
            wgpuComputePassEncoderRelease(keep);
        }
    }
    if (job.veil || job.hud >= 0) {
        CardCover &cover = job.veil ? g_card_veil : g_card_hud[job.hud];
        const bool anew = cover.renew() || (job.veil ? !g_card_veil_begun : job.hud_first);
        color.view = cover.view, color.loadOp = anew ? WGPULoadOp_Clear : WGPULoadOp_Load, color.clearValue = {0, 0, 0, 0};
        depth.depthLoadOp = WGPULoadOp_Load;
        rd.timestampWrites = nullptr;
        if (job.veil) g_card_veil_begun = true;
        pass = wgpuCommandEncoderBeginRenderPass(enc, &rd);
        wgpuRenderPassEncoderSetViewport(pass, 0.0f, 0.0f, static_cast<float>(job.width), static_cast<float>(job.height), 0.0f, 1.0f);
        wgpuRenderPassEncoderSetScissorRect(pass, job.x, job.y, job.w, job.h);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, g_card_group, 1, &offset);
        wgpuRenderPassEncoderSetBindGroup(pass, 1, g_card_textures_group[0], 0, nullptr);
        list = -1;
        std::uint32_t current = kCardNo;
        for (const CardRun &r : job.runs) {
            const std::uint32_t want = kCardVeil | (r.key & kCardVeilKey);
            const WGPURenderPipeline p = r.key & kCardKeepColor ? nullptr : g_card_pipelines[want].load(std::memory_order_acquire);
            if (!p) continue;
            if (want != current) wgpuRenderPassEncoderSetPipeline(pass, p), current = want;
            corners_of(r.threes);
            wgpuRenderPassEncoderDrawIndexed(pass, r.corners, 1, r.index, 0, 0);
        }
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);
    }
    if (!job.store) return;
    WGPUComputePassDescriptor cd = WGPU_COMPUTE_PASS_DESCRIPTOR_INIT;
    if (stamp >= 0) cd.timestampWrites = &end;
    WGPUComputePassEncoder store = wgpuCommandEncoderBeginComputePass(enc, &cd);
    wgpuComputePassEncoderSetPipeline(store, g_card_store);
    const std::uint32_t to = job.back * kParamStride;
    wgpuComputePassEncoderSetBindGroup(store, 0, g_group, 1, &to);
    wgpuComputePassEncoderSetBindGroup(store, 1, g_card_store_group, 0, nullptr);
    wgpuComputePassEncoderDispatchWorkgroups(store, (job.lw + 7) / 8, (job.lh + 7) / 8, 1);
    wgpuComputePassEncoderEnd(store);
    wgpuComputePassEncoderRelease(store);
}
