#pragma once

#include <cstdint>

namespace tuff::ui {

struct Color {
  uint8_t r;
  uint8_t g;
  uint8_t b;
  uint8_t a;
};

constexpr Color rgb(uint32_t hex, uint8_t alpha = 255) {
  return Color{static_cast<uint8_t>((hex >> 16) & 0xFF), static_cast<uint8_t>((hex >> 8) & 0xFF),
               static_cast<uint8_t>(hex & 0xFF), alpha};
}

struct Vertex {
  float x;
  float y;
  Color c;
};

struct TexQuad {
  float x0;
  float y0;
  float x1;
  float y1;
  float u0;
  float v0;
  float u1;
  float v1;
};

class Renderer {
public:
  virtual ~Renderer() = default;
  virtual void drawTriangles(const Vertex* vertices, int count) = 0;
  virtual int createTexture(int width, int height, const uint8_t* rgba, bool smooth) = 0;
  virtual bool updateTexture(int texture, int width, int height, const uint8_t* rgba) = 0;
  virtual void drawQuads(int texture, const TexQuad* quads, int count, Color tint) = 0;
};

}
