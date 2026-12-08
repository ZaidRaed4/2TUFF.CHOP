#include "tuff/ui/edit_screen.h"

#include <algorithm>
#include <cmath>

#include "tuff/slicer.h"

namespace tuff::ui {

namespace {

constexpr float kWaveX = 44.0f;
constexpr float kWaveY = 154.0f;
constexpr float kWaveW = 872.0f;
constexpr float kWaveH = 100.0f;
constexpr int kBars = 174;
constexpr float kTileW = 142.0f;
constexpr float kTileH = 100.0f;
constexpr float kTileGap = 12.0f;
constexpr float kTilesY = 304.0f;
constexpr float kHandleGrab = 16.0f;
constexpr float kDragStep = 14.0f;
constexpr size_t kSnapRadius = 480;
constexpr uint32_t kRepeatDelay = 18;
constexpr uint32_t kRepeatEvery = 3;

const char* const kLabels[] = {"TUNE", "VOLUME", "PAN", "ATTACK", "DECAY", "RELEASE",
                               "MODE", "REVERSE", "FILTER", "CUTOFF", "RESO", "CHOKE"};

float timeStep(float v, float small, float mid, float large) {
  if (v < 100.0f) return small;
  if (v < 500.0f) return mid;
  return large;
}

}

EditScreen::EditScreen(Engine& engine) : engine_(engine) {}

void EditScreen::open(int pad) {
  pad_ = pad;
  sample_ = engine_.sample(engine_.pad(pad).sample);
  drag_ = Drag{};
  repeatDir_ = 0;
  auditioning_ = false;
  confirm_ = false;
  rebuildView();
}

bool EditScreen::consumeChanged() {
  const bool c = changed_;
  changed_ = false;
  return c;
}

std::string EditScreen::consumeMessage() {
  std::string m;
  m.swap(message_);
  return m;
}

int EditScreen::bankLoadedCount() const {
  const int bank = pad_ / Engine::kPadsPerBank;
  int count = 0;
  for (int i = 0; i < Engine::kPadsPerBank; ++i) {
    if (engine_.padLoaded(bank * Engine::kPadsPerBank + i)) ++count;
  }
  return count;
}

EditScreen::Action EditScreen::deletePad() {
  audition(false);
  confirm_ = false;
  message_ = "DELETED " + padLabel(pad_) + " · " + upper(engine_.pad(pad_).name);
  engine_.pad(pad_) = PadSettings{};
  engine_.commitPad(pad_);
  changed_ = true;
  return Action::Deleted;
}

EditScreen::Action EditScreen::clearBank() {
  audition(false);
  confirm_ = false;
  const int bank = pad_ / Engine::kPadsPerBank;
  const int count = bankLoadedCount();
  for (int i = 0; i < Engine::kPadsPerBank; ++i) {
    const int p = bank * Engine::kPadsPerBank + i;
    engine_.pad(p) = PadSettings{};
    engine_.commitPad(p);
  }
  message_ = std::string("CLEARED BANK ") + static_cast<char>('A' + bank) + fmti(" · %d PADS", count);
  changed_ = true;
  return Action::Deleted;
}

void EditScreen::commit() {
  engine_.commitPad(pad_);
  changed_ = true;
}

void EditScreen::rebuildView() {
  if (!sample_) {
    viewStart_ = 0;
    viewEnd_ = 1;
    peaks_.assign(kBars, 0.0f);
    return;
  }
  const PadSettings& p = engine_.pad(pad_);
  const size_t s = p.start;
  const size_t e = engine_.padEnd(pad_);
  const size_t len = e > s ? e - s : 1;
  const size_t margin = std::max(len / 4, static_cast<size_t>(0.02 * sample_->sampleRate));
  viewStart_ = s > margin ? s - margin : 0;
  viewEnd_ = std::min(sample_->frames(), e + margin);
  if (viewEnd_ <= viewStart_) viewEnd_ = viewStart_ + 1;
  peaks_ = computePeaks(*sample_, viewStart_, viewEnd_, kBars);
}

size_t EditScreen::frameAtX(float x) const {
  const float u = std::clamp((x - kWaveX) / kWaveW, 0.0f, 1.0f);
  return viewStart_ + static_cast<size_t>(u * static_cast<float>(viewEnd_ - viewStart_));
}

float EditScreen::xAtFrame(size_t frame) const {
  const double u = (static_cast<double>(frame) - static_cast<double>(viewStart_)) /
                   static_cast<double>(viewEnd_ - viewStart_);
  return kWaveX + static_cast<float>(u) * kWaveW;
}

bool EditScreen::isEnum(int param) const { return param == Mode || param == Reverse || param == Filter; }

bool EditScreen::enabled(int param) const {
  if (param == Cutoff || param == Reso) return engine_.pad(pad_).filter != FilterType::Off;
  return true;
}

int EditScreen::enumCount(int param) const { return param == Reverse ? 2 : 3; }

int EditScreen::enumIndex(int param) const {
  const PadSettings& p = engine_.pad(pad_);
  if (param == Mode) return static_cast<int>(p.mode);
  if (param == Reverse) return p.reverse ? 1 : 0;
  return static_cast<int>(p.filter);
}

bool EditScreen::centered(int param) const { return param == Tune || param == Pan; }

float EditScreen::ratio(int param) const {
  const PadSettings& p = engine_.pad(pad_);
  switch (param) {
    case Tune: return (p.tune + 24.0f) / 48.0f;
    case Volume: return (p.volumeDb + 48.0f) / 54.0f;
    case Pan: return (p.pan + 1.0f) * 0.5f;
    case Attack: return p.attackMs / 500.0f;
    case Decay: return p.decayMs / 2000.0f;
    case Release: return p.releaseMs / 2000.0f;
    case Cutoff: return std::log(std::max(p.cutoffHz, 20.0f) / 20.0f) / std::log(1000.0f);
    case Reso: return p.resonance / 0.9f;
    case Choke: return static_cast<float>(p.chokeGroup) / 8.0f;
    default: return 0.0f;
  }
}

std::string EditScreen::valueText(int param) const {
  const PadSettings& p = engine_.pad(pad_);
  switch (param) {
    case Tune: return fmti("%+03d ST", static_cast<int>(std::lround(p.tune)));
    case Volume: return p.volumeDb == 0.0f ? "0 DB" : fmti("%+d DB", static_cast<int>(std::lround(p.volumeDb)));
    case Pan: {
      const int v = static_cast<int>(std::lround(p.pan * 50.0f));
      return v == 0 ? "C" : fmti(v < 0 ? "L%d" : "R%d", std::abs(v));
    }
    case Attack: return fmti("%d MS", static_cast<int>(std::lround(p.attackMs)));
    case Decay: return p.decayMs <= 0.0f ? "OFF" : fmti("%d MS", static_cast<int>(std::lround(p.decayMs)));
    case Release: return fmti("%d MS", static_cast<int>(std::lround(p.releaseMs)));
    case Mode: return p.mode == PlayMode::OneShot ? "1-SHOT" : p.mode == PlayMode::NoteOn ? "HOLD" : "LOOP";
    case Reverse: return p.reverse ? "ON" : "OFF";
    case Filter: return p.filter == FilterType::Off ? "OFF" : p.filter == FilterType::LowPass ? "LOW" : "HIGH";
    case Cutoff:
      return p.cutoffHz < 1000.0f ? fmti("%d HZ", static_cast<int>(std::lround(p.cutoffHz)))
                                  : fmt("%.1fK", p.cutoffHz / 1000.0);
    case Reso: return fmti("%d%%", static_cast<int>(std::lround(p.resonance * 100.0f)));
    case Choke: return p.chokeGroup == 0 ? "OFF" : fmti("GRP %d", p.chokeGroup);
    default: return "";
  }
}

void EditScreen::adjust(int param, int steps) {
  if (steps == 0 || pad_ < 0 || !enabled(param)) return;
  PadSettings& p = engine_.pad(pad_);
  switch (param) {
    case Tune:
      p.tune = std::clamp(std::round(p.tune) + static_cast<float>(steps), -24.0f, 24.0f);
      break;
    case Volume:
      p.volumeDb = std::clamp(std::round(p.volumeDb) + static_cast<float>(steps), -48.0f, 6.0f);
      break;
    case Pan:
      p.pan = std::clamp(std::round(p.pan * 10.0f + static_cast<float>(steps)) / 10.0f, -1.0f, 1.0f);
      break;
    case Attack:
      p.attackMs = std::clamp(p.attackMs + static_cast<float>(steps) * timeStep(p.attackMs, 5.0f, 10.0f, 25.0f), 0.0f,
                              500.0f);
      break;
    case Decay:
      p.decayMs = std::clamp(p.decayMs + static_cast<float>(steps) * timeStep(p.decayMs, 10.0f, 25.0f, 100.0f), 0.0f,
                             2000.0f);
      break;
    case Release:
      p.releaseMs = std::clamp(p.releaseMs + static_cast<float>(steps) * timeStep(p.releaseMs, 10.0f, 25.0f, 100.0f),
                               0.0f, 2000.0f);
      break;
    case Mode:
      p.mode = static_cast<PlayMode>(((static_cast<int>(p.mode) + steps) % 3 + 3) % 3);
      break;
    case Reverse:
      p.reverse = !p.reverse;
      break;
    case Filter:
      p.filter = static_cast<FilterType>(((static_cast<int>(p.filter) + steps) % 3 + 3) % 3);
      if (p.filter == FilterType::LowPass && p.cutoffHz >= 19999.0f) p.cutoffHz = 2000.0f;
      if (p.filter == FilterType::HighPass && p.cutoffHz >= 19999.0f) p.cutoffHz = 200.0f;
      break;
    case Cutoff:
      p.cutoffHz = std::clamp(p.cutoffHz * std::pow(2.0f, static_cast<float>(steps) / 6.0f), 20.0f, 20000.0f);
      break;
    case Reso:
      p.resonance = std::clamp(std::round(p.resonance * 20.0f + static_cast<float>(steps)) / 20.0f, 0.0f, 0.9f);
      break;
    case Choke:
      p.chokeGroup = std::clamp(p.chokeGroup + steps, 0, 8);
      break;
    default:
      return;
  }
  commit();
}

void EditScreen::audition(bool on) {
  if (on) {
    engine_.trigger(pad_, 1.0f);
    auditioning_ = true;
  } else if (auditioning_) {
    engine_.release(pad_);
    auditioning_ = false;
  }
}

EditScreen::Action EditScreen::touchDown(int id, float x, float y) {
  if (confirm_) {
    if (deletePadRect_.hit(x, y)) return deletePad();
    if (clearBankRect_.hit(x, y)) return clearBank();
    if (cancelRect_.hit(x, y)) confirm_ = false;
    return Action::None;
  }
  if (backRect_.hit(x, y)) {
    audition(false);
    return Action::Back;
  }
  if (deleteRect_.hit(x, y)) {
    audition(false);
    confirm_ = true;
    return Action::None;
  }
  for (int i = 0; i < kParamCount; ++i) {
    if (!tileRects_[i].hit(x, y)) continue;
    focus_ = i;
    if (isEnum(i)) {
      adjust(i, 1);
    } else {
      drag_ = Drag{};
      drag_.id = id;
      drag_.kind = Drag::Tile;
      drag_.tile = i;
      drag_.startX = x;
    }
    return Action::None;
  }
  if (waveRect_.hit(x, y) && sample_) {
    const PadSettings& p = engine_.pad(pad_);
    const float sx = xAtFrame(p.start);
    const float ex = xAtFrame(engine_.padEnd(pad_));
    drag_ = Drag{};
    drag_.id = id;
    if (std::fabs(x - sx) <= kHandleGrab && std::fabs(x - sx) <= std::fabs(x - ex)) {
      drag_.kind = Drag::Start;
    } else if (std::fabs(x - ex) <= kHandleGrab) {
      drag_.kind = Drag::End;
    } else {
      audition(true);
    }
  }
  return Action::None;
}

void EditScreen::touchMove(int id, float x, float) {
  if (drag_.id != id || !sample_) return;
  if (drag_.kind == Drag::Tile) {
    const int steps = static_cast<int>((x - drag_.startX) / kDragStep);
    adjust(drag_.tile, steps - drag_.applied);
    drag_.applied = steps;
    return;
  }
  if (drag_.kind != Drag::Start && drag_.kind != Drag::End) return;
  PadSettings& p = engine_.pad(pad_);
  const size_t minLen = static_cast<size_t>(0.01 * sample_->sampleRate);
  const size_t end = engine_.padEnd(pad_);
  size_t f = frameAtX(x);
  if (drag_.kind == Drag::Start) {
    const size_t hi = end > minLen ? end - minLen : 0;
    f = std::min(f, hi);
    const size_t s = snapToZeroCrossing(*sample_, f, kSnapRadius);
    p.start = s <= hi ? s : f;
  } else {
    const size_t lo = std::min(p.start + minLen, sample_->frames());
    f = std::clamp(f, lo, sample_->frames());
    const size_t s = f < sample_->frames() ? snapToZeroCrossing(*sample_, f, kSnapRadius) : f;
    p.end = s >= lo ? s : f;
  }
  commit();
}

void EditScreen::touchUp(int id) {
  if (drag_.id != id) {
    return;
  }
  if (drag_.kind == Drag::Start || drag_.kind == Drag::End) rebuildView();
  if (drag_.kind == Drag::None) audition(false);
  drag_ = Drag{};
}

EditScreen::Action EditScreen::buttonDown(Button b) {
  if (confirm_) {
    if (b == Button::Cross) return deletePad();
    if (b == Button::Square) return clearBank();
    if (b == Button::Circle || b == Button::Triangle) confirm_ = false;
    return Action::None;
  }
  switch (b) {
    case Button::Triangle:
      audition(false);
      confirm_ = true;
      break;
    case Button::Circle:
    case Button::Square:
      audition(false);
      return Action::Back;
    case Button::Cross:
      audition(true);
      break;
    case Button::Left:
      focus_ = (focus_ % 6 == 0) ? focus_ + 5 : focus_ - 1;
      break;
    case Button::Right:
      focus_ = (focus_ % 6 == 5) ? focus_ - 5 : focus_ + 1;
      break;
    case Button::Up:
    case Button::Down:
      focus_ = (focus_ + 6) % kParamCount;
      break;
    case Button::L:
    case Button::R: {
      const int dir = b == Button::L ? -1 : 1;
      adjust(focus_, dir);
      repeatDir_ = isEnum(focus_) ? 0 : dir;
      repeatFrame_ = frame_;
      break;
    }
    default:
      break;
  }
  return Action::None;
}

void EditScreen::buttonUp(Button b) {
  if (b == Button::Cross) audition(false);
  if (b == Button::L || b == Button::R) repeatDir_ = 0;
}

void EditScreen::draw(Canvas& c, uint32_t frame) {
  frame_ = frame;
  if (repeatDir_ != 0) {
    const uint32_t held = frame_ - repeatFrame_;
    if (held > kRepeatDelay && held % kRepeatEvery == 0) adjust(focus_, repeatDir_);
  }
  drawTop(c);
  drawTrim(c);
  drawTiles(c);
  if (confirm_) drawConfirm(c);
}

void EditScreen::drawConfirm(Canvas& c) {
  c.rect(0.0f, 0.0f, 960.0f, 544.0f, kScrim);
  const float w = 560.0f;
  const float h = 200.0f;
  const float x = 480.0f - w * 0.5f;
  const float y = 172.0f;
  drawSleeveCard(c, x, y, w, h, 16.0f);
  c.roundRect(x, y, w, h, 16.0f, kCard);
  const int bank = pad_ / Engine::kPadsPerBank;
  c.text(FontId::MonoBold, 10, x + 22.0f, y + 30.0f, kMuted, "[DELETE]");
  c.text(FontId::Display, 24, x + 22.0f, y + 64.0f, kInk,
         c.fit(FontId::Display, 24, "DELETE " + padLabel(pad_) + " · " + upper(engine_.pad(pad_).name) + "?", w - 44.0f));
  c.text(FontId::Mono, 11, x + 22.0f, y + 90.0f, kInk, "THE PAD BECOMES EMPTY. WAV FILES ON THE CARD ARE NOT TOUCHED.");

  const float bw = (w - 44.0f - 24.0f) / 3.0f;
  const float by = y + h - 22.0f - 48.0f;
  deletePadRect_ = {x + 22.0f, by, bw, 48.0f};
  clearBankRect_ = {x + 22.0f + bw + 12.0f, by, bw, 48.0f};
  cancelRect_ = {x + 22.0f + (bw + 12.0f) * 2.0f, by, bw, 48.0f};

  c.roundRect(deletePadRect_.x, by, bw, 48.0f, 12.0f, kInk);
  crossIcon(c, deletePadRect_.x + 18.0f, by + 20.0f, 9.0f, kCard);
  c.text(FontId::MonoBold, 12, deletePadRect_.x + 36.0f, centerBaseline(by + 24.0f, 12), kCard, "DELETE PAD");

  c.roundRectStroke(clearBankRect_.x, by, bw, 48.0f, 12.0f, 1.5f, kRec);
  squareIcon(c, clearBankRect_.x + 18.0f, by + 19.5f, 9.0f, kRec);
  c.text(FontId::MonoBold, 12, clearBankRect_.x + 36.0f, centerBaseline(by + 24.0f, 12), kRec,
         std::string("CLEAR BANK ") + static_cast<char>('A' + bank));

  c.roundRectStroke(cancelRect_.x, by, bw, 48.0f, 12.0f, 1.5f, kInk);
  circleIcon(c, cancelRect_.x + 17.0f, by + 19.0f, 10.0f, kInk, kCard);
  c.text(FontId::MonoBold, 12, cancelRect_.x + 36.0f, centerBaseline(by + 24.0f, 12), kInk, "CANCEL");
}

void EditScreen::drawTop(Canvas& c) {
  const float midY = 44.0f;
  const float tw = c.textWidth(FontId::MonoBold, 12, "PADS");
  const float bw = 14.0f + 14.0f + 6.0f + tw + 16.0f;
  backRect_ = {24.0f, midY - 18.0f, bw, 36.0f};
  c.roundRectStroke(24.0f, midY - 18.0f, bw, 36.0f, 18.0f, 1.5f, kInk);
  c.arrow(38.0f, midY, 14.0f, 4.0f, 1.6f, kInk, true);
  c.text(FontId::MonoBold, 12, 58.0f, centerBaseline(midY, 12), kInk, "PADS");

  float x = 24.0f + bw + 12.0f;
  const float pw = c.textWidth(FontId::Display, 14, "EDIT") + 32.0f;
  c.roundRect(x, midY - 15.0f, pw, 30.0f, 15.0f, kInk);
  c.text(FontId::Display, 14, x + pw * 0.5f, centerBaseline(midY, 14), kCard, "EDIT", Align::Center);
  x += pw + 12.0f;

  const PadSettings& p = engine_.pad(pad_);
  c.text(FontId::MonoBold, 13, x, midY - 2.0f, kInk, padLabel(pad_) + " · " + upper(p.name));
  if (sample_) c.text(FontId::MonoBold, 10, x, midY + 13.0f, kInk, c.fit(FontId::MonoBold, 10, upper(sample_->name), 300.0f));

  const float dw = c.textWidth(FontId::MonoBold, 12, "DELETE") + 50.0f;
  deleteRect_ = {936.0f - dw, midY - 17.0f, dw, 34.0f};
  c.roundRectStroke(deleteRect_.x, deleteRect_.y, dw, 34.0f, 17.0f, 1.5f, kRec);
  triangleIcon(c, deleteRect_.x + 16.0f, midY - 5.0f, 10.0f, kRec);
  c.text(FontId::MonoBold, 12, deleteRect_.x + 34.0f, centerBaseline(midY, 12), kRec, "DELETE");

  const float right = deleteRect_.x - 16.0f;
  const float hw = c.text(FontId::MonoBold, 10, right, centerBaseline(midY, 10), kInk, "PLAY", Align::Right);
  crossIcon(c, right - hw - 14.0f, midY - 4.0f, 8.0f, kInk);
  c.text(FontId::MonoBold, 10, right - hw - 26.0f, centerBaseline(midY, 10), kInk, "L/R VALUE · D-PAD MOVE",
         Align::Right);
}

void EditScreen::drawTrim(Canvas& c) {
  const Notch sleeve{14.0f, 70.0f, 932.0f, 224.0f, 320.0f, 52.0f, 24.0f};
  const Notch card{24.0f, 80.0f, 912.0f, 204.0f, 300.0f, 52.0f, 16.0f};
  c.notched(sleeve, kSleeveFill);
  c.notchedStroke(sleeve, 1.5f, kSleeveLine);
  c.notched(card, kCard);

  const PadSettings& p = engine_.pad(pad_);
  const double rate = sample_ ? static_cast<double>(sample_->sampleRate) : 48000.0;
  const size_t s = p.start;
  const size_t e = engine_.padEnd(pad_);

  float tx = 44.0f;
  tx += c.text(FontId::Display, 24, tx, 110.0f, kInk, "TRIM") + 10.0f;
  c.text(FontId::MonoBold, 16, tx, 110.0f, kInk, padLabel(pad_));

  drawSleeveCard(c, 340.0f, 80.0f, 596.0f, 36.0f, 12.0f);
  c.roundRect(340.0f, 80.0f, 596.0f, 36.0f, 12.0f, kCard);
  c.arrow(356.0f, 98.0f, 40.0f, 5.0f, 1.5f, kInk);
  const std::string a = fmt("%.3f", static_cast<double>(s) / rate);
  const std::string b = fmt("%.3fs", static_cast<double>(e) / rate);
  const float aw = c.textWidth(FontId::MonoBold, 12, a);
  const float bw = c.textWidth(FontId::MonoBold, 12, b);
  const float pw = 14.0f + aw + 8.0f + 18.0f + 8.0f + bw + 14.0f;
  const float px = 408.0f;
  c.roundRect(px, 85.5f, pw, 25.0f, 12.5f, kInk);
  c.text(FontId::MonoBold, 12, px + 14.0f, centerBaseline(98.0f, 12), kCard, a);
  c.arrow(px + 14.0f + aw + 8.0f, 98.0f, 18.0f, 3.5f, 1.4f, kCard);
  c.text(FontId::MonoBold, 12, px + pw - 14.0f, centerBaseline(98.0f, 12), kCard, b, Align::Right);
  c.text(FontId::MonoBold, 10, px + pw + 12.0f, centerBaseline(98.0f, 10), kInk,
         "LEN " + fmt("%.3fs", static_cast<double>(e - s) / rate));
  c.text(FontId::MonoBold, 10, 920.0f, centerBaseline(98.0f, 10), kInk, "DRAG S / E · TAP TO PLAY", Align::Right);

  waveRect_ = {kWaveX - 8.0f, kWaveY - 18.0f, kWaveW + 16.0f, kWaveH + 18.0f};
  const float x0 = std::clamp(xAtFrame(s), kWaveX, kWaveX + kWaveW);
  const float x1 = std::clamp(xAtFrame(e), kWaveX, kWaveX + kWaveW);
  c.roundRect(x0, kWaveY, std::max(2.0f, x1 - x0), kWaveH, 4.0f, kInk);
  for (int i = 0; i < kBars; ++i) {
    const float bx = kWaveX + static_cast<float>(i) * (kWaveW - 3.0f) / static_cast<float>(kBars - 1);
    const float h = std::max(2.0f, peaks_[static_cast<size_t>(i)] * (kWaveH - 8.0f));
    const bool inside = bx + 1.5f >= x0 && bx + 1.5f < x1;
    c.rect(bx, kWaveY + kWaveH * 0.5f - h * 0.5f, 3.0f, h, inside ? kCard : kInk);
  }

  const struct {
    float x;
    const char* label;
    bool active;
  } handles[2] = {{x0, "S", drag_.kind == Drag::Start}, {x1, "E", drag_.kind == Drag::End}};
  for (const auto& h : handles) {
    const float hx = std::round(h.x);
    c.rect(hx - 1.0f, kWaveY - 16.0f, h.active ? 4.0f : 3.0f, kWaveH + 16.0f, kInk);
    c.rect(hx - 1.0f, kWaveY - 16.0f, 14.0f, 14.0f, kInk);
    c.text(FontId::MonoBold, 9, hx + 2.5f, kWaveY - 5.5f, kCard, h.label);
  }

  const int playhead = engine_.padPosition(pad_);
  if (playhead >= 0 && static_cast<size_t>(playhead) >= viewStart_ && static_cast<size_t>(playhead) <= viewEnd_) {
    c.rect(xAtFrame(static_cast<size_t>(playhead)), kWaveY, 2.0f, kWaveH, kRec);
  }

  c.text(FontId::MonoBold, 10, kWaveX, 272.0f, kInk, fmt("%.3f", static_cast<double>(viewStart_) / rate));
  c.text(FontId::Mono, 9, kWaveX + kWaveW * 0.5f, 272.0f, kMuted, "ZOOMED TO SLICE · SNAP ZERO-X", Align::Center);
  c.text(FontId::MonoBold, 10, kWaveX + kWaveW, 272.0f, kInk, fmt("%.3fs", static_cast<double>(viewEnd_) / rate),
         Align::Right);
}

void EditScreen::drawTiles(Canvas& c) {
  for (int i = 0; i < kParamCount; ++i) {
    const int row = i / 6;
    const int col = i % 6;
    const float x = 24.0f + static_cast<float>(col) * (kTileW + kTileGap);
    const float y = kTilesY + static_cast<float>(row) * (kTileH + kTileGap);
    tileRects_[i] = {x, y, kTileW, kTileH};

    const bool focused = i == focus_;
    const bool on = enabled(i);
    const Color bg = focused ? kInk : kCard;
    const Color fg = focused ? kCard : on ? kInk : kMuted;
    drawSleeveCard(c, x, y, kTileW, kTileH, 14.0f);
    c.roundRect(x, y, kTileW, kTileH, 14.0f, bg);
    c.text(FontId::MonoBold, 10, x + 14.0f, y + 22.0f, focused ? kOnInk : kMuted, kLabels[i]);
    c.text(FontId::MonoBold, 20, x + 14.0f, y + 56.0f, fg, c.fit(FontId::MonoBold, 20, valueText(i), kTileW - 28.0f));

    const float trackX = x + 14.0f;
    const float trackW = kTileW - 28.0f;
    const float trackY = y + 76.0f;
    if (isEnum(i)) {
      const int n = enumCount(i);
      const int idx = enumIndex(i);
      for (int k = 0; k < n; ++k) {
        const float bx = trackX + static_cast<float>(k) * 18.0f;
        if (k == idx) {
          c.roundRect(bx, trackY, 12.0f, 12.0f, 2.0f, fg);
        } else {
          c.roundRectStroke(bx, trackY, 12.0f, 12.0f, 2.0f, 1.5f, fg);
        }
      }
    } else {
      const Color track = focused ? rgb(0xefefec, 70) : rgb(0x111111, 40);
      c.roundRect(trackX, trackY + 4.0f, trackW, 5.0f, 2.5f, track);
      const float r = std::clamp(ratio(i), 0.0f, 1.0f);
      if (on) {
        if (centered(i)) {
          const float mid = trackX + trackW * 0.5f;
          const float pos = trackX + trackW * r;
          c.rect(std::min(mid, pos), trackY + 4.0f, std::max(2.0f, std::fabs(pos - mid)), 5.0f, fg);
          c.rect(mid - 1.0f, trackY + 1.0f, 2.0f, 11.0f, fg);
        } else {
          c.roundRect(trackX, trackY + 4.0f, std::max(5.0f, trackW * r), 5.0f, 2.5f, fg);
        }
      }
    }
  }
}

}
