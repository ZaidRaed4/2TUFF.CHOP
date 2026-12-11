#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "tuff/engine.h"
#include "tuff/sequencer.h"
#include "tuff/ui/canvas.h"

namespace tuff::ui {

class PadsScreen {
public:
  static constexpr int kSelectedTouchId = -2;

  PadsScreen(Engine& engine, Sequencer& sequencer);

  void init(int coverTexture);
  void refreshPad(int pad);
  void draw(Canvas& canvas);

  void touchDown(int id, float x, float y);
  void touchUp(int id);
  void padDown(int localPad, int id);
  void padUp(int id);
  void playSelected(int id);
  void releaseAll();
  void bankPrev();
  void bankNext();
  void focus(int pad);
  void setRepeat(bool on) { repeat_ = on; }
  bool consumeChanged();
  bool coverHit(float x, float y) const;
  int selected() const { return selected_; }
  int bank() const { return bank_; }

private:
  struct PadView {
    std::vector<float> mini;
    std::vector<float> code;
    std::vector<int> widths;
  };

  struct Touch {
    int id = -1;
    int pad = -1;
    bool repeat = false;
  };

  int padAt(float x, float y) const;
  int chipAt(float x, float y) const;
  void tapChip(int chip);
  void drawCard(Canvas& c);
  void drawTopStrip(Canvas& c);
  void drawPads(Canvas& c);

  Engine& engine_;
  Sequencer& seq_;
  int bank_ = 0;
  int selected_ = 2;
  bool repeat_ = false;
  bool changed_ = false;
  uint32_t frame_ = 1000;
  std::array<Touch, 16> touches_{};
  std::array<PadView, Engine::kPads> views_{};
  std::array<uint32_t, Engine::kPads> hitFrame_{};
  int coverTex_ = -1;
};

}
