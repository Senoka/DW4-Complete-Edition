#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

// Dynasty Warriors 4 Complete Edition: copies of a person's model with fewer triangles, for people far away (dw4ce_thin.cpp)
namespace dw4ce::thin {

using Quad = std::array<std::uint32_t, 4>;

// A model as the game sends it to the vector unit: parts, each a row of batches. A batch is an UNPACK of quadwords and an MSCAL. Its first four quadwords
// set the clamp mode and the palette and open the vertices (the lowest 15 bits: how many; bits 15 to 17 of the second word: 4 a strip, 3 single
// triangles). A corner is s, t, a word with bit 15 set where no triangle ends, and the number of bones it hangs on; then for each of those the
// normal and the number of the bone, and the position. Both are times the weight already, which stands behind the position.
struct Source {
    std::vector<std::vector<std::uint32_t>> parts;
    std::vector<std::array<float, 16>> pose;  // the matrices of the bones of anybody who has this model; bone number / 4 is the place in here
    bool rigid = false;  // a weapon: it hangs on one bone as a whole, which the game tells by itself, and its batches have all s, t first and then normal and position of each corner
};

struct Thin {
    std::vector<std::uint32_t> words;  // one part, a whole number of quadwords
    std::uint32_t triangles = 0, corners = 0;
};

// One copy for every share (of the number of triangles, falling); empty when something in the model is not as expected
std::vector<Thin> make(const Source &source, std::span<const float> shares);

// The number of triangles in a model, 0 when something is not as expected
std::uint32_t triangles_of(const Source &source);

}  // namespace dw4ce::thin
