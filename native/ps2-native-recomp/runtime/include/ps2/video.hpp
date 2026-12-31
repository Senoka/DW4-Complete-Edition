#pragma once
#include <cstdint>

namespace ps2 {
// Display-only options, independent of emulated GS state and save states.
// bit 0: edge antialiasing.
// bit 2: sharp enlargement (cubic plus light contrast-adaptive sharpening), the other two bits are not used with it.
// bit 1: soft enlargement (a smooth blend everywhere) instead of the sharp one (hard pixels, only their borders blend).
void set_video_options(std::uint32_t options);
std::uint32_t video_options();
void set_video_scale(std::uint32_t scale);
std::uint32_t video_scale();
// How the textures of the 3D world are read. 0: as the console does. 1: the level of a texture follows the resolution and blends into the next.
// 2, 4, 8, 16: besides that, at most so many places of it are read along a slant (anisotropic filtering).
void set_texture_filter(std::uint32_t places);
std::uint32_t texture_filter();
// Depth in finer steps than the console's far from the camera (gs.wgsl, deep): for things drawn farther away than the game does by itself.
// Which interface of the graphics card draws: 0 Direct3D 12, 1 Vulkan (Windows). What is wanted counts when the window opens; the other one is tried when it
// cannot start. PS2_GPU_BACKEND, when it is set, wins.
bool under_wine();  // Windows as Wine or Proton make it
void want_graphics_api(int api);
int wanted_graphics_api();
void note_graphics_api(int api);
int graphics_api();  // the one that runs
// Off: a picture is shown at once, whatever the screen is doing, and the game keeps the console's own clock (the window's thread takes it up)
void set_vsync(bool on);
// How a picture smaller than the window is enlarged: 0 as ever, 1 with FSR 1 (blit.wgsl)
void set_upscaling(int how);
int upscaling();
bool vsync();
// A computer that cannot draw every picture in time: off, the game waits for each and goes slower; on, it keeps its speed and some pictures are left out
void set_frame_skip(bool on);
bool frame_skip();
std::uint64_t pictures_left_out();
bool card_time_known();  // whether gpu_busy_ms() can be believed: on AMD cards it said 1 % while the card was the limit (a player's RX 570, 2026-12-25)
void set_fine_depth(bool on);
// Pictures the game sends to graphics memory, changed on their way there: those of `watched` (where they go, how wide their memory is, their format and size)
// come whole to `change`, on the thread that draws. A picture for the first of the list makes the ones kept so far forgotten. change_pictures_again():
// they go through `change` once more, as the game sent them (a setting has changed).
struct SentPicture {
    std::uint32_t place = 0, memory_width = 0, format = 0, width = 0, height = 0;
};
void watch_pictures(const SentPicture *watched, int count, void (*change)(const SentPicture &picture, std::uint8_t *bytes));
void change_pictures_again();
bool fine_depth();
}
