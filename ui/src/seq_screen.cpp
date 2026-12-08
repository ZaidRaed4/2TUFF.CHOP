#include "tuff/ui/seq_screen.h"

#include <algorithm>
#include <cmath>

#include "tuff/ui/tabs.h"

namespace tuff::ui {

namespace {

constexpr float kGridX = 176.0f;
constexpr float kGridW = 740.0f;
constexpr float kGridY = 156.0f;
constexpr float kRowH = 26.0f;
constexpr float kRowGap = 2.0f;
constexpr int kRows = 8;
constexpr int kSteps = 16;
constexpr float kTileW = 142.0f;
constexpr float kTileH = 108.0f;
constexpr float kTileGap = 12.0f;
constexpr float kTilesY = 408.0f;
constexpr float kDragStep = 14.0f;
constexpr uint32_t kRepeatDelay = 18;
constexpr uint32_t kRepeatEvery = 3;
constexpr uint32_t kClearWindow = 90;
constexpr uint32_t kManualPageHold = 120;

const char* const kTileLabels[] = {"BARS", "BPM · TAP", "SWING", "QUANTIZE", "CLICK", "COUNT-IN"};

void smallArrowButton(Canvas& c, float x, float y, float s, bool left) {
  c.roundRectStroke(x, y, s, s, 8.0f, 1.5f, kInk);
  c.arrow(x + s * 0.28f, y + s * 0.5f, s * 0.44f, 4.0f, 1.6f, kInk, left);
}

}

SeqScreen::SeqScreen(Engine& engine, Sequencer& sequencer) : engine_(engine), seq_(sequencer) {}

void SeqScreen::open(int bank, int selectedPad) {
  bank_ = bank;
  selected_ = selectedPad;
  page_ = 0;
  drag_ = Drag{};
  repeatDir_ = 0;
  clearArmed_ = false;
  auditioning_ = false;
}

std::string SeqScreen::consumeMessage() {
  std::string m;
  m.swap(message_);
  return m;
}

int SeqScreen::pageCount() const { return seq_.active().bars; }

void SeqScreen::clampPage() { page_ = std::clamp(page_, 0, pageCount() - 1); }

void SeqScreen::selectPad(int pad) {
  selected_ = bank_ * Engine::kPadsPerBank + std::clamp(pad % Engine::kPadsPerBank, 0, Engine::kPadsPerBank - 1);
}

void SeqScreen::audition(bool on) {
  if (on) {
    engine_.trigger(selected_, 1.0f);
    auditioning_ = true;
  } else if (auditioning_) {
    engine_.release(selected_);
    auditioning_ = false;
  }
}

bool SeqScreen::isEnum(int tile) const { return tile == Quant || tile == Click || tile == CountIn; }

int SeqScreen::enumCount(int tile) const { return tile == Quant ? 5 : 2; }

int SeqScreen::enumIndex(int tile) const {
  if (tile == Quant) return static_cast<int>(seq_.quantize());
  if (tile == Click) return seq_.metronome() ? 1 : 0;
  return seq_.countIn() ? 1 : 0;
}

float SeqScreen::ratio(int tile) const {
  switch (tile) {
    case Bars: return static_cast<float>(seq_.active().bars) / static_cast<float>(Sequencer::kMaxBars);
    case Bpm: return (seq_.bpm() - 40.0f) / 200.0f;
    case Swing: return static_cast<float>(seq_.swing() - 50) / 25.0f;
    default: return 0.0f;
  }
}

std::string SeqScreen::valueText(int tile) const {
  switch (tile) {
    case Bars: return fmti("%d", seq_.active().bars);
    case Bpm: return fmt("%.1f", seq_.bpm());
    case Swing: return fmti("%d%%", seq_.swing());
    case Quant: return quantizeName(seq_.quantize());
    case Click: return seq_.metronome() ? "ON" : "OFF";
    case CountIn: return seq_.countIn() ? "ON" : "OFF";
    default: return "";
  }
}

void SeqScreen::adjust(int tile, int steps) {
  if (steps == 0) return;
  switch (tile) {
    case Bars:
      seq_.setBars(seq_.active().bars + steps);
      clampPage();
      break;
    case Bpm:
      seq_.setBpm(seq_.bpm() + static_cast<float>(steps));
      break;
    case Swing:
      seq_.setSwing(seq_.swing() + steps);
      break;
    case Quant:
      seq_.setQuantize(static_cast<Quantize>(((static_cast<int>(seq_.quantize()) + steps) % 5 + 5) % 5));
      break;
    case Click:
      seq_.setMetronome(!seq_.metronome());
      break;
    case CountIn:
      seq_.setCountIn(!seq_.countIn());
      break;
    default:
      break;
  }
}

bool SeqScreen::showsPlayhead() const {
  if (!seq_.playing() || seq_.countingIn()) return false;
  return !seq_.songPlaying() || seq_.songSequence() == seq_.current();
}

SeqScreen::Action SeqScreen::touchDown(int id, float x, float y) {
  if (seqPrevRect_.hit(x, y)) {
    seq_.select(seq_.current() - 1);
    clampPage();
    return Action::None;
  }
  if (seqNextRect_.hit(x, y)) {
    seq_.select(seq_.current() + 1);
    clampPage();
    return Action::None;
  }
  if (recRect_.hit(x, y)) {
    seq_.toggleRecording();
    return Action::None;
  }
  if (bounceRect_.hit(x, y)) {
    audition(false);
    return Action::Bounce;
  }
  if (playRect_.hit(x, y)) {
    if (!seq_.playing()) seq_.setTarget(PlayTarget::Sequence);
    seq_.togglePlay();
    return Action::None;
  }
  if (pagePrevRect_.hit(x, y)) {
    page_ = (page_ + pageCount() - 1) % pageCount();
    manualPageFrame_ = frame_;
    return Action::None;
  }
  if (pageNextRect_.hit(x, y)) {
    page_ = (page_ + 1) % pageCount();
    manualPageFrame_ = frame_;
    return Action::None;
  }
  if (rowsRect_.hit(x, y)) {
    selectPad((selected_ % Engine::kPadsPerBank + kRows) % Engine::kPadsPerBank);
    return Action::None;
  }
  for (int i = 0; i < kTileCount; ++i) {
    if (!tileRects_[i].hit(x, y)) continue;
    focus_ = i;
    if (isEnum(i)) {
      adjust(i, 1);
    } else {
      drag_ = Drag{};
      drag_.id = id;
      drag_.tile = i;
      drag_.startX = x;
    }
    return Action::None;
  }

  const int rowBase = (selected_ % Engine::kPadsPerBank) / kRows * kRows;
  const int row = static_cast<int>((y - kGridY) / (kRowH + kRowGap));
  if (y >= kGridY && row >= 0 && row < kRows) {
    if (labelsRect_.hit(x, y)) {
      selectPad(rowBase + row);
      drag_ = Drag{};
      drag_.id = id;
      drag_.audition = true;
      audition(true);
      return Action::None;
    }
    if (gridRect_.hit(x, y)) {
      const int col = std::clamp(static_cast<int>((x - kGridX) / (kGridW / kSteps)), 0, kSteps - 1);
      selectPad(rowBase + row);
      const uint32_t tick = static_cast<uint32_t>(page_ * kTicksPerBar + col * (kPpq / 4));
      seq_.toggleStep(selected_, tick);
    }
  }
  return Action::None;
}

void SeqScreen::touchMove(int id, float x, float) {
  if (drag_.id != id || drag_.tile < 0) return;
  if (std::fabs(x - drag_.startX) > 6.0f) drag_.moved = true;
  const int steps = static_cast<int>((x - drag_.startX) / kDragStep);
  adjust(drag_.tile, steps - drag_.applied);
  drag_.applied = steps;
}

void SeqScreen::touchUp(int id) {
  if (drag_.id != id) return;
  if (drag_.tile == Bpm && !drag_.moved) seq_.tap(static_cast<double>(frame_) * 1000.0 / 60.0);
  if (drag_.audition) audition(false);
  drag_ = Drag{};
}

SeqScreen::Action SeqScreen::buttonDown(Button b) {
  const int local = selected_ % Engine::kPadsPerBank;
  switch (b) {
    case Button::Circle:
      audition(false);
      return Action::Back;
    case Button::Cross:
      audition(true);
      break;
    case Button::Triangle: {
      const int removed = seq_.undo();
      message_ = removed > 0 ? fmti("UNDO · %d HITS REMOVED", removed) : "NOTHING TO UNDO";
      break;
    }
    case Button::Square:
      if (clearArmed_ && frame_ - clearArmFrame_ <= kClearWindow) {
        const int removed = seq_.clearPad(selected_);
        message_ = "CLEARED " + padLabel(selected_) + fmti(" · %d HITS", removed);
        clearArmed_ = false;
      } else {
        clearArmed_ = true;
        clearArmFrame_ = frame_;
        message_ = "PRESS SQUARE AGAIN TO CLEAR " + padLabel(selected_);
      }
      break;
    case Button::Up:
      selectPad((local + Engine::kPadsPerBank - 1) % Engine::kPadsPerBank);
      break;
    case Button::Down:
      selectPad((local + 1) % Engine::kPadsPerBank);
      break;
    case Button::Left:
      focus_ = (focus_ + kTileCount - 1) % kTileCount;
      break;
    case Button::Right:
      focus_ = (focus_ + 1) % kTileCount;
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

void SeqScreen::buttonUp(Button b) {
  if (b == Button::Cross) audition(false);
  if (b == Button::L || b == Button::R) repeatDir_ = 0;
}

void SeqScreen::draw(Canvas& c, uint32_t frame) {
  frame_ = frame;
  if (repeatDir_ != 0) {
    const uint32_t held = frame_ - repeatFrame_;
    if (held > kRepeatDelay && held % kRepeatEvery == 0) adjust(focus_, repeatDir_);
  }
  clampPage();
  if (showsPlayhead() && frame_ - manualPageFrame_ > kManualPageHold) {
    page_ = std::clamp(static_cast<int>(seq_.position()) / kTicksPerBar, 0, pageCount() - 1);
  }
  drawTop(c);
  drawGrid(c);
  drawTiles(c);
}

void SeqScreen::drawTop(Canvas& c) {
  const float midY = 44.0f;
  float x = 24.0f + TabBar::width(c) + 16.0f;

  seqPrevRect_ = {x, midY - 16.0f, 32.0f, 32.0f};
  smallArrowButton(c, x, midY - 16.0f, 32.0f, true);
  x += 40.0f;
  const std::string name = fmti("SEQUENCE %02d", seq_.current() + 1);
  const float nw = c.text(FontId::MonoBold, 13, x, centerBaseline(midY, 13), kInk, name);
  x += nw + 8.0f;
  seqNextRect_ = {x, midY - 16.0f, 32.0f, 32.0f};
  smallArrowButton(c, x, midY - 16.0f, 32.0f, false);

  playRect_ = {936.0f - 96.0f, midY - 17.0f, 96.0f, 34.0f};
  drawPlayButton(c, playRect_.x, midY, seq_.playing());

  recRect_ = {playRect_.x - 10.0f - 84.0f, midY - 17.0f, 84.0f, 34.0f};
  const bool rec = seq_.recording();
  if (rec) {
    c.roundRect(recRect_.x, recRect_.y, recRect_.w, recRect_.h, 17.0f, kRec);
    c.circle(recRect_.x + 22.0f, midY, 6.0f, kCard);
  } else {
    c.roundRectStroke(recRect_.x, recRect_.y, recRect_.w, recRect_.h, 17.0f, 1.5f, kInk);
    c.circle(recRect_.x + 22.0f, midY, 6.0f, kRec);
  }
  c.text(FontId::MonoBold, 12, recRect_.x + 36.0f, centerBaseline(midY, 12), rec ? kCard : kInk, "REC");

  bounceRect_ = {recRect_.x - 10.0f - kBounceButtonW, midY - 17.0f, kBounceButtonW, 34.0f};
  drawBounceButton(c, bounceRect_.x, midY);

  std::string pos = barPosition(seq_.position());
  if (seq_.songPlaying()) pos = fmti("SONG %02d · ", seq_.songStep() + 1) + barPosition(seq_.songPosition());
  if (seq_.countingIn()) pos = fmti("COUNT %d", std::max(1, static_cast<int>(-seq_.position()) / kPpq + 1));
  c.text(FontId::MonoBold, 14, bounceRect_.x - 14.0f, centerBaseline(midY, 14), kInk, pos, Align::Right);
}

void SeqScreen::drawGrid(Canvas& c) {
  const Notch sleeve{14.0f, 70.0f, 932.0f, 328.0f, 320.0f, 52.0f, 24.0f};
  const Notch card{24.0f, 80.0f, 912.0f, 308.0f, 300.0f, 52.0f, 16.0f};
  c.notched(sleeve, kSleeveFill);
  c.notchedStroke(sleeve, 1.5f, kSleeveLine);
  c.notched(card, kCard);

  float tx = 44.0f;
  tx += c.text(FontId::Display, 24, tx, 110.0f, kInk, "SEQ") + 8.0f;
  tx += c.text(FontId::MonoBold, 22, tx, 110.0f, kInk, fmti("%02d", seq_.current() + 1)) + 8.0f;
  c.text(FontId::MonoBold, 11, tx, 110.0f, kInk,
         fmti("/ %d BAR", seq_.active().bars) + (seq_.active().bars > 1 ? "S" : ""));

  drawSleeveCard(c, 340.0f, 80.0f, 596.0f, 36.0f, 12.0f);
  c.roundRect(340.0f, 80.0f, 596.0f, 36.0f, 12.0f, kCard);
  pagePrevRect_ = {350.0f, 84.0f, 28.0f, 28.0f};
  smallArrowButton(c, 350.0f, 84.0f, 28.0f, true);
  const float lw = c.text(FontId::MonoBold, 12, 388.0f, centerBaseline(98.0f, 12), kInk,
                          fmti("BAR %d", page_ + 1) + fmti(" / %d", pageCount()));
  pageNextRect_ = {388.0f + lw + 10.0f, 84.0f, 28.0f, 28.0f};
  smallArrowButton(c, pageNextRect_.x, 84.0f, 28.0f, false);
  const int rowBase = (selected_ % Engine::kPadsPerBank) / kRows * kRows;
  const std::string rows = fmti("PADS %d-", rowBase + 1) + fmti("%d", rowBase + kRows);
  const float rw = c.textWidth(FontId::MonoBold, 10, rows) + 24.0f;
  rowsRect_ = {pageNextRect_.x + 40.0f, 85.0f, rw, 26.0f};
  c.roundRectStroke(rowsRect_.x, rowsRect_.y, rowsRect_.w, rowsRect_.h, 13.0f, 1.5f, kInk);
  c.text(FontId::MonoBold, 10, rowsRect_.x + rw * 0.5f, centerBaseline(98.0f, 10), kInk, rows, Align::Center);
  const float hb = centerBaseline(98.0f, 10);
  float rx = 920.0f;
  rx -= c.text(FontId::MonoBold, 10, rx, hb, kInk, "CLEAR", Align::Right) + 14.0f;
  squareIcon(c, rx, 93.5f, 9.0f, kInk);
  squareIcon(c, rx - 12.0f, 93.5f, 9.0f, kInk);
  rx -= 22.0f;
  rx -= c.text(FontId::MonoBold, 10, rx, hb, kInk, "UNDO ·", Align::Right) + 16.0f;
  triangleIcon(c, rx, 93.0f, 10.0f, kInk);
  rx -= 10.0f;
  c.text(FontId::MonoBold, 10, rx, hb, kInk, "TAP CELL ·", Align::Right);

  const float colW = kGridW / kSteps;
  for (int s = 0; s < kSteps; ++s) {
    c.text(FontId::MonoBold, 9, kGridX + colW * (static_cast<float>(s) + 0.5f), 146.0f, s % 4 == 0 ? kInk : kMuted,
           fmti("%d", s + 1), Align::Center);
  }

  labelsRect_ = {40.0f, kGridY, 130.0f, kRows * (kRowH + kRowGap)};
  gridRect_ = {kGridX, kGridY, kGridW, kRows * (kRowH + kRowGap)};
  const uint32_t pageStart = static_cast<uint32_t>(page_ * kTicksPerBar);
  const auto& events = seq_.active().events;

  for (int r = 0; r < kRows; ++r) {
    const int pad = bank_ * Engine::kPadsPerBank + rowBase + r;
    const float y = kGridY + static_cast<float>(r) * (kRowH + kRowGap);
    const bool sel = pad == selected_;
    const bool loaded = engine_.padLoaded(pad);
    const bool hot = engine_.padPlaying(pad);
    if (sel) c.roundRect(40.0f, y, 128.0f, kRowH, 6.0f, kInk);
    const Color fg = sel ? kCard : loaded ? kInk : kMuted;
    c.text(FontId::MonoBold, 10, 48.0f, centerBaseline(y + kRowH * 0.5f, 10), fg, padLabel(pad));
    const std::string name = loaded ? upper(engine_.pad(pad).name) : "EMPTY";
    c.text(FontId::Display, 12, 82.0f, centerBaseline(y + kRowH * 0.5f, 12), fg, c.fit(FontId::Display, 12, name, 80.0f));
    if (hot) c.circle(160.0f, y + kRowH * 0.5f, 3.0f, sel ? kCard : kRec);

    for (int s = 0; s < kSteps; ++s) {
      const float cx = kGridX + colW * static_cast<float>(s) + 2.0f;
      const Color empty = rgb(0x111111, static_cast<uint8_t>((s % 4 == 0 ? 34 : 18) * (loaded ? 1 : 0.6f)));
      c.roundRect(cx, y, colW - 4.0f, kRowH, 5.0f, empty);
    }
    for (const Step& st : events) {
      if (st.pad != pad || st.tick < pageStart || st.tick >= pageStart + kTicksPerBar) continue;
      const float rel = static_cast<float>(st.tick - pageStart) / static_cast<float>(kPpq / 4);
      const int col = static_cast<int>(rel);
      const float cx = kGridX + colW * static_cast<float>(col) + 2.0f;
      if (st.tick % (kPpq / 4) == 0) {
        c.roundRect(cx, y, colW - 4.0f, kRowH, 5.0f, kInk);
      } else {
        const float ox = kGridX + colW * rel;
        c.roundRect(ox - 2.0f, y + 3.0f, 5.0f, kRowH - 6.0f, 2.0f, kInk);
      }
      if (st.length > kPpq / 4) {
        const float endX = std::min(kGridX + kGridW, kGridX + colW * (rel + static_cast<float>(st.length) / (kPpq / 4)));
        c.rect(cx + colW - 6.0f, y + kRowH * 0.5f - 2.0f, std::max(0.0f, endX - (cx + colW - 6.0f)), 4.0f, kInk);
      }
    }
  }

  if (showsPlayhead()) {
    const double pos = seq_.position();
    if (static_cast<int>(pos) / kTicksPerBar == page_) {
      const float px = kGridX + kGridW * static_cast<float>(std::fmod(pos, kTicksPerBar) / kTicksPerBar);
      c.rect(px - 1.0f, kGridY - 4.0f, 2.0f, kRows * (kRowH + kRowGap) + 4.0f, kRec);
    }
  }
}

void SeqScreen::drawTiles(Canvas& c) {
  for (int i = 0; i < kTileCount; ++i) {
    const float x = 24.0f + static_cast<float>(i) * (kTileW + kTileGap);
    const float y = kTilesY;
    tileRects_[i] = {x, y, kTileW, kTileH};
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
      c.roundRect(trackX, trackY + 4.0f, trackW, 5.0f, 2.5f, focused ? rgb(0xefefec, 70) : rgb(0x111111, 40));
      c.roundRect(trackX, trackY + 4.0f, std::max(5.0f, trackW * std::clamp(ratio(i), 0.0f, 1.0f)), 5.0f, 2.5f, fg);
    }
  }
}

}
