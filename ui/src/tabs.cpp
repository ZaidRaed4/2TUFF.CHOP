#include "tuff/ui/tabs.h"

#include "tuff/ui/style.h"

namespace tuff::ui {

namespace {

constexpr float kPad = 3.0f;
constexpr float kGap = 2.0f;
constexpr float kInner = 14.0f;
constexpr float kHeight = 36.0f;
constexpr int kSize = 13;

float buttonWidth(const Canvas& c, int i) {
  return c.textWidth(FontId::Display, kSize, tabName(static_cast<Tab>(i))) + kInner * 2.0f;
}

}

const char* tabName(Tab tab) {
  switch (tab) {
    case Tab::Pads: return "PADS";
    case Tab::Seq: return "SEQ";
    case Tab::Song: return "SONG";
    case Tab::Mix: return "MIX";
  }
  return "";
}

float TabBar::width(const Canvas& c) {
  float w = kPad * 2.0f + kGap * static_cast<float>(kCount - 1);
  for (int i = 0; i < kCount; ++i) w += buttonWidth(c, i);
  return w;
}

void TabBar::draw(Canvas& c, float x, float midY, Tab active) {
  const float total = width(c);
  c.roundRect(x, midY - kHeight * 0.5f, total, kHeight, kHeight * 0.5f, kCard);
  float bx = x + kPad;
  const float bh = kHeight - kPad * 2.0f;
  for (int i = 0; i < kCount; ++i) {
    const float bw = buttonWidth(c, i);
    const bool on = static_cast<Tab>(i) == active;
    if (on) c.roundRect(bx, midY - bh * 0.5f, bw, bh, bh * 0.5f, kInk);
    c.text(FontId::Display, kSize, bx + bw * 0.5f, centerBaseline(midY, kSize), on ? kCard : kInk,
           tabName(static_cast<Tab>(i)), Align::Center);
    x_[static_cast<size_t>(i)] = bx;
    w_[static_cast<size_t>(i)] = bw;
    bx += bw + kGap;
  }
  midY_ = midY;
  drawn_ = true;
}

int TabBar::hit(float x, float y) const {
  if (!drawn_ || y < midY_ - kHeight * 0.5f - 6.0f || y > midY_ + kHeight * 0.5f + 6.0f) return -1;
  for (int i = 0; i < kCount; ++i) {
    if (x >= x_[static_cast<size_t>(i)] - kGap && x < x_[static_cast<size_t>(i)] + w_[static_cast<size_t>(i)] + kGap) return i;
  }
  return -1;
}

}
