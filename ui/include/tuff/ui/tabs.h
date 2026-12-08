#pragma once

#include <array>
#include <cstdint>

#include "tuff/ui/canvas.h"

namespace tuff::ui {

enum class Tab : uint8_t { Pads, Seq, Song, Mix };

const char* tabName(Tab tab);

class TabBar {
public:
  static constexpr int kCount = 4;

  static float width(const Canvas& c);
  void draw(Canvas& c, float x, float midY, Tab active);
  int hit(float x, float y) const;

private:
  std::array<float, kCount> x_{};
  std::array<float, kCount> w_{};
  float midY_ = 0.0f;
  bool drawn_ = false;
};

}
