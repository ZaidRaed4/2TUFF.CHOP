#include "tuff/ui/pads_screen.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>

#include "tuff/ui/art.h"

namespace tuff::ui {

namespace {

constexpr Color kBg = rgb(0x8e8e8c);
constexpr Color kCard = rgb(0xefefec);
constexpr Color kInk = rgb(0x111111);
constexpr Color kMuted = rgb(0x555555);
constexpr Color kHit = rgb(0x5c5c5a);
constexpr Color kRec = rgb(0xc8321e);
constexpr Color kWhite = rgb(0xffffff);
constexpr Color kSleeveFill = rgb(0xffffff, 31);
constexpr Color kSleeveLine = rgb(0xffffff, 140);
constexpr Color kDash = rgb(0x111111, 115);
constexpr Color kEmptyLine = rgb(0x111111, 150);

constexpr float kPadX = 504.0f;
constexpr float kPadY = 88.0f;
constexpr float kPadSize = 102.0f;
constexpr float kPadPitch = 110.0f;
constexpr int kMiniBars = 14;
constexpr int kCodeBuckets = 64;
constexpr float kBarcodeWidth = 272.0f;

std::string upper(std::string s) {
  for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
  return s;
}

std::string format(const char* fmt, double v) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), fmt, v);
  return buf;
}

std::string formatInt(const char* fmt, int v) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), fmt, v);
  return buf;
}

float centerBaseline(float centerY, int size) { return centerY + static_cast<float>(size) * 0.36f; }

void crossIcon(Canvas& c, float x, float y, float s, Color col) {
  c.line(x, y, x + s, y + s, 1.6f, col);
  c.line(x + s, y, x, y + s, 1.6f, col);
}

}

PadsScreen::PadsScreen(Engine& engine) : engine_(engine) {
  for (auto& t : touches_) t = {-1, -1};
}

void PadsScreen::init(Canvas& canvas) {
  grainTex_ = canvas.texture(128, 128, art::grain(128, 0x2f1a9u), true);
  artTex_ = canvas.texture(96, 96, art::artwork(96, 6.0f), true);
  greenTex_ = canvas.texture(30, 30, art::greenTile(30, 8.0f), true);

  for (int pad = 0; pad < Engine::kPads; ++pad) {
    PadView& v = views_[static_cast<size_t>(pad)];
    if (!engine_.padLoaded(pad)) continue;
    const PadSettings& p = engine_.pad(pad);
    const Sample& s = *engine_.sample(p.sample);
    v.mini = computePeaks(s, p.start, p.end, kMiniBars);
    v.code = computePeaks(s, p.start, p.end, kCodeBuckets);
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

void PadsScreen::playSelected(int id) { padDown(selected_ % Engine::kPadsPerBank, id); }

void PadsScreen::padDown(int localPad, int id) {
  if (localPad < 0 || localPad >= Engine::kPadsPerBank) return;
  const int pad = bank_ * Engine::kPadsPerBank + localPad;
  selected_ = pad;
  hitFrame_[static_cast<size_t>(pad)] = frame_;
  if (engine_.padLoaded(pad)) engine_.trigger(pad, 1.0f);
  for (auto& t : touches_) {
    if (t.first == -1) {
      t = {id, pad};
      break;
    }
  }
}

void PadsScreen::padUp(int id) {
  for (auto& t : touches_) {
    if (t.first == id) {
      engine_.release(t.second);
      t = {-1, -1};
    }
  }
}

void PadsScreen::touchDown(int id, float x, float y) {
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

void PadsScreen::draw(Canvas& c) {
  ++frame_;
  c.rect(0.0f, 0.0f, 960.0f, 544.0f, kBg);
  c.tiled(grainTex_, 0.0f, 0.0f, 960.0f, 544.0f, 128.0f, kWhite);
  drawCard(c);
  drawTopStrip(c);
  drawPads(c);
  c.flush();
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
  const std::string label = padLabel(selected_);
  const int local = selected_ % Engine::kPadsPerBank + 1;

  c.text(FontId::Display, 18, cx + 18.0f, cy + 31.0f, kInk, "2TUFF.CHOP");
  const bool kit = s && s->name.rfind("KIT_", 0) == 0;
  c.text(FontId::Mono, 10, cx + 18.0f, cy + 49.0f, kMuted, kit ? "[PROGRAM 01 / KIT]" : "[PROGRAM 01 / WAV]");

  const float sx = cx + 216.0f;
  const float sy = cy;
  c.roundRect(sx - 7.0f, sy - 7.0f, 250.0f, 58.0f, 19.0f, kSleeveFill);
  c.roundRectStroke(sx - 7.0f, sy - 7.0f, 250.0f, 58.0f, 19.0f, 1.0f, rgb(0xffffff, 128));
  c.roundRect(sx, sy, 236.0f, 44.0f, 12.0f, kCard);
  c.arrow(sx + 16.0f, sy + 22.0f, 38.0f, 5.0f, 1.5f, kInk);
  const std::string bank = std::string("BANK ") + static_cast<char>('A' + bank_);
  const float bw = c.textWidth(FontId::Display, 15, bank) + 32.0f;
  c.roundRect(sx + 228.0f - bw, sy + 8.5f, bw, 27.0f, 13.5f, kInk);
  c.text(FontId::Display, 15, sx + 228.0f - bw * 0.5f, centerBaseline(sy + 22.0f, 15), kCard, bank, Align::Center);

  c.image(artTex_, cx + 18.0f, cy + 84.0f, 96.0f, 96.0f, kWhite);
  c.circle(cx + 131.5f, cy + 91.5f, 3.5f, kInk);
  c.roundRect(cx + 128.0f, cy + 101.0f, 7.0f, 26.0f, 3.5f, kInk);

  const float colX = cx + 149.0f;
  const float colW = 285.0f;
  c.text(FontId::Mono, 10, colX, cy + 94.0f, kMuted, "[SAMPLE]");
  const std::string sampleName = s ? upper(s->name) : "NO SAMPLE";
  c.text(FontId::MonoBold, 14, colX, cy + 112.0f, kInk, c.fit(FontId::MonoBold, 14, sampleName, colW));
  std::string meta = "LOAD .WAV FILES TO FILL";
  if (s) {
    meta = std::string(s->channels == 2 ? "STEREO" : "MONO") + " · " + format("%.1fK", s->sampleRate / 1000.0) +
           " · " + format("%.2fs", s->seconds());
  }
  c.text(FontId::Mono, 11, colX, cy + 128.0f, kInk, c.fit(FontId::Mono, 11, meta, colW));

  const float chipY = cy + 142.0f;
  const bool oneShot = p.mode == PlayMode::OneShot;
  const Color oneFg = oneShot ? kCard : kInk;
  if (oneShot) {
    c.roundRect(colX, chipY, 30.0f, 30.0f, 8.0f, kInk);
  } else {
    c.roundRectStroke(colX, chipY, 30.0f, 30.0f, 8.0f, 1.5f, kInk);
  }
  c.arrow(colX + 7.0f, chipY + 15.0f, 11.0f, 3.0f, 1.6f, oneFg);
  c.line(colX + 22.0f, chipY + 8.0f, colX + 22.0f, chipY + 22.0f, 1.6f, oneFg);

  const float loopX = colX + 38.0f;
  const bool hold = p.mode == PlayMode::NoteOn;
  const Color holdFg = hold ? kCard : kInk;
  if (hold) {
    c.roundRect(loopX, chipY, 30.0f, 30.0f, 8.0f, kInk);
  } else {
    c.roundRectStroke(loopX, chipY, 30.0f, 30.0f, 8.0f, 1.5f, kInk);
  }
  c.arrow(loopX + 8.0f, chipY + 11.0f, 14.0f, 3.0f, 1.6f, holdFg);
  c.arrow(loopX + 8.0f, chipY + 19.0f, 14.0f, 3.0f, 1.6f, holdFg, true);

  const float revX = colX + 76.0f;
  c.roundRectStroke(revX, chipY, 30.0f, 30.0f, 8.0f, 1.5f, kInk);
  c.arrow(revX + 9.0f, chipY + 15.0f, 13.0f, 3.0f, 1.6f, kInk, true);
  c.line(revX + 7.0f, chipY + 8.0f, revX + 7.0f, chipY + 22.0f, 1.6f, kInk);

  c.image(greenTex_, colX + 114.0f, chipY, 30.0f, 30.0f, kWhite);

  const float ty = cy + 200.0f;
  float x = cx + 18.0f;
  x += c.text(FontId::Display, 44, x, ty + 36.0f, kInk, "[") + 4.0f;
  const std::string l1 = formatInt("PAD %02d", local);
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
  const std::string tune = p.tune == 0.0f ? "+00" : formatInt("%+03d", static_cast<int>(std::lround(p.tune)));
  const std::string attack = formatInt("%dMS", static_cast<int>(std::lround(p.attackMs)));
  const std::string decay = p.decayMs > 0.0f ? formatInt("%dMS", static_cast<int>(std::lround(p.decayMs))) : "OFF";
  const std::string volume =
      p.volumeDb == 0.0f ? "0DB" : formatInt("%+dDB", static_cast<int>(std::lround(p.volumeDb)));
  const char* labels[4] = {"TUNE", "ATTACK", "DECAY", "VOLUME"};
  const std::string values[4] = {tune, attack, decay, volume};
  for (int i = 0; i < 4; ++i) {
    const float px = cx + 18.0f + static_cast<float>(i) * 106.0f;
    c.text(FontId::Mono, 10, px, cy + 312.0f, kMuted, labels[i]);
    c.text(FontId::Display, 20, px, cy + 334.0f, kInk, values[i]);
  }

  const PadView& view = views_[static_cast<size_t>(selected_)];
  const float mid = cy + 388.0f;
  float bx = cx + 18.0f;
  if (loaded && !view.widths.empty()) {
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
  const int endMs = s ? static_cast<int>(s->seconds() * 1000.0) : 0;
  char code[64];
  std::snprintf(code, sizeof(code), "%s-%04d-%04d[%s]", prefix.c_str(), startMs, endMs, label.c_str());
  c.text(FontId::Mono, 9, cx + 18.0f, cy + 432.0f, kInk, code);

  std::string pan = "C";
  if (p.pan < -0.01f) pan = formatInt("L%d", static_cast<int>(std::lround(-p.pan * 50.0f)));
  if (p.pan > 0.01f) pan = formatInt("R%d", static_cast<int>(std::lround(p.pan * 50.0f)));
  const char* infoLabels[4] = {"PLAY", "CHOKE", "FILTER", "PAN"};
  const std::string infoValues[4] = {oneShot ? "1-SHOT" : "HOLD",
                                     p.chokeGroup > 0 ? formatInt("GRP %02d", p.chokeGroup) : "OFF", "OFF", pan};
  for (int i = 0; i < 4; ++i) {
    const float by = cy + 371.0f + static_cast<float>(i) * 17.0f;
    c.text(FontId::Mono, 10, cx + 306.0f, by, kMuted, infoLabels[i]);
    c.text(FontId::MonoBold, 10, cx + 434.0f, by, kInk, infoValues[i], Align::Right);
  }

  c.dashedLine(cx + 18.0f, cy + 448.0f, cx + 434.0f, 1.5f, 4.0f, 3.0f, kDash);
  const std::string hints[4] = {"PLAY", "L/R BANK", "TOUCH HIT", "START EXIT"};
  float widths[4];
  float total = 0.0f;
  for (int i = 0; i < 4; ++i) {
    widths[i] = c.textWidth(FontId::MonoBold, 11, hints[i]) + (i == 0 ? 15.0f : 0.0f);
    total += widths[i];
  }
  const float gap = (416.0f - total) / 3.0f;
  float hx = cx + 18.0f;
  const float hb = cy + 470.0f;
  for (int i = 0; i < 4; ++i) {
    float tx = hx;
    if (i == 0) {
      crossIcon(c, hx, hb - 8.5f, 8.5f, kInk);
      tx += 15.0f;
    }
    c.text(FontId::MonoBold, 11, tx, hb, kInk, hints[i]);
    hx += widths[i] + gap;
  }
}

void PadsScreen::drawTopStrip(Canvas& c) {
  const float midY = 48.0f;
  const float pillW = c.textWidth(FontId::Display, 14, "PADS") + 32.0f;
  c.roundRect(kPadX, midY - 15.0f, pillW, 30.0f, 15.0f, kInk);
  c.text(FontId::Display, 14, kPadX + pillW * 0.5f, centerBaseline(midY, 14), kCard, "PADS", Align::Center);

  float bx = kPadX + pillW + 10.0f;
  for (int b = 0; b < Engine::kBanks; ++b) {
    const bool active = b == bank_;
    if (active) {
      c.roundRect(bx, midY - 13.0f, 26.0f, 26.0f, 6.0f, kInk);
    } else {
      c.roundRectStroke(bx, midY - 13.0f, 26.0f, 26.0f, 6.0f, 1.5f, kInk);
    }
    const std::string letter(1, static_cast<char>('A' + b));
    c.text(FontId::Display, 12, bx + 13.0f, centerBaseline(midY, 12), active ? kCard : kInk, letter, Align::Center);
    bx += 30.0f;
  }

  const float right = kPadX + 432.0f;
  const float recW = c.text(FontId::MonoBold, 10, right, midY + 4.0f, kInk, "REC", Align::Right);
  const float dotX = right - recW - 12.0f;
  c.circle(dotX, midY, 9.5f, kInk);
  c.circle(dotX, midY, 8.0f, kBg);
  c.circle(dotX, midY, 6.0f, kRec);
  const float bpmLabelRight = dotX - 9.5f - 14.0f;
  const float bpmW = c.text(FontId::MonoBold, 10, bpmLabelRight, midY + 4.0f, kInk, "BPM", Align::Right);
  c.text(FontId::Display, 22, bpmLabelRight - bpmW - 5.0f, midY + 8.0f, kInk, "120.0", Align::Right);
}

void PadsScreen::drawPads(Canvas& c) {
  for (int local = 0; local < Engine::kPadsPerBank; ++local) {
    const int pad = bank_ * Engine::kPadsPerBank + local;
    const int row = 3 - local / 4;
    const int col = local % 4;
    const float x = kPadX + static_cast<float>(col) * kPadPitch;
    const float y = kPadY + static_cast<float>(row) * kPadPitch;
    const std::string label = padLabel(pad);

    if (!engine_.padLoaded(pad)) {
      const bool selected = pad == selected_;
      c.roundRectDashed(x + 0.75f, y + 0.75f, kPadSize - 1.5f, kPadSize - 1.5f, 12.0f, selected ? 2.5f : 1.5f, 5.0f,
                        4.0f, selected ? kInk : kEmptyLine);
      c.text(FontId::MonoBold, 10, x + 10.0f, y + 21.0f, kInk, label);
      c.text(FontId::Display, 13, x + 10.0f, y + 91.0f, kInk, "EMPTY");
      continue;
    }

    const bool selected = pad == selected_;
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
