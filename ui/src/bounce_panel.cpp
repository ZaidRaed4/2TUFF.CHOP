#include "tuff/ui/bounce_panel.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace tuff::ui {

namespace {

constexpr float kX0 = 180.0f;
constexpr float kX1 = 780.0f;
constexpr float kRowY = 122.0f;
constexpr float kRowPitch = 40.0f;
constexpr float kRowHalf = 18.0f;
constexpr float kControlX = 296.0f;
constexpr float kGoY = 382.0f;
constexpr float kGoH = 64.0f;
constexpr int kPasses[] = {1, 2, 4, 8};
const char* const kRowLabels[] = {"[TO]", "[SOURCE]", "[PASSES]", "[LOOP]", "[NORMALIZE]", "[STEMS]"};
const Color kFadedInk = rgb(0x111111, 90);

std::string clock(double seconds) {
  const int s = static_cast<int>(std::lround(std::max(0.0, seconds)));
  return fmti("%d:", s / 60) + fmti("%02d", s % 60);
}

std::string clockTenths(double seconds) {
  const double s = std::max(0.0, seconds);
  const int minutes = static_cast<int>(s / 60.0);
  return fmti("%d:", minutes) + fmt("%04.1f", s - minutes * 60.0);
}

const char* modeName(PlayMode m) {
  switch (m) {
    case PlayMode::Loop: return "LOOP";
    case PlayMode::NoteOn: return "HOLD";
    default: return "1-SHOT";
  }
}

void pillButton(Canvas& c, float x, float y, float w, float h, bool filled, Color ink, const std::string& label, int icon) {
  if (filled) {
    c.roundRect(x, y, w, h, h * 0.5f, ink);
  } else {
    c.roundRectStroke(x, y, w, h, h * 0.5f, 1.5f, ink);
  }
  const Color fg = filled ? kCard : ink;
  const float mid = y + h * 0.5f;
  const float tw = c.textWidth(FontId::MonoBold, 12, label);
  const float total = tw + (icon >= 0 ? 20.0f : 0.0f);
  float tx = x + (w - total) * 0.5f;
  if (icon == 0) crossIcon(c, tx, mid - 5.0f, 10.0f, fg);
  if (icon == 1) circleIcon(c, tx, mid - 5.0f, 10.0f, fg, filled ? ink : kCard);
  if (icon == 2) triangleIcon(c, tx, mid - 5.5f, 11.0f, fg);
  if (icon >= 0) tx += 20.0f;
  c.text(FontId::MonoBold, 12, tx, centerBaseline(mid, 12), fg, label);
}

}

BouncePanel::BouncePanel(Engine& engine, Sequencer& sequencer, std::string dir, std::string exportDir)
    : engine_(engine),
      seq_(sequencer),
      dir_(std::move(dir)),
      exportDir_(exportDir),
      bounce_(engine, sequencer, std::move(exportDir)) {}

void BouncePanel::refreshPreview() {
  previewName_ = nextFreeName(engine_, dir_, "RS");
  previewPad_ = firstEmptyPad(engine_, bank_);
  previewBase_ = bounce_.exportBase(settings_);
  BounceSettings s = settings_;
  s.stems = true;
  previewStems_ = static_cast<int>(bounce_.stemPads(s).size());
}

void BouncePanel::open(int bank) {
  if (bounce_.live()) {
    stopLive();
    return;
  }
  if (bounce_.rendering()) {
    visible_ = true;
    return;
  }
  bank_ = std::clamp(bank, 0, Engine::kBanks - 1);
  phase_ = Phase::Setup;
  visible_ = true;
  if (!rowEnabled(focus_)) focus_ = SourceRow;
  refreshPreview();
}

void BouncePanel::close() {
  visible_ = false;
  phase_ = Phase::Setup;
}

void BouncePanel::stopLive() {
  bounce_.stopLive();
  phase_ = Phase::Working;
  visible_ = true;
}

bool BouncePanel::consumeChanged() {
  const bool c = changed_;
  changed_ = false;
  return c;
}

bool BouncePanel::rowEnabled(int row) const {
  if (row == PassesRow || row == LoopRow) return settings_.source == BounceSource::Sequence;
  if (row == StemsRow) return toFile();
  if (row == NormalizeRow) return !(toFile() && settings_.stems);
  return true;
}

int BouncePanel::optionCount(int row) const {
  if (row == ToRow) return 2;
  if (row == SourceRow) return toFile() ? 2 : 3;
  if (row == PassesRow) return toFile() ? 4 : 3;
  return 1;
}

int BouncePanel::optionIndex(int row) const {
  if (row == ToRow) return toFile() ? 1 : 0;
  if (row == SourceRow) return static_cast<int>(settings_.source);
  if (row == PassesRow) return settings_.passes >= 8 ? 3 : settings_.passes >= 4 ? 2 : settings_.passes == 2 ? 1 : 0;
  return 0;
}

std::string BouncePanel::optionLabel(int row, int i) const {
  if (row == ToRow) return i == 0 ? "PAD" : "WAV FILE";
  if (row == SourceRow) {
    if (i == 0) return fmti("SEQ %02d", seq_.current() + 1);
    return i == 1 ? "SONG" : "LIVE";
  }
  if (row == PassesRow) return fmti("%d", kPasses[i]);
  return "";
}

std::string BouncePanel::rowHint(int row) const {
  switch (row) {
    case ToRow:
      return toFile() ? "SAVED IN EXPORTS · NO LENGTH LIMIT" : "NEW SAMPLE · READY TO CHOP";
    case StemsRow:
      if (!toFile()) return "WAV FILES ONLY";
      return settings_.stems ? fmti("%d FILES, ONE PER PAD", previewStems_) : "ONE STEREO MIX";
    case SourceRow:
      if (settings_.source == BounceSource::Live) return "RECORDS WHAT YOU PLAY · UP TO 60s";
      if (settings_.source == BounceSource::Song) {
        if (seq_.song().steps.empty()) return "SONG IS EMPTY";
        return fmti("%d STEPS · ", static_cast<int>(seq_.song().steps.size())) + clock(bounce_.plannedSeconds(settings_));
      }
      return fmti("%d BAR", seq_.active().bars) + (seq_.active().bars == 1 ? "" : "S") + fmt(" · %.1f BPM", seq_.bpm());
    case PassesRow:
      return fmt("LENGTH %.2fs", bounce_.plannedSeconds(settings_));
    case LoopRow:
      return settings_.seamless ? "PLAYS ONE PASS FIRST · SEAMLESS LOOP" : "STARTS COLD · KEEPS THE RING-OUT";
    case NormalizeRow:
      if (toFile() && settings_.stems) return "STEMS KEEP THEIR MIX LEVELS";
      return settings_.normalize ? "PEAK TO -0.3 DB" : "LEVEL AS PLAYED";
    default:
      return "";
  }
}

void BouncePanel::setOption(int row, int index) {
  switch (row) {
    case ToRow:
      settings_.dest = index == 1 ? BounceDest::File : BounceDest::Pad;
      if (toFile() && settings_.source == BounceSource::Live) settings_.source = BounceSource::Sequence;
      if (!toFile() && settings_.passes > 4) settings_.passes = 4;
      refreshPreview();
      break;
    case SourceRow:
      settings_.source = static_cast<BounceSource>(std::clamp(index, 0, optionCount(SourceRow) - 1));
      refreshPreview();
      break;
    case PassesRow:
      settings_.passes = kPasses[std::clamp(index, 0, optionCount(PassesRow) - 1)];
      break;
    case StemsRow:
      settings_.stems = !settings_.stems;
      break;
    case LoopRow:
      settings_.seamless = !settings_.seamless;
      break;
    case NormalizeRow:
      settings_.normalize = !settings_.normalize;
      break;
    default:
      break;
  }
}

void BouncePanel::change(int row, int dir) {
  if (!rowEnabled(row)) return;
  if (optionCount(row) > 1) {
    setOption(row, std::clamp(optionIndex(row) + dir, 0, optionCount(row) - 1));
  } else {
    setOption(row, 0);
  }
}

void BouncePanel::moveFocus(int dir) {
  int r = focus_;
  for (int i = 0; i < kRows; ++i) {
    r = (r + dir + kRows) % kRows;
    if (rowEnabled(r)) {
      focus_ = r;
      return;
    }
  }
}

bool BouncePanel::canGo(std::string& reason) const {
  if (settings_.source == BounceSource::Song && seq_.song().steps.empty()) {
    reason = "SONG IS EMPTY";
    return false;
  }
  if (toFile()) {
    if (settings_.stems && previewStems_ == 0) {
      reason = "NO PADS PLAY HERE";
      return false;
    }
    return true;
  }
  if (settings_.source != BounceSource::Live && bounce_.plannedSeconds(settings_) > Bounce::kMaxSeconds) {
    reason = "TOO LONG · MAX 60s";
    return false;
  }
  return true;
}

void BouncePanel::go() {
  std::string reason;
  if (!canGo(reason)) return;
  bounce_.start(settings_);
  phase_ = Phase::Working;
  if (settings_.source == BounceSource::Live && bounce_.live()) visible_ = false;
}

std::string BouncePanel::sourceSummary() const {
  if (settings_.source == BounceSource::Live) return "LIVE · UP TO 60s";
  if (settings_.source == BounceSource::Song) return "SONG · " + clock(bounce_.plannedSeconds(settings_));
  return fmti("SEQ %02d", seq_.current() + 1) + fmti(" × %d", settings_.passes) + (settings_.seamless ? " · LOOP" : "");
}

std::string BouncePanel::destination() const {
  if (toFile()) {
    if (settings_.stems) return previewBase_ + "_*.WAV" + fmti(" · %d STEMS", previewStems_);
    return previewBase_ + ".WAV";
  }
  if (previewPad_ < 0) return previewName_ + ".WAV · NO EMPTY PAD";
  return previewName_ + " ON PAD " + padLabel(previewPad_);
}

void BouncePanel::update() {
  if (bounce_.state() == Bounce::State::Idle) return;
  bounce_.step(2 * kOutputRate);
  if (bounce_.state() == Bounce::State::Done && bounce_.settings().dest == BounceDest::File) {
    resultPeaks_ = bounce_.peaks();
    resultPeakDb_ = bounce_.peakDb();
    resultSeconds_ = bounce_.elapsedSeconds();
    resultFile_ = true;
    resultFiles_ = static_cast<int>(bounce_.files().size());
    resultBase_ = bounce_.base();
    const std::string& first = bounce_.files().empty() ? std::string() : bounce_.files().front();
    resultFirst_ = first.substr(first.find_last_of('/') + 1);
    bounce_.reset();
    phase_ = Phase::Result;
    visible_ = true;
  } else if (bounce_.state() == Bounce::State::Done) {
    resultFile_ = false;
    resultPeaks_ = bounce_.peaks();
    resultPeakDb_ = bounce_.peakDb();
    resultSeconds_ = bounce_.elapsedSeconds();
    const PlayMode mode = settings_.source == BounceSource::Sequence && settings_.seamless ? PlayMode::Loop : PlayMode::OneShot;
    placed_ = placeSample(engine_, bounce_.takeResult(), dir_, "RS", bank_, mode);
    resultMode_ = placed_.pad >= 0 ? engine_.pad(placed_.pad).mode : mode;
    changed_ = true;
    phase_ = Phase::Result;
    visible_ = true;
  } else if (bounce_.state() == Bounce::State::Failed) {
    error_ = bounce_.error();
    bounce_.reset();
    phase_ = Phase::Error;
    visible_ = true;
  }
}

BouncePanel::Action BouncePanel::touchDown(int, float x, float y) {
  switch (phase_) {
    case Phase::Setup:
      if (!cardRect_.hit(x, y)) {
        close();
        return Action::None;
      }
      for (int r = 0; r < kRows; ++r) {
        if (!rowEnabled(r)) continue;
        for (int i = 0; i < optionCount(r); ++i) {
          if (optionRects_[static_cast<size_t>(r)][static_cast<size_t>(i)].hit(x, y)) {
            focus_ = r;
            setOption(r, i);
            return Action::None;
          }
        }
        if (rowRects_[static_cast<size_t>(r)].hit(x, y)) focus_ = r;
      }
      if (goRect_.hit(x, y)) go();
      return Action::None;
    case Phase::Working:
      if (cancelRect_.hit(x, y) && bounce_.rendering()) {
        bounce_.cancel();
        phase_ = Phase::Setup;
      }
      return Action::None;
    case Phase::Result:
      if (chopRect_.hit(x, y) && !resultFile_ && placed_.pad >= 0) {
        close();
        return Action::Chop;
      }
      if (doneRect_.hit(x, y)) close();
      return Action::None;
    case Phase::Error:
      if (doneRect_.hit(x, y)) {
        phase_ = Phase::Setup;
        refreshPreview();
      }
      return Action::None;
  }
  return Action::None;
}

BouncePanel::Action BouncePanel::buttonDown(Button b) {
  switch (phase_) {
    case Phase::Setup:
      switch (b) {
        case Button::Up: moveFocus(-1); break;
        case Button::Down: moveFocus(1); break;
        case Button::Left:
        case Button::L: change(focus_, -1); break;
        case Button::Right:
        case Button::R: change(focus_, 1); break;
        case Button::Cross: go(); break;
        case Button::Circle: close(); break;
        default: break;
      }
      return Action::None;
    case Phase::Working:
      if (b == Button::Circle && bounce_.rendering()) {
        bounce_.cancel();
        phase_ = Phase::Setup;
      }
      return Action::None;
    case Phase::Result:
      if (b == Button::Triangle && !resultFile_ && placed_.pad >= 0) {
        close();
        return Action::Chop;
      }
      if (b == Button::Cross || b == Button::Circle) close();
      return Action::None;
    case Phase::Error:
      if (b == Button::Cross || b == Button::Circle) {
        phase_ = Phase::Setup;
        refreshPreview();
      }
      return Action::None;
  }
  return Action::None;
}

void BouncePanel::drawFrame(Canvas& c) {
  c.rect(0.0f, 0.0f, 960.0f, 544.0f, kScrim);
  const Notch sleeve{150.0f, 60.0f, 660.0f, 424.0f, 256.0f, 52.0f, 24.0f};
  const Notch card{160.0f, 70.0f, 640.0f, 404.0f, 236.0f, 52.0f, 16.0f};
  cardRect_ = {150.0f, 60.0f, 660.0f, 424.0f};
  c.notched(sleeve, kSleeveFill);
  c.notchedStroke(sleeve, 1.5f, kSleeveLine);
  c.notched(card, kCard);

  const bool done = phase_ == Phase::Result;
  const bool file = done ? resultFile_ : toFile();
  float tx = kX0;
  tx += c.text(FontId::Display, 24, tx, 100.0f, kInk, "BOUNCE") + 10.0f;
  c.text(FontId::MonoBold, 11, tx, 100.0f, kInk, file ? "/ TO FILE" : "/ TO PAD");

  drawSleeveCard(c, 412.0f, 70.0f, 388.0f, 36.0f, 12.0f);
  c.roundRect(412.0f, 70.0f, 388.0f, 36.0f, 12.0f, kCard);
  std::string name = done ? placed_.name : previewName_;
  const int pad = done ? placed_.pad : previewPad_;
  std::string to = pad >= 0 ? padLabel(pad) : "FILE";
  if (file) {
    name = done ? resultBase_ : previewBase_;
    to = settings_.stems ? "STEMS" : "WAV";
  }
  const float nw = c.textWidth(FontId::Display, 13, name);
  const float pw = nw + 30.0f + c.textWidth(FontId::Display, 13, to) + 28.0f;
  c.roundRect(420.0f, 75.0f, pw, 26.0f, 13.0f, kInk);
  c.text(FontId::Display, 13, 434.0f, centerBaseline(88.0f, 13), kCard, name);
  c.arrow(434.0f + nw + 7.0f, 88.0f, 16.0f, 4.0f, 1.5f, kCard);
  c.text(FontId::Display, 13, 434.0f + nw + 30.0f, centerBaseline(88.0f, 13), kCard, to);
  c.text(FontId::MonoBold, 10, 788.0f, centerBaseline(88.0f, 10), kInk, "STEREO · 48K · 16-BIT", Align::Right);
}

void BouncePanel::drawSetup(Canvas& c) {
  for (int r = 0; r < kRows; ++r) {
    const float y = kRowY + static_cast<float>(r) * kRowPitch;
    const float mid = y + kRowHalf;
    rowRects_[static_cast<size_t>(r)] = {176.0f, y, 608.0f, kRowHalf * 2.0f};
    const bool on = rowEnabled(r);
    const Color ink = on ? kInk : kFadedInk;
    if (r == focus_) {
      c.roundRect(174.0f, mid - 12.0f, 104.0f, 24.0f, 12.0f, kInk);
      c.text(FontId::MonoBold, 10, 184.0f, centerBaseline(mid, 10), kCard, kRowLabels[r]);
    } else {
      c.text(FontId::MonoBold, 10, 184.0f, centerBaseline(mid, 10), ink, kRowLabels[r]);
    }

    if (optionCount(r) > 1) {
      float total = 6.0f;
      float widths[kMaxOptions];
      for (int i = 0; i < optionCount(r); ++i) {
        widths[i] = std::max(44.0f, c.textWidth(FontId::MonoBold, 11, optionLabel(r, i)) + 30.0f);
        total += widths[i] + (i > 0 ? 2.0f : 0.0f);
      }
      c.roundRect(kControlX, mid - 16.0f, total, 32.0f, 16.0f, rgb(0x111111, 24));
      float bx = kControlX + 3.0f;
      for (int i = 0; i < optionCount(r); ++i) {
        const bool active = i == optionIndex(r);
        if (active) c.roundRect(bx, mid - 13.0f, widths[i], 26.0f, 13.0f, ink);
        c.text(FontId::MonoBold, 11, bx + widths[i] * 0.5f, centerBaseline(mid, 11), active ? kCard : ink, optionLabel(r, i),
               Align::Center);
        optionRects_[static_cast<size_t>(r)][static_cast<size_t>(i)] = {bx, mid - 18.0f, widths[i], 36.0f};
        bx += widths[i] + 2.0f;
      }
    } else {
      bool value = r == LoopRow ? settings_.seamless : r == StemsRow ? settings_.stems : settings_.normalize;
      if (r == NormalizeRow && !on) value = false;
      if (r == StemsRow && !on) value = false;
      if (value) {
        c.roundRect(kControlX, mid - 12.0f, 46.0f, 24.0f, 12.0f, ink);
        c.circle(kControlX + 34.0f, mid, 8.5f, kCard);
      } else {
        c.roundRectStroke(kControlX, mid - 12.0f, 46.0f, 24.0f, 12.0f, 1.5f, ink);
        c.circle(kControlX + 12.0f, mid, 7.0f, ink);
      }
      c.text(FontId::MonoBold, 11, kControlX + 58.0f, centerBaseline(mid, 11), ink, value ? "ON" : "OFF");
      optionRects_[static_cast<size_t>(r)][0] = {kControlX - 4.0f, mid - 18.0f, 100.0f, 36.0f};
    }
    c.text(FontId::MonoBold, 10, kX1, centerBaseline(mid, 10), on ? kMuted : kFadedInk, rowHint(r), Align::Right);
  }

  c.dashedLine(kX0, kGoY - 10.0f, kX1, 1.5f, 4.0f, 3.0f, kDash);
  std::string reason;
  const bool ok = canGo(reason);
  goRect_ = {kX0, kGoY, kX1 - kX0, kGoH};
  c.roundRect(goRect_.x, goRect_.y, goRect_.w, goRect_.h, 14.0f, ok ? kInk : kFadedInk);
  c.text(FontId::MonoBold, 10, kX0 + 18.0f, kGoY + 20.0f, kOnInk, "[" + sourceSummary() + " · " + destination() + "]");
  std::string main = settings_.source == BounceSource::Live ? "START RECORDING" : "BOUNCE TO PAD";
  if (toFile()) main = settings_.stems ? fmti("EXPORT %d STEMS", previewStems_) : "EXPORT WAV";
  c.text(FontId::Display, 22, kX0 + 18.0f, kGoY + 52.0f, kCard, ok ? main : reason);
  const float hb = kGoY + 52.0f;
  float rx = kX1 - 18.0f;
  rx -= c.text(FontId::MonoBold, 10, rx, hb, kOnInk, "CANCEL", Align::Right) + 16.0f;
  circleIcon(c, rx, hb - 9.0f, 10.0f, kOnInk, ok ? kInk : kFadedInk);
  rx -= 10.0f;
  rx -= c.text(FontId::MonoBold, 10, rx, hb, kOnInk, "GO ·", Align::Right) + 15.0f;
  crossIcon(c, rx, hb - 8.5f, 8.5f, kOnInk);
}

void BouncePanel::drawWave(Canvas& c, const std::vector<float>& peaks, float progress, float y, float h) {
  float top = 0.0f;
  for (float p : peaks) top = std::max(top, p);
  if (top <= 0.0f) top = 1.0f;
  const size_t n = peaks.size();
  const float pitch = (kX1 - kX0) / static_cast<float>(std::max<size_t>(n, 1));
  for (size_t i = 0; i < n; ++i) {
    const float bh = std::max(2.0f, peaks[i] / top * h);
    const bool done = static_cast<float>(i) / static_cast<float>(n) < progress;
    c.rect(kX0 + static_cast<float>(i) * pitch, y + (h - bh) * 0.5f, pitch - 2.0f, bh, done ? kInk : rgb(0x111111, 46));
  }
}

void BouncePanel::drawWorking(Canvas& c, uint32_t frame) {
  const Bounce::State st = bounce_.state();
  std::string title = st == Bounce::State::Waiting ? "GETTING READY" : st == Bounce::State::Stopping ? "SAVING" : "RENDERING";
  if (st == Bounce::State::Rendering && toFile()) {
    if (bounce_.measuring()) title = "MEASURING";
    if (settings_.stems) title = fmti("STEM %d", bounce_.job() + 1) + fmti(" / %d", bounce_.jobCount());
  }
  c.text(FontId::Display, 30, kX0, 170.0f, kInk, title);
  const float prog = bounce_.progress();
  if (st == Bounce::State::Rendering) {
    c.text(FontId::MonoBold, 30, kX1, 170.0f, kInk, fmti("%d%%", static_cast<int>(prog * 100.0f)), Align::Right);
  } else if ((frame / 20) % 2 == 0) {
    c.circle(kX1 - 8.0f, 160.0f, 6.0f, kInk);
  }
  drawWave(c, bounce_.peaks(), bounce_.live() ? 1.0f : prog, 190.0f, 120.0f);
  c.roundRect(kX0, 322.0f, kX1 - kX0, 6.0f, 3.0f, rgb(0x111111, 46));
  c.roundRect(kX0, 322.0f, std::max(6.0f, (kX1 - kX0) * prog), 6.0f, 3.0f, kInk);
  c.text(FontId::MonoBold, 10, kX0, 348.0f, kInk,
         fmt("%.2f", bounce_.elapsedSeconds()) + fmt(" / %.2fs", bounce_.totalSeconds()));
  c.text(FontId::MonoBold, 10, kX1, 348.0f, kMuted,
         bounce_.live() ? "TRIMMING SILENCE" : "SPEAKERS MUTED WHILE RENDERING", Align::Right);
  c.dashedLine(kX0, 362.0f, kX1, 1.5f, 4.0f, 3.0f, kDash);
  if (bounce_.rendering()) {
    cancelRect_ = {kX0, 376.0f, 140.0f, 44.0f};
    pillButton(c, cancelRect_.x, cancelRect_.y, cancelRect_.w, cancelRect_.h, false, kInk, "CANCEL", 1);
  } else {
    cancelRect_ = {};
  }
  std::string info = sourceSummary();
  if (toFile() && settings_.stems && bounce_.jobPad() >= 0) {
    info = padLabel(bounce_.jobPad()) + " " + upper(engine_.pad(bounce_.jobPad()).name) + " · " + info;
  }
  c.text(FontId::MonoBold, 10, kX1, 392.0f, kInk, info, Align::Right);
  c.text(FontId::MonoBold, 10, kX1, 410.0f, kMuted,
         toFile() ? "TO EXPORTS/" + destination() : "TO RESAMPLE/" + previewName_ + ".WAV", Align::Right);
}

void BouncePanel::drawResult(Canvas& c) {
  if (resultFile_) {
    c.text(FontId::Display, 30, kX0, 170.0f, kInk, "EXPORTED");
    c.text(FontId::MonoBold, 14, kX1, 170.0f, kInk, fmt("%.2fs", resultSeconds_), Align::Right);
    drawWave(c, resultPeaks_, 1.0f, 190.0f, 120.0f);
    std::string info = "STEREO · 48K · PEAK " + fmt("%.1f DB", resultPeakDb_);
    if (resultFiles_ > 1) info += fmti(" · %d STEMS", resultFiles_);
    c.text(FontId::MonoBold, 10, kX0, 348.0f, kInk, info);
    c.dashedLine(kX0, 362.0f, kX1, 1.5f, 4.0f, 3.0f, kDash);
    chopRect_ = {};
    doneRect_ = {kX0, 376.0f, 130.0f, 44.0f};
    pillButton(c, doneRect_.x, doneRect_.y, doneRect_.w, doneRect_.h, true, kInk, "DONE", 0);
    const std::string where = resultFiles_ > 1 ? "EXPORTS/" + resultBase_ + "_*.WAV" : "EXPORTS/" + resultFirst_;
    c.text(FontId::MonoBold, 10, kX1, 392.0f, kInk, upper(where), Align::Right);
    c.text(FontId::MonoBold, 10, kX1, 410.0f, kMuted, "COPY THEM OFF WITH VITASHELL", Align::Right);
    return;
  }
  const bool onPad = placed_.pad >= 0;
  c.text(FontId::Display, 30, kX0, 170.0f, kInk, onPad ? "ON PAD " + padLabel(placed_.pad) : "SAVED");
  c.text(FontId::MonoBold, 14, kX1, 170.0f, kInk, fmt("%.2fs", resultSeconds_), Align::Right);
  drawWave(c, resultPeaks_, 1.0f, 190.0f, 120.0f);
  c.text(FontId::MonoBold, 10, kX0, 348.0f, kInk,
         "STEREO · 48K · PEAK " + fmt("%.1f DB", resultPeakDb_) + " · " + modeName(resultMode_));
  std::string note;
  if (!placed_.saved) note = "COULD NOT SAVE THE FILE · THE PAD WORKS UNTIL YOU QUIT";
  if (!onPad) note = "NO EMPTY PAD · SAVED AS RESAMPLE/" + placed_.name + ".WAV";
  if (!note.empty()) c.text(FontId::MonoBold, 10, kX1, 348.0f, kInk, note, Align::Right);
  c.dashedLine(kX0, 362.0f, kX1, 1.5f, 4.0f, 3.0f, kDash);
  chopRect_ = {kX0, 376.0f, 176.0f, 44.0f};
  pillButton(c, chopRect_.x, chopRect_.y, chopRect_.w, chopRect_.h, true, onPad ? kInk : kFadedInk, "CHOP IT", 2);
  doneRect_ = {kX0 + 188.0f, 376.0f, 130.0f, 44.0f};
  pillButton(c, doneRect_.x, doneRect_.y, doneRect_.w, doneRect_.h, false, kInk, "DONE", 0);
  if (placed_.saved) c.text(FontId::MonoBold, 10, kX1, 404.0f, kMuted, "RESAMPLE/" + placed_.name + ".WAV", Align::Right);
}

void BouncePanel::drawError(Canvas& c) {
  c.text(FontId::Display, 30, kX0, 170.0f, kInk, "COULDN'T BOUNCE");
  c.text(FontId::MonoBold, 14, kX0, 230.0f, kInk, error_);
  c.text(FontId::MonoBold, 10, kX0, 256.0f, kMuted,
         error_ == "NOTHING WAS RECORDED" ? "EVERYTHING STAYED BELOW -60 DB. THE METRONOME IS NEVER RECORDED." : "");
  c.dashedLine(kX0, 362.0f, kX1, 1.5f, 4.0f, 3.0f, kDash);
  doneRect_ = {kX0, 376.0f, 130.0f, 44.0f};
  pillButton(c, doneRect_.x, doneRect_.y, doneRect_.w, doneRect_.h, false, kInk, "OK", 0);
}

void BouncePanel::draw(Canvas& c, uint32_t frame) {
  if (!visible_) return;
  drawFrame(c);
  switch (phase_) {
    case Phase::Setup: drawSetup(c); break;
    case Phase::Working: drawWorking(c, frame); break;
    case Phase::Result: drawResult(c); break;
    case Phase::Error: drawError(c); break;
  }
}

void BouncePanel::drawBanner(Canvas& c, uint32_t frame) {
  if (!recordingLive()) return;
  const std::string text = "RESAMPLING " + clockTenths(bounce_.elapsedSeconds()) + " / 1:00 · TAP HERE OR BOUNCE TO STOP";
  const float w = c.textWidth(FontId::MonoBold, 12, text) + 64.0f;
  bannerRect_ = {480.0f - w * 0.5f, 486.0f, w, 40.0f};
  c.roundRect(bannerRect_.x - 4.0f, bannerRect_.y - 4.0f, w + 8.0f, 48.0f, 24.0f, kSleeveRing);
  c.roundRect(bannerRect_.x, bannerRect_.y, w, 40.0f, 20.0f, kRec);
  if ((frame / 20) % 2 == 0) c.circle(bannerRect_.x + 24.0f, bannerRect_.y + 20.0f, 6.0f, kCard);
  c.text(FontId::MonoBold, 12, bannerRect_.x + 42.0f, centerBaseline(bannerRect_.y + 20.0f, 12), kCard, text);
}

bool BouncePanel::bannerHit(float x, float y) const { return recordingLive() && bannerRect_.hit(x, y); }

}
