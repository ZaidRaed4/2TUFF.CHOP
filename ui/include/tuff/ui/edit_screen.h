#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "tuff/engine.h"
#include "tuff/ui/canvas.h"
#include "tuff/ui/style.h"

namespace tuff::ui {

class EditScreen {
public:
  enum class Action { None, Back, Deleted };

  explicit EditScreen(Engine& engine);

  void open(int pad);
  void draw(Canvas& c, uint32_t frame);
  Action touchDown(int id, float x, float y);
  void touchMove(int id, float x, float y);
  void touchUp(int id);
  Action buttonDown(Button b);
  void buttonUp(Button b);
  bool consumeChanged();
  int pad() const { return pad_; }
  std::string consumeMessage();

private:
  enum Param { Tune, Volume, Pan, Attack, Decay, Release, Mode, Reverse, Filter, Cutoff, Reso, Choke, kParamCount };

  struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    bool hit(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  };

  struct Drag {
    enum Kind { None, Start, End, Tile };
    int id = -1;
    Kind kind = None;
    int tile = -1;
    float startX = 0.0f;
    int applied = 0;
  };

  void adjust(int param, int steps);
  void commit();
  void rebuildView();
  bool isEnum(int param) const;
  bool enabled(int param) const;
  int enumCount(int param) const;
  int enumIndex(int param) const;
  float ratio(int param) const;
  bool centered(int param) const;
  std::string valueText(int param) const;
  size_t frameAtX(float x) const;
  float xAtFrame(size_t frame) const;
  void audition(bool on);
  int bankLoadedCount() const;
  Action deletePad();
  Action clearBank();

  void drawTop(Canvas& c);
  void drawTrim(Canvas& c);
  void drawTiles(Canvas& c);
  void drawConfirm(Canvas& c);

  Engine& engine_;
  int pad_ = -1;
  const Sample* sample_ = nullptr;
  int focus_ = 0;
  bool changed_ = false;
  size_t viewStart_ = 0;
  size_t viewEnd_ = 0;
  std::vector<float> peaks_;
  Drag drag_;
  int repeatDir_ = 0;
  uint32_t repeatFrame_ = 0;
  uint32_t frame_ = 0;
  bool auditioning_ = false;
  bool confirm_ = false;
  std::string message_;

  Rect backRect_;
  Rect deleteRect_;
  Rect waveRect_;
  Rect tileRects_[kParamCount];
  Rect deletePadRect_;
  Rect clearBankRect_;
  Rect cancelRect_;
};

}
