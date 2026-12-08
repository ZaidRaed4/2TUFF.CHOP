#include "tuff/sequencer.h"

#include <algorithm>
#include <cmath>

namespace tuff {

int quantizeTicks(Quantize q) {
  switch (q) {
    case Quantize::Eighth: return kPpq / 2;
    case Quantize::Sixteenth: return kPpq / 4;
    case Quantize::SixteenthTriplet: return kPpq / 6;
    case Quantize::ThirtySecond: return kPpq / 8;
    default: return 0;
  }
}

const char* quantizeName(Quantize q) {
  switch (q) {
    case Quantize::Eighth: return "1/8";
    case Quantize::Sixteenth: return "1/16";
    case Quantize::SixteenthTriplet: return "1/16T";
    case Quantize::ThirtySecond: return "1/32";
    default: return "OFF";
  }
}

Sequencer::Sequencer(Engine& engine) : engine_(engine) {}

bool Sequencer::consumeChanged() {
  const bool c = changed_;
  changed_ = false;
  return c;
}

uint32_t Sequencer::swung(uint32_t tick) const {
  constexpr uint32_t kPair = kPpq / 2;
  constexpr uint32_t kHalf = kPpq / 4;
  if (swing_ <= 50 || tick % kPair != kHalf) return tick;
  const uint32_t pairStart = tick - kHalf;
  return pairStart + static_cast<uint32_t>(std::lround(static_cast<double>(kPair) * swing_ / 100.0));
}

void Sequencer::sortActive() {
  auto& ev = activeMutable().events;
  std::stable_sort(ev.begin(), ev.end(), [](const Step& a, const Step& b) { return a.tick < b.tick; });
}

PatternData* Sequencer::build(const Sequence& s) const {
  auto* data = new PatternData();
  data->length = s.length();
  data->events.reserve(s.events.size());
  for (const Step& st : s.events) {
    if (st.tick >= data->length) continue;
    SeqEvent e;
    e.tick = std::min(swung(st.tick), data->length - 1);
    e.pad = st.pad;
    e.length = st.length;
    data->events.push_back(e);
  }
  std::stable_sort(data->events.begin(), data->events.end(),
                   [](const SeqEvent& a, const SeqEvent& b) { return a.tick < b.tick; });
  return data;
}

void Sequencer::publish() {
  engine_.setPattern(build(active()));
  engine_.setTempo(bpm_);
  engine_.setMetronome(metronome_);
  const int grid = quantizeTicks(quantize_);
  engine_.setRepeatGrid(grid > 0 ? grid : kPpq / 4);
  engine_.setRecording(recording_);
  if (!song_.steps.empty() || songPublished_) publishSong();
}

void Sequencer::publishSong() {
  auto* data = new SongData();
  data->loop = song_.loop;
  std::array<int, kSequences> index{};
  index.fill(-1);
  for (const SongStep& st : song_.steps) {
    const int seq = std::clamp<int>(st.sequence, 0, kSequences - 1);
    if (index[static_cast<size_t>(seq)] < 0) {
      index[static_cast<size_t>(seq)] = static_cast<int>(data->patterns.size());
      data->patterns.emplace_back(build(seqs_[static_cast<size_t>(seq)]));
    }
    SongData::Step step;
    step.pattern = index[static_cast<size_t>(seq)];
    step.repeats = std::clamp<int>(st.repeats, 1, kMaxRepeats);
    data->steps.push_back(step);
  }
  engine_.setSong(data);
  songPublished_ = !song_.steps.empty();
}

void Sequencer::insertStep(int at, SongStep step) {
  if (static_cast<int>(song_.steps.size()) >= kMaxSongSteps) return;
  at = std::clamp(at, 0, static_cast<int>(song_.steps.size()));
  step.sequence = static_cast<uint8_t>(std::clamp<int>(step.sequence, 0, kSequences - 1));
  step.repeats = static_cast<uint8_t>(std::clamp<int>(step.repeats, 1, kMaxRepeats));
  song_.steps.insert(song_.steps.begin() + at, step);
  publishSong();
  changed_ = true;
}

void Sequencer::removeStep(int at) {
  if (at < 0 || at >= static_cast<int>(song_.steps.size())) return;
  song_.steps.erase(song_.steps.begin() + at);
  setSongStart(songStart_);
  publishSong();
  changed_ = true;
}

void Sequencer::setStep(int at, SongStep step) {
  if (at < 0 || at >= static_cast<int>(song_.steps.size())) return;
  step.sequence = static_cast<uint8_t>(std::clamp<int>(step.sequence, 0, kSequences - 1));
  step.repeats = static_cast<uint8_t>(std::clamp<int>(step.repeats, 1, kMaxRepeats));
  song_.steps[static_cast<size_t>(at)] = step;
  publishSong();
  changed_ = true;
}

void Sequencer::setSongLoop(bool on) {
  song_.loop = on;
  publishSong();
  changed_ = true;
}

void Sequencer::setSong(const Song& song) {
  song_ = song;
  if (static_cast<int>(song_.steps.size()) > kMaxSongSteps) song_.steps.resize(kMaxSongSteps);
  for (SongStep& st : song_.steps) {
    st.sequence = static_cast<uint8_t>(std::clamp<int>(st.sequence, 0, kSequences - 1));
    st.repeats = static_cast<uint8_t>(std::clamp<int>(st.repeats, 1, kMaxRepeats));
  }
  setSongStart(songStart_);
  publishSong();
  changed_ = true;
}

uint32_t Sequencer::songTicksBefore(int step) const {
  uint32_t total = 0;
  const int n = std::min(step, static_cast<int>(song_.steps.size()));
  for (int i = 0; i < n; ++i) {
    const SongStep& st = song_.steps[static_cast<size_t>(i)];
    total += seqs_[st.sequence].length() * st.repeats;
  }
  return total;
}

uint32_t Sequencer::songTicks() const { return songTicksBefore(static_cast<int>(song_.steps.size())); }

int Sequencer::songSequence() const {
  const int step = engine_.songStep();
  if (step < 0 || step >= static_cast<int>(song_.steps.size())) return -1;
  return song_.steps[static_cast<size_t>(step)].sequence;
}

void Sequencer::playSongFrom(int step) {
  target_ = PlayTarget::Song;
  setSongStart(step);
  if (song_.steps.empty()) return;
  publishSong();
  if (playing()) engine_.silence();
  engine_.playSong(songStart_);
}

double Sequencer::songPosition() const {
  const int step = engine_.songStep();
  if (step < 0 || step >= static_cast<int>(song_.steps.size())) return 0.0;
  const SongStep& st = song_.steps[static_cast<size_t>(step)];
  const int pass = std::min(engine_.songPass(), static_cast<int>(st.repeats) - 1);
  return static_cast<double>(songTicksBefore(step)) + static_cast<double>(seqs_[st.sequence].length()) * pass +
         std::max(0.0, engine_.transportTick());
}

void Sequencer::setSongStart(int step) {
  songStart_ = std::clamp(step, 0, std::max(0, static_cast<int>(song_.steps.size()) - 1));
}

void Sequencer::update() {
  RecEvent e;
  bool merged = false;
  while (engine_.popRecorded(e)) {
    merge(e);
    merged = true;
  }
  if (merged) {
    sortActive();
    publish();
    changed_ = true;
  }
  engine_.collectGarbage();
}

void Sequencer::merge(const RecEvent& e) {
  if (!recording_) return;
  Sequence& s = activeMutable();
  const uint32_t len = s.length();
  Open& open = open_[e.pad];
  if (e.type == RecEvent::Hit) {
    const int q = quantizeTicks(quantize_);
    uint32_t t = e.tick % len;
    if (q > 0) t = static_cast<uint32_t>(std::lround(static_cast<double>(e.tick) / q) * q) % len;
    for (const Step& st : s.events) {
      if (st.pad == e.pad && st.tick == t) {
        open = Open{true, e.tick, t};
        return;
      }
    }
    Step st;
    st.tick = t;
    st.pad = e.pad;
    st.length = kStepLength;
    st.pass = pass_;
    s.events.push_back(st);
    open = Open{true, e.tick, t};
  } else if (open.active) {
    const uint32_t held = (e.tick + len - open.raw) % len;
    for (Step& st : s.events) {
      if (st.pad == e.pad && st.tick == open.tick && st.pass == pass_) {
        st.length = static_cast<uint16_t>(std::clamp<uint32_t>(held, 6, 65535));
      }
    }
    open.active = false;
  }
}

void Sequencer::select(int index) {
  current_ = std::clamp(index, 0, kSequences - 1);
  publish();
  changed_ = true;
}

void Sequencer::setBpm(float bpm) {
  bpm_ = std::clamp(std::round(bpm * 10.0f) / 10.0f, 40.0f, 240.0f);
  engine_.setTempo(bpm_);
  changed_ = true;
}

void Sequencer::setSwing(int swing) {
  swing_ = std::clamp(swing, 50, 75);
  publish();
  changed_ = true;
}

void Sequencer::setQuantize(Quantize q) {
  quantize_ = q;
  publish();
  changed_ = true;
}

void Sequencer::setMetronome(bool on) {
  metronome_ = on;
  engine_.setMetronome(on);
  changed_ = true;
}

void Sequencer::setCountIn(bool on) {
  countIn_ = on;
  changed_ = true;
}

void Sequencer::setBars(int bars) {
  activeMutable().bars = std::clamp(bars, kMinBars, kMaxBars);
  publish();
  changed_ = true;
}

void Sequencer::startPass() {
  ++pass_;
  if (pass_ == 0) pass_ = 1;
  lastPass_ = pass_;
  for (Open& o : open_) o.active = false;
}

void Sequencer::play() {
  if (playing()) return;
  if (target_ == PlayTarget::Song) {
    if (song_.steps.empty()) return;
    publishSong();
    engine_.playSong(songStart_);
    return;
  }
  if (recording_) startPass();
  engine_.play(recording_ && countIn_);
}

void Sequencer::stop() {
  engine_.stop();
  engine_.silence();
}

void Sequencer::togglePlay() {
  if (playing()) {
    stop();
  } else {
    play();
  }
}

void Sequencer::setRecording(bool on) {
  if (on == recording_) return;
  recording_ = on;
  if (on && playing()) startPass();
  engine_.setRecording(on);
}

void Sequencer::toggleRecording() { setRecording(!recording_); }

int Sequencer::undo() {
  if (lastPass_ == 0) return 0;
  auto& ev = activeMutable().events;
  const size_t before = ev.size();
  const uint16_t pass = lastPass_;
  ev.erase(std::remove_if(ev.begin(), ev.end(), [pass](const Step& s) { return s.pass == pass; }), ev.end());
  lastPass_ = 0;
  const int removed = static_cast<int>(before - ev.size());
  if (removed > 0) {
    publish();
    changed_ = true;
  }
  return removed;
}

int Sequencer::clearPad(int pad) {
  auto& ev = activeMutable().events;
  const size_t before = ev.size();
  ev.erase(std::remove_if(ev.begin(), ev.end(), [pad](const Step& s) { return s.pad == pad; }), ev.end());
  const int removed = static_cast<int>(before - ev.size());
  if (removed > 0) {
    publish();
    changed_ = true;
  }
  return removed;
}

void Sequencer::clearSequence() {
  activeMutable().events.clear();
  publish();
  changed_ = true;
}

bool Sequencer::hasStep(int pad, uint32_t tick) const {
  for (const Step& s : active().events) {
    if (s.pad == pad && s.tick == tick) return true;
  }
  return false;
}

void Sequencer::toggleStep(int pad, uint32_t tick) {
  auto& ev = activeMutable().events;
  const size_t before = ev.size();
  ev.erase(std::remove_if(ev.begin(), ev.end(), [pad, tick](const Step& s) { return s.pad == pad && s.tick == tick; }),
           ev.end());
  if (ev.size() == before) {
    Step s;
    s.tick = tick;
    s.pad = static_cast<uint8_t>(pad);
    s.length = kStepLength;
    s.pass = 0;
    ev.push_back(s);
    sortActive();
  }
  publish();
  changed_ = true;
}

void Sequencer::tap(double ms) {
  if (!taps_.empty() && ms - taps_.back() > 2000.0) taps_.clear();
  taps_.push_back(ms);
  if (taps_.size() > 5) taps_.erase(taps_.begin());
  if (taps_.size() < 2) return;
  const double avg = (taps_.back() - taps_.front()) / static_cast<double>(taps_.size() - 1);
  if (avg > 0.0) setBpm(static_cast<float>(60000.0 / avg));
}

}
