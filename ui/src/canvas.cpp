#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb_image.h"

#include "tuff/ui/canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace tuff::ui {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr int kAtlasW = 1024;
constexpr int kAtlasH = 2048;
constexpr int kCornerSegments = 8;
constexpr int kCircleSegments = 28;

int glyphIndex(uint32_t cp) {
  if (cp >= 32 && cp <= 126) return static_cast<int>(cp) - 32;
  if (cp == 0xA9) return 95;
  if (cp == 0xB7) return 96;
  if (cp == 0xD7) return 97;
  return '?' - 32;
}

uint32_t nextCodepoint(const std::string& s, size_t& i) {
  const unsigned char c = static_cast<unsigned char>(s[i]);
  if (c < 0x80) {
    i += 1;
    return c;
  }
  if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
    const uint32_t cp = ((c & 0x1Fu) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3Fu);
    i += 2;
    return cp;
  }
  if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
    const uint32_t cp = ((c & 0x0Fu) << 12) | ((static_cast<unsigned char>(s[i + 1]) & 0x3Fu) << 6) |
                        (static_cast<unsigned char>(s[i + 2]) & 0x3Fu);
    i += 3;
    return cp;
  }
  i += 1;
  return '?';
}

bool readFile(const std::string& path, std::vector<unsigned char>& out) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  std::fseek(f, 0, SEEK_END);
  const long size = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  if (size <= 0) {
    std::fclose(f);
    return false;
  }
  out.resize(static_cast<size_t>(size));
  const size_t got = std::fread(out.data(), 1, out.size(), f);
  std::fclose(f);
  return got == out.size();
}

struct FontSpec {
  FontId id;
  const char* file;
  std::vector<int> sizes;
};

}

Canvas::Canvas(Renderer& renderer) : renderer_(renderer) {
  batch_.reserve(16384);
}

bool Canvas::loadAssets(const std::string& assetDir) {
  assetDir_ = assetDir;
  const std::string dir = assetDir + "fonts/";
  std::vector<unsigned char> atlas(static_cast<size_t>(kAtlasW) * kAtlasH, 0);
  stbtt_pack_context pc;
  if (!stbtt_PackBegin(&pc, atlas.data(), kAtlasW, kAtlasH, 0, 1, nullptr)) return false;
  stbtt_PackSetOversampling(&pc, 1, 1);

  std::array<int, kGlyphCount> codepoints{};
  for (int i = 0; i < 95; ++i) codepoints[static_cast<size_t>(i)] = 32 + i;
  codepoints[95] = 0xA9;
  codepoints[96] = 0xB7;
  codepoints[97] = 0xD7;

  const FontSpec specs[] = {
      {FontId::Display, "SpaceGrotesk-Bold.ttf", {56, 44, 30, 24, 22, 20, 18, 15, 14, 13, 12}},
      {FontId::Mono, "SpaceMono-Regular.ttf", {11, 10, 9}},
      {FontId::MonoBold, "SpaceMono-Bold.ttf", {36, 30, 22, 20, 18, 16, 14, 13, 12, 11, 10, 9}},
  };

  bool ok = true;
  fonts_.clear();
  for (const FontSpec& spec : specs) {
    std::vector<unsigned char> data;
    if (!readFile(dir + spec.file, data)) {
      ok = false;
      continue;
    }
    for (int size : spec.sizes) {
      std::array<stbtt_packedchar, kGlyphCount> packed{};
      stbtt_pack_range range{};
      range.font_size = STBTT_POINT_SIZE(static_cast<float>(size));
      range.array_of_unicode_codepoints = codepoints.data();
      range.num_chars = kGlyphCount;
      range.chardata_for_range = packed.data();
      if (!stbtt_PackFontRanges(&pc, data.data(), 0, &range, 1)) ok = false;

      SizedFont sf{};
      sf.id = spec.id;
      sf.size = size;
      for (int g = 0; g < kGlyphCount; ++g) {
        const stbtt_packedchar& p = packed[static_cast<size_t>(g)];
        Glyph& out = sf.glyphs[static_cast<size_t>(g)];
        out.s0 = static_cast<float>(p.x0) / kAtlasW;
        out.t0 = static_cast<float>(p.y0) / kAtlasH;
        out.s1 = static_cast<float>(p.x1) / kAtlasW;
        out.t1 = static_cast<float>(p.y1) / kAtlasH;
        out.xoff = p.xoff;
        out.yoff = p.yoff;
        out.xoff2 = p.xoff2;
        out.yoff2 = p.yoff2;
        out.advance = p.xadvance;
      }
      fonts_.push_back(sf);
    }
  }
  stbtt_PackEnd(&pc);

  std::vector<uint8_t> rgba(atlas.size() * 4);
  for (size_t i = 0; i < atlas.size(); ++i) {
    rgba[i * 4 + 0] = 255;
    rgba[i * 4 + 1] = 255;
    rgba[i * 4 + 2] = 255;
    rgba[i * 4 + 3] = atlas[i];
  }
  fontTexture_ = renderer_.createTexture(kAtlasW, kAtlasH, rgba.data(), false);
  return ok && fontTexture_ >= 0;
}

int Canvas::texture(int width, int height, const std::vector<uint8_t>& rgba, bool smooth) {
  return renderer_.createTexture(width, height, rgba.data(), smooth);
}

int Canvas::loadImage(const std::string& file, float cornerRadius) {
  std::vector<unsigned char> data;
  if (!readFile(assetDir_ + file, data)) return -1;
  int w = 0;
  int h = 0;
  int channels = 0;
  unsigned char* pixels =
      stbi_load_from_memory(data.data(), static_cast<int>(data.size()), &w, &h, &channels, 4);
  if (!pixels) return -1;
  std::vector<uint8_t> rgba(pixels, pixels + static_cast<size_t>(w) * h * 4);
  stbi_image_free(pixels);
  const float r = cornerRadius;
  if (r > 0.0f) {
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) {
        const float px = static_cast<float>(x) + 0.5f;
        const float py = static_cast<float>(y) + 0.5f;
        const float dx = std::max(std::max(r - px, px - (static_cast<float>(w) - r)), 0.0f);
        const float dy = std::max(std::max(r - py, py - (static_cast<float>(h) - r)), 0.0f);
        if (dx <= 0.0f || dy <= 0.0f) continue;
        const float a = std::clamp(r - std::sqrt(dx * dx + dy * dy) + 0.5f, 0.0f, 1.0f);
        uint8_t& alpha = rgba[(static_cast<size_t>(y) * w + x) * 4 + 3];
        alpha = static_cast<uint8_t>(static_cast<float>(alpha) * a);
      }
    }
  }
  return renderer_.createTexture(w, h, rgba.data(), true);
}

void Canvas::flush() {
  if (!batch_.empty()) {
    renderer_.drawTriangles(batch_.data(), static_cast<int>(batch_.size()));
    batch_.clear();
  }
}

void Canvas::tri(Pt a, Pt b, Pt c, Color col) {
  batch_.push_back({a.x, a.y, col});
  batch_.push_back({b.x, b.y, col});
  batch_.push_back({c.x, c.y, col});
}

void Canvas::fan(const std::vector<Pt>& pts, Pt center, Color c) {
  const size_t n = pts.size();
  for (size_t i = 0; i < n; ++i) tri(center, pts[i], pts[(i + 1) % n], c);
}

void Canvas::corner(std::vector<Pt>& out, float cx, float cy, float r, float a0, float a1) const {
  for (int i = 0; i <= kCornerSegments; ++i) {
    const float a = (a0 + (a1 - a0) * static_cast<float>(i) / kCornerSegments) * kPi / 180.0f;
    out.push_back({cx + r * std::cos(a), cy + r * std::sin(a)});
  }
}

void Canvas::roundRectPoints(std::vector<Pt>& out, float x, float y, float w, float h, float tl, float tr,
                             float br, float bl) const {
  const float m = std::max(0.0f, std::min(w, h) * 0.5f);
  tl = std::clamp(tl, 0.0f, m);
  tr = std::clamp(tr, 0.0f, m);
  br = std::clamp(br, 0.0f, m);
  bl = std::clamp(bl, 0.0f, m);
  out.clear();
  corner(out, x + tl, y + tl, tl, 180.0f, 270.0f);
  corner(out, x + w - tr, y + tr, tr, 270.0f, 360.0f);
  corner(out, x + w - br, y + h - br, br, 0.0f, 90.0f);
  corner(out, x + bl, y + h - bl, bl, 90.0f, 180.0f);
}

void Canvas::rect(float x, float y, float w, float h, Color c) {
  tri({x, y}, {x + w, y}, {x + w, y + h}, c);
  tri({x, y}, {x + w, y + h}, {x, y + h}, c);
}

void Canvas::roundRect(float x, float y, float w, float h, float r, Color c) {
  roundRect(x, y, w, h, r, r, r, r, c);
}

void Canvas::roundRect(float x, float y, float w, float h, float tl, float tr, float br, float bl, Color c) {
  roundRectPoints(scratch_, x, y, w, h, tl, tr, br, bl);
  fan(scratch_, {x + w * 0.5f, y + h * 0.5f}, c);
}

void Canvas::roundRectStroke(float x, float y, float w, float h, float r, float t, Color c) {
  roundRectPoints(scratch_, x, y, w, h, r, r, r, r);
  const float ri = std::max(r - t, 0.0f);
  roundRectPoints(scratch2_, x + t, y + t, w - 2.0f * t, h - 2.0f * t, ri, ri, ri, ri);
  const size_t n = scratch_.size();
  for (size_t i = 0; i < n; ++i) {
    const size_t j = (i + 1) % n;
    tri(scratch_[i], scratch_[j], scratch2_[j], c);
    tri(scratch_[i], scratch2_[j], scratch2_[i], c);
  }
}

void Canvas::roundRectDashed(float x, float y, float w, float h, float r, float t, float dash, float gap,
                             Color c) {
  roundRectPoints(scratch_, x, y, w, h, r, r, r, r);
  dashedPolygon(scratch_, t, dash, gap, c);
}

void Canvas::circle(float cx, float cy, float radius, Color c) {
  scratch_.clear();
  for (int i = 0; i < kCircleSegments; ++i) {
    const float a = 2.0f * kPi * static_cast<float>(i) / kCircleSegments;
    scratch_.push_back({cx + radius * std::cos(a), cy + radius * std::sin(a)});
  }
  fan(scratch_, {cx, cy}, c);
}

void Canvas::line(float x0, float y0, float x1, float y1, float t, Color c) {
  const float dx = x1 - x0;
  const float dy = y1 - y0;
  const float len = std::sqrt(dx * dx + dy * dy);
  if (len <= 0.0f) return;
  const float nx = -dy / len * t * 0.5f;
  const float ny = dx / len * t * 0.5f;
  tri({x0 + nx, y0 + ny}, {x1 + nx, y1 + ny}, {x1 - nx, y1 - ny}, c);
  tri({x0 + nx, y0 + ny}, {x1 - nx, y1 - ny}, {x0 - nx, y0 - ny}, c);
}

void Canvas::dashedLine(float x0, float y, float x1, float t, float dash, float gap, Color c) {
  for (float x = x0; x < x1; x += dash + gap) rect(x, y - t * 0.5f, std::min(dash, x1 - x), t, c);
}

void Canvas::arrow(float x, float y, float length, float head, float t, Color c, bool left) {
  line(x, y, x + length, y, t, c);
  const float tip = left ? x : x + length;
  const float back = left ? tip + head : tip - head;
  line(tip, y, back, y - head * 0.8f, t, c);
  line(tip, y, back, y + head * 0.8f, t, c);
}

void Canvas::notched(const Notch& n, Color c) {
  roundRect(n.x, n.y, n.tab, n.step, n.r, n.r, 0.0f, 0.0f, c);
  roundRect(n.x, n.y + n.step, n.w, n.h - n.step, 0.0f, n.r, n.r, n.r, c);
  scratch_.clear();
  corner(scratch_, n.x + n.tab + n.r, n.y + n.step - n.r, n.r, 180.0f, 90.0f);
  const Pt pivot{n.x + n.tab, n.y + n.step};
  for (size_t i = 0; i + 1 < scratch_.size(); ++i) tri(pivot, scratch_[i], scratch_[i + 1], c);
}

void Canvas::notchPoints(std::vector<Pt>& out, const Notch& n) const {
  out.clear();
  corner(out, n.x + n.r, n.y + n.r, n.r, 180.0f, 270.0f);
  corner(out, n.x + n.tab - n.r, n.y + n.r, n.r, 270.0f, 360.0f);
  corner(out, n.x + n.tab + n.r, n.y + n.step - n.r, n.r, 180.0f, 90.0f);
  corner(out, n.x + n.w - n.r, n.y + n.step + n.r, n.r, 270.0f, 360.0f);
  corner(out, n.x + n.w - n.r, n.y + n.h - n.r, n.r, 0.0f, 90.0f);
  corner(out, n.x + n.r, n.y + n.h - n.r, n.r, 90.0f, 180.0f);
}

void Canvas::notchedStroke(const Notch& n, float t, Color c) {
  notchPoints(scratch_, n);
  strokePolygon(scratch_, t, c);
}

void Canvas::strokePolygon(const std::vector<Pt>& pts, float t, Color c) {
  const size_t n = pts.size();
  for (size_t i = 0; i < n; ++i) {
    const Pt& a = pts[i];
    const Pt& b = pts[(i + 1) % n];
    line(a.x, a.y, b.x, b.y, t, c);
  }
}

void Canvas::dashedPolygon(const std::vector<Pt>& pts, float t, float dash, float gap, Color c) {
  const size_t n = pts.size();
  bool on = true;
  float phase = 0.0f;
  for (size_t i = 0; i < n; ++i) {
    const Pt a = pts[i];
    const Pt b = pts[(i + 1) % n];
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len <= 0.0f) continue;
    float pos = 0.0f;
    while (pos < len) {
      const float span = on ? dash : gap;
      const float step = std::min(span - phase, len - pos);
      if (on) {
        const float u0 = pos / len;
        const float u1 = (pos + step) / len;
        line(a.x + dx * u0, a.y + dy * u0, a.x + dx * u1, a.y + dy * u1, t, c);
      }
      pos += step;
      phase += step;
      if (phase >= span) {
        phase = 0.0f;
        on = !on;
      }
    }
  }
}

void Canvas::image(int tex, float x, float y, float w, float h, Color tint) {
  if (tex < 0) return;
  flush();
  const TexQuad q{x, y, x + w, y + h, 0.0f, 0.0f, 1.0f, 1.0f};
  renderer_.drawQuads(tex, &q, 1, tint);
}

void Canvas::tiled(int tex, float x, float y, float w, float h, float tile, Color tint) {
  if (tex < 0 || tile <= 0.0f) return;
  flush();
  quads_.clear();
  for (float ty = y; ty < y + h; ty += tile) {
    const float th = std::min(tile, y + h - ty);
    for (float tx = x; tx < x + w; tx += tile) {
      const float tw = std::min(tile, x + w - tx);
      quads_.push_back({tx, ty, tx + tw, ty + th, 0.0f, 0.0f, tw / tile, th / tile});
    }
  }
  renderer_.drawQuads(tex, quads_.data(), static_cast<int>(quads_.size()), tint);
}

const Canvas::SizedFont* Canvas::find(FontId font, int size) const {
  const SizedFont* best = nullptr;
  int bestDiff = 1 << 30;
  for (const SizedFont& f : fonts_) {
    if (f.id != font) continue;
    const int diff = std::abs(f.size - size);
    if (diff < bestDiff) {
      best = &f;
      bestDiff = diff;
    }
  }
  return best;
}

float Canvas::measure(const SizedFont& font, const std::string& s) const {
  float w = 0.0f;
  size_t i = 0;
  while (i < s.size()) w += font.glyphs[static_cast<size_t>(glyphIndex(nextCodepoint(s, i)))].advance;
  return w;
}

float Canvas::textWidth(FontId font, int size, const std::string& s) const {
  const SizedFont* f = find(font, size);
  return f ? measure(*f, s) : 0.0f;
}

std::string Canvas::fit(FontId font, int size, const std::string& s, float maxWidth) const {
  if (textWidth(font, size, s) <= maxWidth) return s;
  std::string cut = s;
  while (!cut.empty() && textWidth(font, size, cut + "..") > maxWidth) cut.pop_back();
  return cut + "..";
}

float Canvas::text(FontId font, int size, float x, float baseline, Color c, const std::string& s, Align align) {
  const SizedFont* f = find(font, size);
  if (!f || fontTexture_ < 0 || s.empty()) return 0.0f;
  const float w = measure(*f, s);
  float pen = align == Align::Left ? x : align == Align::Center ? x - w * 0.5f : x - w;
  pen = std::round(pen);
  const float by = std::round(baseline);

  quads_.clear();
  size_t i = 0;
  while (i < s.size()) {
    const Glyph& g = f->glyphs[static_cast<size_t>(glyphIndex(nextCodepoint(s, i)))];
    if (g.xoff2 > g.xoff && g.yoff2 > g.yoff) {
      const float gx = std::round(pen + g.xoff);
      const float gy = std::round(by + g.yoff);
      quads_.push_back({gx, gy, gx + (g.xoff2 - g.xoff), gy + (g.yoff2 - g.yoff), g.s0, g.t0, g.s1, g.t1});
    }
    pen += g.advance;
  }
  if (!quads_.empty()) {
    flush();
    renderer_.drawQuads(fontTexture_, quads_.data(), static_cast<int>(quads_.size()), c);
  }
  return w;
}

}
