#include "tuff/ui/mix_screen.h"

#include <algorithm>
#include <cmath>

#include "tuff/ui/tabs.h"

namespace tuff::ui {

namespace {

constexpr float kStripsX = 44.0f;
constexpr float kStripsY = 152.0f;
constexpr float kStripW = 44.0f;
constexpr float kStripPitch = 48.0f;
constexpr float kStripH = 352.0f;
constexpr float kFaderTop = 44.0f;
constexpr float kFaderH = 180.0f;
constexpr float kMasterX = 824.0f;
constexpr float kMasterW = 92.0f;
constexpr float kMinDb = -48.0f;
constexpr float kMaxDb = 6.0f;
constexpr float kMeterFloorDb = -48.0f;
constexpr float kMeterFall = 0.6f;
constexpr uint32_t kPeakHoldFrames = 60;
constexpr uint32_t kClipFrames = 120;
constexpr uint32_t kDoubleTapFrames = 18;
constexpr uint32_t kRepeatDelay = 18;
constexpr uint32_t kRepeatEvery = 2;

float faderFrac(float db) { return std::clamp((db - kMinDb) / (kMaxDb - kMinDb), 0.0f, 1.0f); }

float masterFrac(float db) {
  return std::clamp((db - Engine::kMasterMinDb) / (Engine::kMasterMaxDb - Engine::kMasterMinDb), 0.0f, 1.0f);
}

float meterFrac(float db) { return std::clamp((db - kMeterFloorDb) / (kMaxDb - kMeterFloorDb), 0.0f, 1.0f); }

float toDb(float linear) { return linear > 1.0e-6f ? 20.0f * std::log10(linear) : -120.0f; }

std::string panText(float pan) {
  const int v = static_cast<int>(std::lround(pan * 50.0f));
  return v == 0 ? "C" : fmti(v < 0 ? "L%d" : "R%d", std::abs(v));
}

std::string dbText(float db) {
  const float r = std::round(db * 10.0f) / 10.0f;
  if (r == 0.0f) return "0.0";
  return fmt(r > 0.0f ? "+%.1f" : "%.1f", r);
}

void leftRightIcon(Canvas& c, float x, float y, float s, Color col) {
  c.line(x + s * 0.3f, y, x, y + s * 0.5f, 1.6f, col);
  c.line(x, y + s * 0.5f, x + s * 0.3f, y + s, 1.6f, col);
  c.line(x + s * 0.7f, y, x + s, y + s * 0.5f, 1.6f, col);
  c.line(x + s, y + s * 0.5f, x + s * 0.7f, y + s, 1.6f, col);
}

void toggleBox(Canvas& c, float x, float y, float w, float h, bool on, Color fg, Color bgOn, const char* label) {
  if (on) {
    c.roundRect(x, y, w, h, 6.0f, fg);
  } else {
    c.roundRectStroke(x, y, w, h, 6.0f, 1.5f, fg);
  }
  c.text(FontId::MonoBold, 11, x + w * 0.5f, centerBaseline(y + h * 0.5f, 11), on ? bgOn : fg, label, Align::Center);
}

}

MixScreen::MixScreen(Engine& engine, Sequencer& sequencer) : engine_(engine), seq_(sequencer) {}

void MixScreen::open(int bank, int selectedPad) {
  bank_ = std::clamp(bank, 0, Engine::kBanks - 1);
  selected_ = std::clamp(selectedPad, 0, Engine::kPads - 1);
  if (selected_ / Engine::kPadsPerBank != bank_) selected_ = bank_ * Engine::kPadsPerBank;
  drag_ = Drag{};
  hold_ = Hold::None;
  auditioning_ = false;
  for (int p = 0; p < Engine::kPads; ++p) engine_.padMeter(p);
  float l = 0.0f;
  float r = 0.0f;
  bool clip = false;
  engine_.masterMeter(l, r, clip);
  for (Meter& m : meters_) m = Meter{};
  masterL_ = Meter{};
  masterR_ = Meter{};
}

bool MixScreen::consumeChanged() {
  const bool c = changed_;
  changed_ = false;
  return c;
}

bool MixScreen::anySolo() const {
  for (int p = 0; p < Engine::kPads; ++p) {
    if (engine_.pad(p).solo && engine_.padLoaded(p)) return true;
  }
  return false;
}

bool MixScreen::audible(int pad) const {
  const PadSettings& p = engine_.pad(pad);
  return anySolo() ? p.solo : !p.mute;
}

void MixScreen::select(int pad) {
  selected_ = (pad % Engine::kPads + Engine::kPads) % Engine::kPads;
  bank_ = selected_ / Engine::kPadsPerBank;
}

void MixScreen::setLevel(int pad, float db) {
  if (pad == kMaster) {
    engine_.setMaster(std::round(db * 10.0f) / 10.0f);
    changed_ = true;
    return;
  }
  if (!engine_.padLoaded(pad)) return;
  PadSettings& p = engine_.pad(pad);
  const float v = std::clamp(std::round(db * 10.0f) / 10.0f, kMinDb, kMaxDb);
  if (v == p.volumeDb) return;
  p.volumeDb = v;
  engine_.commitPad(pad);
  changed_ = true;
}

void MixScreen::setPan(int pad, float pan) {
  if (!engine_.padLoaded(pad)) return;
  PadSettings& p = engine_.pad(pad);
  const float v = std::clamp(std::round(pan * 50.0f) / 50.0f, -1.0f, 1.0f);
  if (v == p.pan) return;
  p.pan = v;
  engine_.commitPad(pad);
  changed_ = true;
}

void MixScreen::toggleMute(int pad) {
  if (!engine_.padLoaded(pad)) return;
  PadSettings& p = engine_.pad(pad);
  p.mute = !p.mute;
  engine_.commitPad(pad);
  changed_ = true;
}

void MixScreen::toggleSolo(int pad) {
  if (!engine_.padLoaded(pad)) return;
  PadSettings& p = engine_.pad(pad);
  p.solo = !p.solo;
  engine_.commitPad(pad);
  changed_ = true;
}

void MixScreen::audition(bool on) {
  if (on) {
    engine_.trigger(selected_, 1.0f);
    auditioning_ = true;
  } else if (auditioning_) {
    engine_.release(selected_);
    auditioning_ = false;
  }
}

void MixScreen::stepMeter(Meter& m, float linear) {
  const float db = toDb(linear);
  m.level = std::max(db, m.level - kMeterFall);
  if (db >= m.peak) {
    m.peak = db;
    m.peakFrame = frame_;
  } else if (frame_ - m.peakFrame > kPeakHoldFrames) {
    m.peak = std::max(m.level, m.peak - kMeterFall);
  }
}

void MixScreen::updateMeters() {
  for (int p = 0; p < Engine::kPads; ++p) stepMeter(meters_[static_cast<size_t>(p)], engine_.padMeter(p));
  float l = 0.0f;
  float r = 0.0f;
  bool clip = false;
  engine_.masterMeter(l, r, clip);
  stepMeter(masterL_, l);
  stepMeter(masterR_, r);
  masterPeakDb_ = std::max(masterPeakDb_, toDb(std::max(l, r)));
  if (clip) clipUntil_ = frame_ + kClipFrames;
}

MixScreen::Action MixScreen::touchDown(int id, float x, float y) {
  if (playRect_.hit(x, y)) {
    if (!seq_.playing() && seq_.target() == PlayTarget::Song && seq_.song().steps.empty()) {
      seq_.setTarget(PlayTarget::Sequence);
    }
    seq_.togglePlay();
    return Action::None;
  }
  if (bounceRect_.hit(x, y)) {
    audition(false);
    return Action::Bounce;
  }
  for (int b = 0; b < Engine::kBanks; ++b) {
    const Rect& r = bankRects_[static_cast<size_t>(b)];
    if (x >= r.x - 2.0f && x < r.x + r.w + 2.0f && y >= r.y - 10.0f && y < r.y + r.h + 10.0f) {
      select(b * Engine::kPadsPerBank + selected_ % Engine::kPadsPerBank);
      return Action::None;
    }
  }
  if (x >= clipRect_.x - 6.0f && x < clipRect_.x + clipRect_.w + 6.0f && y >= clipRect_.y - 8.0f &&
      y < clipRect_.y + clipRect_.h + 60.0f) {
    clipUntil_ = 0;
    masterPeakDb_ = -120.0f;
    return Action::None;
  }

  const float ry = y - kStripsY;
  if (ry < 0.0f || ry >= kStripH) return Action::None;

  int target = -100;
  DragKind kind = DragKind::None;
  if (x >= kMasterX && x < kMasterX + kMasterW) {
    if (ry >= kFaderTop - 10.0f && ry < kFaderTop + kFaderH + 12.0f) {
      target = kMaster;
      kind = DragKind::Level;
    }
  } else if (x >= kStripsX && x < kStripsX + kStripPitch * Engine::kPadsPerBank) {
    const int local = std::clamp(static_cast<int>((x - kStripsX) / kStripPitch), 0, Engine::kPadsPerBank - 1);
    const int pad = bank_ * Engine::kPadsPerBank + local;
    select(pad);
    if (ry >= 284.0f && ry < 315.0f) {
      toggleMute(pad);
      return Action::None;
    }
    if (ry >= 315.0f) {
      toggleSolo(pad);
      return Action::None;
    }
    target = pad;
    if (ry >= kFaderTop - 8.0f && ry < kFaderTop + kFaderH + 8.0f) kind = DragKind::Level;
    if (ry >= 244.0f && ry < 284.0f) kind = DragKind::Pan;
  }
  if (kind == DragKind::None) return Action::None;

  if (target == lastTapTarget_ && kind == lastTapKind_ && frame_ - lastTapFrame_ <= kDoubleTapFrames) {
    if (kind == DragKind::Level) setLevel(target, 0.0f);
    if (kind == DragKind::Pan) setPan(target, 0.0f);
    lastTapTarget_ = -100;
    return Action::None;
  }
  lastTapTarget_ = target;
  lastTapKind_ = kind;
  lastTapFrame_ = frame_;

  drag_ = Drag{};
  drag_.id = id;
  drag_.target = target;
  drag_.kind = kind;
  drag_.startX = x;
  drag_.startY = y;
  if (target == kMaster) {
    drag_.startValue = engine_.masterDb();
  } else {
    drag_.startValue = kind == DragKind::Level ? engine_.pad(target).volumeDb : engine_.pad(target).pan;
  }
  return Action::None;
}

void MixScreen::touchMove(int id, float x, float y) {
  if (drag_.id != id) return;
  if (drag_.kind == DragKind::Level) {
    const float span = drag_.target == kMaster ? Engine::kMasterMaxDb - Engine::kMasterMinDb : kMaxDb - kMinDb;
    setLevel(drag_.target, drag_.startValue + (drag_.startY - y) * span / kFaderH);
  } else if (drag_.kind == DragKind::Pan) {
    setPan(drag_.target, drag_.startValue + (x - drag_.startX) / 100.0f);
  }
}

void MixScreen::touchUp(int id) {
  if (drag_.id == id) drag_ = Drag{};
}

MixScreen::Action MixScreen::buttonDown(Button b) {
  switch (b) {
    case Button::Circle:
      audition(false);
      return Action::Back;
    case Button::Cross:
      audition(true);
      break;
    case Button::Triangle:
      toggleMute(selected_);
      break;
    case Button::Square:
      toggleSolo(selected_);
      break;
    case Button::Left:
      audition(false);
      select(selected_ - 1);
      break;
    case Button::Right:
      audition(false);
      select(selected_ + 1);
      break;
    case Button::Up:
    case Button::Down:
      holdDir_ = b == Button::Up ? 1 : -1;
      hold_ = Hold::Level;
      holdFrame_ = frame_;
      setLevel(selected_, engine_.pad(selected_).volumeDb + 0.5f * static_cast<float>(holdDir_));
      break;
    case Button::L:
    case Button::R:
      holdDir_ = b == Button::L ? -1 : 1;
      hold_ = Hold::Pan;
      holdFrame_ = frame_;
      setPan(selected_, engine_.pad(selected_).pan + 0.02f * static_cast<float>(holdDir_));
      break;
    default:
      break;
  }
  return Action::None;
}

void MixScreen::buttonUp(Button b) {
  if (b == Button::Cross) audition(false);
  if (b == Button::Up || b == Button::Down || b == Button::L || b == Button::R) hold_ = Hold::None;
}

void MixScreen::draw(Canvas& c, uint32_t frame) {
  frame_ = frame;
  if (hold_ != Hold::None) {
    const uint32_t held = frame_ - holdFrame_;
    if (held > kRepeatDelay && held % kRepeatEvery == 0) {
      if (hold_ == Hold::Level) setLevel(selected_, engine_.pad(selected_).volumeDb + 0.5f * static_cast<float>(holdDir_));
      if (hold_ == Hold::Pan) setPan(selected_, engine_.pad(selected_).pan + 0.02f * static_cast<float>(holdDir_));
    }
  }
  updateMeters();
  drawTop(c);
  drawCard(c);
  for (int i = 0; i < Engine::kPadsPerBank; ++i) drawStrip(c, i);
  drawMaster(c);
}

void MixScreen::drawTop(Canvas& c) {
  const float midY = 44.0f;
  float bx = 24.0f + TabBar::width(c) + 16.0f;
  for (int b = 0; b < Engine::kBanks; ++b) {
    const bool active = b == bank_;
    bankRects_[static_cast<size_t>(b)] = {bx, midY - 13.0f, 26.0f, 26.0f};
    if (active) {
      c.roundRect(bx, midY - 13.0f, 26.0f, 26.0f, 6.0f, kInk);
    } else {
      c.roundRectStroke(bx, midY - 13.0f, 26.0f, 26.0f, 6.0f, 1.5f, kInk);
    }
    const std::string letter(1, static_cast<char>('A' + b));
    c.text(FontId::Display, 12, bx + 13.0f, centerBaseline(midY, 12), active ? kCard : kInk, letter, Align::Center);
    bx += 30.0f;
  }

  playRect_ = {936.0f - 96.0f, midY - 17.0f, 96.0f, 34.0f};
  drawPlayButton(c, playRect_.x, midY, seq_.playing());
  bounceRect_ = {playRect_.x - 10.0f - kBounceButtonW, midY - 17.0f, kBounceButtonW, 34.0f};
  drawBounceButton(c, bounceRect_.x, midY);
  std::string pos;
  if (seq_.countingIn()) {
    pos = fmti("COUNT %d", std::max(1, static_cast<int>(-seq_.position()) / kPpq + 1));
  } else if (seq_.songPlaying()) {
    pos = fmti("SONG %02d · ", seq_.songStep() + 1) + barPosition(seq_.songPosition());
  } else {
    pos = barPosition(seq_.position());
  }
  c.text(FontId::MonoBold, 14, bounceRect_.x - 14.0f, centerBaseline(midY, 14), kInk, pos, Align::Right);
}

void MixScreen::drawCard(Canvas& c) {
  const Notch sleeve{14.0f, 70.0f, 932.0f, 462.0f, 320.0f, 52.0f, 24.0f};
  const Notch card{24.0f, 80.0f, 912.0f, 442.0f, 300.0f, 52.0f, 16.0f};
  c.notched(sleeve, kSleeveFill);
  c.notchedStroke(sleeve, 1.5f, kSleeveLine);
  c.notched(card, kCard);

  int muted = 0;
  int soloed = 0;
  for (int p = 0; p < Engine::kPads; ++p) {
    if (!engine_.padLoaded(p)) continue;
    muted += engine_.pad(p).mute ? 1 : 0;
    soloed += engine_.pad(p).solo ? 1 : 0;
  }
  std::string info = std::string("/ BANK ") + static_cast<char>('A' + bank_);
  if (muted > 0) info += fmti(" · %d MUTED", muted);
  if (soloed > 0) info += fmti(" · %d SOLO", soloed);
  float tx = 44.0f;
  tx += c.text(FontId::Display, 24, tx, 110.0f, kInk, "MIX") + 10.0f;
  c.text(FontId::MonoBold, 11, tx, 110.0f, kInk, c.fit(FontId::MonoBold, 11, info, 300.0f - (tx - 24.0f)));

  drawSleeveCard(c, 340.0f, 80.0f, 596.0f, 36.0f, 12.0f);
  c.roundRect(340.0f, 80.0f, 596.0f, 36.0f, 12.0f, kCard);
  const bool loaded = engine_.padLoaded(selected_);
  const PadSettings& p = engine_.pad(selected_);
  const std::string name = padLabel(selected_) + " · " + (loaded ? upper(p.name) : "EMPTY");
  const std::string shown = c.fit(FontId::Display, 13, name, 150.0f);
  const float pw = c.textWidth(FontId::Display, 13, shown) + 28.0f;
  c.roundRect(348.0f, 85.0f, pw, 26.0f, 13.0f, kInk);
  c.text(FontId::Display, 13, 348.0f + pw * 0.5f, centerBaseline(98.0f, 13), kCard, shown, Align::Center);
  if (loaded) {
    c.text(FontId::MonoBold, 10, 348.0f + pw + 10.0f, centerBaseline(98.0f, 10), kInk,
           dbText(p.volumeDb) + " DB · " + panText(p.pan));
  }

  const float hb = centerBaseline(98.0f, 10);
  float rx = 920.0f;
  rx -= c.text(FontId::MonoBold, 10, rx, hb, kInk, "SOLO", Align::Right) + 14.0f;
  squareIcon(c, rx, 93.5f, 9.0f, kInk);
  rx -= 10.0f;
  rx -= c.text(FontId::MonoBold, 10, rx, hb, kInk, "MUTE ·", Align::Right) + 16.0f;
  triangleIcon(c, rx, 93.0f, 10.0f, kInk);
  rx -= 10.0f;
  rx -= c.text(FontId::MonoBold, 10, rx, hb, kInk, "L/R PAN ·", Align::Right) + 6.0f;
  rx -= c.text(FontId::MonoBold, 10, rx, hb, kInk, "LEVEL ·", Align::Right) + 16.0f;
  upDownIcon(c, rx, 92.5f, 10.0f, kInk);
  rx -= 10.0f;
  rx -= c.text(FontId::MonoBold, 10, rx, hb, kInk, "PAD ·", Align::Right) + 16.0f;
  leftRightIcon(c, rx, 93.0f, 10.0f, kInk);
}

void MixScreen::drawStrip(Canvas& c, int local) {
  const int pad = bank_ * Engine::kPadsPerBank + local;
  const float x = kStripsX + static_cast<float>(local) * kStripPitch;
  const float y0 = kStripsY;
  const bool loaded = engine_.padLoaded(pad);
  const bool sel = pad == selected_;
  const PadSettings& p = engine_.pad(pad);
  const bool dim = !loaded || !audible(pad);

  const Color fg = sel ? kCard : kInk;
  const Color faded = sel ? rgb(0xefefec, 110) : rgb(0x111111, 100);
  const Color body = dim ? faded : fg;
  const Color label = dim ? faded : sel ? kOnInk : kMuted;
  const Color track = sel ? rgb(0xefefec, 115) : rgb(0x111111, 90);
  const Color meterTrack = sel ? rgb(0xefefec, 50) : rgb(0x111111, 30);

  if (sel) c.roundRect(x, y0, kStripW, kStripH, 8.0f, kInk);
  const float cx = x + kStripW * 0.5f;
  c.text(FontId::MonoBold, 9, cx, y0 + 16.0f, body, padLabel(pad), Align::Center);
  c.text(FontId::MonoBold, 9, cx, y0 + 30.0f, label, c.fit(FontId::MonoBold, 9, loaded ? upper(p.name) : "EMPTY", 42.0f),
         Align::Center);

  const float top = y0 + kFaderTop;
  c.rect(x + 20.0f, top, 2.0f, kFaderH, track);
  c.rect(x + 13.0f, top + (1.0f - faderFrac(0.0f)) * kFaderH - 0.75f, 16.0f, 1.5f, track);

  const Meter& m = meters_[static_cast<size_t>(pad)];
  c.rect(x + 37.0f, top, 3.0f, kFaderH, meterTrack);
  const float mh = meterFrac(m.level) * kFaderH;
  if (mh > 0.0f) c.rect(x + 37.0f, top + kFaderH - mh, 3.0f, mh, body);
  const float ph = meterFrac(m.peak) * kFaderH;
  if (ph > 1.0f) c.rect(x + 37.0f, top + kFaderH - ph - 1.0f, 3.0f, 2.0f, body);

  if (loaded) {
    const float fy = top + (1.0f - faderFrac(p.volumeDb)) * kFaderH;
    c.roundRect(x + 7.0f, fy - 7.0f, 28.0f, 14.0f, 3.0f, dim ? faded : (sel ? kCard : kInk));
    c.rect(x + 11.0f, fy - 0.75f, 20.0f, 1.5f, sel ? kInk : kCard);
  }

  c.text(FontId::MonoBold, 10, cx, y0 + 242.0f, body, loaded ? dbText(p.volumeDb) : "--", Align::Center);
  c.rect(x + 6.0f, y0 + 255.25f, 32.0f, 1.5f, track);
  c.rect(x + 21.25f, y0 + 253.0f, 1.5f, 6.0f, track);
  if (loaded) c.rect(x + 20.5f + p.pan * 14.5f, y0 + 252.0f, 3.0f, 8.0f, body);
  c.text(FontId::MonoBold, 9, cx, y0 + 274.0f, body, loaded ? panText(p.pan) : "", Align::Center);

  const Color bg = sel ? kInk : kCard;
  toggleBox(c, x + 4.0f, y0 + 286.0f, 36.0f, 26.0f, loaded && p.mute, loaded ? fg : faded, bg, "M");
  toggleBox(c, x + 4.0f, y0 + 318.0f, 36.0f, 26.0f, loaded && p.solo, loaded ? fg : faded, bg, "S");
}

void MixScreen::drawMaster(Canvas& c) {
  const float x = kMasterX;
  const float y0 = kStripsY;
  const float cx = x + kMasterW * 0.5f;
  c.roundRectStroke(x, y0, kMasterW, kStripH, 10.0f, 1.5f, kInk);
  c.text(FontId::Display, 12, cx, y0 + 20.0f, kInk, "MASTER", Align::Center);
  c.text(FontId::Mono, 9, cx, y0 + 34.0f, kMuted, "STEREO OUT", Align::Center);

  const float top = y0 + kFaderTop;
  const Color track = rgb(0x111111, 90);
  c.rect(x + 29.0f, top, 2.0f, kFaderH, track);
  c.rect(x + 18.0f, top + (1.0f - masterFrac(0.0f)) * kFaderH - 0.75f, 24.0f, 1.5f, track);
  const Meter* ms[2] = {&masterL_, &masterR_};
  for (int k = 0; k < 2; ++k) {
    const float mx = x + 58.0f + static_cast<float>(k) * 10.0f;
    c.rect(mx, top, 5.0f, kFaderH, rgb(0x111111, 30));
    const float mh = meterFrac(ms[k]->level) * kFaderH;
    if (mh > 0.0f) c.rect(mx, top + kFaderH - mh, 5.0f, mh, kInk);
    const float ph = meterFrac(ms[k]->peak) * kFaderH;
    if (ph > 1.0f) c.rect(mx, top + kFaderH - ph - 1.0f, 5.0f, 2.0f, kInk);
  }
  c.rect(x + 56.0f, top + (1.0f - meterFrac(0.0f)) * kFaderH - 0.5f, 19.0f, 1.0f, kInk);
  const float fy = top + (1.0f - masterFrac(engine_.masterDb())) * kFaderH;
  c.roundRect(x + 12.0f, fy - 8.0f, 36.0f, 16.0f, 3.0f, kInk);
  c.rect(x + 17.0f, fy - 0.75f, 26.0f, 1.5f, kCard);

  const float db = engine_.masterDb();
  c.text(FontId::MonoBold, 12, cx, y0 + 246.0f, kInk, db <= Engine::kMasterMinDb ? "OFF" : dbText(db) + " DB", Align::Center);

  clipRect_ = {x + 14.0f, y0 + 256.0f, 64.0f, 22.0f};
  const bool lit = frame_ < clipUntil_;
  if (lit) {
    c.roundRect(clipRect_.x, clipRect_.y, clipRect_.w, clipRect_.h, 11.0f, kInk);
  } else {
    c.roundRectStroke(clipRect_.x, clipRect_.y, clipRect_.w, clipRect_.h, 11.0f, 1.5f, kInk);
  }
  c.text(FontId::MonoBold, 9, cx, centerBaseline(clipRect_.y + 11.0f, 9), lit ? kCard : kInk, "CLIP", Align::Center);
  c.text(FontId::Mono, 9, cx, y0 + 298.0f, kMuted, "PEAK", Align::Center);
  c.text(FontId::MonoBold, 11, cx, y0 + 313.0f, kInk, masterPeakDb_ < -90.0f ? "-INF" : dbText(masterPeakDb_) + " DB",
         Align::Center);
  c.text(FontId::Mono, 9, cx, y0 + 338.0f, kMuted, "TAP TO RESET", Align::Center);
}

}
