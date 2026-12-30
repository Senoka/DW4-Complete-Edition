#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dw4ce::files {

void keep(const std::string &path, std::vector<std::uint8_t> content);  // written soon, on a thread of its own; the game goes on
void settle();                                                          // waits until everything is written

}  // namespace dw4ce::files
