#pragma once
// Between dw4ce_dw2.cpp (the files of the stages) and dw4ce_dw2_page.cpp (the timeline)
#include <cstdint>
#include <vector>

namespace dw4ce::dw2 {

struct Now {
    bool on = false;          // DW2 MODE is where the player is
    int stage = 0, side = 0;  // DW2's
};
Now &now();
std::vector<std::uint8_t> page_file(int stage);  // the pictures of the page for that stage

}  // namespace dw4ce::dw2
