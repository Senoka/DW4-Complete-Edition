#pragma once

// Distances for a program that stands between the game and the screen and works with them: ReShade (depth of field, shade in corners ...).
//
// It looks for a depth buffer that has the shape of the window and into which something was drawn. This program has none: it draws the console's
// picture, 640 x 224 dots and finer, and the window only gets it at the end. So when such a program is there, the distances of the picture that is
// being shown are drawn once more, into a depth buffer of the window's size, right below the picture. The numbers in it are what ReShade expects
// when nothing is set (reversed, not logarithmic, the far end at 1000), so there is nothing for a player to set up.
//
// Such effects are laid over the finished window, displays and all. So the window's fourth channel, which nobody sees, says how much of every dot is a
// display (life bars, map, messages; a menu altogether): with that an effect file (public/reshade/DW4CE_HUD.fx) puts them back on top.
#include <webgpu/webgpu.h>

#include <cstdint>

namespace ps2::gs::gpu::share {

bool wanted();  // such a program is there (after the graphics interface was opened: that brings it along). PS2_SHARE_DEPTH=1 or 0 says it instead

// Would ReShade take a depth buffer of this size for the picture's? It goes by the shape of the window, and then by the number of corners drawn into it.
// Our own ones for other things are made in another shape then (card_targets)
bool mistaken(std::uint32_t width, std::uint32_t height);

struct Picture {
    WGPUTextureView distances = nullptr;    // of every sample, 0 where nothing is; none: nothing is known about this picture
    WGPUTextureView displays = nullptr;     // alpha: how much of every sample they cover; none: there are none
    std::uint32_t width = 0, height = 0;    // the samples of the picture the window shows
    float box[4] = {};                      // the part of them that has a scene (left, top, right, bottom): the black bars of an event have none
    float lower = 0;                        // how far down it is shown, in parts of its height (the odd half of the lines)
    float x = 0, y = 0, w = 0, h = 0;       // where in the window it lies
    std::uint32_t window_w = 0, window_h = 0;
};
void encode(WGPUDevice device, WGPUQueue queue, WGPUCommandEncoder enc, const Picture &p, WGPUTextureView window, WGPUTextureFormat format);  // behind the pass that fills the window

}
