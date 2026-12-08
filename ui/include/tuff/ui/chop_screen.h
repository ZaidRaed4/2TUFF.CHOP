#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "tuff/engine.h"
#include "tuff/ui/canvas.h"
#include "tuff/ui/style.h"

namespace tuff::ui {

class ChopScreen {
public:
  enum class Action { None, Back, Chopped };

  explicit ChopScreen(Engine& engine);

  void open(int pad);
  void draw(Canvas& c, uint32_t frame);
  Action touchDown(int id, float x, float y);
  void touchMove(int id, float x, float y);
  void touchUp(int id);
  Action buttonDown(Button b);
  void auditionSlice(int index);

  int chopBank() const { return chopBank_; }
  int chopCount() const { return chopCount_; }
  int sliceCount() const { return static_cast<int>(markers_.size()); }

private:
  enum class Mode { Threshold, Regions, Manual };

  struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    bool hit(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  };

  struct Drag {
    enum Kind { None, Slider, Marker, Tap, Pan, Overview };
    int id = -1;
    Kind kind = None;
    int marker = -1;
    float startX = 0.0f;
    float startY = 0.0f;
    uint32_t startFrame = 0;
    bool moved = false;
    size_t origin = 0;
    double startView = 0.0;
  };

  struct Finger {
    int id = -1;
    float x = 0.0f;
  };

  struct Pinch {
    bool active = false;
    float startDist = 1.0f;
    double startLen = 0.0;
    double anchor = 0.0;
  };

  void rebuild();
  void setMode(Mode m);
  void setSlices(int n);
  void setSensitivity(int s);
  void toggleSnap();
  void selectSlice(int index, bool follow = true);
  bool addMarker(size_t frame);
  size_t snapped(size_t frame) const;
  size_t snappedNear(size_t frame) const;
  double minView() const;
  void setView(double start, double len);
  void zoomCentered(double factor);
  void scrollBy(double fraction);
  void ensureVisible(size_t frame);
  void buildPeakCache();
  void updatePeaks();
  float levelBetween(size_t a, size_t b) const;
  void startPinch();
  void updatePinch();
  void cancelWaveGesture();
  void tapWave(float x);
  int zoomFactor() const;
  size_t minGap() const;
  size_t frames() const;
  size_t sliceStart(int i) const;
  size_t sliceEnd(int i) const;
  int sliceAt(size_t frame) const;
  size_t frameAtX(float x) const;
  float xAtFrame(size_t frame) const;
  bool bankEmpty(int bank) const;
  Action requestChop();
  Action commitChop(int bank);

  void drawTop(Canvas& c);
  void drawCard(Canvas& c);
  void drawControls(Canvas& c);
  void drawConfirm(Canvas& c);

  Engine& engine_;
  int pad_ = -1;
  int sampleIndex_ = -1;
  const Sample* sample_ = nullptr;
  Mode mode_ = Mode::Threshold;
  int sensitivity_ = 60;
  int slices_ = 16;
  bool snap_ = true;
  std::vector<size_t> markers_;
  int selected_ = 0;
  std::vector<float> peaks_;
  std::vector<float> overview_;
  std::vector<float> fine_;
  float globalPeak_ = 1.0f;
  double viewStart_ = 0.0;
  double viewLen_ = 1.0;
  bool peaksDirty_ = true;
  Finger fingers_[2];
  Pinch pinch_;
  uint32_t lastOverviewTap_ = 0;
  bool confirm_ = false;
  int confirmBank_ = -1;
  int chopBank_ = -1;
  int chopCount_ = 0;
  Drag drag_;
  uint32_t frame_ = 0;

  Rect backRect_;
  Rect modeRects_[3];
  Rect minusRect_;
  Rect plusRect_;
  Rect toggleRect_;
  Rect chopRect_;
  Rect sliderRect_;
  Rect waveRect_;
  Rect zoomOutRect_;
  Rect zoomInRect_;
  Rect overviewRect_;
  Rect yesRect_;
  Rect noRect_;
};

}
