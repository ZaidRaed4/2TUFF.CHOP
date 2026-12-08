#include "tuff/ui/art.h"

namespace tuff::ui::art {

std::vector<uint8_t> grain(int size, uint32_t seed) {
  std::vector<uint8_t> out(static_cast<size_t>(size) * size * 4, 0);
  uint32_t s = seed ? seed : 1u;
  for (size_t i = 0; i < static_cast<size_t>(size) * size; ++i) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    const float n = static_cast<float>(s & 0xFFFF) / 65535.0f;
    out[i * 4 + 3] = static_cast<uint8_t>(n * n * 46.0f);
  }
  return out;
}

}
