#include "tuff/ui/pads_screen.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>

#include "tuff/ui/style.h"

namespace tuff::ui {

namespace {

constexpr float kPadX = 504.0f;
constexpr float kPadY = 88.0f;
constexpr float kPadSize = 102.0f;
constexpr float kPadPitch = 110.0f;
constexpr int kMiniBars = 14;
constexpr int kCodeBuckets = 64;
constexpr float kBarcodeWidth = 272.0f;
constexpr float kCoverX = 42.0f;
constexpr float kCoverY = 108.0f;
constexpr float kCoverSize = 96.0f;
constexpr float kChipX = 173.0f;
constexpr float kChipY = 166.0f;
constexpr float kChipSize = 30.0f;
constexpr float kChipPitch = 38.0f;
constexpr int kChips = 4;

}

PadsScreen::PadsScreen(Engine& engine, Sequencer& sequencer) : engine_(engine), seq_(sequencer) {}

void PadsScreen::init(int coverTexture) {
  coverTex_ = coverTexture;
  for (int pad = 0; pad < Engine::kPads; ++pad) refreshPad(pad);
}

void PadsScreen::refreshPad(int pad) {
  PadView& v = views_[static_cast<size_t>(pad)];
  v = PadView{};
  if (!engine_.padLoaded(pad)) return;
  const PadSettings& p = engine_.pad(pad);
  const Sample& s = *engine_.sample(p.sample);
  const size_t end = engine_.padEnd(pad);
  v.mini = computePeaks(s, p.start, end, kMiniBars);
  v.code = computePeaks(s, p.start, end, kCodeBuckets);
  if (p.reverse) {
    std::reverse(v.mini.begin(), v.mini.end());
    std::reverse(v.code.begin(), v.code.end());
  }
  uint32_t r = 0x9E3779B9u ^ static_cast<uint32_t>(pad * 7919 + 17);
  float used = 0.0f;
  const int pattern[6] = {1, 2, 3, 2, 4, 1};
  while (true) {
    r ^= r << 13;
    r ^= r >> 17;
    r ^= r << 5;
    const int w = pattern[r % 6];
    if (used + static_cast<float>(w) > kBarcodeWidth) break;
    v.widths.push_back(w);
    used += static_cast<float>(w + 2);
  }
}

int PadsScreen::padAt(float x, float y) const {
  const float lx = x - kPadX;
  const float ly = y - kPadY;
  if (lx < 0.0f || ly < 0.0f) return -1;
  const int col = static_cast<int>(lx / kPadPitch);
  const int row = static_cast<int>(ly / kPadPitch);
  if (col > 3 || row > 3) return -1;
  if (lx - static_cast<float>(col) * kPadPitch > kPadSize + 4.0f) return -1;
  if (ly - static_cast<float>(row) * kPadPitch > kPadSize + 4.0f) return -1;
  return (3 - row) * 4 + col;
}

int PadsScreen::chipAt(float x, float y) const {
  const float margin = (kChipPitch - kChipSize) * 0.5f;
  const float lx = x - (kChipX - margin);
  const float ly = y - (kChipY - margin);
  if (lx < 0.0f || ly < 0.0f || ly >= kChipPitch) return -1;
  const int chip = static_cast<int>(lx / kChipPitch);
  return chip < kChips ? chip : -1;
}

bool PadsScreen::coverHit(float x, float y) const {
  return x >= kCoverX && x < kCoverX + kCoverSize && y >= kCoverY && y < kCoverY + kCoverSize;
}

void PadsScreen::tapChip(int chip) {
  PadSettings& p = engine_.pad(selected_);
  if (chip == 0) p.mode = PlayMode::OneShot;
  if (chip == 1) p.mode = PlayMode::NoteOn;
  if (chip == 2) p.mode = PlayMode::Loop;
  if (chip == 3) {
    p.reverse = !p.reverse;
    refreshPad(selected_);
  }
  changed_ = true;
}

bool PadsScreen::consumeChanged() {
  const bool c = changed_;
  changed_ = false;
  return c;
}

void PadsScreen::playSelected(int id) { padDown(selected_ % Engine::kPadsPerBank, id); }

void PadsScreen::padDown(int localPad, int id) {
  if (localPad < 0 || localPad >= Engine::kPadsPerBank) return;
  const int pad = bank_ * Engine::kPadsPerBank + localPad;
  selected_ = pad;
  hitFrame_[static_cast<size_t>(pad)] = frame_;
  const bool repeat = repeat_ && engine_.padLoaded(pad);
  if (repeat) {
    engine_.noteRepeat(pad, true);
  } else if (engine_.padLoaded(pad)) {
    engine_.trigger(pad, 1.0f);
  }
  for (Touch& t : touches_) {
    if (t.id == -1) {
      t = Touch{id, pad, repeat};
      break;
    }
  }
}

void PadsScreen::padUp(int id) {
  for (Touch& t : touches_) {
    if (t.id != id) continue;
    if (t.repeat) {
      engine_.noteRepeat(t.pad, false);
    } else {
      engine_.release(t.pad);
    }
    t = Touch{};
  }
}

void PadsScreen::releaseAll() {
  for (Touch& t : touches_) {
    if (t.id != -1) padUp(t.id);
  }
}

void PadsScreen::touchDown(int id, float x, float y) {
  const int chip = chipAt(x, y);
  if (chip >= 0) {
    tapChip(chip);
    return;
  }
  const int local = padAt(x, y);
  if (local >= 0) padDown(local, id);
}

void PadsScreen::touchUp(int id) { padUp(id); }

void PadsScreen::bankPrev() {
  bank_ = (bank_ + Engine::kBanks - 1) % Engine::kBanks;
  selected_ = bank_ * Engine::kPadsPerBank + selected_ % Engine::kPadsPerBank;
}

void PadsScreen::bankNext() {
  bank_ = (bank_ + 1) % Engine::kBanks;
  selected_ = bank_ * Engine::kPadsPerBank + selected_ % Engine::kPadsPerBank;
}

void PadsScreen::focus(int pad) {
  if (pad < 0 || pad >= Engine::kPads) return;
  bank_ = pad / Engine::kPadsPerBank;
  selected_ = pad;
}

void PadsScreen::draw(Canvas& c) {
  ++frame_;
  drawCard(c);
  drawTopStrip(c);
  drawPads(c);
}

void PadsScreen::drawCard(Canvas& c) {
  const float cx = 24.0f;
  const float cy = 24.0f;
  const Notch sleeve{14.0f, 14.0f, 472.0f, 516.0f, 220.0f, 66.0f, 24.0f};
  const Notch card{cx, cy, 452.0f, 496.0f, 200.0f, 66.0f, 16.0f};
  c.notched(sleeve, kSleeveFill);
  c.notchedStroke(sleeve, 1.5f, kSleeveLine);
  c.notched(card, kCard);

  const bool loaded = engine_.padLoaded(selected_);
  const PadSettings& p = engine_.pad(selected_);
  const Sample* s = loaded ? engine_.sample(p.sample) : nullptr;
  const size_t end = loaded ? engine_.padEnd(selected_) : 0;
  const double sliceSeconds = s ? static_cast<double>(end - p.start) / s->sampleRate : 0.0;
  const std::string label = padLabel(selected_);
  const int local = selected_ % Engine::kPadsPerBank + 1;

  c.text(FontId::Display, 18, cx + 18.0f, cy + 31.0f, kInk, "2TUFF.CHOP");
  const bool kit = s && s->name.rfind("KIT_", 0) == 0;
  const char* program = !s ? "[PROGRAM 01]" : kit ? "[PROGRAM 01 / KIT]" : "[PROGRAM 01 / WAV]";
  c.text(FontId::Mono, 10, cx + 18.0f, cy + 49.0f, kMuted, program);

  const float sx = cx + 216.0f;
  const float sy = cy;
  drawSleeveCard(c, sx, sy, 236.0f, 44.0f, 12.0f);
  c.roundRect(sx, sy, 236.0f, 44.0f, 12.0f, kCard);
  const float my = sy + 22.0f;
  if (seq_.playing()) {
    c.rect(sx + 14.0f, my - 5.0f, 10.0f, 10.0f, kInk);
  } else {
    c.line(sx + 15.0f, my - 6.0f, sx + 15.0f, my + 6.0f, 2.0f, kInk);
    c.line(sx + 15.0f, my - 6.0f, sx + 25.0f, my, 2.0f, kInk);
    c.line(sx + 15.0f, my + 6.0f, sx + 25.0f, my, 2.0f, kInk);
  }
  std::string transport;
  if (seq_.countingIn()) {
    transport = fmti("COUNT %d", std::max(1, static_cast<int>(-seq_.position()) / kPpq + 1));
  } else if (seq_.songPlaying()) {
    transport = "SONG " + barPosition(seq_.songPosition());
  } else if (!seq_.playing() && seq_.target() == PlayTarget::Song) {
    transport = fmti("SONG FROM %02d", seq_.songStart() + 1);
  } else {
    transport = fmti("S%02d ", seq_.current() + 1) + barPosition(seq_.position());
  }
  c.text(FontId::MonoBold, 12, sx + 32.0f, centerBaseline(my, 12), kInk, transport);
  const std::string bank = std::string("BANK ") + static_cast<char>('A' + bank_);
  const float bw = c.textWidth(FontId::Display, 15, bank) + 32.0f;
  c.roundRect(sx + 228.0f - bw, sy + 8.5f, bw, 27.0f, 13.5f, kInk);
  c.text(FontId::Display, 15, sx + 228.0f - bw * 0.5f, centerBaseline(sy + 22.0f, 15), kCard, bank, Align::Center);

  if (coverTex_ >= 0) {
    c.image(coverTex_, kCoverX, kCoverY, kCoverSize, kCoverSize, kWhite);
  } else {
    c.roundRect(kCoverX, kCoverY, kCoverSize, kCoverSize, 6.0f, kInk);
  }
  c.circle(cx + 131.5f, cy + 91.5f, 3.5f, kInk);
  c.roundRect(cx + 128.0f, cy + 101.0f, 7.0f, 26.0f, 3.5f, kInk);

  const float colX = cx + 149.0f;
  const float colW = 285.0f;
  c.text(FontId::Mono, 10, colX, cy + 94.0f, kMuted, "[SAMPLE]");
  const std::string sampleName = s ? upper(s->name) : "NO SAMPLE";
  c.text(FontId::MonoBold, 14, colX, cy + 112.0f, kInk, c.fit(FontId::MonoBold, 14, sampleName, colW));
  std::string meta = "LOAD .WAV FILES TO FILL";
  if (s) {
    meta = std::string(s->channels == 2 ? "STEREO" : "MONO") + " · " + fmt("%.1fK", s->sampleRate / 1000.0) +
           " · " + fmt("%.2fs", sliceSeconds);
  }
  c.text(FontId::Mono, 11, colX, cy + 128.0f, kInk, c.fit(FontId::Mono, 11, meta, colW));

  const bool oneShot = p.mode == PlayMode::OneShot;
  const bool active[kChips] = {oneShot, p.mode == PlayMode::NoteOn, p.mode == PlayMode::Loop, p.reverse};
  for (int i = 0; i < kChips; ++i) {
    const float x = kChipX + static_cast<float>(i) * kChipPitch;
    const float y = kChipY;
    const Color fg = active[i] ? kCard : kInk;
    if (active[i]) {
      c.roundRect(x, y, kChipSize, kChipSize, 8.0f, kInk);
    } else {
      c.roundRectStroke(x, y, kChipSize, kChipSize, 8.0f, 1.5f, kInk);
    }
    if (i == 0) {
      c.arrow(x + 7.0f, y + 15.0f, 11.0f, 3.0f, 1.6f, fg);
      c.line(x + 22.0f, y + 8.0f, x + 22.0f, y + 22.0f, 1.6f, fg);
    } else if (i == 1) {
      c.line(x + 8.0f, y + 9.0f, x + 8.0f, y + 21.0f, 1.6f, fg);
      c.line(x + 8.0f, y + 15.0f, x + 22.0f, y + 15.0f, 1.6f, fg);
      c.line(x + 22.0f, y + 9.0f, x + 22.0f, y + 21.0f, 1.6f, fg);
    } else if (i == 2) {
      c.arrow(x + 8.0f, y + 11.0f, 14.0f, 3.0f, 1.6f, fg);
      c.arrow(x + 8.0f, y + 19.0f, 14.0f, 3.0f, 1.6f, fg, true);
    } else {
      c.arrow(x + 9.0f, y + 15.0f, 13.0f, 3.0f, 1.6f, fg, true);
      c.line(x + 7.0f, y + 8.0f, x + 7.0f, y + 22.0f, 1.6f, fg);
    }
  }

  const float ty = cy + 200.0f;
  float x = cx + 18.0f;
  x += c.text(FontId::Display, 44, x, ty + 36.0f, kInk, "[") + 4.0f;
  const std::string l1 = fmti("PAD %02d", local);
  c.text(FontId::MonoBold, 11, x, ty + 17.0f, kInk, l1);
  const float lw = c.text(FontId::Mono, 11, x, ty + 33.0f, kInk, label);
  c.arrow(x + lw + 6.0f, ty + 29.0f, 24.0f, 4.0f, 1.4f, kInk);
  x += std::max(c.textWidth(FontId::MonoBold, 11, l1), lw + 30.0f) + 4.0f;
  x += c.text(FontId::Display, 44, x, ty + 36.0f, kInk, "]") + 12.0f;

  const std::string bigName = loaded ? upper(p.name) : "EMPTY";
  const float room = cx + 434.0f - x;
  int bigSize = 56;
  if (c.textWidth(FontId::Display, 56, bigName) > room) bigSize = 30;
  c.text(FontId::Display, bigSize, x, ty + (bigSize == 56 ? 39.0f : 31.0f), kInk,
         c.fit(FontId::Display, bigSize, bigName, room));

  c.rect(cx + 18.0f, cy + 290.0f, 416.0f, 2.0f, kInk);
  const std::string tune = p.tune == 0.0f ? "+00" : fmti("%+03d", static_cast<int>(std::lround(p.tune)));
  const std::string attack = fmti("%dMS", static_cast<int>(std::lround(p.attackMs)));
  const std::string decay = p.decayMs > 0.0f ? fmti("%dMS", static_cast<int>(std::lround(p.decayMs))) : "OFF";
  const std::string volume = p.volumeDb == 0.0f ? "0DB" : fmti("%+dDB", static_cast<int>(std::lround(p.volumeDb)));
  const char* labels[4] = {"TUNE", "ATTACK", "DECAY", "VOLUME"};
  const std::string values[4] = {tune, attack, decay, volume};
  for (int i = 0; i < 4; ++i) {
    const float px = cx + 18.0f + static_cast<float>(i) * 106.0f;
    c.text(FontId::Mono, 10, px, cy + 312.0f, kMuted, labels[i]);
    c.text(FontId::MonoBold, 18, px, cy + 334.0f, kInk, values[i]);
  }

  const PadView& view = views_[static_cast<size_t>(selected_)];
  const float mid = cy + 388.0f;
  float bx = cx + 18.0f;
  if (loaded && !view.widths.empty() && !view.code.empty()) {
    const size_t count = view.widths.size();
    for (size_t k = 0; k < count; ++k) {
      const size_t bucket = std::min(view.code.size() - 1, k * view.code.size() / count);
      const float h = std::max(3.0f, view.code[bucket] * 56.0f);
      const float w = static_cast<float>(view.widths[k]);
      c.rect(bx, mid - h * 0.5f, w, h, kInk);
      bx += w + 2.0f;
    }
  } else {
    c.dashedLine(cx + 18.0f, mid, cx + 18.0f + kBarcodeWidth, 1.5f, 4.0f, 3.0f, kDash);
  }

  std::string prefix;
  for (char ch : upper(loaded ? p.name : std::string("EMPTY"))) {
    if (std::isalnum(static_cast<unsigned char>(ch))) prefix.push_back(ch);
    if (prefix.size() == 5) break;
  }
  const int startMs = s ? static_cast<int>(static_cast<double>(p.start) * 1000.0 / s->sampleRate) : 0;
  const int endMs = s ? static_cast<int>(static_cast<double>(end) * 1000.0 / s->sampleRate) : 0;
  char code[64];
  std::snprintf(code, sizeof(code), "%s-%04d-%04d[%s]", prefix.c_str(), startMs, endMs, label.c_str());
  c.text(FontId::Mono, 9, cx + 18.0f, cy + 432.0f, kInk, code);

  std::string pan = "C";
  if (p.pan < -0.01f) pan = fmti("L%d", static_cast<int>(std::lround(-p.pan * 50.0f)));
  if (p.pan > 0.01f) pan = fmti("R%d", static_cast<int>(std::lround(p.pan * 50.0f)));
  std::string filter = "OFF";
  if (p.filter != FilterType::Off) {
    const std::string hz = p.cutoffHz < 1000.0f ? fmti("%d", static_cast<int>(std::lround(p.cutoffHz)))
                                                : fmt("%.1fK", p.cutoffHz / 1000.0);
    filter = std::string(p.filter == FilterType::LowPass ? "LP " : "HP ") + hz;
  }
  const char* infoLabels[4] = {"PLAY", "CHOKE", "FILTER", "PAN"};
  const std::string infoValues[4] = {oneShot ? "1-SHOT" : p.mode == PlayMode::Loop ? "LOOP" : "HOLD",
                                     p.chokeGroup > 0 ? fmti("GRP %02d", p.chokeGroup) : "OFF", filter, pan};
  for (int i = 0; i < 4; ++i) {
    const float by = cy + 371.0f + static_cast<float>(i) * 17.0f;
    c.text(FontId::Mono, 10, cx + 306.0f, by, kMuted, infoLabels[i]);
    c.text(FontId::MonoBold, 10, cx + 434.0f, by, kInk, infoValues[i], Align::Right);
  }

  c.dashedLine(cx + 18.0f, cy + 448.0f, cx + 434.0f, 1.5f, 4.0f, 3.0f, kDash);
  constexpr int kHints = 6;
  const std::string hints[kHints] = {"HIT", "CHOP", "EDIT", "REC", "SEL NEXT", "START PLAY"};
  const float iconW[kHints] = {15.0f, 16.0f, 15.0f, 15.0f, 0.0f, 0.0f};
  float widths[kHints];
  float total = 0.0f;
  for (int i = 0; i < kHints; ++i) {
    widths[i] = c.textWidth(FontId::MonoBold, 11, hints[i]) + iconW[i];
    total += widths[i];
  }
  const float gap = (416.0f - total) / static_cast<float>(kHints - 1);
  float hx = cx + 18.0f;
  const float hb = cy + 470.0f;
  for (int i = 0; i < kHints; ++i) {
    if (i == 0) crossIcon(c, hx, hb - 8.5f, 8.5f, kInk);
    if (i == 1) triangleIcon(c, hx, hb - 9.0f, 10.0f, kInk);
    if (i == 2) squareIcon(c, hx, hb - 9.0f, 9.0f, kInk);
    if (i == 3) circleIcon(c, hx, hb - 9.0f, 10.0f, kInk, kCard);
    c.text(FontId::MonoBold, 11, hx + iconW[i], hb, kInk, hints[i]);
    hx += widths[i] + gap;
  }
}

void PadsScreen::drawTopStrip(Canvas& c) {
  const float midY = 48.0f;
  const float right = kPadX + 432.0f;
  const bool rec = seq_.recording();
  const float recW = c.text(FontId::MonoBold, 10, right, midY + 4.0f, rec ? kRec : kInk, "REC", Align::Right);
  const float dotX = right - recW - 12.0f;
  c.circle(dotX, midY, 9.5f, kInk);
  c.circle(dotX, midY, 8.0f, kBg);
  const bool lit = rec && (!seq_.playing() || frame_ % 40 < 26);
  c.circle(dotX, midY, 6.0f, lit ? kRec : rgb(0xc8321e, 70));
  const float bpmLabelRight = dotX - 9.5f - 14.0f;
  const float bpmW = c.text(FontId::MonoBold, 10, bpmLabelRight, midY + 4.0f, kInk, "BPM", Align::Right);
  c.text(FontId::MonoBold, 20, bpmLabelRight - bpmW - 6.0f, midY + 7.0f, kInk, fmt("%.1f", seq_.bpm()), Align::Right);
}

void PadsScreen::drawPads(Canvas& c) {
  for (int local = 0; local < Engine::kPadsPerBank; ++local) {
    const int pad = bank_ * Engine::kPadsPerBank + local;
    const int row = 3 - local / 4;
    const int col = local % 4;
    const float x = kPadX + static_cast<float>(col) * kPadPitch;
    const float y = kPadY + static_cast<float>(row) * kPadPitch;
    const std::string label = padLabel(pad);
    const bool selected = pad == selected_;

    if (!engine_.padLoaded(pad)) {
      c.roundRectDashed(x + 0.75f, y + 0.75f, kPadSize - 1.5f, kPadSize - 1.5f, 12.0f, selected ? 2.5f : 1.5f, 5.0f,
                        4.0f, selected ? kInk : kEmptyLine);
      c.text(FontId::MonoBold, 10, x + 10.0f, y + 21.0f, kInk, label);
      c.text(FontId::Display, 13, x + 10.0f, y + 91.0f, kInk, "EMPTY");
      continue;
    }

    const bool playing = engine_.padPlaying(pad) || frame_ - hitFrame_[static_cast<size_t>(pad)] < 5;
    const Color bg = selected ? kInk : playing ? kHit : kCard;
    const Color fg = selected || playing ? kCard : kInk;
    c.roundRect(x, y, kPadSize, kPadSize, 12.0f, bg);
    c.text(FontId::MonoBold, 10, x + 10.0f, y + 21.0f, fg, label);
    c.circle(x + kPadSize - 13.0f, y + 17.0f, 3.0f, fg);

    const PadView& view = views_[static_cast<size_t>(pad)];
    for (size_t k = 0; k < view.mini.size(); ++k) {
      const float h = std::max(2.0f, view.mini[k] * 24.0f);
      c.rect(x + 10.0f + static_cast<float>(k) * 5.0f, y + 51.0f - h * 0.5f, 3.0f, h, fg);
    }

    const std::string name = c.fit(FontId::Display, 13, upper(engine_.pad(pad).name), kPadSize - 20.0f);
    c.text(FontId::Display, 13, x + 10.0f, y + 91.0f, fg, name);
  }
}

}
