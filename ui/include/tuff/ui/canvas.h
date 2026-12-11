#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "tuff/ui/renderer.h"

namespace tuff::ui {

enum class FontId : uint8_t { Display, Mono, MonoBold };
enum class Align : uint8_t { Left, Center, Right };

struct Notch {
  float x;
  float y;
  float w;
  float h;
  float tab;
  float step;
  float r;
};

class Canvas {
public:
  explicit Canvas(Renderer& renderer);

  bool loadAssets(const std::string& assetDir);
  int texture(int width, int height, const std::vector<uint8_t>& rgba, bool smooth);
  bool updateTexture(int tex, int width, int height, const std::vector<uint8_t>& rgba);
  const std::string& assetDir() const { return assetDir_; }
  void flush();

  void rect(float x, float y, float w, float h, Color c);
  void roundRect(float x, float y, float w, float h, float r, Color c);
  void roundRect(float x, float y, float w, float h, float tl, float tr, float br, float bl, Color c);
  void roundRectStroke(float x, float y, float w, float h, float r, float t, Color c);
  void roundRectDashed(float x, float y, float w, float h, float r, float t, float dash, float gap, Color c);
  void circle(float cx, float cy, float radius, Color c);
  void line(float x0, float y0, float x1, float y1, float t, Color c);
  void dashedLine(float x0, float y, float x1, float t, float dash, float gap, Color c);
  void arrow(float x, float y, float length, float head, float t, Color c, bool left = false);
  void notched(const Notch& n, Color c);
  void notchedStroke(const Notch& n, float t, Color c);
  void image(int tex, float x, float y, float w, float h, Color tint);
  void tiled(int tex, float x, float y, float w, float h, float tile, Color tint);

  float text(FontId font, int size, float x, float baseline, Color c, const std::string& s, Align align = Align::Left);
  float textWidth(FontId font, int size, const std::string& s) const;
  std::string fit(FontId font, int size, const std::string& s, float maxWidth) const;

private:
  static constexpr int kGlyphCount = 98;

  struct Pt {
    float x;
    float y;
  };

  struct Glyph {
    float s0;
    float t0;
    float s1;
    float t1;
    float xoff;
    float yoff;
    float xoff2;
    float yoff2;
    float advance;
  };

  struct SizedFont {
    FontId id;
    int size;
    std::array<Glyph, kGlyphCount> glyphs;
  };

  void tri(Pt a, Pt b, Pt c, Color col);
  void fan(const std::vector<Pt>& pts, Pt center, Color c);
  void corner(std::vector<Pt>& out, float cx, float cy, float r, float a0, float a1) const;
  void roundRectPoints(std::vector<Pt>& out, float x, float y, float w, float h, float tl, float tr, float br,
                       float bl) const;
  void notchPoints(std::vector<Pt>& out, const Notch& n) const;
  void strokePolygon(const std::vector<Pt>& pts, float t, Color c);
  void dashedPolygon(const std::vector<Pt>& pts, float t, float dash, float gap, Color c);
  const SizedFont* find(FontId font, int size) const;
  float measure(const SizedFont& font, const std::string& s) const;

  Renderer& renderer_;
  std::vector<Vertex> batch_;
  std::vector<Pt> scratch_;
  std::vector<Pt> scratch2_;
  std::vector<TexQuad> quads_;
  std::vector<SizedFont> fonts_;
  std::string assetDir_;
  int fontTexture_ = -1;
};

}
