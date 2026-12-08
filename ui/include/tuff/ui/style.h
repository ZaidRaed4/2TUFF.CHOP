#pragma once

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <string>

#include "tuff/engine.h"
#include "tuff/ui/canvas.h"

namespace tuff::ui {

enum class Button : uint8_t { Cross, Circle, Triangle, Square, L, R, Up, Down, Left, Right, Select, Start };

inline constexpr Color kBg = rgb(0x8e8e8c);
inline constexpr Color kCard = rgb(0xefefec);
inline constexpr Color kInk = rgb(0x111111);
inline constexpr Color kMuted = rgb(0x555555);
inline constexpr Color kFaint = rgb(0x111111, 70);
inline constexpr Color kHit = rgb(0x5c5c5a);
inline constexpr Color kRec = rgb(0xc8321e);
inline constexpr Color kWhite = rgb(0xffffff);
inline constexpr Color kOnInk = rgb(0xc9c9c4);
inline constexpr Color kSleeveFill = rgb(0xffffff, 31);
inline constexpr Color kSleeveLine = rgb(0xffffff, 140);
inline constexpr Color kSleeveRing = rgb(0xffffff, 128);
inline constexpr Color kDash = rgb(0x111111, 115);
inline constexpr Color kEmptyLine = rgb(0x111111, 150);
inline constexpr Color kScrim = rgb(0x111111, 140);

inline float centerBaseline(float centerY, int size) { return centerY + static_cast<float>(size) * 0.36f; }

inline std::string upper(std::string s) {
  for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
  return s;
}

inline std::string fmt(const char* f, double v) {
  char buf[48];
  std::snprintf(buf, sizeof(buf), f, v);
  return buf;
}

inline std::string fmti(const char* f, int v) {
  char buf[48];
  std::snprintf(buf, sizeof(buf), f, v);
  return buf;
}

inline std::string barPosition(double tick) {
  const int t = tick > 0.0 ? static_cast<int>(tick) : 0;
  return fmti("%d.", t / kTicksPerBar + 1) + fmti("%d.", (t % kTicksPerBar) / kPpq + 1) +
         fmti("%d", (t % kPpq) / (kPpq / 4) + 1);
}

inline void upDownIcon(Canvas& c, float x, float y, float s, Color col) {
  c.line(x, y + s * 0.3f, x + s * 0.5f, y, 1.6f, col);
  c.line(x + s * 0.5f, y, x + s, y + s * 0.3f, 1.6f, col);
  c.line(x, y + s * 0.7f, x + s * 0.5f, y + s, 1.6f, col);
  c.line(x + s * 0.5f, y + s, x + s, y + s * 0.7f, 1.6f, col);
}

inline void crossIcon(Canvas& c, float x, float y, float s, Color col) {
  c.line(x, y, x + s, y + s, 1.6f, col);
  c.line(x + s, y, x, y + s, 1.6f, col);
}

inline void triangleIcon(Canvas& c, float x, float y, float s, Color col) {
  c.line(x, y + s, x + s * 0.5f, y, 1.6f, col);
  c.line(x + s * 0.5f, y, x + s, y + s, 1.6f, col);
  c.line(x + s, y + s, x, y + s, 1.6f, col);
}

inline void circleIcon(Canvas& c, float x, float y, float s, Color col, Color fill) {
  c.circle(x + s * 0.5f, y + s * 0.5f, s * 0.5f + 0.4f, col);
  c.circle(x + s * 0.5f, y + s * 0.5f, s * 0.5f - 1.2f, fill);
}

inline void squareIcon(Canvas& c, float x, float y, float s, Color col) { c.roundRectStroke(x, y, s, s, 1.0f, 1.6f, col); }

inline void drawPlayButton(Canvas& c, float x, float midY, bool playing) {
  c.roundRect(x, midY - 17.0f, 96.0f, 34.0f, 17.0f, kInk);
  if (playing) {
    c.rect(x + 18.0f, midY - 5.0f, 10.0f, 10.0f, kCard);
    c.text(FontId::MonoBold, 12, x + 36.0f, centerBaseline(midY, 12), kCard, "STOP");
  } else {
    c.line(x + 19.0f, midY - 6.0f, x + 19.0f, midY + 6.0f, 2.0f, kCard);
    c.line(x + 19.0f, midY - 6.0f, x + 29.0f, midY, 2.0f, kCard);
    c.line(x + 19.0f, midY + 6.0f, x + 29.0f, midY, 2.0f, kCard);
    c.text(FontId::MonoBold, 12, x + 36.0f, centerBaseline(midY, 12), kCard, "PLAY");
  }
}

inline constexpr float kBounceButtonW = 104.0f;

inline void drawBounceButton(Canvas& c, float x, float midY) {
  c.roundRectStroke(x, midY - 17.0f, kBounceButtonW, 34.0f, 17.0f, 1.5f, kInk);
  const float ix = x + 17.0f;
  c.line(ix + 6.0f, midY - 7.0f, ix + 6.0f, midY + 2.0f, 1.6f, kInk);
  c.line(ix + 2.0f, midY - 2.0f, ix + 6.0f, midY + 2.0f, 1.6f, kInk);
  c.line(ix + 10.0f, midY - 2.0f, ix + 6.0f, midY + 2.0f, 1.6f, kInk);
  c.line(ix, midY + 3.0f, ix, midY + 6.0f, 1.6f, kInk);
  c.line(ix, midY + 6.0f, ix + 12.0f, midY + 6.0f, 1.6f, kInk);
  c.line(ix + 12.0f, midY + 6.0f, ix + 12.0f, midY + 3.0f, 1.6f, kInk);
  c.text(FontId::MonoBold, 12, x + 38.0f, centerBaseline(midY, 12), kInk, "BOUNCE");
}

inline void drawSleeveCard(Canvas& c, float x, float y, float w, float h, float r) {
  c.roundRect(x - 7.0f, y - 7.0f, w + 14.0f, h + 14.0f, r + 7.0f, kSleeveFill);
  c.roundRectStroke(x - 7.0f, y - 7.0f, w + 14.0f, h + 14.0f, r + 7.0f, 1.0f, kSleeveRing);
}

}
