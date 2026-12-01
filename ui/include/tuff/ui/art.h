#pragma once

#include <cstdint>
#include <vector>

namespace tuff::ui::art {

std::vector<uint8_t> grain(int size, uint32_t seed);
std::vector<uint8_t> artwork(int size, float radius);
std::vector<uint8_t> greenTile(int size, float radius);

}
