// Enhanced graphics.
//
// The draw program (gs.wgsl, the lines that begin with "//G") notes for every sample of the picture which shape record was drawn there last. When the
// land and the people of a scene are finished, and before dust, trails and displays come, the picture gets its light in a few steps (enhance.wgsl):
//
//   e_weld_*       the corners that lie in one place are found again, and the mean direction of the surfaces that meet there: smooth surfaces
//   e_surfaces     of every sample: how far away it is, which way its surface faces, how much fog lies before it, land or people
//   e_shadow_*     the scene as the sun sees it, three maps around the camera: near, middle, far. Shapes beside the picture throw shadows into it, so
//   e_map_moves    gpu.cpp keeps them; and the land's part of the maps is kept from picture to picture
//   e_occlusion_*  where little light gets in, and the light that comes back from what is near
//   e_light        all of it together
//   e_lens_*       depth of field of the land and the people
//   e_veil_*       later, behind the effects and before the displays: depth of field of dust, fire, trails, water, names and life bars
//   e_finish_*     then glow, colours, smooth edges
//
// Without anything that changes the light only the distances are worked out (e_distances).
//
// Everything is worked out in the game's own space. The numbers of the console's pixels (640 x 224) are kept; SCALE only makes the samples finer.
#include "enhance.hpp"

#include "ps2/os.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

extern const char kEnhanceShader[];

namespace ps2::enhance {

namespace {
std::mutex g_mutex;
Settings g_settings;
bool g_distances = false;
std::array<View, 64> g_views;
std::array<std::pair<std::uint64_t, SteadyFog>, 32> g_fogs;
std::uint64_t g_next_fog = 1;
std::uint64_t g_next = 1;
}
std::atomic<bool> g_working{false};

void set(const Settings &s) {
    const std::lock_guard lock(g_mutex);
    g_settings = s;
    g_settings.distances = g_distances;
}
void want_distances(bool on) {
    const std::lock_guard lock(g_mutex);
    g_settings.distances = g_distances = on;
}
Settings get() {
    const std::lock_guard lock(g_mutex);
    return g_settings;
}
bool working() { return g_working.load(std::memory_order_relaxed); }
std::uint64_t view(const View &v) {
    const std::lock_guard lock(g_mutex);
    const std::uint64_t id = g_next++;
    View &w = g_views[id % g_views.size()];
    w = v;
    w.id = id;
    return id;
}
std::uint64_t steady_fog(const SteadyFog &f) {
    const std::lock_guard lock(g_mutex);
    const std::uint64_t id = g_next_fog++;
    g_fogs[id % g_fogs.size()] = {id, f};
    return id;
}
bool steady_fog_of(std::uint64_t id, SteadyFog &f) {
    const std::lock_guard lock(g_mutex);
    const auto &[own, fog] = g_fogs[id % g_fogs.size()];
    if (!id || own != id) return false;
    f = fog;
    return true;
}
bool view_of(std::uint64_t id, View &v) {
    const std::lock_guard lock(g_mutex);
    const View &w = g_views[id % g_views.size()];
    if (!id || w.id != id) return false;
    v = w;
    return true;
}

}

namespace ps2::gs::gpu::enhance {

namespace {

struct V3 {
    double x = 0, y = 0, z = 0;
    V3 operator+(const V3 &b) const { return {x + b.x, y + b.y, z + b.z}; }
    V3 operator-(const V3 &b) const { return {x - b.x, y - b.y, z - b.z}; }
    V3 operator*(double s) const { return {x * s, y * s, z * s}; }
};
double dot(const V3 &a, const V3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(const V3 &a, const V3 &b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V3 unit(const V3 &a) {
    const double l = std::sqrt(dot(a, a));
    return l > 0 ? a * (1 / l) : a;
}

struct Uniform {  // EnhanceView in enhance.wgsl
    std::uint32_t size[4], area[4], frame[4], more[4];
    float eye[4], ray_x[4], ray_y[4], ray_0[4], to_x[4], to_y[4], to_w[4], sun[4], sun_colour[4], sky_colour[4], up[4], reach[4], texel[4], shadow[4], ambient[4], light[4], relief[4],
        glow[4], tone[4], finish[4], sun_at[4], light_more[4];
    float maps[4][16];
    float map_side[4], map_over[4], map_area[4][4], map_move[4][4];
    float field[4], field_x[4], field_y[4], lens[4], steady[4], steady_by[4];
};
static_assert(sizeof(Uniform) % 16 == 0);

constexpr int kMaps = 4, kFarMap = 3;
constexpr std::uint32_t kWelds = 1048576;  // E_WELDS
constexpr std::uint32_t kField = 512;       // E_FIELD_SIZE, the map of the grass
constexpr std::uint32_t kWeldWords = kWelds * 4 + 262144 / 32 + kField * kField * 3 + kWelds;  // behind the places: E_GRASS_BITS, E_FIELD, E_WELD_ALL
constexpr std::size_t kMostJobs = 8;      // in one submit
constexpr std::uint32_t kMostBatches = 65536;

enum Step { kWeldClear, kWeldAdd, kGrass, kFieldBlur, kSurfaces, kOcclusion, kOcclusionBlur, kAir, kAirBlur, kLighting, kRead, kGlowFirst, kGlowDown, kGlowUp, kFinishing, kDistances, kKeep, kLensFirst, kLensBlur, kLensFill, kLensMix, kVeilFirst, kVeilBlur, kVeilFill, kVeilMix, kSteps };
const char *const kEntries[kSteps] = {"e_weld_clear", "e_weld_add", "e_grass", "e_field_blur", "e_surfaces", "e_occlusion", "e_occlusion_blur", "e_air_light", "e_air_blur", "e_light",
                                      "e_finish_read", "e_glow_first", "e_glow_down", "e_glow_up", "e_finish", "e_distances", "e_keep", "e_lens_first", "e_lens_blur", "e_lens_fill", "e_lens_mix",
                                      "e_veil_first", "e_veil_blur", "e_veil_fill", "e_veil_mix"};

Card g_c;
std::atomic<int> g_state{0};  // 0 nothing yet, 1 being made, 2 there, 3 it cannot be done
std::thread *g_maker = nullptr;
WGPUComputePipeline g_steps[kSteps] = {};
WGPURenderPipeline g_shadow = nullptr, g_moving = nullptr;
WGPUBuffer g_marks = nullptr, g_weld = nullptr, g_setups = nullptr, g_uniforms[kMostJobs] = {};
WGPUSampler g_compare = nullptr, g_smooth = nullptr;
std::uint64_t g_pictures = 0;
int g_shown = -1;

struct Texture {
    WGPUTexture texture = nullptr;
    WGPUTextureView view = nullptr;
    std::uint32_t w = 0, h = 0, layers = 0;
    void need(std::uint32_t width, std::uint32_t height, WGPUTextureFormat format, WGPUTextureUsage usage, std::uint32_t count = 1) {
        if (texture && w == width && h == height && layers == count) return;
        if (view) wgpuTextureViewRelease(view);
        if (texture) wgpuTextureRelease(texture);
        WGPUTextureDescriptor d = WGPU_TEXTURE_DESCRIPTOR_INIT;
        d.usage = usage;
        d.dimension = WGPUTextureDimension_2D;
        d.size = {width, height, count};
        d.format = format;
        texture = wgpuDeviceCreateTexture(g_c.device, &d);
        w = width, h = height, layers = count;
        WGPUTextureViewDescriptor v = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
        v.format = format;
        v.dimension = count > 1 ? WGPUTextureViewDimension_2DArray : WGPUTextureViewDimension_2D;
        v.mipLevelCount = 1;
        v.arrayLayerCount = count;
        view = wgpuTextureCreateView(texture, &v);
    }
};
constexpr int kGlows = 6;
Texture g_surface, g_distance, g_blocks, g_colour, g_field, g_ambient[2], g_air[2], g_glow[kGlows], g_raised[kGlows], g_maps, g_land[2], g_lens[2], g_seen[2], g_before;
WGPUTextureView g_map_views[kMaps] = {}, g_land_views[2][kMaps] = {};

// What the land's maps hold: where they lay in the last picture. Two of them, for the halves of two players
struct Kept {
    long long x[kMaps] = {}, y[kMaps] = {}, top[kMaps] = {};  // in dots, and in steps toward the sun
    V3 sun;
    double person = 0;
    std::uint32_t size = 0;
    std::uint64_t frame = 0;
    unsigned turn = 0;
    double range = 0;
    enum Does : std::uint8_t { kRests, kGetsLand, kMoves, kUnused } does[kMaps] = {};  // in this picture
    V3 look[kMaps];                                                           // where the camera looked when the land was drawn into it last
} g_kept[2];
Kept::Does g_does[kMostJobs][kMaps] = {};  // the same for the jobs of a submit
int half_of(const Job &j) { return j.y0 > 0 ? 1 : 0; }

WGPUStringView text(const char *s) { return {s, std::strlen(s)}; }

// The prepared textures move to a larger buffer when they need one (decoded_grow in gpu.cpp), also while this part of the program is still being started
std::atomic<WGPUBuffer> g_prepared{nullptr};
WGPUBuffer prepared() {
    const WGPUBuffer now = g_prepared.load();
    return now ? now : g_c.decoded;
}

WGPUBuffer buffer(std::uint64_t bytes, WGPUBufferUsage usage) {
    WGPUBufferDescriptor d = WGPU_BUFFER_DESCRIPTOR_INIT;
    d.size = bytes;
    d.usage = usage;
    return wgpuDeviceCreateBuffer(g_c.device, &d);
}

void make() {
    const auto begun = std::chrono::steady_clock::now();
    g_refused = false;
    std::string code = g_c.shader;
    std::string own = kEnhanceShader;
    if (const std::string path = os::env("PS2_ENHANCE_SHADER"); !path.empty()) {  // tests: another enhance.wgsl without a new build
        if (std::FILE *f = os::open(path, "rb")) {
            own.clear();
            char part[65536];
            for (std::size_t n; (n = std::fread(part, 1, sizeof part, f)) > 0;) own.append(part, n);
            std::fclose(f);
            std::fprintf(stderr, "[enhance] shader from %s\n", path.c_str());
        }
    }
    code += own;
    WGPUShaderSourceWGSL source = WGPU_SHADER_SOURCE_WGSL_INIT;
    source.code = {code.data(), code.size()};
    WGPUShaderModuleDescriptor md = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    md.nextInChain = &source.chain;
    WGPUShaderModule module = wgpuDeviceCreateShaderModule(g_c.device, &md);
    if (!module) return g_state.store(3);
    WGPUConstantEntry constants[2] = {WGPU_CONSTANT_ENTRY_INIT, WGPU_CONSTANT_ENTRY_INIT};
    constants[0].key = text("SCALE"), constants[0].value = static_cast<double>(g_c.scale);
    constants[1].key = text("EXPLICIT_FMA"), constants[1].value = g_c.fma ? 1.0 : 0.0;
    bool good = true;
    for (int i = 0; i < kSteps; ++i) {
        WGPUComputePipelineDescriptor cd = WGPU_COMPUTE_PIPELINE_DESCRIPTOR_INIT;
        cd.compute.module = module;
        cd.compute.entryPoint = text(kEntries[i]);
        cd.compute.constantCount = 2;
        cd.compute.constants = constants;
        g_steps[i] = wgpuDeviceCreateComputePipeline(g_c.device, &cd);
        good = good && g_steps[i];
    }
    {
        WGPURenderPipelineDescriptor rd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
        rd.vertex.module = module;
        rd.vertex.entryPoint = text("e_shadow_corner");
        rd.vertex.constantCount = 2;
        rd.vertex.constants = constants;
        WGPUFragmentState fs = WGPU_FRAGMENT_STATE_INIT;
        fs.module = module;
        fs.entryPoint = text("e_shadow_holes");
        fs.constantCount = 2;
        fs.constants = constants;
        rd.fragment = &fs;
        WGPUDepthStencilState ds = WGPU_DEPTH_STENCIL_STATE_INIT;
        ds.format = WGPUTextureFormat_Depth32Float;
        ds.depthWriteEnabled = WGPUOptionalBool_True;
        ds.depthCompare = WGPUCompareFunction_Less;
        ds.depthBias = 2;
        ds.depthBiasSlopeScale = 2.0f;
        rd.depthStencil = &ds;
        rd.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        rd.primitive.cullMode = WGPUCullMode_None;
        g_shadow = wgpuDeviceCreateRenderPipeline(g_c.device, &rd);
        rd.vertex.entryPoint = text("e_map_corner");
        fs.entryPoint = text("e_map_moves");
        ds.depthCompare = WGPUCompareFunction_Always;
        ds.depthBias = 0;
        ds.depthBiasSlopeScale = 0.0f;
        g_moving = wgpuDeviceCreateRenderPipeline(g_c.device, &rd);
        good = good && g_shadow && g_moving;
    }
    wgpuShaderModuleRelease(module);
    WGPUSamplerDescriptor sd = WGPU_SAMPLER_DESCRIPTOR_INIT;
    sd.magFilter = sd.minFilter = WGPUFilterMode_Linear;
    sd.addressModeU = sd.addressModeV = WGPUAddressMode_ClampToEdge;
    g_smooth = wgpuDeviceCreateSampler(g_c.device, &sd);
    sd.compare = WGPUCompareFunction_LessEqual;
    g_compare = wgpuDeviceCreateSampler(g_c.device, &sd);
    good = good && !g_refused;
    std::fprintf(stderr, "[enhance] %s in %.0f ms\n", good ? "ready" : "FAILED", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count());
    g_state.store(good ? 2 : 3);
}

// The camera, taken apart: every point of the picture at a distance is eye + distance * (x * ray_x + y * ray_y + ray_0), x and y in the records' pixels
struct Eye {
    V3 at, ray_x, ray_y, ray_0;
    double far_z = 0, near_z = 0;
    bool fine = false;
};

Eye take_apart(const Job &j) {
    Eye e;
    const auto &m = j.view.to;
    // [x y z] * A = (X * d - m30, Y * d - m31, d - m33), the columns of A are those of the picture's x and y and of the distance
    const V3 cx{m[0][0], m[1][0], m[2][0]}, cy{m[0][1], m[1][1], m[2][1]}, cw{m[0][3], m[1][3], m[2][3]}, cz{m[0][2], m[1][2], m[2][2]};
    const double det = dot(cx, cross(cy, cw));
    if (!std::isfinite(det) || std::fabs(det) < 1e-9) return e;
    // the point p with p.cx = a, p.cy = b, p.cw = c is a * rx + b * ry + c * rw
    const V3 rx = cross(cy, cw) * (1 / det), ry = cross(cw, cx) * (1 / det), rw = cross(cx, cy) * (1 / det);
    e.at = rx * -m[3][0] + ry * -m[3][1] + rw * -m[3][3];
    e.ray_x = rx, e.ray_y = ry;
    e.ray_0 = rx * j.offset_x + ry * j.offset_y + rw;
    const double w2 = dot(cw, cw);
    e.far_z = dot(cz, cw) / w2;
    e.near_z = dot(e.at, cz) + m[3][2];
    e.fine = std::isfinite(e.at.x + e.at.y + e.at.z + e.far_z + e.near_z) && e.near_z > 0;
    return e;
}

void put(float (&to)[4], const V3 &v, double w = 0) { to[0] = static_cast<float>(v.x), to[1] = static_cast<float>(v.y), to[2] = static_cast<float>(v.z), to[3] = static_cast<float>(w); }
void put(float (&to)[4], double a, double b, double c, double d) { to[0] = static_cast<float>(a), to[1] = static_cast<float>(b), to[2] = static_cast<float>(c), to[3] = static_cast<float>(d); }

constexpr double kLens[4][3] = {{1, 0, 0}, {20, 0.0026, 20}, {15, 0.0039, 32}, {11, 0.0054, 48}};  // depth of field: from how many persons away on; the spot; places looked at

std::uint32_t map_size(int shadows) { return shadows >= 3 ? 3072u : shadows == 2 ? 2048u : 1536u; }

void fill(Uniform &u, const Job &j, std::uint32_t serial) {
    std::memset(&u, 0, sizeof u);
    const std::uint32_t scale = g_c.scale;
    const auto &s = j.settings;
    u.size[0] = static_cast<std::uint32_t>(j.x1 + 1) * scale, u.size[1] = static_cast<std::uint32_t>(j.y1 + 1) * scale, u.size[2] = j.first, u.size[3] = j.shapes;
    u.area[0] = static_cast<std::uint32_t>(j.x0) * scale, u.area[1] = static_cast<std::uint32_t>(j.y0) * scale, u.area[2] = u.size[0], u.area[3] = u.size[1];
    for (int i = 0; i < 4; ++i) u.frame[i] = j.frame[i];
    for (int i = 0; i < 3; ++i) u.steady[i] = j.view.fog_from[i];
    u.steady[3] = j.view.fog_add, u.steady_by[0] = j.view.fog_by, u.steady_by[1] = j.view.fog_more, u.steady_by[2] = u.steady_by[3] = 0;
    u.more[0] = j.frame[4], u.more[1] = serial & 0xFFu, u.more[2] = static_cast<std::uint32_t>(std::max(g_shown, 0)), u.more[3] = static_cast<std::uint32_t>(g_pictures);
    const Eye e = take_apart(j);
    const auto &m = j.view.to;
    put(u.eye, e.at, e.far_z), put(u.ray_x, e.ray_x, e.near_z), put(u.ray_y, e.ray_y), put(u.ray_0, e.ray_0);
    put(u.to_x, m[0][0] - j.offset_x * m[0][3], m[1][0] - j.offset_x * m[1][3], m[2][0] - j.offset_x * m[2][3], m[3][0] - j.offset_x * m[3][3]);
    put(u.to_y, m[0][1] - j.offset_y * m[0][3], m[1][1] - j.offset_y * m[1][3], m[2][1] - j.offset_y * m[2][3], m[3][1] - j.offset_y * m[3][3]);
    put(u.to_w, m[0][3], m[1][3], m[2][3], m[3][3]);
    const double person = j.view.size;
    const V3 sun = unit({j.view.sun[0], j.view.sun[1], j.view.sun[2]});
    put(u.sun, sun, person);
    put(u.sun_colour, j.view.sun_colour[0], j.view.sun_colour[1], j.view.sun_colour[2], 0);
    put(u.sky_colour, j.view.sky_colour[0], j.view.sky_colour[1], j.view.sky_colour[2], map_size(s.shadows));
    put(u.up, j.view.up[0], j.view.up[1], j.view.up[2], 0);

    // The three shadow maps, around the camera. They only ever move by whole dots, and their depths by whole steps. With VIEW DISTANCE raised one sees further than they reach, and houses and trees
    // had shadows only once one came near: then a fourth holds the land up to where the view ends. Nobody is drawn into it, a person is a dot or two there.
    static constexpr double kReach[4][3] = {{8, 24, 60}, {8, 24, 60}, {8, 26, 80}, {9, 32, 110}}, kFarther[3][3] = {{8, 18, 35}, {8, 26, 80}, {9, 40, 160}};
    static const bool three = os::env("PS2_FAR_MAP") != "1";  // the fourth map is off: it works, but in seven views at the largest settings nothing changed by more than a hair (2026-12-28), what lies that far is in the haze
    static const double shorter = os::env("PS2_SHADOW_REACH").empty() ? 1 : std::atof(os::env("PS2_SHADOW_REACH").c_str());  // tests: the three end sooner, so the fourth can be seen close by
    const double *const table = s.reach ? kFarther[std::clamp(s.reach, 1, 3) - 1] : kReach[std::clamp(s.shadows, 0, 3)], ends[3] = {table[0] * shorter, table[1] * shorter, table[2] * shorter}, sees = std::min(std::ceil(j.view.sees / person * 1.05 / 40) * 40, 400.0);  // in steps: with every change the maps begin anew
    const bool far_map = s.shadows && !three && sees > ends[2];
    const double reach[kMaps] = {ends[0], ends[1], ends[2], far_map ? sees : ends[2]};
    const std::uint32_t size = map_size(s.shadows);
    put(u.reach, reach[0] * person, reach[1] * person, reach[2] * person, reach[3] * person);
    const V3 side = unit(cross(sun, std::fabs(sun.y) < 0.9 ? V3{0, 1, 0} : V3{1, 0, 0})), over = cross(sun, side);
    const double range = (2 * reach[kMaps - 1] + 160) * person;
    put(u.map_side, side, range), put(u.map_over, over);
    Kept &kept = g_kept[half_of(j)];
    const std::uint64_t now = frame_count();
    const V3 turned = kept.sun - sun;
    const bool anew = kept.size != size || kept.range != range || kept.person != person || dot(turned, turned) > 1e-8 || now > kept.frame + 90 || now < kept.frame;
    // To move a map every dot of it is read and written, nine million at the largest size, and that was most of what the shadows cost. But only the camera moves, and they are a little wider than they
    // are used: one of them moves in every picture, the near one in every second. The others stay where they are, and have
    // the land already, unless the camera turned and new land came into the picture. The people are drawn into all of them.
    static const bool all_move = os::env("PS2_MAPS_MOVE") == "1";  // tests: as up to 1.10
    const bool light = j.what == Job::kLight;
    if (light) ++kept.turn;
    for (int i = 0; i < kMaps; ++i) {
        const double r = reach[i] * person * 1.03, texel = 2 * r / size;  // a little wider than it is used, for the soft looks at its edge
        auto x = static_cast<long long>(std::floor(dot(e.at, side) / texel)), y = static_cast<long long>(std::floor(dot(e.at, over) / texel)), z = static_cast<long long>(std::floor(dot(e.at, sun) / person));
        const long long room = size / 90;  // of the 3 in 100 they are wider, half on each side
        const bool due = i == kFarMap ? false : i ? (kept.turn & 3u) == (i == 1 ? 1u : 3u) : !(kept.turn & 1u);
        const bool moves = light && (all_move || due || anew || std::llabs(x - kept.x[i]) > room || std::llabs(y - kept.y[i]) > room || std::llabs(z - kept.top[i]) > 3);
        if (light) {
            const V3 look = unit({m[0][3], m[1][3], m[2][3]});
            const bool land = moves || dot(look, kept.look[i]) < 0.9976;  // 4 degrees
            kept.does[i] = moves ? Kept::kMoves : land ? Kept::kGetsLand : Kept::kRests;
            if (land) kept.look[i] = look;
            if (i == kFarMap && !far_map) kept.does[i] = Kept::kUnused;
        }
        if (!moves && !anew) x = kept.x[i], y = kept.y[i], z = kept.top[i];
        const double cx = static_cast<double>(x) * texel, cy = static_cast<double>(y) * texel, top = (static_cast<double>(z) + reach[kMaps - 1] + 120) * person;
        const bool far_off = std::llabs(x - kept.x[i]) >= size || std::llabs(y - kept.y[i]) >= size || std::llabs(z - kept.top[i]) > 100;
        put(u.map_area[i], cx, cy, r, top);
        put(u.map_move[i], static_cast<double>(x - kept.x[i]), static_cast<double>(kept.y[i] - y), static_cast<double>(z - kept.top[i]) * person / range, anew || far_off ? 1 : 0);
        if (j.what == Job::kLight) kept.x[i] = x, kept.y[i] = y, kept.top[i] = z;
        u.texel[i] = static_cast<float>(texel);
        // rows: x, y, depth, 1; WGSL keeps a matrix column by column
        const double rows[4][4] = {{side.x / r, side.y / r, side.z / r, -cx / r}, {over.x / r, over.y / r, over.z / r, -cy / r}, {-sun.x / range, -sun.y / range, -sun.z / range, top / range}, {0, 0, 0, 1}};
        for (int c = 0; c < 4; ++c)
            for (int q = 0; q < 4; ++q) u.maps[i][c * 4 + q] = static_cast<float>(rows[q][c]);
    }
    // the map of the grass lies on the ground, around the camera, and moves by whole cells too
    const V3 up = unit({j.view.up[0], j.view.up[1], j.view.up[2]}), ground_x = unit(cross(up, std::fabs(up.x) < 0.9 ? V3{1, 0, 0} : V3{0, 0, 1})), ground_y = cross(up, ground_x);
    const double cell = person * 0.36;
    put(u.field, std::floor(dot(e.at, ground_x) / cell) * cell, std::floor(dot(e.at, ground_y) / cell) * cell, cell, dot(e.at, up));
    const double rises = std::max(0.25, dot(sun, up));  // the lower the sun, the more grass its light goes through
    put(u.field_x, ground_x, 0.64 * std::sqrt(1 - std::min(1.0, rises * rises)) / rises * 1.5), put(u.field_y, ground_y, 0.8);
    if (j.what == Job::kLight && (s.shadows || s.rays)) kept.sun = sun, kept.person = person, kept.size = size, kept.range = range, kept.frame = now;
    put(u.shadow, s.shadows ? 0.86 : 0.0, person * (s.shadows >= 3 ? 0.03 : 0.025), s.shadows >= 3 ? 24 : s.shadows == 2 ? 14 : 8, s.shadows >= 2 ? 0.35 : 0.0);
    static constexpr double kAmbient[4][4] = {{0, 0.9, 2, 4}, {0.6, 0.9, 2, 4}, {0.8, 1.2, 3, 5}, {1.0, 1.4, 4, 7}};
    for (int i = 0; i < 4; ++i) u.ambient[i] = static_cast<float>(kAmbient[std::clamp(s.ambient, 0, 3)][i]);
    static constexpr double kLight[4][4] = {{0, 0, 0, 0}, {0.45, 0.35, 0, 0.5}, {0.7, 0.7, 0, 1.0}, {0.95, 1.1, 0, 1.6}};
    for (int i = 0; i < 4; ++i) u.light[i] = static_cast<float>(kLight[std::clamp(s.light, 0, 3)][i]);
    u.light[2] = s.bounce ? 1.0f : 0.0f;
    static constexpr double kRelief[4][3] = {{0, 0, 0}, {0.0012, 0.006, 0.8}, {0.0022, 0.012, 1.4}, {0.0036, 0.020, 2.0}};  // heights, in parts of a person: of people, of land; and the small shades
    for (int i = 0; i < 3; ++i) u.relief[i] = static_cast<float>(kRelief[std::clamp(s.relief, 0, 3)][i]);
    // every second picture is taken half a line lower: by so many rows the patterns go up with it (e_row)
    static const bool stay = os::env("PS2_PATTERN_STAY") == "1";  // tests: patterns that stay on the screen, as up to 1.10
    const double lower = stay ? 0 : std::floor((j.offset_y - std::floor(j.offset_y)) * scale + 0.5);
    put(u.light_more, 1.0 + (s.shadows ? 0.07 : 0.0) + 0.035 * std::clamp(s.ambient, 0, 3), 0, 0, lower);
    static constexpr double kGlow[4][3] = {{0, 0.7, 0}, {0.35, 0.70, 0.85}, {0.65, 0.66, 1.0}, {1.0, 0.62, 1.1}};
    for (int i = 0; i < 3; ++i) u.glow[i] = static_cast<float>(kGlow[std::clamp(s.glow, 0, 3)][i]);
    u.glow[3] = s.rays ? 0.30f : 0.0f;
    //                                       curve, colour, warmth, brightness
    static constexpr double kTone[4][4] = {{0, 1, 0, 1}, {0.22, 1.06, 0.15, 1.10}, {0.42, 1.26, 0.25, 1.18}, {0.45, 0.94, 0.1, 1.12}};
    const auto &tone = kTone[std::clamp(s.colour, 0, 3)];
    put(u.tone, tone[0], tone[1], tone[2], s.colour ? 1 : 0);
    // Depth of field. The spot is as large on the screen at every resolution, and larger when the camera looks through a longer lens
    const auto &lens = kLens[std::clamp(s.lens, 0, 3)];
    const double wide = std::sqrt(dot(e.ray_x, e.ray_x)), high = std::sqrt(dot(e.ray_y, e.ray_y));
    if (wide > 0 && high > 0) put(u.lens, lens[0] * person, std::min(lens[1] / high * scale, 0.02 * (j.y1 - j.y0 + 1) * scale), high / (2 * wide), lens[2]);
    put(u.finish, s.edges ? (s.edges == 1 ? 0.35 : 0.6) : 0.0, std::clamp(s.edges, 0, 3), tone[3], s.colour == 3 ? 1 : 0);
}

// A bind group of the resources named by their numbers in enhance.wgsl; the layout is the pipeline's own
struct Bind {
    std::uint32_t binding;
    WGPUBuffer buffer = nullptr;
    WGPUTextureView view = nullptr;
    WGPUSampler sampler = nullptr;
};
WGPUBindGroup group(WGPUBindGroupLayout layout, std::initializer_list<Bind> list) {
    WGPUBindGroupEntry entries[14];
    std::size_t n = 0;
    for (const Bind &b : list) {
        entries[n] = WGPU_BIND_GROUP_ENTRY_INIT;
        entries[n].binding = b.binding, entries[n].buffer = b.buffer, entries[n].textureView = b.view, entries[n].sampler = b.sampler;
        if (b.buffer) entries[n].size = WGPU_WHOLE_SIZE;
        ++n;
    }
    WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    d.layout = layout, d.entryCount = n, d.entries = entries;
    WGPUBindGroup g = wgpuDeviceCreateBindGroup(g_c.device, &d);
    wgpuBindGroupLayoutRelease(layout);
    return g;
}

// PS2_GPU_PROFILE: the card's time of every step. Each gets a pass of its own then; without it this does nothing
struct Times {
    static constexpr std::uint32_t kMost = 96;
    WGPUQuerySet set = nullptr;
    WGPUBuffer resolve = nullptr, read = nullptr;
    WGPUCommandEncoder enc = nullptr;  // null: nobody measures
    std::uint32_t n = 0;
    const char *what[kMost] = {};
    WGPUPassTimestampWrites writes = WGPU_PASS_TIMESTAMP_WRITES_INIT;
    const WGPUPassTimestampWrites *next(const char *name) {
        if (!enc || n >= kMost) return nullptr;
        writes.querySet = set, writes.beginningOfPassWriteIndex = n * 2, writes.endOfPassWriteIndex = n * 2 + 1;
        what[n++] = name;
        return &writes;
    }
} g_times;
constexpr const char *kStepNames[kSteps] = {"weld_clear", "weld_add", "grass", "field_blur", "surfaces", "occlusion", "occlusion_blur", "air", "air_blur", "lighting", "read", "glow_first", "glow_down", "glow_up",
                                            "finishing", "distances", "keep", "lens_first", "lens_blur", "lens_fill", "lens_mix", "veil_first", "veil_blur", "veil_fill", "veil_mix"};

void run(WGPUComputePassEncoder &pass, Step step, std::initializer_list<Bind> zero, std::initializer_list<Bind> one, std::uint32_t x, std::uint32_t y) {
    const auto renew = [&](const WGPUPassTimestampWrites *w) {
        wgpuComputePassEncoderEnd(pass);
        wgpuComputePassEncoderRelease(pass);
        WGPUComputePassDescriptor cd = WGPU_COMPUTE_PASS_DESCRIPTOR_INIT;
        cd.timestampWrites = w;
        pass = wgpuCommandEncoderBeginComputePass(g_times.enc, &cd);
    };
    const WGPUPassTimestampWrites *timed = g_times.next(kStepNames[step]);
    if (timed) renew(timed);
    wgpuComputePassEncoderSetPipeline(pass, g_steps[step]);
    if (zero.size()) {
        WGPUBindGroup g = group(wgpuComputePipelineGetBindGroupLayout(g_steps[step], 0), zero);
        wgpuComputePassEncoderSetBindGroup(pass, 0, g, 0, nullptr);
        wgpuBindGroupRelease(g);
    }
    if (one.size()) {
        WGPUBindGroup g = group(wgpuComputePipelineGetBindGroupLayout(g_steps[step], 1), one);
        wgpuComputePassEncoderSetBindGroup(pass, 1, g, 0, nullptr);
        wgpuBindGroupRelease(g);
    }
    wgpuComputePassEncoderDispatchWorkgroups(pass, x, y, 1);
    if (timed) renew(nullptr);
}

void linear(std::uint32_t items, std::uint32_t &x, std::uint32_t &y) {
    const std::uint32_t groups = (items + 63) / 64;
    x = std::min(groups, 1024u), y = (groups + 1023) / 1024;
}

// What lies far behind the fight gets soft: the picture as it is now, with its light, before anything is drawn over it
void encode_lens(WGPUComputePassEncoder &pass, const Job &j, WGPUBuffer uniform, std::uint32_t aw, std::uint32_t ah) {
    constexpr WGPUTextureUsage both = WGPUTextureUsage_StorageBinding | WGPUTextureUsage_TextureBinding;
    for (Texture &t : g_lens) t.need((g_colour.w + 1) / 2, g_colour.h, WGPUTextureFormat_RGBA16Float, both);
    const std::uint32_t x = (aw / 2 + 8) / 8, y = (ah + 7) / 8;
    run(pass, kRead, {{0, g_c.vram}, {1, g_c.tables}}, {{0, uniform}, {3, nullptr, g_colour.view}}, (aw + 7) / 8, y);
    run(pass, kLensFirst, {}, {{0, uniform}, {5, nullptr, g_distance.view}, {6, nullptr, g_colour.view}, {14, nullptr, g_lens[0].view}}, x, y);
    run(pass, kLensBlur, {}, {{0, uniform}, {10, nullptr, nullptr, g_smooth}, {14, nullptr, g_lens[1].view}, {15, nullptr, g_lens[0].view}}, x, y);
    run(pass, kLensFill, {}, {{0, uniform}, {14, nullptr, g_lens[0].view}, {15, nullptr, g_lens[1].view}}, x, y);
    run(pass, kLensMix, {{0, g_c.vram}, {1, g_c.tables}}, {{0, uniform}, {5, nullptr, g_distance.view}, {6, nullptr, g_colour.view}, {10, nullptr, nullptr, g_smooth}, {15, nullptr, g_lens[0].view}}, (aw + 7) / 8, y);
    g_before.need(g_colour.w, g_colour.h, WGPUTextureFormat_RGBA16Float, both);
    run(pass, kRead, {{0, g_c.vram}, {1, g_c.tables}}, {{0, uniform}, {3, nullptr, g_before.view}}, (aw + 7) / 8, y);
}

// And what the game drew over it since then, each by its own distance (veil: from card_encode)
void encode_veil(WGPUComputePassEncoder &pass, WGPUTextureView veil, WGPUBuffer uniform, std::uint32_t aw, std::uint32_t ah) {
    const std::uint32_t x = (aw / 2 + 8) / 8, y = (ah + 7) / 8;
    run(pass, kRead, {{0, g_c.vram}, {1, g_c.tables}}, {{0, uniform}, {3, nullptr, g_colour.view}}, (aw + 7) / 8, y);
    run(pass, kVeilFirst, {}, {{0, uniform}, {5, nullptr, g_distance.view}, {6, nullptr, g_colour.view}, {14, nullptr, g_lens[0].view}, {20, nullptr, g_before.view}, {21, nullptr, veil}}, x, y);
    run(pass, kVeilBlur, {}, {{0, uniform}, {14, nullptr, g_lens[1].view}, {15, nullptr, g_lens[0].view}}, x, y);
    run(pass, kVeilFill, {}, {{0, uniform}, {14, nullptr, g_lens[0].view}, {15, nullptr, g_lens[1].view}}, x, y);
    run(pass, kVeilMix, {{0, g_c.vram}, {1, g_c.tables}}, {{0, uniform}, {5, nullptr, g_distance.view}, {6, nullptr, g_colour.view}, {10, nullptr, nullptr, g_smooth}, {15, nullptr, g_lens[0].view}, {20, nullptr, g_before.view}, {21, nullptr, veil}}, (aw + 7) / 8, y);
}

constexpr WGPUTextureUsage kMapUsage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopySrc | WGPUTextureUsage_CopyDst;
void layers_of(const Texture &t, WGPUTextureView (&views)[kMaps]) {
    for (std::uint32_t i = 0; i < kMaps; ++i) {
        WGPUTextureViewDescriptor v = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
        v.format = WGPUTextureFormat_Depth32Float, v.dimension = WGPUTextureViewDimension_2D, v.baseArrayLayer = i, v.arrayLayerCount = 1, v.mipLevelCount = 1;
        views[i] = wgpuTextureCreateView(t.texture, &v);
    }
}

void encode_light(WGPUCommandEncoder enc, WGPUBuffer data, const Job &j, std::size_t which) {
    const WGPUBuffer uniform = g_uniforms[which];
    const std::uint32_t w = static_cast<std::uint32_t>(j.x1 + 1) * g_c.scale, h = static_cast<std::uint32_t>(j.y1 + 1) * g_c.scale;
    const std::uint32_t aw = static_cast<std::uint32_t>(j.x1 - j.x0 + 1) * g_c.scale, ah = static_cast<std::uint32_t>(j.y1 - j.y0 + 1) * g_c.scale;
    constexpr WGPUTextureUsage both = WGPUTextureUsage_StorageBinding | WGPUTextureUsage_TextureBinding;
    const std::uint32_t full_w = std::max(w, g_distance.w), full_h = std::max(h, g_distance.h);  // two players share them
    g_distance.need(full_w, full_h, WGPUTextureFormat_R32Float, both);
    g_colour.need(full_w, full_h, WGPUTextureFormat_RGBA16Float, both);
    WGPUComputePassDescriptor cd = WGPU_COMPUTE_PASS_DESCRIPTOR_INIT;
    if (!j.settings.lit() && !g_shown) {
        WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(enc, &cd);
        run(pass, kDistances, {{1, g_c.tables}, {3, data}, {8, g_marks}}, {{0, uniform}, {2, nullptr, g_distance.view}}, (aw + 7) / 8, (ah + 7) / 8);
        if (j.settings.lens) encode_lens(pass, j, uniform, aw, ah);
        wgpuComputePassEncoderEnd(pass);
        wgpuComputePassEncoderRelease(pass);
        return;
    }
    g_surface.need(full_w, full_h, WGPUTextureFormat_RGBA16Float, both);
    g_blocks.need(full_w, full_h, WGPUTextureFormat_R32Float, both);
    g_field.need(kField, kField, WGPUTextureFormat_RGBA16Float, both);
    for (Texture &t : g_ambient) t.need((full_w + 1) / 2, full_h, WGPUTextureFormat_RGBA16Float, both);
    for (Texture &t : g_air) t.need((full_w + 3) / 4, (full_h + 1) / 2, WGPUTextureFormat_RGBA16Float, both);
    const std::uint32_t maps = map_size(j.settings.shadows);
    if (!g_maps.texture || g_maps.w != maps) {
        for (WGPUTextureView &v : g_map_views)
            if (v) wgpuTextureViewRelease(v), v = nullptr;
        g_maps.need(maps, maps, WGPUTextureFormat_Depth32Float, kMapUsage, kMaps);
        layers_of(g_maps, g_map_views);
    }
    std::uint32_t gx = 0, gy = 0;
    WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(enc, &cd);
    linear(kWeldWords, gx, gy);
    run(pass, kWeldClear, {{9, g_weld}}, {}, gx, gy);
    linear(j.shapes, gx, gy);
    run(pass, kWeldAdd, {{3, data}, {9, g_weld}}, {{0, uniform}}, gx, gy);
    run(pass, kGrass, {{3, data}, {7, prepared()}, {9, g_weld}, {10, g_setups}}, {{0, uniform}}, gx, gy);
    run(pass, kFieldBlur, {{9, g_weld}}, {{19, nullptr, g_field.view}}, kField / 8, kField / 8);
    run(pass, kSurfaces, {{0, g_c.vram}, {1, g_c.tables}, {3, data}, {8, g_marks}, {9, g_weld}},
        {{0, uniform}, {1, nullptr, g_surface.view}, {2, nullptr, g_distance.view}, {3, nullptr, g_colour.view}, {22, nullptr, g_blocks.view}}, (aw + 7) / 8, (ah + 7) / 8);
    wgpuComputePassEncoderEnd(pass);
    wgpuComputePassEncoderRelease(pass);

    if (j.settings.shadows || j.settings.rays) {
        Texture &land = g_land[half_of(j)];
        if (!land.texture || land.w != maps) {
            WGPUTextureView(&views)[kMaps] = g_land_views[half_of(j)];
            for (WGPUTextureView &v : views)
                if (v) wgpuTextureViewRelease(v), v = nullptr;
            land.need(maps, maps, WGPUTextureFormat_Depth32Float, kMapUsage, kMaps);
            layers_of(land, views);
        }
        WGPUBindGroup zero = group(wgpuRenderPipelineGetBindGroupLayout(g_shadow, 0), {{3, data}, {7, prepared()}, {10, g_setups}, {11, g_weld}});
        WGPUBindGroup one = group(wgpuRenderPipelineGetBindGroupLayout(g_shadow, 1), {{0, uniform}});
        WGPUBindGroup moving = group(wgpuRenderPipelineGetBindGroupLayout(g_moving, 1), {{0, uniform}, {5, nullptr, g_distance.view}, {17, nullptr, land.view}});
        const std::uint32_t land_shapes = std::min(j.land, j.shapes);
        for (std::uint32_t i = 0; i < kMaps; ++i) {
            const Kept::Does does = g_does[which][i];
            if (does == Kept::kUnused) continue;
            const bool moves = does == Kept::kMoves;
            const auto draw = [&](bool people) {
                WGPURenderPassDepthStencilAttachment depth = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
                depth.view = people || moves ? g_map_views[i] : g_land_views[half_of(j)][i];  // a map that stays gets the land where it is kept, and the picture's own is a copy of it
                depth.depthLoadOp = people || !moves ? WGPULoadOp_Load : WGPULoadOp_Clear, depth.depthStoreOp = WGPUStoreOp_Store, depth.depthClearValue = 1.0f;
                WGPURenderPassDescriptor rd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
                rd.depthStencilAttachment = &depth;
                rd.timestampWrites = g_times.next(people ? (i == 0 ? "map_near_people" : i == 1 ? "map_middle_people" : "map_far_people") : moves ? (i == 0 ? "map_near_moves" : i == 1 ? "map_middle_moves" : i == 2 ? "map_far_moves" : "map_end_moves") : i == 0 ? "map_near_stays" : i == 1 ? "map_middle_stays" : i == 2 ? "map_far_stays" : "map_end_stays");
                WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rd);
                if (!people && moves) {
                    wgpuRenderPassEncoderSetPipeline(rp, g_moving);
                    wgpuRenderPassEncoderSetBindGroup(rp, 1, moving, 0, nullptr);
                    wgpuRenderPassEncoderDraw(rp, 3, 1, 0, i);
                }
                wgpuRenderPassEncoderSetPipeline(rp, g_shadow);
                wgpuRenderPassEncoderSetBindGroup(rp, 0, zero, 0, nullptr);
                wgpuRenderPassEncoderSetBindGroup(rp, 1, one, 0, nullptr);
                if (people) wgpuRenderPassEncoderDraw(rp, (j.shapes - land_shapes) * 3, 1, land_shapes * 3, i);
                else wgpuRenderPassEncoderDraw(rp, land_shapes * 3, 1, 0, i);
                wgpuRenderPassEncoderEnd(rp);
                wgpuRenderPassEncoderRelease(rp);
            };
            if (does != Kept::kRests) draw(false);
            if (i == kFarMap) {  // it is copied only when there is something new in it, or the other player's was there
                static int whose = -1;
                static WGPUTexture where = nullptr;
                const bool there = whose == half_of(j) && where == g_maps.texture;
                whose = half_of(j), where = g_maps.texture;
                if (there && does == Kept::kRests) continue;
            }
            WGPUTexelCopyTextureInfo from = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT, to = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
            from.texture = moves ? g_maps.texture : land.texture, from.origin.z = i, from.aspect = WGPUTextureAspect_All;
            to.texture = moves ? land.texture : g_maps.texture, to.origin.z = i, to.aspect = WGPUTextureAspect_All;
            const WGPUExtent3D all{maps, maps, 1};
            wgpuCommandEncoderCopyTextureToTexture(enc, &from, &to, &all);
            if (i != kFarMap) draw(true);
        }
        wgpuBindGroupRelease(zero);
        wgpuBindGroupRelease(one);
        wgpuBindGroupRelease(moving);
    }

    pass = wgpuCommandEncoderBeginComputePass(enc, &cd);
    if (j.settings.ambient || j.settings.bounce) {
        run(pass, kOcclusion, {}, {{0, uniform}, {4, nullptr, g_surface.view}, {5, nullptr, g_distance.view}, {6, nullptr, g_colour.view}, {12, nullptr, g_ambient[0].view}, {23, nullptr, g_blocks.view}}, (aw / 2 + 7) / 8, (ah + 7) / 8);
        run(pass, kOcclusionBlur, {}, {{0, uniform}, {4, nullptr, g_surface.view}, {5, nullptr, g_distance.view}, {7, nullptr, g_ambient[0].view}, {12, nullptr, g_ambient[1].view}}, (aw / 2 + 7) / 8, (ah + 7) / 8);
    }
    if (j.settings.rays) {
        const std::uint32_t x = (aw / 4 + 8) / 8, y = (ah / 2 + 8) / 8;
        run(pass, kAir, {}, {{0, uniform}, {5, nullptr, g_distance.view}, {8, nullptr, g_maps.view}, {9, nullptr, nullptr, g_compare}, {14, nullptr, g_air[0].view}}, x, y);
        run(pass, kAirBlur, {}, {{0, uniform}, {13, nullptr, g_air[0].view}, {14, nullptr, g_air[1].view}}, x, y);
    }
    run(pass, kLighting, {{0, g_c.vram}, {1, g_c.tables}},
        {{0, uniform}, {4, nullptr, g_surface.view}, {5, nullptr, g_distance.view}, {6, nullptr, g_colour.view}, {7, nullptr, g_ambient[1].view}, {8, nullptr, g_maps.view}, {9, nullptr, nullptr, g_compare},
         {10, nullptr, nullptr, g_smooth}, {13, nullptr, g_air[1].view}, {18, nullptr, g_field.view}},
        (aw + 7) / 8, (ah + 7) / 8);
    if (j.settings.lens && !g_shown) encode_lens(pass, j, uniform, aw, ah);
    wgpuComputePassEncoderEnd(pass);
    wgpuComputePassEncoderRelease(pass);
}

void encode_finish(WGPUCommandEncoder enc, WGPUBuffer data, const Job &j, std::size_t which, WGPUTextureView veil) {
    const WGPUBuffer uniform = g_uniforms[which];
    const std::uint32_t w = static_cast<std::uint32_t>(j.x1 + 1) * g_c.scale, h = static_cast<std::uint32_t>(j.y1 + 1) * g_c.scale;
    const std::uint32_t aw = static_cast<std::uint32_t>(j.x1 - j.x0 + 1) * g_c.scale, ah = static_cast<std::uint32_t>(j.y1 - j.y0 + 1) * g_c.scale;
    constexpr WGPUTextureUsage both = WGPUTextureUsage_StorageBinding | WGPUTextureUsage_TextureBinding;
    const std::uint32_t full_w = std::max(w, g_colour.w), full_h = std::max(h, g_colour.h);
    g_colour.need(full_w, full_h, WGPUTextureFormat_RGBA16Float, both);
    std::uint32_t gw = (full_w + 3) / 4, gh = (full_h + 1) / 2;
    for (int i = 0; i < kGlows; ++i, gw = std::max(1u, (gw + 1) / 2), gh = std::max(1u, (gh + 1) / 2)) {
        g_glow[i].need(gw, gh, WGPUTextureFormat_RGBA16Float, both);
        g_raised[i].need(gw, gh, WGPUTextureFormat_RGBA16Float, both);
    }
    WGPUComputePassDescriptor cd = WGPU_COMPUTE_PASS_DESCRIPTOR_INIT;
    WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(enc, &cd);
    if (j.settings.distances && g_distance.w) {
        g_seen[j.keep].need(g_distance.w, g_distance.h, WGPUTextureFormat_R32Float, both);
        run(pass, kKeep, {}, {{0, uniform}, {2, nullptr, g_seen[j.keep].view}, {5, nullptr, g_distance.view}}, (aw + 7) / 8, (ah + 7) / 8);
    }
    if (j.settings.lens && veil && !g_shown && g_before.texture && g_before.w == g_colour.w && g_before.h == g_colour.h && g_distance.w == g_colour.w && g_distance.h == g_colour.h && g_lens[0].texture)
        encode_veil(pass, veil, uniform, aw, ah);
    if (!j.settings.finished()) {
        wgpuComputePassEncoderEnd(pass);
        wgpuComputePassEncoderRelease(pass);
        return;
    }
    run(pass, kRead, {{0, g_c.vram}, {1, g_c.tables}}, {{0, uniform}, {3, nullptr, g_colour.view}}, (aw + 7) / 8, (ah + 7) / 8);
    if (j.settings.glow) {
        run(pass, kGlowFirst, {}, {{0, uniform}, {6, nullptr, g_colour.view}, {14, nullptr, g_glow[0].view}}, (aw / 4 + 8) / 8, (ah / 2 + 8) / 8);
        for (int i = 1; i < kGlows; ++i)
            run(pass, kGlowDown, {}, {{10, nullptr, nullptr, g_smooth}, {14, nullptr, g_glow[i].view}, {15, nullptr, g_glow[i - 1].view}}, (g_glow[i].w + 7) / 8, (g_glow[i].h + 7) / 8);
        for (int i = kGlows - 2; i >= 0; --i)
            run(pass, kGlowUp, {}, {{0, uniform}, {10, nullptr, nullptr, g_smooth}, {14, nullptr, g_raised[i].view}, {15, nullptr, g_glow[i].view}, {16, nullptr, i == kGlows - 2 ? g_glow[i + 1].view : g_raised[i + 1].view}},
                (g_glow[i].w + 7) / 8, (g_glow[i].h + 7) / 8);
    }
    run(pass, kFinishing, {{0, g_c.vram}, {1, g_c.tables}, {3, data}, {8, g_marks}}, {{0, uniform}, {5, nullptr, g_distance.view}, {6, nullptr, g_colour.view}, {10, nullptr, nullptr, g_smooth}, {15, nullptr, g_raised[0].view}}, (aw + 7) / 8, (ah + 7) / 8);
    wgpuComputePassEncoderEnd(pass);
    wgpuComputePassEncoderRelease(pass);
}

}

bool start(const Card &c) {
    const int state = g_state.load();
    if (state == 0) {
        g_c = c;
        g_shown = std::atoi(os::env("PS2_ENHANCE_SHOW").c_str());
        const std::uint64_t memory = static_cast<std::uint64_t>(kMemorySize) * c.scale * c.scale;
        g_marks = buffer(memory, WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst);
        g_weld = buffer(kWeldWords * 4ull, WGPUBufferUsage_Storage);
        g_setups = buffer(kMostBatches * 4ull, WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst);
        for (WGPUBuffer &u : g_uniforms) u = buffer(sizeof(Uniform), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
        g_state.store(1);
        g_maker = new std::thread(make);
        return false;
    }
    if (state == 2 && g_maker) {
        g_maker->join();
        delete g_maker;
        g_maker = nullptr;
        ps2::enhance::g_working.store(true);
    }
    return state == 2;
}

void await() {
    if (!g_maker) return;
    g_maker->join();
    delete g_maker;
    g_maker = nullptr;
    ps2::enhance::g_working.store(g_state.load() == 2);
}

void stop() {
    if (g_state.load() == 0) return;
    if (g_maker) g_maker->join(), delete g_maker, g_maker = nullptr;
    for (WGPUComputePipeline &p : g_steps)
        if (p) wgpuComputePipelineRelease(p), p = nullptr;
    for (WGPURenderPipeline *p : {&g_shadow, &g_moving})
        if (*p) wgpuRenderPipelineRelease(*p), *p = nullptr;
    for (Kept &k : g_kept) k = {};
    for (WGPUBuffer *b : {&g_marks, &g_weld, &g_setups})
        if (*b) wgpuBufferRelease(*b), *b = nullptr;
    for (WGPUBuffer &u : g_uniforms)
        if (u) wgpuBufferRelease(u), u = nullptr;
    if (g_compare) wgpuSamplerRelease(g_compare), g_compare = nullptr;
    if (g_smooth) wgpuSamplerRelease(g_smooth), g_smooth = nullptr;
    for (Texture *t : {&g_surface, &g_distance, &g_blocks, &g_colour, &g_ambient[0], &g_ambient[1], &g_air[0], &g_air[1], &g_lens[0], &g_lens[1], &g_seen[0], &g_seen[1], &g_before}) t->w = 0;  // made anew when they are needed
    ps2::enhance::g_working.store(false);
    g_state.store(0);
}

WGPUBuffer marks() { return g_marks; }
void moved(WGPUBuffer prepared_textures) { g_prepared.store(prepared_textures); }
WGPUTextureView kept(int place) { return place >= 0 && g_seen[place].w ? g_seen[place].view : nullptr; }
std::atomic<bool> g_refused{false};
bool failed() { return g_state.load() == 3; }

bool lens_depths(const Job &j, float (&to)[3]) {
    const Eye e = take_apart(j);
    to[0] = static_cast<float>(e.far_z), to[1] = static_cast<float>(e.near_z), to[2] = static_cast<float>(kLens[std::clamp(j.settings.lens, 0, 3)][0] * static_cast<double>(j.view.size));
    return e.fine;
}

void prepare(const std::vector<Job> &jobs, const std::vector<std::uint32_t> &setups, std::uint32_t serial) {
    for (std::size_t i = 0; i < jobs.size() && i < kMostJobs; ++i) {
        if (jobs[i].what == Job::kClear) continue;  // done already, or not yet
        Uniform u;
        fill(u, jobs[i], serial);
        std::copy_n(g_kept[half_of(jobs[i])].does, kMaps, g_does[i]);
        wgpuQueueWriteBuffer(g_c.queue, g_uniforms[i], 0, &u, sizeof u);
    }
    if (!setups.empty()) wgpuQueueWriteBuffer(g_c.queue, g_setups, 0, setups.data(), std::min<std::size_t>(setups.size(), kMostBatches) * 4);
}

void times_begin(WGPUCommandEncoder enc) {
    Times &t = g_times;
    if (!t.set && g_state.load() == 2) {
        WGPUQuerySetDescriptor qd = WGPU_QUERY_SET_DESCRIPTOR_INIT;
        qd.type = WGPUQueryType_Timestamp, qd.count = Times::kMost * 2;
        t.set = wgpuDeviceCreateQuerySet(g_c.device, &qd);
        t.resolve = buffer(Times::kMost * 16, WGPUBufferUsage_QueryResolve | WGPUBufferUsage_CopySrc);
        t.read = buffer(Times::kMost * 16, WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst);
    }
    t.n = 0, t.enc = t.set ? enc : nullptr;
}

WGPUBuffer times_end(std::uint32_t &count) {
    Times &t = g_times;
    count = t.enc ? t.n : 0;
    if (count) {
        wgpuCommandEncoderResolveQuerySet(t.enc, t.set, 0, count * 2, t.resolve, 0);
        wgpuCommandEncoderCopyBufferToBuffer(t.enc, t.resolve, 0, t.read, 0, count * 16);
    }
    t.enc = nullptr;
    return t.read;
}

const char *times_name(std::uint32_t i) { return g_times.what[i]; }

void encode(WGPUCommandEncoder enc, WGPUBuffer data, const std::vector<Job> &jobs, std::size_t which, WGPUTextureView veil) {
    if (which >= jobs.size() || which >= kMostJobs || g_state.load() != 2) return;
    const Job &j = jobs[which];
    if (j.what == Job::kLight && j.shapes) {
        encode_light(enc, data, j, which);
        ++g_pictures;
    }
    if (j.what == Job::kFinish) encode_finish(enc, data, j, which, veil);
}

}

namespace ps2::gs::gpu::enhance {

// ---------------------------------------------------------------- the frame inspector

bool g_tracing = false;

namespace {

std::uint64_t g_trace_from = 0, g_trace_to = 0, g_picture = 0;

struct Run {
    std::uint32_t key[10] = {};
    std::uint32_t shapes = 0, textures = 0, last_texture = ~0u;
    std::uint32_t z0 = ~0u, z1 = 0;
    float q0 = 1e30f, q1 = -1e30f;
    int x0 = 1 << 20, y0 = 1 << 20, x1 = -(1 << 20), y1 = -(1 << 20);
    std::uint32_t f0 = 255, f1 = 0;
} g_run;

void print_run() {
    const Run &r = g_run;
    if (!r.shapes || g_picture < g_trace_from || g_picture >= g_trace_to) return;
    const std::uint32_t *k = r.key;
    static const char *const prims[8] = {"point", "line", "strip-", "tri", "tristrip", "trifan", "sprite", "?"};
    std::fprintf(stderr, "[trace] %5u %-8s fb %4u z %4u%s | %s%s%s%s%s%s | test %03x alpha %02x fix %02x mask %08x | z %u..%u q %.3g..%.3g fog %u..%u | box %d,%d-%d,%d | textures %u last %u psm %02x\n", r.shapes, prims[k[0] & 7u], k[1], k[2],
                 k[3] == 0x32 ? " z16" : k[3] == 0x3A ? " z16s" : k[3] == 0x31 ? " z24" : "", (k[4] & 512u) ? "ztest " : "", (k[4] & 32u) ? "" : "zwrite ", (k[4] & 8u) ? "blend " : "", (k[4] & 64u) ? "atest " : "", (k[4] & 4u) ? "fog " : "",
                 (k[4] & 2u) ? ((k[4] & 16u) ? "uv" : "stq") : "plain", k[5] & 0xFFFu, (k[5] >> 12) & 0xFFu, k[6], k[7], r.z0, r.z1, static_cast<double>(r.q0), static_cast<double>(r.q1), r.f0, r.f1, r.x0, r.y0, r.x1, r.y1, r.textures, r.last_texture, k[8]);
}

}

void trace_init() {
    const std::string v = os::env("PS2_ENHANCE_TRACE");
    unsigned long long a = 0, n = 1;
    if (std::sscanf(v.c_str(), "%llu,%llu", &a, &n) < 1) return;
    g_trace_from = a, g_trace_to = a + n, g_tracing = true;
}

void trace_note(const char *what, std::uint64_t value) {
    print_run();
    g_run = {};
    if (g_picture >= g_trace_from && g_picture < g_trace_to) std::fprintf(stderr, "[trace] ---- %s %llx\n", what, static_cast<unsigned long long>(value));
}

void trace(const State &s, std::uint64_t attr, const std::uint32_t *w, const Vertex *v, int count) {
    const Context &c = s.ctx[(attr >> 9) & 1u];
    const std::uint32_t key[10] = {static_cast<std::uint32_t>(attr & 7u), w[1], w[5], w[6], w[0] & ~(1u | 8192u | 16384u), w[7] & 0xFFFFFu, w[9], w[4], (w[0] & 2u) ? w[14] : 0u, 0u};
    static std::uint32_t last_target = 0;
    if (w[1] != last_target) {  // the picture is copied to where the TV looks: the next one begins
        if (w[1] == 0) print_run(), g_run = {}, ++g_picture;
        last_target = w[1];
    }
    if (g_picture + 1 < g_trace_from || g_picture >= g_trace_to) return;
    if (std::memcmp(key, g_run.key, sizeof key) != 0) {
        print_run();
        g_run = {};
        std::memcpy(g_run.key, key, sizeof key);
    }
    Run &r = g_run;
    ++r.shapes;
    if (w[12] != r.last_texture) ++r.textures, r.last_texture = w[12];
    const int ox = static_cast<int>(c.xyoffset & 0xFFFFu), oy = static_cast<int>((c.xyoffset >> 32) & 0xFFFFu);
    for (int i = 0; i < count; ++i) {
        r.z0 = std::min(r.z0, v[i].z), r.z1 = std::max(r.z1, v[i].z);
        r.q0 = std::min(r.q0, v[i].q), r.q1 = std::max(r.q1, v[i].q);
        r.f0 = std::min<std::uint32_t>(r.f0, v[i].f), r.f1 = std::max<std::uint32_t>(r.f1, v[i].f);
        const int x = (static_cast<int>(v[i].x) - ox) / 16, y = (static_cast<int>(v[i].y) - oy) / 16;
        r.x0 = std::min(r.x0, x), r.x1 = std::max(r.x1, x), r.y0 = std::min(r.y0, y), r.y1 = std::max(r.y1, y);
    }
}

}
