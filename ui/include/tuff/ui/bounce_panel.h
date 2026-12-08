#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "tuff/bounce.h"
#include "tuff/engine.h"
#include "tuff/library.h"
#include "tuff/sequencer.h"
#include "tuff/ui/canvas.h"
#include "tuff/ui/style.h"

namespace tuff::ui {

class BouncePanel {
public:
  enum class Action { None, Chop };

  BouncePanel(Engine& engine, Sequencer& sequencer, std::string dir, std::string exportDir);

  void open(int bank);
  bool visible() const { return visible_; }
  bool recordingLive() const { return !visible_ && bounce_.live(); }
  void stopLive();
  void update();
  void draw(Canvas& c, uint32_t frame);
  void drawBanner(Canvas& c, uint32_t frame);
  bool bannerHit(float x, float y) const;
  Action touchDown(int id, float x, float y);
  Action buttonDown(Button b);
  int resultPad() const { return placed_.pad; }
  bool consumeChanged();

private:
  enum class Phase { Setup, Working, Result, Error };
  enum Row { ToRow, SourceRow, PassesRow, LoopRow, NormalizeRow, StemsRow, kRows };
  static constexpr int kMaxOptions = 4;

  struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    bool hit(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  };

  bool rowEnabled(int row) const;
  int optionCount(int row) const;
  int optionIndex(int row) const;
  std::string optionLabel(int row, int i) const;
  std::string rowHint(int row) const;
  void setOption(int row, int index);
  void change(int row, int dir);
  void moveFocus(int dir);
  bool toFile() const { return settings_.dest == BounceDest::File; }
  bool canGo(std::string& reason) const;
  void go();
  void close();
  void refreshPreview();
  std::string sourceSummary() const;
  std::string destination() const;

  void drawFrame(Canvas& c);
  void drawSetup(Canvas& c);
  void drawWorking(Canvas& c, uint32_t frame);
  void drawResult(Canvas& c);
  void drawError(Canvas& c);
  void drawWave(Canvas& c, const std::vector<float>& peaks, float progress, float y, float h);

  Engine& engine_;
  Sequencer& seq_;
  std::string dir_;
  std::string exportDir_;
  Bounce bounce_;
  BounceSettings settings_;
  Phase phase_ = Phase::Setup;
  bool visible_ = false;
  int bank_ = 0;
  int focus_ = SourceRow;
  bool changed_ = false;
  std::string previewName_;
  int previewPad_ = -1;
  std::string previewBase_;
  int previewStems_ = 0;
  bool resultFile_ = false;
  int resultFiles_ = 0;
  std::string resultBase_;
  std::string resultFirst_;
  Placement placed_;
  std::vector<float> resultPeaks_;
  double resultSeconds_ = 0.0;
  float resultPeakDb_ = 0.0f;
  PlayMode resultMode_ = PlayMode::OneShot;
  std::string error_;

  std::array<std::array<Rect, kMaxOptions>, kRows> optionRects_{};
  std::array<Rect, kRows> rowRects_{};
  Rect goRect_;
  Rect cancelRect_;
  Rect chopRect_;
  Rect doneRect_;
  Rect cardRect_;
  Rect bannerRect_;
};

}
