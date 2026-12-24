#pragma once
#include <string>

// Compiled shaders kept from one start to the next (shader_cache.cpp). Direct3D 12 with DXC only
namespace ps2::shader_cache {
// The path to give wgpu for dxcompiler.dll: this program's own, which keeps what the real one compiles in `folder`; or the same one again, when that cannot be
std::string begin(const std::string &dxcompiler, const std::string &folder);
std::string report();  // for the log
}
