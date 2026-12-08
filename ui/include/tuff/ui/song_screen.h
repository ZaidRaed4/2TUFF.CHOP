#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "tuff/engine.h"
#include "tuff/sequencer.h"
#include "tuff/ui/canvas.h"
#include "tuff/ui/style.h"

namespace tuff::ui {

class SongScreen {
public:
  enum class Action { None, Back, Bounce };

  SongScreen(Engine& engine, Sequencer& sequencer);

  void open();
  void draw(Canvas& c, uint32_t frame);
  Action touchDown(int id, float x, float y);
  void touchMove(int id, float x, float y);
  void touchUp(int id);
  Action buttonDown(Button b);
  void buttonUp(Button b);
  std::string consumeMessage();

private:
  enum Tile { SeqTile, Repeats, StepLength, SongLength, Loop, Bpm, kTileCount };
  enum Hold { HoldNone, HoldSeq, HoldRepeats };
  static constexpr int kSlots = 10;

  struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    bool hit(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  };

  struct Drag {
    int id = -1;
    int tile = -1;
    float startX = 0.0f;
    int applied = 0;
    bool moved = false;
  };

  int count() const;
  void select(int step);
  void changeSeq(int delta);
  void changeRepeats(int delta);
  void insert();
  void append();
  void remove();
  void adjust(int tile, int steps);
  float ratio(int tile) const;
  std::string valueText(int tile) const;
  std::string subText(int tile) const;
  bool isSlider(int tile) const;
  double seconds(uint32_t ticks) const;
  float stepProgress(int step) const;

  void drawTop(Canvas& c);
  void drawCard(Canvas& c);
  void drawStrip(Canvas& c);
  void drawTimeline(Canvas& c);
  void drawTiles(Canvas& c);

  Engine& engine_;
  Sequencer& seq_;
  int selected_ = 0;
  int first_ = 0;
  int focus_ = SeqTile;
  Drag drag_;
  Hold hold_ = HoldNone;
  int holdDir_ = 0;
  uint32_t holdFrame_ = 0;
  bool deleteArmed_ = false;
  uint32_t deleteArmFrame_ = 0;
  uint32_t frame_ = 0;
  std::string message_;

  Rect playRect_;
  Rect bounceRect_;
  Rect prevRect_;
  Rect nextRect_;
  Rect timelineRect_;
  std::array<Rect, kSlots> slotRects_{};
  std::array<int, kSlots> slotStep_{};
  std::array<Rect, kTileCount> tileRects_{};
  std::vector<float> segX_;
  std::vector<float> segW_;
};

}
