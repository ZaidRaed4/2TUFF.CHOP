#include "tuff/ui/song_screen.h"

#include <algorithm>
#include <cmath>

#include "tuff/ui/tabs.h"

namespace tuff::ui {

namespace {

constexpr float kStripX = 44.0f;
constexpr float kStripY = 140.0f;
constexpr float kSlotW = 80.0f;
constexpr float kSlotH = 132.0f;
constexpr float kSlotGap = 8.0f;
constexpr float kLineX = 44.0f;
constexpr float kLineW = 872.0f;
constexpr float kLineY = 290.0f;
constexpr float kLineH = 28.0f;
constexpr float kTileW = 142.0f;
constexpr float kTileH = 108.0f;
constexpr float kTileGap = 12.0f;
constexpr float kTilesY = 408.0f;
constexpr float kDragStep = 14.0f;
constexpr uint32_t kRepeatDelay = 18;
constexpr uint32_t kRepeatEvery = 4;
constexpr uint32_t kDeleteWindow = 90;

const char* const kTileLabels[] = {"SEQUENCE", "REPEATS", "STEP LENGTH", "SONG", "LOOP SONG", "BPM · TAP"};

void smallArrowButton(Canvas& c, float x, float y, float s, bool left) {
  c.roundRectStroke(x, y, s, s, 8.0f, 1.5f, kInk);
  c.arrow(x + s * 0.28f, y + s * 0.5f, s * 0.44f, 4.0f, 1.6f, kInk, left);
}

std::string clock(double seconds) {
  const int s = static_cast<int>(std::lround(std::max(0.0, seconds)));
  return fmti("%d:", s / 60) + fmti("%02d", s % 60);
}

std::string bars(int n) { return fmti("%d BAR", n) + (n == 1 ? "" : "S"); }

}

SongScreen::SongScreen(Engine& engine, Sequencer& sequencer) : engine_(engine), seq_(sequencer) {}

void SongScreen::open() {
  drag_ = Drag{};
  hold_ = HoldNone;
  deleteArmed_ = false;
  select(seq_.songStart());
}

std::string SongScreen::consumeMessage() {
  std::string m;
  m.swap(message_);
  return m;
}

int SongScreen::count() const { return static_cast<int>(seq_.song().steps.size()); }

void SongScreen::select(int step) {
  selected_ = std::clamp(step, 0, std::max(0, count() - 1));
  seq_.setSongStart(selected_);
  deleteArmed_ = false;
}

void SongScreen::changeSeq(int delta) {
  if (count() == 0 || delta == 0) return;
  SongStep st = seq_.song().steps[static_cast<size_t>(selected_)];
  st.sequence = static_cast<uint8_t>(std::clamp(st.sequence + delta, 0, Sequencer::kSequences - 1));
  seq_.setStep(selected_, st);
}

void SongScreen::changeRepeats(int delta) {
  if (count() == 0 || delta == 0) return;
  SongStep st = seq_.song().steps[static_cast<size_t>(selected_)];
  st.repeats = static_cast<uint8_t>(std::clamp(st.repeats + delta, 1, Sequencer::kMaxRepeats));
  seq_.setStep(selected_, st);
}

void SongScreen::insert() {
  const int n = count();
  if (n >= Sequencer::kMaxSongSteps) {
    message_ = fmti("SONG IS FULL · %d STEPS", Sequencer::kMaxSongSteps);
    return;
  }
  if (n == 0) {
    SongStep st;
    st.sequence = static_cast<uint8_t>(seq_.current());
    seq_.insertStep(0, st);
    select(0);
  } else {
    seq_.insertStep(selected_ + 1, seq_.song().steps[static_cast<size_t>(selected_)]);
    select(selected_ + 1);
  }
  message_ = fmti("STEP %02d ADDED", selected_ + 1);
}

void SongScreen::append() {
  const int n = count();
  if (n >= Sequencer::kMaxSongSteps) {
    message_ = fmti("SONG IS FULL · %d STEPS", Sequencer::kMaxSongSteps);
    return;
  }
  SongStep st;
  st.sequence = static_cast<uint8_t>(seq_.current());
  if (n > 0) st = seq_.song().steps.back();
  seq_.insertStep(n, st);
  select(n);
  message_ = fmti("STEP %02d ADDED", n + 1);
}

void SongScreen::remove() {
  if (count() == 0) return;
  if (deleteArmed_ && frame_ - deleteArmFrame_ <= kDeleteWindow) {
    const int gone = selected_;
    seq_.removeStep(gone);
    select(gone);
    message_ = fmti("STEP %02d DELETED", gone + 1);
    return;
  }
  deleteArmed_ = true;
  deleteArmFrame_ = frame_;
  message_ = fmti("PRESS SQUARE AGAIN TO DELETE STEP %02d", selected_ + 1);
}

bool SongScreen::isSlider(int tile) const { return tile == SeqTile || tile == Repeats || tile == Bpm; }

float SongScreen::ratio(int tile) const {
  if (tile == Bpm) return (seq_.bpm() - 40.0f) / 200.0f;
  if (count() == 0) return 0.0f;
  const SongStep& st = seq_.song().steps[static_cast<size_t>(selected_)];
  if (tile == SeqTile) return static_cast<float>(st.sequence + 1) / static_cast<float>(Sequencer::kSequences);
  if (tile == Repeats) return static_cast<float>(st.repeats) / static_cast<float>(Sequencer::kMaxRepeats);
  return 0.0f;
}

double SongScreen::seconds(uint32_t ticks) const {
  return static_cast<double>(ticks) * 60.0 / (static_cast<double>(seq_.bpm()) * kPpq);
}

std::string SongScreen::valueText(int tile) const {
  const bool empty = count() == 0;
  if (tile == Bpm) return fmt("%.1f", seq_.bpm());
  if (tile == Loop) return seq_.song().loop ? "ON" : "OFF";
  if (tile == SongLength) return empty ? "0:00" : clock(seconds(seq_.songTicks()));
  if (empty) return "--";
  const SongStep& st = seq_.song().steps[static_cast<size_t>(selected_)];
  switch (tile) {
    case SeqTile: return fmti("SEQ %02d", st.sequence + 1);
    case Repeats: return fmti("×%d", st.repeats);
    case StepLength: return bars(seq_.sequence(st.sequence).bars * st.repeats);
    default: return "";
  }
}

std::string SongScreen::subText(int tile) const {
  if (tile == SongLength) {
    return bars(static_cast<int>(seq_.songTicks() / kTicksPerBar)) + fmti(" · %d STEP", count()) + (count() == 1 ? "" : "S");
  }
  if (tile == StepLength && count() > 0) {
    const SongStep& st = seq_.song().steps[static_cast<size_t>(selected_)];
    return bars(seq_.sequence(st.sequence).bars) + fmti(" × %d", st.repeats);
  }
  return "";
}

void SongScreen::adjust(int tile, int steps) {
  if (steps == 0) return;
  switch (tile) {
    case SeqTile:
      changeSeq(steps);
      break;
    case Repeats:
      changeRepeats(steps);
      break;
    case Loop:
      seq_.setSongLoop(!seq_.song().loop);
      break;
    case Bpm:
      seq_.setBpm(seq_.bpm() + static_cast<float>(steps));
      break;
    default:
      break;
  }
}

float SongScreen::stepProgress(int step) const {
  if (seq_.songStep() != step || step < 0 || step >= count()) return 0.0f;
  const SongStep& st = seq_.song().steps[static_cast<size_t>(step)];
  const double len = static_cast<double>(seq_.sequence(st.sequence).length());
  const int pass = std::min(seq_.songPass(), static_cast<int>(st.repeats) - 1);
  const double done = len * pass + std::max(0.0, seq_.position());
  return static_cast<float>(std::clamp(done / (len * st.repeats), 0.0, 1.0));
}

SongScreen::Action SongScreen::touchDown(int id, float x, float y) {
  if (playRect_.hit(x, y)) {
    if (!seq_.playing()) seq_.setTarget(PlayTarget::Song);
    if (!seq_.playing() && count() == 0) message_ = "SONG IS EMPTY · ADD A STEP FIRST";
    seq_.togglePlay();
    return Action::None;
  }
  if (bounceRect_.hit(x, y)) return Action::Bounce;
  if (prevRect_.hit(x, y)) {
    select(selected_ - 1);
    return Action::None;
  }
  if (nextRect_.hit(x, y)) {
    select(selected_ + 1);
    return Action::None;
  }
  for (int i = 0; i < kSlots; ++i) {
    if (!slotRects_[static_cast<size_t>(i)].hit(x, y)) continue;
    const int step = slotStep_[static_cast<size_t>(i)];
    if (step >= 0) select(step);
    if (step == -2) append();
    return Action::None;
  }
  if (x >= timelineRect_.x && x < timelineRect_.x + timelineRect_.w && y >= timelineRect_.y - 10.0f &&
      y < timelineRect_.y + timelineRect_.h + 18.0f) {
    for (size_t i = 0; i < segX_.size(); ++i) {
      if (x >= segX_[i] - 1.5f && x < segX_[i] + segW_[i] + 1.5f) {
        select(static_cast<int>(i));
        break;
      }
    }
    return Action::None;
  }
  for (int i = 0; i < kTileCount; ++i) {
    if (!tileRects_[static_cast<size_t>(i)].hit(x, y)) continue;
    focus_ = i;
    if (i == Loop) {
      adjust(Loop, 1);
    } else if (isSlider(i)) {
      drag_ = Drag{};
      drag_.id = id;
      drag_.tile = i;
      drag_.startX = x;
    }
    return Action::None;
  }
  return Action::None;
}

void SongScreen::touchMove(int id, float x, float) {
  if (drag_.id != id || drag_.tile < 0) return;
  if (std::fabs(x - drag_.startX) > 6.0f) drag_.moved = true;
  const int steps = static_cast<int>((x - drag_.startX) / kDragStep);
  adjust(drag_.tile, steps - drag_.applied);
  drag_.applied = steps;
}

void SongScreen::touchUp(int id) {
  if (drag_.id != id) return;
  if (drag_.tile == Bpm && !drag_.moved) seq_.tap(static_cast<double>(frame_) * 1000.0 / 60.0);
  drag_ = Drag{};
}

SongScreen::Action SongScreen::buttonDown(Button b) {
  switch (b) {
    case Button::Circle:
      return Action::Back;
    case Button::Cross:
      if (count() == 0) {
        message_ = "SONG IS EMPTY · ADD A STEP FIRST";
      } else {
        seq_.playSongFrom(selected_);
      }
      break;
    case Button::Triangle:
      insert();
      break;
    case Button::Square:
      remove();
      break;
    case Button::Left:
      select(selected_ - 1);
      break;
    case Button::Right:
      select(selected_ + 1);
      break;
    case Button::L:
    case Button::R:
      holdDir_ = b == Button::L ? -1 : 1;
      hold_ = HoldSeq;
      holdFrame_ = frame_;
      focus_ = SeqTile;
      changeSeq(holdDir_);
      break;
    case Button::Up:
    case Button::Down:
      holdDir_ = b == Button::Up ? 1 : -1;
      hold_ = HoldRepeats;
      holdFrame_ = frame_;
      focus_ = Repeats;
      changeRepeats(holdDir_);
      break;
    default:
      break;
  }
  return Action::None;
}

void SongScreen::buttonUp(Button b) {
  if (b == Button::L || b == Button::R || b == Button::Up || b == Button::Down) hold_ = HoldNone;
}

void SongScreen::draw(Canvas& c, uint32_t frame) {
  frame_ = frame;
  if (hold_ != HoldNone) {
    const uint32_t held = frame_ - holdFrame_;
    if (held > kRepeatDelay && held % kRepeatEvery == 0) {
      if (hold_ == HoldSeq) changeSeq(holdDir_);
      if (hold_ == HoldRepeats) changeRepeats(holdDir_);
    }
  }
  if (deleteArmed_ && frame_ - deleteArmFrame_ > kDeleteWindow) deleteArmed_ = false;
  selected_ = std::clamp(selected_, 0, std::max(0, count() - 1));
  drawTop(c);
  drawCard(c);
  drawStrip(c);
  drawTimeline(c);
  drawTiles(c);
}

void SongScreen::drawTop(Canvas& c) {
  const float midY = 44.0f;
  playRect_ = {936.0f - 96.0f, midY - 17.0f, 96.0f, 34.0f};
  drawPlayButton(c, playRect_.x, midY, seq_.playing());
  bounceRect_ = {playRect_.x - 10.0f - kBounceButtonW, midY - 17.0f, kBounceButtonW, 34.0f};
  drawBounceButton(c, bounceRect_.x, midY);

  std::string pos;
  if (seq_.songPlaying()) {
    pos = fmti("%02d · ", seq_.songStep() + 1) + barPosition(seq_.songPosition());
  } else if (seq_.playing()) {
    pos = fmti("SEQ %02d · ", seq_.current() + 1) + barPosition(seq_.position());
  } else if (count() == 0) {
    pos = "EMPTY SONG";
  } else {
    pos = fmti("FROM STEP %02d", seq_.songStart() + 1);
  }
  c.text(FontId::MonoBold, 14, bounceRect_.x - 14.0f, centerBaseline(midY, 14), kInk, pos, Align::Right);
}

void SongScreen::drawCard(Canvas& c) {
  const Notch sleeve{14.0f, 70.0f, 932.0f, 328.0f, 320.0f, 52.0f, 24.0f};
  const Notch card{24.0f, 80.0f, 912.0f, 308.0f, 300.0f, 52.0f, 16.0f};
  c.notched(sleeve, kSleeveFill);
  c.notchedStroke(sleeve, 1.5f, kSleeveLine);
  c.notched(card, kCard);

  const int n = count();
  float tx = 44.0f;
  tx += c.text(FontId::Display, 24, tx, 110.0f, kInk, "SONG") + 10.0f;
  c.text(FontId::MonoBold, 11, tx, 110.0f, kInk,
         fmti("/ %d STEP", n) + (n == 1 ? "" : "S") + " · " + bars(static_cast<int>(seq_.songTicks() / kTicksPerBar)));

  drawSleeveCard(c, 340.0f, 80.0f, 596.0f, 36.0f, 12.0f);
  c.roundRect(340.0f, 80.0f, 596.0f, 36.0f, 12.0f, kCard);
  prevRect_ = {350.0f, 84.0f, 28.0f, 28.0f};
  smallArrowButton(c, 350.0f, 84.0f, 28.0f, true);
  const std::string label = n == 0 ? "NO STEPS" : fmti("STEP %02d", selected_ + 1) + fmti(" / %02d", n);
  const float lw = c.text(FontId::MonoBold, 12, 388.0f, centerBaseline(98.0f, 12), kInk, label);
  nextRect_ = {388.0f + lw + 10.0f, 84.0f, 28.0f, 28.0f};
  smallArrowButton(c, nextRect_.x, 84.0f, 28.0f, false);

  const float hb = centerBaseline(98.0f, 10);
  float rx = 920.0f;
  rx -= c.text(FontId::MonoBold, 10, rx, hb, kInk, "DELETE", Align::Right) + 14.0f;
  squareIcon(c, rx, 93.5f, 9.0f, kInk);
  squareIcon(c, rx - 12.0f, 93.5f, 9.0f, kInk);
  rx -= 22.0f;
  rx -= c.text(FontId::MonoBold, 10, rx, hb, kInk, "INSERT ·", Align::Right) + 16.0f;
  triangleIcon(c, rx, 93.0f, 10.0f, kInk);
  rx -= 10.0f;
  rx -= c.text(FontId::MonoBold, 10, rx, hb, kInk, "REPEATS ·", Align::Right) + 16.0f;
  upDownIcon(c, rx, 92.5f, 10.0f, kInk);
  rx -= 10.0f;
  c.text(FontId::MonoBold, 10, rx, hb, kInk, "L/R SEQ ·", Align::Right);
}

void SongScreen::drawStrip(Canvas& c) {
  const int n = count();
  const bool canAdd = n < Sequencer::kMaxSongSteps;
  const int items = n + (canAdd ? 1 : 0);
  const int lastNeeded = canAdd && selected_ == n - 1 ? n : selected_;
  if (selected_ < first_) first_ = selected_;
  if (lastNeeded >= first_ + kSlots) first_ = lastNeeded - kSlots + 1;
  first_ = std::clamp(first_, 0, std::max(0, items - kSlots));

  const int playing = seq_.songStep();
  for (int i = 0; i < kSlots; ++i) {
    const int idx = first_ + i;
    const float x = kStripX + static_cast<float>(i) * (kSlotW + kSlotGap);
    const float y = kStripY;
    slotRects_[static_cast<size_t>(i)] = {x, y, kSlotW, kSlotH};
    if (idx < n) {
      slotStep_[static_cast<size_t>(i)] = idx;
    } else if (idx == n && canAdd) {
      slotStep_[static_cast<size_t>(i)] = -2;
    } else {
      slotStep_[static_cast<size_t>(i)] = -1;
      continue;
    }

    if (idx == n) {
      c.roundRectDashed(x + 0.75f, y + 0.75f, kSlotW - 1.5f, kSlotH - 1.5f, 10.0f, 1.5f, 5.0f, 4.0f, kEmptyLine);
      c.text(FontId::Display, 30, x + kSlotW * 0.5f, y + 72.0f, kInk, "+", Align::Center);
      c.text(FontId::MonoBold, 9, x + kSlotW * 0.5f, y + 94.0f, kInk, "ADD", Align::Center);
      continue;
    }

    const SongStep& st = seq_.song().steps[static_cast<size_t>(idx)];
    const bool sel = idx == selected_;
    const Color fg = sel ? kCard : kInk;
    const Color muted = sel ? kOnInk : kMuted;
    if (sel) {
      c.roundRect(x, y, kSlotW, kSlotH, 10.0f, kInk);
    } else {
      c.roundRectStroke(x, y, kSlotW, kSlotH, 10.0f, 1.5f, kInk);
    }
    c.text(FontId::MonoBold, 10, x + 10.0f, y + 20.0f, fg, fmti("%02d", idx + 1));
    if (idx == playing) c.circle(x + kSlotW - 13.0f, y + 16.0f, 3.0f, fg);
    c.text(FontId::MonoBold, 9, x + 10.0f, y + 46.0f, muted, "SEQ");
    c.text(FontId::MonoBold, 30, x + 10.0f, y + 76.0f, fg, fmti("%02d", st.sequence + 1));
    c.text(FontId::MonoBold, 9, x + 10.0f, y + 92.0f, muted, bars(seq_.sequence(st.sequence).bars));
    c.text(FontId::Display, 22, x + 10.0f, y + 120.0f, fg, fmti("×%d", st.repeats));
    if (idx == playing) {
      const float tw = kSlotW - 20.0f;
      c.roundRect(x + 10.0f, y + kSlotH - 7.0f, tw, 3.0f, 1.5f, sel ? rgb(0xefefec, 70) : rgb(0x111111, 40));
      c.roundRect(x + 10.0f, y + kSlotH - 7.0f, std::max(3.0f, tw * stepProgress(idx)), 3.0f, 1.5f, fg);
    }
  }

  if (n == 0) {
    const float x = kStripX + kSlotW + 24.0f;
    c.text(FontId::Display, 22, x, kStripY + 56.0f, kInk, "NO STEPS YET");
    const float by = kStripY + 84.0f;
    float hx = x + c.text(FontId::MonoBold, 11, x, by, kMuted, "TAP + OR PRESS") + 8.0f;
    triangleIcon(c, hx, by - 9.0f, 10.0f, kMuted);
    hx += 18.0f;
    c.text(FontId::MonoBold, 11, hx, by, kMuted, fmti("TO ADD SEQ %02d", seq_.current() + 1));
  }
}

void SongScreen::drawTimeline(Canvas& c) {
  const int n = count();
  timelineRect_ = {kLineX, kLineY, kLineW, kLineH};
  segX_.assign(static_cast<size_t>(n), 0.0f);
  segW_.assign(static_cast<size_t>(n), 0.0f);
  const uint32_t total = seq_.songTicks();

  if (n == 0 || total == 0) {
    c.roundRectDashed(kLineX, kLineY, kLineW, kLineH, 6.0f, 1.5f, 5.0f, 4.0f, kEmptyLine);
    c.text(FontId::MonoBold, 10, kLineX + kLineW * 0.5f, centerBaseline(kLineY + kLineH * 0.5f, 10), kMuted, "EMPTY SONG",
           Align::Center);
  } else {
    const float gap = kLineW - 3.0f * static_cast<float>(n - 1) >= static_cast<float>(n) * 2.0f ? 3.0f : 1.0f;
    const float avail = kLineW - gap * static_cast<float>(n - 1);
    float x = kLineX;
    for (int i = 0; i < n; ++i) {
      const SongStep& st = seq_.song().steps[static_cast<size_t>(i)];
      const uint32_t ticks = seq_.sequence(st.sequence).length() * st.repeats;
      const float w = std::max(1.0f, avail * static_cast<float>(ticks) / static_cast<float>(total));
      segX_[static_cast<size_t>(i)] = x;
      segW_[static_cast<size_t>(i)] = w;
      const Color col = i == selected_ ? kInk : rgb(0x111111, 77);
      const int reps = st.repeats;
      const float pw = (w - static_cast<float>(reps - 1)) / static_cast<float>(reps);
      if (reps > 1 && pw >= 2.0f) {
        for (int p = 0; p < reps; ++p) c.rect(x + static_cast<float>(p) * (pw + 1.0f), kLineY, pw, kLineH, col);
      } else {
        c.rect(x, kLineY, w, kLineH, col);
      }
      if (w >= 14.0f) {
        c.text(FontId::MonoBold, 9, x, kLineY + kLineH + 14.0f, i == selected_ ? kInk : kMuted, fmti("%02d", i + 1));
      }
      x += w + gap;
    }

    const int step = seq_.songStep();
    if (step >= 0 && step < n) {
      const float px = segX_[static_cast<size_t>(step)] + segW_[static_cast<size_t>(step)] * stepProgress(step);
      c.rect(px - 2.5f, kLineY - 6.0f, 5.0f, kLineH + 12.0f, kInk);
      c.rect(px - 1.0f, kLineY - 4.5f, 2.0f, kLineH + 9.0f, kCard);
    }
  }

  const float dy = kLineY + kLineH + 24.0f;
  c.dashedLine(kLineX, dy, kLineX + kLineW, 1.5f, 4.0f, 3.0f, kDash);
  if (total == 0) return;
  const double secs = seconds(total);
  const float by = dy + 18.0f;
  for (int k = 0; k <= 4; ++k) {
    const float fx = kLineX + kLineW * static_cast<float>(k) / 4.0f;
    const Align a = k == 0 ? Align::Left : k == 4 ? Align::Right : Align::Center;
    c.text(FontId::MonoBold, 10, fx, by, kInk, clock(secs * k / 4.0), a);
  }
}

void SongScreen::drawTiles(Canvas& c) {
  for (int i = 0; i < kTileCount; ++i) {
    const float x = 24.0f + static_cast<float>(i) * (kTileW + kTileGap);
    const float y = kTilesY;
    tileRects_[static_cast<size_t>(i)] = {x, y, kTileW, kTileH};
    const bool focused = i == focus_;
    const Color bg = focused ? kInk : kCard;
    const Color fg = focused ? kCard : kInk;
    drawSleeveCard(c, x, y, kTileW, kTileH, 14.0f);
    c.roundRect(x, y, kTileW, kTileH, 14.0f, bg);
    c.text(FontId::MonoBold, 10, x + 14.0f, y + 24.0f, focused ? kOnInk : kMuted, kTileLabels[i]);
    c.text(FontId::MonoBold, 22, x + 14.0f, y + 62.0f, fg, valueText(i));
    const float trackX = x + 14.0f;
    const float trackW = kTileW - 28.0f;
    const float trackY = y + 82.0f;
    if (i == Loop) {
      const int idx = seq_.song().loop ? 1 : 0;
      for (int k = 0; k < 2; ++k) {
        const float bx = trackX + static_cast<float>(k) * 18.0f;
        if (k == idx) {
          c.roundRect(bx, trackY, 12.0f, 12.0f, 2.0f, fg);
        } else {
          c.roundRectStroke(bx, trackY, 12.0f, 12.0f, 2.0f, 1.5f, fg);
        }
      }
    } else if (isSlider(i)) {
      c.roundRect(trackX, trackY + 4.0f, trackW, 5.0f, 2.5f, focused ? rgb(0xefefec, 70) : rgb(0x111111, 40));
      if (count() > 0 || i == Bpm) {
        c.roundRect(trackX, trackY + 4.0f, std::max(5.0f, trackW * std::clamp(ratio(i), 0.0f, 1.0f)), 5.0f, 2.5f, fg);
      }
    } else {
      c.text(FontId::MonoBold, 10, trackX, trackY + 10.0f, focused ? kOnInk : kMuted,
             c.fit(FontId::MonoBold, 10, subText(i), trackW));
    }
  }
}

}
