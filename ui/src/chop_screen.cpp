#include "tuff/ui/chop_screen.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

#include "tuff/slicer.h"

namespace tuff::ui {

namespace {

constexpr float kWaveX = 44.0f;
constexpr float kWaveY = 154.0f;
constexpr float kWaveW = 872.0f;
constexpr float kWaveH = 168.0f;
constexpr int kBars = 174;
constexpr int kMinSlices = 2;
constexpr int kMaxSlices = 16;
constexpr float kSliceFadeMs = 4.0f;
constexpr uint32_t kHoldFrames = 30;
constexpr float kMarkerGrab = 14.0f;
constexpr size_t kSnapRadius = 480;
constexpr float kSliderX = 40.0f;
constexpr float kSliderW = 172.0f;
constexpr float kSliderY = 494.0f;
constexpr float kControlsY = 412.0f;
constexpr float kControlsH = 108.0f;
constexpr size_t kFineFrames = 64;
constexpr double kMinViewSeconds = 0.02;
constexpr float kOverviewY = 352.0f;
constexpr float kOverviewH = 22.0f;
constexpr float kTapSlop = 10.0f;
constexpr uint32_t kDoubleTap = 18;

const char* const kModeNames[3] = {"THRESHOLD", "REGIONS", "MANUAL"};

void plusIcon(Canvas& c, float cx, float cy, float s, Color col) {
  c.rect(cx - s * 0.5f, cy - 1.0f, s, 2.0f, col);
  c.rect(cx - 1.0f, cy - s * 0.5f, 2.0f, s, col);
}

void minusIcon(Canvas& c, float cx, float cy, float s, Color col) { c.rect(cx - s * 0.5f, cy - 1.0f, s, 2.0f, col); }

}

ChopScreen::ChopScreen(Engine& engine) : engine_(engine) {}

size_t ChopScreen::frames() const { return sample_ ? sample_->frames() : 0; }

size_t ChopScreen::minGap() const { return sample_ ? static_cast<size_t>(0.01 * sample_->sampleRate) : 1; }

size_t ChopScreen::sliceStart(int i) const { return markers_[static_cast<size_t>(i)]; }

size_t ChopScreen::sliceEnd(int i) const {
  return i + 1 < static_cast<int>(markers_.size()) ? markers_[static_cast<size_t>(i + 1)] : frames();
}

int ChopScreen::sliceAt(size_t frame) const {
  int index = 0;
  for (size_t i = 0; i < markers_.size(); ++i) {
    if (markers_[i] <= frame) index = static_cast<int>(i);
  }
  return index;
}

size_t ChopScreen::frameAtX(float x) const {
  const double u = std::clamp(static_cast<double>(x - kWaveX) / kWaveW, 0.0, 1.0);
  const double f = viewStart_ + u * viewLen_;
  return std::min(static_cast<size_t>(std::max(0.0, f)), frames() > 0 ? frames() - 1 : 0);
}

float ChopScreen::xAtFrame(size_t frame) const {
  if (frames() == 0 || viewLen_ <= 0.0) return kWaveX;
  return kWaveX + static_cast<float>((static_cast<double>(frame) - viewStart_) / viewLen_) * kWaveW;
}

size_t ChopScreen::snapped(size_t frame) const {
  return snap_ && sample_ ? snapToZeroCrossing(*sample_, frame, kSnapRadius) : frame;
}

size_t ChopScreen::snappedNear(size_t frame) const {
  if (!snap_ || !sample_) return frame;
  const size_t radius = std::clamp(static_cast<size_t>(viewLen_ / kWaveW * 6.0), static_cast<size_t>(4), kSnapRadius);
  return snapToZeroCrossing(*sample_, frame, radius);
}

double ChopScreen::minView() const {
  const double rate = sample_ ? static_cast<double>(sample_->sampleRate) : 48000.0;
  return std::min(static_cast<double>(frames()), std::max(kBars * 4.0, kMinViewSeconds * rate));
}

void ChopScreen::setView(double start, double len) {
  const double total = static_cast<double>(frames());
  len = std::clamp(len, minView(), std::max(total, 1.0));
  start = std::clamp(start, 0.0, std::max(0.0, total - len));
  if (start == viewStart_ && len == viewLen_) return;
  viewStart_ = start;
  viewLen_ = len;
  peaksDirty_ = true;
}

int ChopScreen::zoomFactor() const {
  return viewLen_ > 0.0 ? static_cast<int>(std::lround(static_cast<double>(frames()) / viewLen_)) : 1;
}

void ChopScreen::zoomCentered(double factor) {
  double anchor = viewStart_ + viewLen_ * 0.5;
  if (!markers_.empty()) {
    const double m = static_cast<double>(mode_ == Mode::Manual && selected_ > 0 ? markers_[static_cast<size_t>(selected_)]
                                                                                : sliceStart(selected_));
    if (m >= viewStart_ && m <= viewStart_ + viewLen_) anchor = m;
  }
  const double len = viewLen_ / factor;
  setView(anchor - len * 0.5, len);
}

void ChopScreen::scrollBy(double fraction) { setView(viewStart_ + viewLen_ * fraction, viewLen_); }

void ChopScreen::ensureVisible(size_t frame) {
  const double f = static_cast<double>(frame);
  if (f < viewStart_ || f > viewStart_ + viewLen_ * 0.95) setView(f - viewLen_ * 0.25, viewLen_);
}

void ChopScreen::buildPeakCache() {
  fine_.clear();
  overview_.assign(kBars, 0.0f);
  globalPeak_ = 1.0f;
  if (!sample_) return;
  const size_t n = frames();
  const int ch = sample_->channels;
  const int16_t* d = sample_->data.data();
  fine_.assign((n + kFineFrames - 1) / kFineFrames, 0.0f);
  float top = 0.0f;
  for (size_t f = 0; f < n; ++f) {
    int v = 0;
    for (int k = 0; k < ch; ++k) v = std::max(v, std::abs(static_cast<int>(d[f * static_cast<size_t>(ch) + static_cast<size_t>(k)])));
    float& slot = fine_[f / kFineFrames];
    slot = std::max(slot, static_cast<float>(v) / 32768.0f);
    top = std::max(top, slot);
  }
  globalPeak_ = top > 0.0f ? top : 1.0f;
  for (int i = 0; i < kBars; ++i) {
    const size_t a = n * static_cast<size_t>(i) / kBars;
    const size_t b = std::max(a + 1, n * static_cast<size_t>(i + 1) / kBars);
    overview_[static_cast<size_t>(i)] = levelBetween(a, b);
  }
}

float ChopScreen::levelBetween(size_t a, size_t b) const {
  if (!sample_ || a >= b) return 0.0f;
  float v = 0.0f;
  if (b - a >= kFineFrames * 2) {
    for (size_t i = a / kFineFrames; i < std::min(fine_.size(), (b + kFineFrames - 1) / kFineFrames); ++i) v = std::max(v, fine_[i]);
  } else {
    const int ch = sample_->channels;
    const int16_t* d = sample_->data.data();
    for (size_t f = a; f < std::min(b, frames()); ++f) {
      for (int k = 0; k < ch; ++k) {
        v = std::max(v, static_cast<float>(std::abs(static_cast<int>(d[f * static_cast<size_t>(ch) + static_cast<size_t>(k)]))) / 32768.0f);
      }
    }
  }
  return v / globalPeak_;
}

void ChopScreen::updatePeaks() {
  if (!peaksDirty_) return;
  peaksDirty_ = false;
  peaks_.assign(kBars, 0.0f);
  for (int i = 0; i < kBars; ++i) {
    const size_t a = static_cast<size_t>(viewStart_ + viewLen_ * i / kBars);
    const size_t b = std::max(a + 1, static_cast<size_t>(viewStart_ + viewLen_ * (i + 1) / kBars));
    peaks_[static_cast<size_t>(i)] = levelBetween(a, b);
  }
}

void ChopScreen::open(int pad) {
  pad_ = pad;
  const PadSettings& p = engine_.pad(pad);
  sampleIndex_ = p.sample;
  sample_ = engine_.sample(p.sample);
  confirm_ = false;
  selected_ = 0;
  drag_ = Drag{};
  chopBank_ = -1;
  chopCount_ = 0;
  buildPeakCache();
  viewStart_ = 0.0;
  viewLen_ = std::max(1.0, static_cast<double>(frames()));
  peaksDirty_ = true;
  fingers_[0] = Finger{};
  fingers_[1] = Finger{};
  pinch_ = Pinch{};
  if (mode_ == Mode::Manual) mode_ = Mode::Threshold;
  rebuild();
}

void ChopScreen::rebuild() {
  if (!sample_) {
    markers_ = {0};
    selected_ = 0;
    return;
  }
  if (mode_ == Mode::Threshold) {
    markers_ = detectOnsets(*sample_, sensitivity_, slices_);
  } else if (mode_ == Mode::Regions) {
    markers_ = equalRegions(frames(), slices_);
  }
  for (size_t i = 1; i < markers_.size(); ++i) markers_[i] = snapped(markers_[i]);
  normalizeMarkers(markers_, frames(), minGap());
  selected_ = std::clamp(selected_, 0, static_cast<int>(markers_.size()) - 1);
}

void ChopScreen::setMode(Mode m) {
  if (m == mode_) return;
  mode_ = m;
  if (mode_ != Mode::Manual) rebuild();
}

void ChopScreen::setSlices(int n) {
  if (mode_ == Mode::Manual) return;
  slices_ = std::clamp(n, kMinSlices, kMaxSlices);
  rebuild();
}

void ChopScreen::setSensitivity(int s) {
  if (mode_ != Mode::Threshold) return;
  sensitivity_ = std::clamp(s, 0, 100);
  rebuild();
}

void ChopScreen::toggleSnap() {
  snap_ = !snap_;
  if (mode_ != Mode::Manual) {
    rebuild();
  } else if (snap_) {
    for (size_t i = 1; i < markers_.size(); ++i) markers_[i] = snapped(markers_[i]);
    normalizeMarkers(markers_, frames(), minGap());
    selected_ = std::clamp(selected_, 0, static_cast<int>(markers_.size()) - 1);
  }
}

void ChopScreen::auditionSlice(int index) {
  if (!sample_ || markers_.empty()) return;
  index = std::clamp(index, 0, static_cast<int>(markers_.size()) - 1);
  engine_.preview(sample_, sliceStart(index), sliceEnd(index));
}

void ChopScreen::selectSlice(int index, bool follow) {
  if (markers_.empty()) return;
  selected_ = std::clamp(index, 0, static_cast<int>(markers_.size()) - 1);
  if (follow) ensureVisible(sliceStart(selected_));
  auditionSlice(selected_);
}

bool ChopScreen::addMarker(size_t frame) {
  if (!sample_ || static_cast<int>(markers_.size()) >= kMaxSlices) return false;
  frame = snappedNear(frame);
  const size_t gap = minGap();
  if (frame < gap || frame + gap >= frames()) return false;
  for (size_t m : markers_) {
    const size_t d = m > frame ? m - frame : frame - m;
    if (d < gap) return false;
  }
  markers_.push_back(frame);
  std::sort(markers_.begin(), markers_.end());
  selectSlice(sliceAt(frame), false);
  return true;
}

bool ChopScreen::bankEmpty(int bank) const {
  for (int i = 0; i < Engine::kPadsPerBank; ++i) {
    if (engine_.padLoaded(bank * Engine::kPadsPerBank + i)) return false;
  }
  return true;
}

ChopScreen::Action ChopScreen::requestChop() {
  if (!sample_ || markers_.empty()) return Action::None;
  for (int b = 0; b < Engine::kBanks; ++b) {
    if (bankEmpty(b)) return commitChop(b);
  }
  confirmBank_ = (pad_ / Engine::kPadsPerBank + 1) % Engine::kBanks;
  confirm_ = true;
  return Action::None;
}

ChopScreen::Action ChopScreen::commitChop(int bank) {
  confirm_ = false;
  if (!sample_) return Action::None;
  engine_.stopPreview();

  std::string prefix;
  for (char ch : upper(engine_.pad(pad_).name)) {
    if (std::isalnum(static_cast<unsigned char>(ch))) prefix.push_back(ch);
    if (prefix.size() == 4) break;
  }
  if (prefix.empty()) prefix = "SL";

  const int count = std::min(static_cast<int>(markers_.size()), Engine::kPadsPerBank);
  for (int i = 0; i < Engine::kPadsPerBank; ++i) {
    const int pad = bank * Engine::kPadsPerBank + i;
    PadSettings& p = engine_.pad(pad);
    p = PadSettings{};
    if (i < count) {
      p.name = prefix + "." + std::to_string(i + 1);
      p.sample = sampleIndex_;
      p.start = sliceStart(i);
      p.end = sliceEnd(i);
      p.fadeMs = kSliceFadeMs;
    }
    engine_.commitPad(pad);
  }
  chopBank_ = bank;
  chopCount_ = count;
  return Action::Chopped;
}

ChopScreen::Action ChopScreen::touchDown(int id, float x, float y) {
  if (confirm_) {
    if (yesRect_.hit(x, y)) return commitChop(confirmBank_);
    if (noRect_.hit(x, y)) confirm_ = false;
    return Action::None;
  }
  if (backRect_.hit(x, y)) return Action::Back;
  for (int m = 0; m < 3; ++m) {
    if (modeRects_[m].hit(x, y)) {
      setMode(static_cast<Mode>(m));
      return Action::None;
    }
  }
  if (minusRect_.hit(x, y)) {
    setSlices(slices_ - 1);
    return Action::None;
  }
  if (plusRect_.hit(x, y)) {
    setSlices(slices_ + 1);
    return Action::None;
  }
  if (toggleRect_.hit(x, y)) {
    toggleSnap();
    return Action::None;
  }
  if (chopRect_.hit(x, y)) return requestChop();
  if (zoomInRect_.hit(x, y)) {
    zoomCentered(2.0);
    return Action::None;
  }
  if (zoomOutRect_.hit(x, y)) {
    zoomCentered(0.5);
    return Action::None;
  }
  if (mode_ == Mode::Threshold && sliderRect_.hit(x, y)) {
    drag_ = Drag{};
    drag_.id = id;
    drag_.kind = Drag::Slider;
    touchMove(id, x, y);
    return Action::None;
  }
  if (overviewRect_.hit(x, y) && sample_) {
    if (frame_ - lastOverviewTap_ <= kDoubleTap) {
      setView(0.0, static_cast<double>(frames()));
      lastOverviewTap_ = 0;
      return Action::None;
    }
    lastOverviewTap_ = frame_;
    drag_ = Drag{};
    drag_.id = id;
    drag_.kind = Drag::Overview;
    touchMove(id, x, y);
    return Action::None;
  }
  if (waveRect_.hit(x, y) && sample_) {
    if (fingers_[0].id >= 0 && fingers_[1].id < 0 && fingers_[0].id != id) {
      fingers_[1] = Finger{id, x};
      startPinch();
      return Action::None;
    }
    if (fingers_[0].id >= 0) return Action::None;
    fingers_[0] = Finger{id, x};
    if (mode_ == Mode::Manual) {
      int nearest = -1;
      float best = kMarkerGrab;
      for (size_t i = 1; i < markers_.size(); ++i) {
        const float d = std::fabs(xAtFrame(markers_[i]) - x);
        if (d <= best) {
          best = d;
          nearest = static_cast<int>(i);
        }
      }
      if (nearest > 0) {
        drag_ = Drag{};
        drag_.id = id;
        drag_.kind = Drag::Marker;
        drag_.marker = nearest;
        drag_.startX = x;
        drag_.startFrame = frame_;
        drag_.origin = markers_[static_cast<size_t>(nearest)];
        selected_ = nearest;
        return Action::None;
      }
    }
    drag_ = Drag{};
    drag_.id = id;
    drag_.kind = Drag::Tap;
    drag_.startX = x;
    drag_.startY = y;
    drag_.startView = viewStart_;
  }
  return Action::None;
}

void ChopScreen::cancelWaveGesture() {
  if (drag_.kind == Drag::Marker && drag_.marker > 0 && drag_.marker < static_cast<int>(markers_.size())) {
    markers_[static_cast<size_t>(drag_.marker)] = drag_.origin;
  }
  if (drag_.kind == Drag::Marker || drag_.kind == Drag::Tap || drag_.kind == Drag::Pan) drag_ = Drag{};
}

void ChopScreen::startPinch() {
  cancelWaveGesture();
  const float mid = (fingers_[0].x + fingers_[1].x) * 0.5f;
  pinch_.active = true;
  pinch_.startDist = std::max(20.0f, std::fabs(fingers_[1].x - fingers_[0].x));
  pinch_.startLen = viewLen_;
  pinch_.anchor = viewStart_ + static_cast<double>(mid - kWaveX) / kWaveW * viewLen_;
}

void ChopScreen::updatePinch() {
  const float dist = std::max(20.0f, std::fabs(fingers_[1].x - fingers_[0].x));
  const float mid = (fingers_[0].x + fingers_[1].x) * 0.5f;
  const double len = std::clamp(pinch_.startLen * pinch_.startDist / dist, minView(), static_cast<double>(frames()));
  setView(pinch_.anchor - static_cast<double>(mid - kWaveX) / kWaveW * len, len);
}

void ChopScreen::tapWave(float x) {
  const size_t f = frameAtX(x);
  if (mode_ == Mode::Manual && addMarker(f)) return;
  selectSlice(sliceAt(f), false);
}

void ChopScreen::touchMove(int id, float x, float y) {
  for (Finger& fg : fingers_) {
    if (fg.id == id) fg.x = x;
  }
  if (pinch_.active && (fingers_[0].id == id || fingers_[1].id == id)) {
    updatePinch();
    return;
  }
  if (drag_.id != id) return;
  if (drag_.kind == Drag::Slider) {
    const int s = static_cast<int>(std::lround((x - kSliderX) / kSliderW * 100.0f));
    if (std::clamp(s, 0, 100) != sensitivity_) setSensitivity(s);
    return;
  }
  if (drag_.kind == Drag::Overview) {
    const double u = std::clamp(static_cast<double>(x - kWaveX) / kWaveW, 0.0, 1.0);
    setView(u * static_cast<double>(frames()) - viewLen_ * 0.5, viewLen_);
    return;
  }
  if (drag_.kind == Drag::Tap) {
    if (std::fabs(x - drag_.startX) > kTapSlop || std::fabs(y - drag_.startY) > kTapSlop) {
      drag_.kind = zoomFactor() > 1 ? Drag::Pan : Drag::None;
    }
  }
  if (drag_.kind == Drag::Pan) {
    setView(drag_.startView - static_cast<double>(x - drag_.startX) / kWaveW * viewLen_, viewLen_);
    return;
  }
  if (drag_.kind != Drag::Marker || drag_.marker <= 0 || drag_.marker >= static_cast<int>(markers_.size())) return;
  if (std::fabs(x - drag_.startX) > 6.0f) drag_.moved = true;
  if (!drag_.moved) return;
  const size_t m = static_cast<size_t>(drag_.marker);
  const size_t gap = minGap();
  const size_t lo = markers_[m - 1] + gap;
  const size_t hi = (m + 1 < markers_.size() ? markers_[m + 1] : frames()) - gap;
  if (lo >= hi) return;
  size_t f = std::clamp(frameAtX(x), lo, hi);
  const size_t s = snappedNear(f);
  if (s >= lo && s <= hi) f = s;
  markers_[m] = f;
}

void ChopScreen::touchUp(int id) {
  const bool wasPinch = pinch_.active && (fingers_[0].id == id || fingers_[1].id == id);
  if (wasPinch) {
    pinch_ = Pinch{};
    fingers_[0] = Finger{};
    fingers_[1] = Finger{};
    return;
  }
  for (Finger& fg : fingers_) {
    if (fg.id == id) fg = Finger{};
  }
  if (drag_.id != id) return;
  if (drag_.kind == Drag::Tap) tapWave(drag_.startX);
  if (drag_.kind == Drag::Marker && !drag_.moved) selectSlice(drag_.marker, false);
  if (drag_.kind == Drag::Marker && drag_.moved) auditionSlice(drag_.marker);
  drag_ = Drag{};
}

ChopScreen::Action ChopScreen::buttonDown(Button b) {
  if (confirm_) {
    if (b == Button::Cross) return commitChop(confirmBank_);
    if (b == Button::Circle) confirm_ = false;
    return Action::None;
  }
  switch (b) {
    case Button::Circle:
      engine_.stopPreview();
      return Action::Back;
    case Button::Cross:
      auditionSlice(selected_);
      break;
    case Button::Triangle:
      return requestChop();
    case Button::Square:
      toggleSnap();
      break;
    case Button::L:
      selectSlice(selected_ - 1);
      break;
    case Button::R:
      selectSlice(selected_ + 1);
      break;
    case Button::Up:
      if (mode_ == Mode::Manual) {
        zoomCentered(2.0);
      } else {
        setSlices(slices_ + 1);
      }
      break;
    case Button::Down:
      if (mode_ == Mode::Manual) {
        zoomCentered(0.5);
      } else {
        setSlices(slices_ - 1);
      }
      break;
    case Button::Left:
      if (mode_ == Mode::Manual) {
        scrollBy(-0.25);
      } else {
        setSensitivity(sensitivity_ - 5);
      }
      break;
    case Button::Right:
      if (mode_ == Mode::Manual) {
        scrollBy(0.25);
      } else {
        setSensitivity(sensitivity_ + 5);
      }
      break;
    case Button::Select:
      setMode(static_cast<Mode>((static_cast<int>(mode_) + 1) % 3));
      break;
    default:
      break;
  }
  return Action::None;
}

void ChopScreen::draw(Canvas& c, uint32_t frame) {
  frame_ = frame;
  if (drag_.kind == Drag::Marker && !drag_.moved && frame_ - drag_.startFrame >= kHoldFrames &&
      drag_.marker > 0 && drag_.marker < static_cast<int>(markers_.size())) {
    markers_.erase(markers_.begin() + drag_.marker);
    selected_ = std::clamp(drag_.marker - 1, 0, static_cast<int>(markers_.size()) - 1);
    drag_ = Drag{};
  }
  drawTop(c);
  drawCard(c);
  drawControls(c);
  if (confirm_) drawConfirm(c);
}

void ChopScreen::drawTop(Canvas& c) {
  const float midY = 44.0f;
  const float tw = c.textWidth(FontId::MonoBold, 12, "PADS");
  const float bw = 14.0f + 14.0f + 6.0f + tw + 16.0f;
  backRect_ = {24.0f, midY - 18.0f, bw, 36.0f};
  c.roundRectStroke(24.0f, midY - 18.0f, bw, 36.0f, 18.0f, 1.5f, kInk);
  c.arrow(38.0f, midY, 14.0f, 4.0f, 1.6f, kInk, true);
  c.text(FontId::MonoBold, 12, 58.0f, centerBaseline(midY, 12), kInk, "PADS");

  float x = 24.0f + bw + 12.0f;
  const float pw = c.textWidth(FontId::Display, 14, "CHOP") + 32.0f;
  c.roundRect(x, midY - 15.0f, pw, 30.0f, 15.0f, kInk);
  c.text(FontId::Display, 14, x + pw * 0.5f, centerBaseline(midY, 14), kCard, "CHOP", Align::Center);
  x += pw + 12.0f;

  float segW[3];
  float total = 8.0f + 4.0f;
  for (int m = 0; m < 3; ++m) {
    segW[m] = c.textWidth(FontId::MonoBold, 11, kModeNames[m]) + 28.0f;
    total += segW[m];
  }
  const float sx = 936.0f - total;
  const std::string name = sample_ ? upper(sample_->name) : "NO SAMPLE";
  const float nameRoom = sx - x - 16.0f;
  c.text(FontId::MonoBold, 13, x, midY - 2.0f, kInk, c.fit(FontId::MonoBold, 13, name, nameRoom));
  if (sample_) {
    const std::string meta = std::string(sample_->channels == 2 ? "STEREO" : "MONO") + " · " +
                             fmt("%.1fK", sample_->sampleRate / 1000.0) + " · " + fmt("%.3fs", sample_->seconds());
    c.text(FontId::MonoBold, 10, x, midY + 13.0f, kInk, c.fit(FontId::MonoBold, 10, meta, nameRoom));
  }

  c.roundRect(sx, midY - 19.0f, total, 38.0f, 19.0f, kCard);
  float bx = sx + 4.0f;
  for (int m = 0; m < 3; ++m) {
    modeRects_[m] = {bx, midY - 15.0f, segW[m], 30.0f};
    const bool active = static_cast<int>(mode_) == m;
    if (active) c.roundRect(bx, midY - 15.0f, segW[m], 30.0f, 15.0f, kInk);
    c.text(FontId::MonoBold, 11, bx + segW[m] * 0.5f, centerBaseline(midY, 11), active ? kCard : kInk, kModeNames[m],
           Align::Center);
    bx += segW[m] + 2.0f;
  }
}

void ChopScreen::drawCard(Canvas& c) {
  const Notch sleeve{14.0f, 70.0f, 932.0f, 328.0f, 320.0f, 56.0f, 24.0f};
  const Notch card{24.0f, 80.0f, 912.0f, 308.0f, 300.0f, 56.0f, 16.0f};
  c.notched(sleeve, kSleeveFill);
  c.notchedStroke(sleeve, 1.5f, kSleeveLine);
  c.notched(card, kCard);

  const int count = static_cast<int>(markers_.size());
  const double rate = sample_ ? static_cast<double>(sample_->sampleRate) : 48000.0;
  const double t0 = count > 0 ? static_cast<double>(sliceStart(selected_)) / rate : 0.0;
  const double t1 = count > 0 ? static_cast<double>(sliceEnd(selected_)) / rate : 0.0;

  float tx = 44.0f;
  tx += c.text(FontId::Display, 24, tx, 112.0f, kInk, "SLICE") + 8.0f;
  tx += c.text(FontId::MonoBold, 22, tx, 112.0f, kInk, fmti("%02d", selected_ + 1)) + 8.0f;
  c.text(FontId::MonoBold, 11, tx, 112.0f, kInk, fmti("/%d", count));

  drawSleeveCard(c, 340.0f, 80.0f, 596.0f, 38.0f, 12.0f);
  c.roundRect(340.0f, 80.0f, 596.0f, 38.0f, 12.0f, kCard);
  c.arrow(356.0f, 99.0f, 40.0f, 5.0f, 1.5f, kInk);
  const std::string a = fmt("%.3f", t0);
  const std::string b = fmt("%.3fs", t1);
  const float aw = c.textWidth(FontId::MonoBold, 12, a);
  const float bw2 = c.textWidth(FontId::MonoBold, 12, b);
  const float pw = 14.0f + aw + 8.0f + 18.0f + 8.0f + bw2 + 14.0f;
  const float px = 408.0f;
  c.roundRect(px, 86.5f, pw, 25.0f, 12.5f, kInk);
  c.text(FontId::MonoBold, 12, px + 14.0f, centerBaseline(99.0f, 12), kCard, a);
  c.arrow(px + 14.0f + aw + 8.0f, 99.0f, 18.0f, 3.5f, 1.4f, kCard);
  c.text(FontId::MonoBold, 12, px + pw - 14.0f, centerBaseline(99.0f, 12), kCard, b, Align::Right);
  c.text(FontId::MonoBold, 10, px + pw + 12.0f, centerBaseline(99.0f, 10), kInk, "LEN " + fmt("%.3fs", t1 - t0));

  zoomInRect_ = {892.0f, 85.0f, 28.0f, 28.0f};
  const std::string zoom = fmti("%d×", zoomFactor());
  const float zw = std::max(34.0f, c.textWidth(FontId::MonoBold, 11, zoom) + 10.0f);
  zoomOutRect_ = {892.0f - 6.0f - zw - 6.0f - 28.0f, 85.0f, 28.0f, 28.0f};
  const Rect* zr[2] = {&zoomOutRect_, &zoomInRect_};
  for (int k = 0; k < 2; ++k) {
    c.roundRectStroke(zr[k]->x, zr[k]->y, 28.0f, 28.0f, 8.0f, 1.5f, kInk);
    if (k == 0) minusIcon(c, zr[k]->x + 14.0f, zr[k]->y + 14.0f, 10.0f, kInk);
    if (k == 1) plusIcon(c, zr[k]->x + 14.0f, zr[k]->y + 14.0f, 10.0f, kInk);
  }
  c.text(FontId::MonoBold, 11, zoomOutRect_.x + 28.0f + 6.0f + zw * 0.5f, centerBaseline(99.0f, 11), kInk, zoom,
         Align::Center);
  const float hintRight = zoomOutRect_.x - 12.0f;
  if (mode_ == Mode::Manual) {
    c.text(FontId::MonoBold, 10, hintRight, centerBaseline(99.0f, 10), kInk, "TAP ADD · DRAG · HOLD DEL", Align::Right);
  } else {
    const float hw = c.text(FontId::MonoBold, 10, hintRight, centerBaseline(99.0f, 10), kInk, "PLAY", Align::Right);
    crossIcon(c, hintRight - hw - 14.0f, 95.0f, 8.0f, kInk);
    c.text(FontId::MonoBold, 10, hintRight - hw - 26.0f, centerBaseline(99.0f, 10), kInk, "L/R SLICE", Align::Right);
  }

  updatePeaks();
  const float waveRight = kWaveX + kWaveW;
  waveRect_ = {kWaveX - 4.0f, kWaveY - 18.0f, kWaveW + 8.0f, kWaveH + 18.0f};
  if (count > 0) {
    const float x0 = std::clamp(xAtFrame(sliceStart(selected_)), kWaveX, waveRight);
    const float x1 = std::clamp(xAtFrame(sliceEnd(selected_)), kWaveX, waveRight);
    if (x1 > x0) c.roundRect(x0, kWaveY, std::max(2.0f, x1 - x0), kWaveH, 4.0f, kInk);
  }

  const size_t n = frames();
  const size_t s0 = count > 0 ? sliceStart(selected_) : 0;
  const size_t s1 = count > 0 ? sliceEnd(selected_) : 0;
  for (int i = 0; i < kBars; ++i) {
    const float bx = kWaveX + static_cast<float>(i) * (kWaveW - 3.0f) / static_cast<float>(kBars - 1);
    const float h = std::max(2.0f, std::min(1.0f, peaks_[static_cast<size_t>(i)]) * 160.0f);
    const size_t center = static_cast<size_t>(viewStart_ + (static_cast<double>(i) + 0.5) / kBars * viewLen_);
    const bool inside = center >= s0 && center < s1;
    c.rect(bx, kWaveY + kWaveH * 0.5f - h * 0.5f, 3.0f, h, inside ? kCard : kInk);
  }

  for (int i = 0; i < count; ++i) {
    const float mx = std::round(xAtFrame(markers_[static_cast<size_t>(i)]));
    if (mx < kWaveX - 1.0f || mx > waveRight + 1.0f) continue;
    const bool sel = i == selected_;
    const bool dragging = drag_.kind == Drag::Marker && drag_.marker == i;
    c.rect(mx, kWaveY - 16.0f, dragging ? 3.0f : 2.0f, kWaveH + 16.0f, kInk);
    const std::string num = fmti("%02d", i + 1);
    const float fw = c.textWidth(FontId::MonoBold, 9, num) + 6.0f;
    if (sel) {
      c.rect(mx, kWaveY - 16.0f, fw, 14.0f, kInk);
      c.rect(mx + 1.0f, kWaveY - 15.0f, fw - 2.0f, 12.0f, kCard);
      c.text(FontId::MonoBold, 9, mx + 3.0f, kWaveY - 5.5f, kInk, num);
    } else {
      c.rect(mx, kWaveY - 16.0f, fw, 14.0f, kInk);
      c.text(FontId::MonoBold, 9, mx + 3.0f, kWaveY - 5.5f, kCard, num);
    }
  }

  const int playhead = engine_.previewPosition();
  if (playhead >= 0 && n > 0) {
    const float px = xAtFrame(static_cast<size_t>(playhead));
    if (px >= kWaveX && px <= waveRight) c.rect(px, kWaveY, 2.0f, kWaveH, kRec);
  }

  for (int i = 0; i <= 4; ++i) {
    const double t = (viewStart_ + viewLen_ * i / 4.0) / rate;
    const std::string label = fmt(i == 4 ? "%.3fs" : "%.3f", t);
    const Align align = i == 0 ? Align::Left : i == 4 ? Align::Right : Align::Center;
    c.text(FontId::MonoBold, 10, kWaveX + kWaveW * static_cast<float>(i) / 4.0f, 344.0f, kInk, label, align);
  }

  overviewRect_ = {kWaveX, kOverviewY - 4.0f, kWaveW, kOverviewH + 8.0f};
  const float total = static_cast<float>(std::max<size_t>(n, 1));
  const float v0 = kWaveX + static_cast<float>(viewStart_) / total * kWaveW;
  const float v1 = kWaveX + static_cast<float>(viewStart_ + viewLen_) / total * kWaveW;
  const bool zoomed = zoomFactor() > 1;
  for (int i = 0; i < kBars; ++i) {
    const float bx = kWaveX + static_cast<float>(i) * (kWaveW - 3.0f) / static_cast<float>(kBars - 1);
    const float h = std::max(1.5f, std::min(1.0f, overview_[static_cast<size_t>(i)]) * (kOverviewH - 4.0f));
    const bool inView = !zoomed || (bx + 3.0f >= v0 && bx <= v1);
    c.rect(bx, kOverviewY + kOverviewH * 0.5f - h * 0.5f, 3.0f, h, inView ? kInk : rgb(0x111111, 70));
  }
  if (zoomed) {
    const float bw = std::max(6.0f, v1 - v0);
    c.roundRectStroke(std::min(v0, waveRight - bw) - 2.0f, kOverviewY - 3.0f, bw + 4.0f, kOverviewH + 6.0f, 4.0f, 1.5f, kInk);
  }
}

void ChopScreen::drawControls(Canvas& c) {
  const float y = kControlsY;
  const float h = kControlsH;
  const bool threshold = mode_ == Mode::Threshold;
  const bool manual = mode_ == Mode::Manual;

  const float c1 = 24.0f;
  drawSleeveCard(c, c1, y, 204.0f, h, 14.0f);
  c.roundRect(c1, y, 204.0f, h, 14.0f, kCard);
  c.text(FontId::MonoBold, 10, c1 + 16.0f, y + 21.0f, threshold ? kInk : kMuted, "[SENSITIVITY]");
  c.text(FontId::MonoBold, 30, c1 + 16.0f, y + 62.0f, threshold ? kInk : kFaint,
         threshold ? fmti("%d%%", sensitivity_) : "--");
  sliderRect_ = {kSliderX - 10.0f, y + 66.0f, kSliderW + 20.0f, h - 66.0f};
  c.roundRect(kSliderX, kSliderY, kSliderW, 6.0f, 3.0f, rgb(0x111111, 51));
  if (threshold) {
    const float fillW = kSliderW * static_cast<float>(sensitivity_) / 100.0f;
    c.roundRect(kSliderX, kSliderY, std::max(6.0f, fillW), 6.0f, 3.0f, kInk);
    c.roundRect(kSliderX + fillW - 10.0f, kSliderY - 7.0f, 20.0f, 20.0f, 4.0f, kInk);
    c.roundRect(kSliderX + fillW - 7.0f, kSliderY - 4.0f, 14.0f, 14.0f, 2.0f, kCard);
    c.roundRect(kSliderX + fillW - 4.0f, kSliderY - 1.0f, 8.0f, 8.0f, 1.0f, kInk);
  }

  const float c2 = 244.0f;
  drawSleeveCard(c, c2, y, 204.0f, h, 14.0f);
  c.roundRect(c2, y, 204.0f, h, 14.0f, kCard);
  c.text(FontId::MonoBold, 10, c2 + 16.0f, y + 21.0f, kInk, manual ? "[SLICES / MANUAL]" : "[SLICES]");
  c.text(FontId::MonoBold, 36, c2 + 16.0f, y + 72.0f, kInk,
         fmti("%d", manual ? static_cast<int>(markers_.size()) : slices_));
  minusRect_ = {c2 + 204.0f - 16.0f - 44.0f - 6.0f - 44.0f, y + 36.0f, 44.0f, 44.0f};
  plusRect_ = {c2 + 204.0f - 16.0f - 44.0f, y + 36.0f, 44.0f, 44.0f};
  const Color btn = manual ? rgb(0x111111, 60) : kInk;
  c.roundRect(minusRect_.x, minusRect_.y, 44.0f, 44.0f, 10.0f, btn);
  c.roundRect(plusRect_.x, plusRect_.y, 44.0f, 44.0f, 10.0f, btn);
  minusIcon(c, minusRect_.x + 22.0f, minusRect_.y + 22.0f, 14.0f, kCard);
  plusIcon(c, plusRect_.x + 22.0f, plusRect_.y + 22.0f, 14.0f, kCard);
  c.text(FontId::MonoBold, 10, c2 + 16.0f, y + 98.0f, kInk, manual ? "D-PAD ZOOM · MAX 16" : "UP / DOWN ADJUST");

  const float c3 = 464.0f;
  drawSleeveCard(c, c3, y, 204.0f, h, 14.0f);
  c.roundRect(c3, y, 204.0f, h, 14.0f, kCard);
  c.text(FontId::MonoBold, 10, c3 + 16.0f, y + 21.0f, kInk, "[SNAP TO]");
  c.text(FontId::Display, 22, c3 + 16.0f, y + 66.0f, snap_ ? kInk : kMuted, "ZERO-X");
  toggleRect_ = {c3 + 204.0f - 16.0f - 52.0f - 8.0f, y + 38.0f, 68.0f, 40.0f};
  const float tgx = c3 + 204.0f - 16.0f - 52.0f;
  const float tgy = y + 45.0f;
  if (snap_) {
    c.roundRect(tgx, tgy, 52.0f, 28.0f, 14.0f, kInk);
    c.circle(tgx + 38.0f, tgy + 14.0f, 10.0f, kCard);
  } else {
    c.roundRectStroke(tgx, tgy, 52.0f, 28.0f, 14.0f, 1.5f, kInk);
    c.circle(tgx + 14.0f, tgy + 14.0f, 10.0f, kInk);
  }
  squareIcon(c, c3 + 16.0f, y + 89.0f, 9.0f, kInk);
  c.text(FontId::MonoBold, 10, c3 + 31.0f, y + 98.0f, kInk, "TOGGLE · NO CLICKS");

  const float c4 = 684.0f;
  drawSleeveCard(c, c4, y, 252.0f, h, 14.0f);
  chopRect_ = {c4, y, 252.0f, h};
  c.roundRect(c4, y, 252.0f, h, 14.0f, kInk);
  const int count = std::min(static_cast<int>(markers_.size()), Engine::kPadsPerBank);
  int target = -1;
  for (int b = 0; b < Engine::kBanks && target < 0; ++b) {
    if (bankEmpty(b)) target = b;
  }
  const std::string bankName =
      target >= 0 ? std::string("BANK ") + static_cast<char>('A' + target) : std::string("A FULL BANK");
  c.text(FontId::MonoBold, 10, c4 + 18.0f, y + 21.0f, kOnInk, fmti("[%d SLICES TO ", count) + bankName + "]");
  c.text(FontId::Display, 22, c4 + 18.0f, y + 64.0f, kCard, "CHOP TO PADS");
  c.arrow(c4 + 252.0f - 18.0f - 34.0f, y + 57.0f, 34.0f, 6.0f, 2.0f, kCard);
  triangleIcon(c, c4 + 18.0f, y + 89.0f, 10.0f, kOnInk);
  c.text(FontId::MonoBold, 10, c4 + 34.0f, y + 98.0f, kOnInk, "CONFIRM · ONE-SHOT PADS");
}

void ChopScreen::drawConfirm(Canvas& c) {
  c.rect(0.0f, 0.0f, 960.0f, 544.0f, kScrim);
  const float x = 260.0f;
  const float y = 177.0f;
  const float w = 440.0f;
  const float h = 190.0f;
  drawSleeveCard(c, x, y, w, h, 16.0f);
  c.roundRect(x, y, w, h, 16.0f, kCard);
  const std::string bank = std::string("BANK ") + static_cast<char>('A' + confirmBank_);
  c.text(FontId::MonoBold, 10, x + 22.0f, y + 30.0f, kMuted, "[NO EMPTY BANK]");
  c.text(FontId::Display, 24, x + 22.0f, y + 64.0f, kInk, "OVERWRITE " + bank + "?");
  c.text(FontId::Mono, 11, x + 22.0f, y + 90.0f, kInk,
         fmti("%d SLICES WILL REPLACE ALL 16 PADS IN ", std::min(static_cast<int>(markers_.size()), 16)) + bank + ".");

  yesRect_ = {x + 22.0f, y + h - 22.0f - 48.0f, 190.0f, 48.0f};
  noRect_ = {x + w - 22.0f - 190.0f, y + h - 22.0f - 48.0f, 190.0f, 48.0f};
  c.roundRect(yesRect_.x, yesRect_.y, yesRect_.w, yesRect_.h, 12.0f, kInk);
  crossIcon(c, yesRect_.x + 20.0f, yesRect_.y + 20.0f, 9.0f, kCard);
  c.text(FontId::MonoBold, 13, yesRect_.x + 38.0f, centerBaseline(yesRect_.y + 24.0f, 13), kCard, "OVERWRITE");
  c.roundRectStroke(noRect_.x, noRect_.y, noRect_.w, noRect_.h, 12.0f, 1.5f, kInk);
  circleIcon(c, noRect_.x + 19.0f, noRect_.y + 19.0f, 10.0f, kInk, kCard);
  c.text(FontId::MonoBold, 13, noRect_.x + 38.0f, centerBaseline(noRect_.y + 24.0f, 13), kInk, "CANCEL");
}

}
