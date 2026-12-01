#include "tuff/ui/art.h"

#include <algorithm>
#include <cmath>

namespace tuff::ui::art {

namespace {

struct Rgb {
  float r;
  float g;
  float b;
};

constexpr Rgb hex(uint32_t v) {
  return Rgb{static_cast<float>((v >> 16) & 0xFF), static_cast<float>((v >> 8) & 0xFF), static_cast<float>(v & 0xFF)};
}

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

float smooth(float e0, float e1, float x) {
  const float t = clamp01((x - e0) / (e1 - e0));
  return t * t * (3.0f - 2.0f * t);
}

Rgb mix(Rgb a, Rgb b, float t) { return Rgb{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }

float roundedAlpha(float x, float y, float size, float r) {
  const float dx = std::max(std::max(r - x, x - (size - r)), 0.0f);
  const float dy = std::max(std::max(r - y, y - (size - r)), 0.0f);
  if (dx <= 0.0f || dy <= 0.0f) return 1.0f;
  return clamp01(r - std::sqrt(dx * dx + dy * dy) + 0.5f);
}

void put(std::vector<uint8_t>& out, size_t i, Rgb c, float alpha) {
  out[i * 4 + 0] = static_cast<uint8_t>(std::clamp(c.r, 0.0f, 255.0f));
  out[i * 4 + 1] = static_cast<uint8_t>(std::clamp(c.g, 0.0f, 255.0f));
  out[i * 4 + 2] = static_cast<uint8_t>(std::clamp(c.b, 0.0f, 255.0f));
  out[i * 4 + 3] = static_cast<uint8_t>(clamp01(alpha) * 255.0f);
}

}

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

std::vector<uint8_t> artwork(int size, float radius) {
  std::vector<uint8_t> out(static_cast<size_t>(size) * size * 4, 0);
  const Rgb c0 = hex(0x1e7a3c);
  const Rgb c1 = hex(0x2b5fd8);
  const Rgb c2 = hex(0x3a2f99);
  const Rgb purple = hex(0x2b1f7a);
  const Rgb yellow = hex(0xf1c232);
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
      const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
      const float t = (u + v) * 0.5f;
      Rgb c = t < 0.6f ? mix(c0, c1, t / 0.6f) : mix(c1, c2, (t - 0.6f) / 0.4f);
      const float d1 = std::hypot(u - 0.34f, v - 0.40f);
      const float d2 = std::hypot(u - 0.64f, v - 0.58f);
      c = mix(c, purple, 1.0f - smooth(0.05f, 0.36f, d1));
      c = mix(c, yellow, 1.0f - smooth(0.06f, 0.42f, d2));
      const float a = roundedAlpha(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, static_cast<float>(size), radius);
      put(out, static_cast<size_t>(y) * size + x, c, a);
    }
  }
  return out;
}

std::vector<uint8_t> greenTile(int size, float radius) {
  std::vector<uint8_t> out(static_cast<size_t>(size) * size * 4, 0);
  const Rgb dark = hex(0x0f5d1f);
  const Rgb mid = hex(0x1d8a2b);
  const Rgb bright = hex(0x48c33f);
  const float ca = std::cos(1.0472f);
  const float sa = std::sin(1.0472f);
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      const float s = static_cast<float>(x) * ca + static_cast<float>(y) * sa;
      const float w = 0.5f + 0.5f * std::sin(s * 6.28318530718f / 9.0f);
      const Rgb c = w < 0.5f ? mix(dark, mid, w * 2.0f) : mix(mid, bright, (w - 0.5f) * 2.0f);
      const float a = roundedAlpha(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, static_cast<float>(size), radius);
      put(out, static_cast<size_t>(y) * size + x, c, a);
    }
  }
  return out;
}

}
