#pragma once

// Enhanced graphics: see ps2/enhance.hpp for what the game's part of the runner asks for, and the top of enhance.cpp for how it works.

#include "../gs.hpp"

#include "ps2/enhance.hpp"

#include <webgpu/webgpu.h>

#include <atomic>
#include <cstdint>
#include <vector>

namespace ps2::gs::gpu::enhance {

// Bits of word 1 of a shape record that tell what it is (gs.wgsl looks only at the lowest nine)
inline constexpr std::uint32_t kInScene = 1u << 9;     // part of a scene whose camera is known
inline constexpr std::uint32_t kPeople = 1u << 10;     // drawn after the people began
inline constexpr std::uint32_t kPerspective = 1u << 11;  // the corners' q is one through their distance
inline constexpr std::uint32_t kOdd = 1u << 12;        // the triangle turns the other way round (every second one of a strip)
inline constexpr std::uint32_t kBatchShift = 16;       // from here on: which batch of the scene it belongs to, for its set-up

struct Card {
    WGPUDevice device;
    WGPUQueue queue;
    WGPUBuffer vram, tables, clut, scratch, cache, decoded;
    std::uint32_t scale;
    bool fma, trusted;
    const char *shader;  // gs.wgsl
};

struct Job {  // one step between the drawing batches of a picture
    enum What { kClear, kLight, kFinish } what = kClear;
    ps2::enhance::View view;
    ps2::enhance::Settings settings;
    float offset_x = 0, offset_y = 0;          // what the GS takes away from the coordinates of vertices
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;        // the picture of this view, in pixels, both ends included
    std::uint32_t frame[5] = {}, width = 640;  // where it is drawn (fmt_words), and how wide that is
    std::uint32_t first = 0, shapes = 0;       // the shape records of the scene: a word of the data buffer, and how many
    std::uint32_t land = 0;                    // how many of them are the land's; the people's follow
    int keep = 0;                              // which of the two places its distances are kept in, when somebody wants them (kept)
};

bool start(const Card &c);   // drawing thread; true once everything is there. The first call begins the work in the background
bool failed();                  // this graphics chip cannot do it: the game goes on without
extern std::atomic<bool> g_refused;  // the device complained; looked at while programs are being made
void await();  // until everything begun by start() is there
void stop();                    // nothing of it is in use any more: the resolution changes. start() begins anew
WGPUTextureView kept(int place);  // the distances of a picture, Settings::distances; null: there are none yet
void moved(WGPUBuffer prepared_textures);  // they lie in another buffer from now on (the Context's `decoded`)
WGPUBuffer marks();             // for every word of graphics memory and sample: the shape record that was drawn there last (gs.wgsl, "//G")
// Depth of field of what leaves no depth: the depth value of what is endlessly far away, what comes on top of it at distance 1, and from how far away on. False: not known
bool lens_depths(const Job &j, float (&to)[3]);
// before the submit that holds them, when nothing is under way any more; setups: of each batch of a scene, where its set-ups start in the data buffer
void prepare(const std::vector<Job> &jobs, const std::vector<std::uint32_t> &setups, std::uint32_t serial);
void encode(WGPUCommandEncoder enc, WGPUBuffer data, const std::vector<Job> &jobs, std::size_t which, WGPUTextureView veil);  // between two compute passes; veil: g_card_veil, or null
// PS2_GPU_PROFILE: every step encoded between the two is timed. times_end gives the buffer to read (two numbers of 8 bytes for each) and how many there are
void times_begin(WGPUCommandEncoder enc);
WGPUBuffer times_end(std::uint32_t &count);
const char *times_name(std::uint32_t i);

// PS2_ENHANCE_TRACE=<picture>[,<pictures>]: what is drawn from that picture on, in order, one line for each run of shapes with the same settings
extern bool g_tracing;
void trace_init();
void trace(const State &s, std::uint64_t attr, const std::uint32_t *setup, const Vertex *v, int count);
void trace_note(const char *what, std::uint64_t value);

}
