#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace Resources {
// Read a named entry through the game's mounted MIX search order.
std::vector<unsigned char> mountedBytes(const std::string& name,std::size_t limit);
}
