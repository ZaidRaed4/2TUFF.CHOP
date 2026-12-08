#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "tuff/engine.h"
#include "tuff/sequencer.h"
#include "tuff/ui/canvas.h"
#include "tuff/ui/style.h"

namespace tuff::ui {

class MixScreen {
public:
  enum class Action { None, Back, Bounce };

  MixScreen(Engine& engine, Sequencer& sequencer);

  void open(int bank, int selectedPad);
  void draw(Canvas& c, uint32_t frame);
  Action touchDown(int id, float x, float y);
  void touchMove(int id, float x, float y);
  void touchUp(int id);
  Action buttonDown(Button b);
  void buttonUp(Button b);
  int selected() const { return selected_; }
  bool consumeChanged();

private:
  static constexpr int kMaster = -1;

  enum class DragKind { None, Level, Pan };
  enum class Hold { None, Level, Pan };

  struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    bool hit(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  };

  struct Drag {
    int id = -1;
    int target = 0;
    DragKind kind = DragKind::None;
    float startX = 0.0f;
    float startY = 0.0f;
    float startValue = 0.0f;
  };

  struct Meter {
    float level = -100.0f;
    float peak = -100.0f;
    uint32_t peakFrame = 0;
  };

  void select(int pad);
  void setLevel(int pad, float db);
  void setPan(int pad, float pan);
  void toggleMute(int pad);
  void toggleSolo(int pad);
  void audition(bool on);
  void updateMeters();
  void stepMeter(Meter& m, float linear);
  bool anySolo() const;
  bool audible(int pad) const;

  void drawTop(Canvas& c);
  void drawCard(Canvas& c);
  void drawStrip(Canvas& c, int local);
  void drawMaster(Canvas& c);

  Engine& engine_;
  Sequencer& seq_;
  int bank_ = 0;
  int selected_ = 0;
  Drag drag_;
  Hold hold_ = Hold::None;
  int holdDir_ = 0;
  uint32_t holdFrame_ = 0;
  uint32_t frame_ = 0;
  uint32_t lastTapFrame_ = 0;
  int lastTapTarget_ = -100;
  DragKind lastTapKind_ = DragKind::None;
  bool auditioning_ = false;
  bool changed_ = false;
  uint32_t clipUntil_ = 0;
  float masterPeakDb_ = -100.0f;
  std::array<Meter, Engine::kPads> meters_{};
  Meter masterL_;
  Meter masterR_;

  Rect playRect_;
  Rect bounceRect_;
  std::array<Rect, Engine::kBanks> bankRects_{};
  Rect clipRect_;
};

}
