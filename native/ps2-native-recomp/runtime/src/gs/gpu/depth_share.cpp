#include "depth_share.hpp"

#include "ps2/os.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#endif

namespace ps2::gs::gpu::share {

namespace {

// kFar: the distance that is shown as 1000, the far end of what ReShade's own header reckons with. A person is 180 high here, so one of its units is
// a hundred of the game's, about a metre.
constexpr const char *kShader = R"(
struct Shown { size: vec2<f32>, lower: f32, known: f32, place: vec4<f32>, box: vec4<f32>, displays: vec4<f32> };
@group(0) @binding(0) var distances: texture_2d<f32>;
@group(0) @binding(1) var<uniform> u: Shown;

const kFar: f32 = 100000.0;
const kRows: u32 = 64u;

// A picture-sized rectangle, in strips: a buffer with a handful of corners in it is taken for something else
@vertex
fn vs(@builtin(vertex_index) i: u32, @builtin(instance_index) row: u32) -> @builtin(position) vec4<f32> {
    let k = i % 6u;
    let x = select(-1.0, 1.0, k == 1u || k == 2u || k == 4u);
    let y = (f32(row) + select(0.0, 1.0, k == 2u || k == 4u || k == 5u)) / f32(kRows);
    return vec4<f32>(x, 1.0 - 2.0 * y, 0.0, 1.0);
}

@fragment
fn fs(@builtin(position) at: vec4<f32>) -> @builtin(frag_depth) f32 {
    if (u.known < 0.5) {
        return 0.0;
    }
    var uv = (at.xy - u.place.xy) / u.place.zw;
    uv.y = uv.y - u.lower;
    // The window mostly has more dots than the picture: between dots of one surface the distance goes on evenly (one through it does, on a flat
    // one), so that the ways surfaces face, which shaders work out from it, are no steps. At an edge the nearest dot counts
    let most = min(u.box.zw, vec2<f32>(textureDimensions(distances))) - 1.0;
    if (any(uv * u.size < u.box.xy - 1.0) || any(uv * u.size >= most + 2.0)) {  // (a dot more: the odd lines lie half a one lower)
        return 0.0;
    }
    let p = clamp(uv * u.size - 0.5, u.box.xy, most);
    let first = floor(p);
    let f = p - first;
    let q = vec2<i32>(first);
    let r = vec2<i32>(min(first + 1.0, most));
    let four = vec4<f32>(textureLoad(distances, q, 0).x, textureLoad(distances, vec2<i32>(r.x, q.y), 0).x, textureLoad(distances, vec2<i32>(q.x, r.y), 0).x, textureLoad(distances, r, 0).x);
    let low = min(min(four.x, four.y), min(four.z, four.w));
    let high = max(max(four.x, four.y), max(four.z, four.w));
    var d: f32;
    if (low > 0.0 && high < low * 1.06 + 4.0) {
        let one = 1.0 / four;
        d = 1.0 / mix(mix(one.x, one.y, f.x), mix(one.z, one.w, f.x), f.y);
    } else {
        d = select(select(four.x, four.y, f.x >= 0.5), select(four.z, four.w, f.x >= 0.5), f.y >= 0.5);
    }
    if (d <= 0.0) {
        return 0.0;
    }
    let part = clamp(d / kFar, 0.0, 1.0);
    return (1.0 - part) / (1.0 + part * 999.0);
}

@group(0) @binding(2) var cover: texture_2d<f32>;

// Into the window's alpha: how much of it is a display. A picture without a scene, a menu, is nothing else
@fragment
fn fs_displays(@builtin(position) at: vec4<f32>) -> @location(0) vec4<f32> {
    var uv = (at.xy - u.place.xy) / u.place.zw;
    uv.y = uv.y - u.lower;
    if (u.known < 0.5) {
        return vec4<f32>(1.0);
    }
    if (u.displays.x < 0.5 || any(uv < vec2<f32>(0.0)) || any(uv > vec2<f32>(1.0))) {
        return vec4<f32>(0.0);
    }
    let most = min(u.size, vec2<f32>(textureDimensions(cover))) - 1.0;
    let p = clamp(uv * u.size - 0.5, vec2<f32>(0.0), most);
    let first = floor(p);
    let f = p - first;
    let q = vec2<i32>(first);
    let r = vec2<i32>(min(first + 1.0, most));
    let four = vec4<f32>(textureLoad(cover, q, 0).w, textureLoad(cover, vec2<i32>(r.x, q.y), 0).w, textureLoad(cover, vec2<i32>(q.x, r.y), 0).w, textureLoad(cover, r, 0).w);
    return vec4<f32>(0.0, 0.0, 0.0, mix(mix(four.x, four.y, f.x), mix(four.z, four.w, f.x), f.y));
}
)";

struct Words { float size[2], lower, known, place[4], box[4], displays[4]; };

WGPURenderPipeline g_pipeline = nullptr, g_displays = nullptr;
bool g_failed = false;
WGPUBuffer g_words = nullptr;
WGPUTexture g_depth = nullptr, g_none = nullptr;
WGPUTextureView g_depth_view = nullptr, g_none_view = nullptr;
std::uint32_t g_w = 0, g_h = 0;

WGPUStringView text(const char *s) { return {s, std::strlen(s)}; }

bool make(WGPUDevice device, WGPUTextureFormat format) {
    if (g_pipeline || g_failed) return g_pipeline != nullptr;
    WGPUShaderSourceWGSL source = WGPU_SHADER_SOURCE_WGSL_INIT;
    source.code = text(kShader);
    WGPUShaderModuleDescriptor md = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    md.nextInChain = &source.chain;
    WGPUShaderModule module = wgpuDeviceCreateShaderModule(device, &md);
    if (module) {
        WGPURenderPipelineDescriptor rd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
        rd.vertex.module = module, rd.vertex.entryPoint = text("vs");
        WGPUFragmentState fs = WGPU_FRAGMENT_STATE_INIT;
        fs.module = module, fs.entryPoint = text("fs");
        rd.fragment = &fs;
        WGPUDepthStencilState ds = WGPU_DEPTH_STENCIL_STATE_INIT;
        ds.format = WGPUTextureFormat_Depth32Float, ds.depthWriteEnabled = WGPUOptionalBool_True, ds.depthCompare = WGPUCompareFunction_Always;
        rd.depthStencil = &ds;
        rd.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        g_pipeline = wgpuDeviceCreateRenderPipeline(device, &rd);
        WGPUColorTargetState alpha = WGPU_COLOR_TARGET_STATE_INIT;
        alpha.format = format, alpha.writeMask = WGPUColorWriteMask_Alpha;
        fs.entryPoint = text("fs_displays"), fs.targetCount = 1, fs.targets = &alpha;
        rd.depthStencil = nullptr;
        g_displays = wgpuDeviceCreateRenderPipeline(device, &rd);
        wgpuShaderModuleRelease(module);
    }
    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.size = sizeof(Words), bd.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    g_words = wgpuDeviceCreateBuffer(device, &bd);
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.usage = WGPUTextureUsage_TextureBinding, td.size = {1, 1, 1}, td.format = WGPUTextureFormat_R32Float;
    g_none = wgpuDeviceCreateTexture(device, &td), g_none_view = wgpuTextureCreateView(g_none, nullptr);
    g_failed = !g_pipeline || !g_displays || !g_words || !g_none_view;
    std::fprintf(stderr, "[share] %s\n", g_failed ? "the depth buffer could not be made" : "ReShade is there: it gets a depth buffer of the window's size");
    return !g_failed;
}

}

bool wanted() {
    static const bool there = [] {
        if (const std::string v = os::env("PS2_SHARE_DEPTH"); !v.empty()) return v != "0";
#ifdef _WIN32
        HMODULE modules[1024];
        DWORD bytes = 0;
        if (!K32EnumProcessModules(GetCurrentProcess(), modules, sizeof modules, &bytes)) return false;
        for (DWORD i = 0; i < std::min<DWORD>(bytes, sizeof modules) / sizeof(HMODULE); ++i)
            if (GetProcAddress(modules[i], "ReShadeVersion")) return true;
#endif
        return false;
    }();
    return there;
}

bool mistaken(std::uint32_t width, std::uint32_t height) {
    if (!g_w || !width || !height) return false;
    const double by = static_cast<double>(width) / height - static_cast<double>(g_w) / g_h;
    return by < 0.12 && by > -0.12;  // it takes all within 0.1
}

void encode(WGPUDevice device, WGPUQueue queue, WGPUCommandEncoder enc, const Picture &p, WGPUTextureView window, WGPUTextureFormat format) {
    if (!p.window_w || !p.window_h || !make(device, format)) return;
    if (g_w != p.window_w || g_h != p.window_h) {
        if (g_depth_view) wgpuTextureViewRelease(g_depth_view);
        if (g_depth) wgpuTextureRelease(g_depth);
        g_w = p.window_w, g_h = p.window_h;
        WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
        td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        td.size = {g_w, g_h, 1};
        td.format = WGPUTextureFormat_Depth32Float;
        g_depth = wgpuDeviceCreateTexture(device, &td);
        g_depth_view = g_depth ? wgpuTextureCreateView(g_depth, nullptr) : nullptr;
    }
    if (!g_depth_view) return;
    const bool known = p.distances && p.width && p.height;
    const Words words = {{static_cast<float>(p.width), static_cast<float>(p.height)}, p.lower, known ? 1.0f : 0.0f, {p.x, p.y, p.w, p.h}, {p.box[0], p.box[1], p.box[2], p.box[3]}, {known && p.displays ? 1.0f : 0.0f, 0, 0, 0}};
    wgpuQueueWriteBuffer(queue, g_words, 0, &words, sizeof words);
    WGPUBindGroupEntry e[2] = {WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT};
    e[0].binding = 0, e[0].textureView = known ? p.distances : g_none_view;
    e[1].binding = 1, e[1].buffer = g_words, e[1].size = sizeof words;
    WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    d.layout = wgpuRenderPipelineGetBindGroupLayout(g_pipeline, 0), d.entryCount = 2, d.entries = e;
    WGPUBindGroup group = wgpuDeviceCreateBindGroup(device, &d);
    wgpuBindGroupLayoutRelease(d.layout);
    WGPURenderPassDepthStencilAttachment depth = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
    depth.view = g_depth_view, depth.depthLoadOp = WGPULoadOp_Clear, depth.depthStoreOp = WGPUStoreOp_Store, depth.depthClearValue = 0.0f;
    WGPURenderPassDescriptor rd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rd.depthStencilAttachment = &depth;
    WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rd);
    wgpuRenderPassEncoderSetViewport(rp, p.x, p.y, p.w, p.h, 0.0f, 1.0f);
    wgpuRenderPassEncoderSetPipeline(rp, g_pipeline);
    wgpuRenderPassEncoderSetBindGroup(rp, 0, group, 0, nullptr);
    wgpuRenderPassEncoderDraw(rp, 6, 64, 0, 0);
    wgpuRenderPassEncoderEnd(rp);
    wgpuRenderPassEncoderRelease(rp);
    wgpuBindGroupRelease(group);

    e[0].binding = 2, e[0].textureView = known && p.displays ? p.displays : g_none_view;
    d.layout = wgpuRenderPipelineGetBindGroupLayout(g_displays, 0);
    group = wgpuDeviceCreateBindGroup(device, &d);
    wgpuBindGroupLayoutRelease(d.layout);
    WGPURenderPassColorAttachment color = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    color.view = window, color.loadOp = WGPULoadOp_Load, color.storeOp = WGPUStoreOp_Store;
    rd.depthStencilAttachment = nullptr, rd.colorAttachmentCount = 1, rd.colorAttachments = &color;
    rp = wgpuCommandEncoderBeginRenderPass(enc, &rd);
    wgpuRenderPassEncoderSetPipeline(rp, g_displays);
    wgpuRenderPassEncoderSetBindGroup(rp, 0, group, 0, nullptr);
    wgpuRenderPassEncoderDraw(rp, 6, 64, 0, 0);
    wgpuRenderPassEncoderEnd(rp);
    wgpuRenderPassEncoderRelease(rp);
    wgpuBindGroupRelease(group);
}

}
