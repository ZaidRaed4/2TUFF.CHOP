#pragma once

#include <array>
#include <cstdint>
#include <utility>
#include <vector>

#include "tuff/engine.h"
#include "tuff/ui/canvas.h"

namespace tuff::ui {

class PadsScreen {
public:
  explicit PadsScreen(Engine& engine);

  void init(Canvas& canvas);
  void draw(Canvas& canvas);

  void touchDown(int id, float x, float y);
  void touchUp(int id);
  void padDown(int localPad, int id);
  void padUp(int id);
  void playSelected(int id);
  void bankPrev();
  void bankNext();

  static constexpr int kSelectedTouchId = -2;

private:
  struct PadView {
    std::vector<float> mini;
    std::vector<float> code;
    std::vector<int> widths;
  };

  int padAt(float x, float y) const;
  void drawCard(Canvas& c);
  void drawTopStrip(Canvas& c);
  void drawPads(Canvas& c);

  Engine& engine_;
  int bank_ = 0;
  int selected_ = 2;
  uint32_t frame_ = 1000;
  std::array<std::pair<int, int>, 16> touches_{};
  std::array<PadView, Engine::kPads> views_{};
  std::array<uint32_t, Engine::kPads> hitFrame_{};
  int grainTex_ = -1;
  int artTex_ = -1;
  int greenTex_ = -1;
};

}
