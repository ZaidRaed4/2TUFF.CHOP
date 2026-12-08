#pragma once

#include <cstdint>
#include <string>

#include "tuff/engine.h"
#include "tuff/sequencer.h"
#include "tuff/ui/canvas.h"
#include "tuff/ui/style.h"

namespace tuff::ui {

class SeqScreen {
public:
  enum class Action { None, Back, Bounce };

  SeqScreen(Engine& engine, Sequencer& sequencer);

  void open(int bank, int selectedPad);
  void draw(Canvas& c, uint32_t frame);
  Action touchDown(int id, float x, float y);
  void touchMove(int id, float x, float y);
  void touchUp(int id);
  Action buttonDown(Button b);
  void buttonUp(Button b);
  int selected() const { return selected_; }
  std::string consumeMessage();

private:
  enum Tile { Bars, Bpm, Swing, Quant, Click, CountIn, kTileCount };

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
    bool audition = false;
  };

  void adjust(int tile, int steps);
  bool isEnum(int tile) const;
  int enumCount(int tile) const;
  int enumIndex(int tile) const;
  float ratio(int tile) const;
  std::string valueText(int tile) const;
  void selectPad(int pad);
  void audition(bool on);
  int pageCount() const;
  void clampPage();
  bool showsPlayhead() const;

  void drawTop(Canvas& c);
  void drawGrid(Canvas& c);
  void drawTiles(Canvas& c);

  Engine& engine_;
  Sequencer& seq_;
  int bank_ = 0;
  int selected_ = 0;
  int page_ = 0;
  uint32_t manualPageFrame_ = 0;
  int focus_ = 1;
  Drag drag_;
  int repeatDir_ = 0;
  uint32_t repeatFrame_ = 0;
  uint32_t clearArmFrame_ = 0;
  bool clearArmed_ = false;
  bool auditioning_ = false;
  uint32_t frame_ = 0;
  std::string message_;

  Rect seqPrevRect_;
  Rect seqNextRect_;
  Rect recRect_;
  Rect playRect_;
  Rect bounceRect_;
  Rect pagePrevRect_;
  Rect pageNextRect_;
  Rect rowsRect_;
  Rect gridRect_;
  Rect labelsRect_;
  Rect tileRects_[kTileCount];
};

}
