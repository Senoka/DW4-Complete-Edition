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
void want_graphics_api(int api);
int wanted_graphics_api();
void note_graphics_api(int api);
int graphics_api();  // the one that runs
void set_fine_depth(bool on);
bool fine_depth();
}
