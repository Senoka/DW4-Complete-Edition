#pragma once

#include "../gs.hpp"

#include <cstdint>
#include <vector>

namespace ps2::gs::gpu {

enum class Mode { off, mirror, primary };

struct DisplaySource {
    std::uint32_t fbp, fbw, psm, dbx, dby, width, height;
    bool halved;
    DisplayOverlay overlay;
};

struct SurfaceTarget {
    enum Kind { X11, Wayland, Canvas, Win32, Metal } kind;
    void *display;
    std::uint64_t window;
    void *surface;
    const char *selector;
    std::uint32_t width, height;
};

extern Mode g_current_mode;  // set by init(); read through mode() on every shape, so it is not a call
inline Mode mode() { return g_current_mode; }
bool init(Mode m);
void draw(const State &s, const Vertex *v, int count);
std::uint32_t run(State &s, const std::uint8_t *corners, std::uint32_t count, bool fogged);  // a strip at once (run.inl)
inline std::uint32_t g_run_drawn = 0;  // the shapes the last run() took
extern const bool g_tell_packets;  // PS2_PACKETS=<file>: for every picture, how many corners the game sent in vain (gpu.cpp, packet_over)
void packet_over(std::uint32_t corners, std::uint64_t shapes);
void image_begin(const State &s);
void image_data(const std::uint8_t *data, std::size_t bytes);
void local_copy(const State &s);
void load_clut(std::uint64_t tex0, std::uint64_t texclut);
void flush();
void texflush();
void depth_view(const State &s, std::uint64_t id);
std::uint32_t steady_fog(std::uint64_t id);  // kSteadyFogRegister (ps2/enhance.hpp): the number its place has in the set-ups, 0 none  // ps2/depth_view.hpp
void enhance_view(const State &s, std::uint64_t id);  // ps2/enhance.hpp
void enhance_left_out();  // shapes over the finished scene were left out (kNoShapesRegister): the effects come here all the same
void wait_idle();
void download(std::uint8_t *memory, std::uint32_t offset = 0, std::uint32_t bytes = kMemorySize);
bool download_async(std::uint8_t *memory, std::uint32_t offset, std::uint32_t bytes, std::uint32_t serial);
bool finish_download(std::uint32_t serial);
// The depth round trip: trip_save copies graphics memory offset..offset+bytes (every sample) into one of
// kTripSlots copies, trip_restore puts it back in place of the upload under way (false, and nothing done, unless that upload has had
// no data yet), trip_read gives the copy's bytes as a download would have. trip_supported: the compute path only, not PS2_GPU_HW.
inline constexpr std::uint32_t kTripSlots = 4;
bool trip_supported();
void trip_save(std::uint32_t slot, std::uint32_t offset, std::uint32_t bytes);
bool trip_restore(std::uint32_t slot, std::uint32_t offset, std::uint32_t bytes);
void trip_read(std::uint32_t slot, std::uint32_t bytes, std::uint8_t *out);
// A piece of the picture memory kept on the card and put back (FPS UNLOCK, between.inl)
void keep_memory(int slot, std::uint32_t offset, std::uint32_t bytes);  // 0, 1
bool put_memory(int slot, std::uint32_t offset, std::uint32_t bytes);   // false: nothing kept, or at another resolution
void read_state(std::vector<std::uint32_t> &vram, std::uint32_t &scale, std::vector<std::uint32_t> &clut);
void write_state(const std::vector<std::uint32_t> &vram, std::uint32_t scale, const std::vector<std::uint32_t> &clut);
bool display(const DisplaySource &src, std::vector<std::uint32_t> &rgba, std::uint32_t &width, std::uint32_t &height);
bool display_async(const DisplaySource &src, std::vector<std::uint32_t> &rgba, std::uint32_t &width, std::uint32_t &height);
bool attach_surface(const SurfaceTarget &target);
void resize_surface(std::uint32_t width, std::uint32_t height);
bool has_surface();
void set_field(bool odd);  // of the picture present() gets next
bool present(const DisplaySource &src);
// Leaving a picture out (ps2/video.hpp, frame_skip): what the game draws next on the buffers that are shown or drawn on with depth is not drawn, up to the next present. Everything else is, uploads,
// palettes and pictures drawn for later among it.
void leave_out(bool on);
bool leaving_out();
void end_left_out();
std::uint32_t scale();
void set_scale(std::uint32_t s);
double busy_ms();
std::uint32_t vendor();
void stats();

}
