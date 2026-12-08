#include "tuff/engine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

namespace tuff {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kFastReleaseMs = 3.0f;
constexpr float kMuteFadeMs = 5.0f;
constexpr float kPreviewFadeMs = 4.0f;
constexpr float kLoopFadeSeconds = 0.01f;
constexpr float kHeadroom = 0.7f;
constexpr float kSampleScale = 1.0f / 32768.0f;
constexpr float kRate = static_cast<float>(kOutputRate);
constexpr int kGainRampFrames = 240;
constexpr double kEpsilon = 1e-7;
constexpr double kLiveWindow = 26.0;
constexpr double kNever = std::numeric_limits<double>::infinity();
constexpr uint8_t kStateRunning = 1;
constexpr uint8_t kStateCountIn = 2;

float softClip(float x) {
  const float a = std::fabs(x);
  if (a <= 0.8f) return x;
  const float y = 0.8f + 0.2f * std::tanh((a - 0.8f) / 0.2f);
  return x < 0.0f ? -y : y;
}

uint16_t meterValue(float peak) {
  return static_cast<uint16_t>(std::min(65535.0f, peak * Engine::kMeterUnity));
}

void raise(std::atomic<uint16_t>& meter, uint16_t value) {
  if (value > meter.load(std::memory_order_relaxed)) meter.store(value, std::memory_order_relaxed);
}

Sample makeClick(float freq) {
  Sample s;
  s.name = "CLICK";
  s.source = "internal:click";
  s.sampleRate = kOutputRate;
  s.channels = 1;
  const int n = static_cast<int>(0.03f * kRate);
  s.data.resize(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    const float t = static_cast<float>(i) / kRate;
    const float env = std::exp(-t / 0.006f);
    s.data[static_cast<size_t>(i)] = static_cast<int16_t>(std::lrintf(std::sin(2.0f * kPi * freq * t) * env * 26000.0f));
  }
  return s;
}

}

std::string padLabel(int pad) {
  char buf[8];
  std::snprintf(buf, sizeof(buf), "%c%02d", 'A' + pad / Engine::kPadsPerBank, pad % Engine::kPadsPerBank + 1);
  return buf;
}

Engine::Engine()
    : clickHi_(makeClick(1600.0f)),
      clickLo_(makeClick(1000.0f)),
      mix_(static_cast<size_t>(kMaxBlock) * 2, 0.0f),
      clickMix_(static_cast<size_t>(kMaxBlock) * 2, 0.0f) {
  for (auto& p : playing_) p.store(0, std::memory_order_relaxed);
  for (auto& m : meters_) m.store(0, std::memory_order_relaxed);
  lastLive_.fill(-1e12);
  samples_.reserve(static_cast<size_t>(kPads) * 2);
}

Engine::~Engine() {
  Command c;
  while (commands_.pop(c)) {
    if (c.type == Command::SetPattern) delete c.pattern;
    if (c.type == Command::SetSong) delete c.song;
  }
  collectGarbage();
  delete pattern_;
  delete song_;
}

void Engine::prepareGains(PadPlay& p) {
  p.lin = std::pow(10.0f, p.volumeDb / 20.0f);
  const float angle = (std::clamp(p.pan, -1.0f, 1.0f) + 1.0f) * kPi * 0.25f;
  p.cosA = std::cos(angle);
  p.sinA = std::sin(angle);
}

int Engine::addSample(Sample sample) {
  samples_.push_back(std::make_unique<Sample>(std::move(sample)));
  return static_cast<int>(samples_.size()) - 1;
}

std::set<std::string> Engine::knownSources() const {
  std::set<std::string> out = knownSources_;
  for (const auto& s : samples_) out.insert(s->source);
  return out;
}

const Sample* Engine::sample(int index) const {
  if (index < 0 || index >= static_cast<int>(samples_.size())) return nullptr;
  return samples_[static_cast<size_t>(index)].get();
}

bool Engine::padLoaded(int index) const {
  if (index < 0 || index >= kPads) return false;
  const Sample* s = sample(pads_[static_cast<size_t>(index)].sample);
  return s && s->frames() >= 2;
}

size_t Engine::padEnd(int index) const {
  if (!padLoaded(index)) return 0;
  const PadSettings& p = pads_[static_cast<size_t>(index)];
  const size_t frames = sample(p.sample)->frames();
  return (p.end == 0 || p.end > frames) ? frames : p.end;
}

bool Engine::commitPad(int pad) {
  if (pad < 0 || pad >= kPads) return false;
  const PadSettings& p = pads_[static_cast<size_t>(pad)];
  Command c;
  c.type = Command::SetPad;
  c.pad = static_cast<uint8_t>(pad);
  c.play.sample = padLoaded(pad) ? sample(p.sample) : nullptr;
  c.play.start = p.start;
  c.play.end = padEnd(pad);
  c.play.volumeDb = p.volumeDb;
  c.play.pan = p.pan;
  c.play.tune = p.tune;
  c.play.attackMs = p.attackMs;
  c.play.decayMs = p.decayMs;
  c.play.releaseMs = p.releaseMs;
  c.play.fadeMs = p.fadeMs;
  c.play.mode = p.mode;
  c.play.reverse = p.reverse;
  c.play.filter = p.filter;
  c.play.cutoffHz = p.cutoffHz;
  c.play.resonance = p.resonance;
  c.play.chokeGroup = p.chokeGroup;
  c.play.mute = p.mute;
  c.play.solo = p.solo;
  prepareGains(c.play);
  return commands_.push(c);
}

void Engine::trigger(int pad, float velocity) {
  if (pad < 0 || pad >= kPads) return;
  Command c;
  c.type = Command::Trigger;
  c.pad = static_cast<uint8_t>(pad);
  c.velocity = velocity;
  commands_.push(c);
}

void Engine::release(int pad) {
  if (pad < 0 || pad >= kPads) return;
  Command c;
  c.type = Command::Release;
  c.pad = static_cast<uint8_t>(pad);
  commands_.push(c);
}

bool Engine::padPlaying(int pad) const {
  if (pad < 0 || pad >= kPads) return false;
  return playing_[static_cast<size_t>(pad)].load(std::memory_order_relaxed) != 0;
}

void Engine::preview(const Sample* sample, size_t start, size_t end) {
  if (!sample || sample->frames() < 2) return;
  Command c;
  c.type = Command::Preview;
  c.play.sample = sample;
  c.play.start = start;
  c.play.end = (end == 0 || end > sample->frames()) ? sample->frames() : end;
  c.play.fadeMs = kPreviewFadeMs;
  prepareGains(c.play);
  commands_.push(c);
}

void Engine::stopPreview() {
  Command c;
  c.type = Command::StopPreview;
  commands_.push(c);
}

void Engine::silence() {
  Command c;
  c.type = Command::Silence;
  commands_.push(c);
}

int Engine::previewPosition() const { return previewPos_.load(std::memory_order_relaxed); }

int Engine::padPosition(int pad) const {
  if (lastPad_.load(std::memory_order_relaxed) != pad) return -1;
  return lastPadPos_.load(std::memory_order_relaxed);
}

void Engine::setPattern(PatternData* pattern) {
  if (!pattern) return;
  Command c;
  c.type = Command::SetPattern;
  c.pattern = pattern;
  if (!commands_.push(c)) delete pattern;
}

void Engine::setSong(SongData* song) {
  if (!song) return;
  Command c;
  c.type = Command::SetSong;
  c.song = song;
  if (!commands_.push(c)) delete song;
}

void Engine::collectGarbage() {
  PatternData* p = nullptr;
  while (garbage_.pop(p)) delete p;
  SongData* s = nullptr;
  while (songGarbage_.pop(s)) delete s;
}

void Engine::play(bool countIn) {
  Command c;
  c.type = Command::Play;
  c.flag = countIn ? 1 : 0;
  commands_.push(c);
}

void Engine::playSong(int fromStep, bool once) {
  Command c;
  c.type = Command::PlaySong;
  c.value = static_cast<float>(std::max(0, fromStep));
  c.flag = once ? 1 : 0;
  commands_.push(c);
}

void Engine::setStem(int pad) {
  Command c;
  c.type = Command::Stem;
  c.value = static_cast<float>(pad < 0 || pad >= kPads ? -1 : pad);
  commands_.push(c);
}

void Engine::startCapture(int16_t* buffer, size_t frames) {
  if (!buffer || frames == 0) return;
  captureLen_.store(0, std::memory_order_release);
  captureOn_.store(true, std::memory_order_release);
  Command c;
  c.type = Command::Capture;
  c.buffer = buffer;
  c.count = frames;
  if (!commands_.push(c)) captureOn_.store(false, std::memory_order_release);
}

void Engine::stopCapture() {
  Command c;
  c.type = Command::StopCapture;
  commands_.push(c);
}

void Engine::stop() {
  Command c;
  c.type = Command::Stop;
  commands_.push(c);
}

void Engine::setTempo(float bpm) {
  Command c;
  c.type = Command::Tempo;
  c.value = bpm;
  commands_.push(c);
}

void Engine::setRecording(bool on) {
  Command c;
  c.type = Command::Recording;
  c.flag = on ? 1 : 0;
  commands_.push(c);
}

void Engine::setMetronome(bool on) {
  Command c;
  c.type = Command::Metronome;
  c.flag = on ? 1 : 0;
  commands_.push(c);
}

void Engine::setRepeatGrid(int ticks) {
  Command c;
  c.type = Command::RepeatGrid;
  c.value = static_cast<float>(ticks);
  commands_.push(c);
}

void Engine::noteRepeat(int pad, bool on) {
  if (pad < 0 || pad >= kPads) return;
  Command c;
  c.type = Command::Repeat;
  c.pad = static_cast<uint8_t>(pad);
  c.flag = on ? 1 : 0;
  commands_.push(c);
}

void Engine::setMaster(float db) {
  masterDb_ = std::clamp(db, kMasterMinDb, kMasterMaxDb);
  Command c;
  c.type = Command::Master;
  c.value = masterDb_ <= kMasterMinDb ? 0.0f : std::pow(10.0f, masterDb_ / 20.0f);
  commands_.push(c);
}

float Engine::padMeter(int pad) {
  if (pad < 0 || pad >= kPads) return 0.0f;
  return static_cast<float>(meters_[static_cast<size_t>(pad)].exchange(0, std::memory_order_relaxed)) / kMeterUnity;
}

void Engine::masterMeter(float& left, float& right, bool& clipped) {
  left = static_cast<float>(meterL_.exchange(0, std::memory_order_relaxed)) / kMeterUnity;
  right = static_cast<float>(meterR_.exchange(0, std::memory_order_relaxed)) / kMeterUnity;
  clipped = clipped_.exchange(0, std::memory_order_relaxed) != 0;
}

bool Engine::popRecorded(RecEvent& out) { return recorded_.pop(out); }

bool Engine::transportRunning() const { return (transportState_.load(std::memory_order_relaxed) & kStateRunning) != 0; }

bool Engine::countingIn() const { return (transportState_.load(std::memory_order_relaxed) & kStateCountIn) != 0; }

double Engine::transportTick() const { return static_cast<double>(transportTick_.load(std::memory_order_relaxed)); }

int Engine::songStep() const { return songStepOut_.load(std::memory_order_relaxed); }

int Engine::songPass() const { return songPassOut_.load(std::memory_order_relaxed); }

void Engine::requestOffline() {
  if ((offlineGen_.load(std::memory_order_relaxed) & 1u) == 0) offlineGen_.fetch_add(1, std::memory_order_acq_rel);
}

bool Engine::offlineReady() const {
  const uint32_t gen = offlineGen_.load(std::memory_order_relaxed);
  return (gen & 1u) != 0 && offlineAck_.load(std::memory_order_acquire) == gen;
}

void Engine::endOffline() {
  if ((offlineGen_.load(std::memory_order_relaxed) & 1u) != 0) offlineGen_.fetch_add(1, std::memory_order_acq_rel);
}

void Engine::renderLive(int16_t* out, int frames) {
  const uint32_t gen = offlineGen_.load(std::memory_order_acquire);
  offlineAck_.store(gen, std::memory_order_release);
  if (gen & 1u) {
    std::memset(out, 0, static_cast<size_t>(frames) * 2 * sizeof(int16_t));
    return;
  }
  render(out, frames);
}

double Engine::patternLength() const {
  return active_ && active_->length > 0 ? static_cast<double>(active_->length) : static_cast<double>(kTicksPerBar * 2);
}

double Engine::absoluteTick() const { return base_ + tick_; }

double Engine::clockTick() const { return running_ ? tick_ : freeTick_; }

bool Engine::anyRepeat() const {
  for (uint8_t r : repeat_) {
    if (r) return true;
  }
  return false;
}

bool Engine::seqAudible(int pad) const {
  if (stem_ >= 0) return pad == stem_;
  const PadPlay& p = play_[static_cast<size_t>(pad)];
  return anySolo_ ? p.solo : !p.mute;
}

void Engine::applyMix() {
  anySolo_ = false;
  for (const PadPlay& p : play_) {
    if (p.solo) {
      anySolo_ = true;
      break;
    }
  }
  for (Voice& v : voices_) {
    if (v.active && !v.releasing && v.fromSeq && v.pad >= 0 && !seqAudible(v.pad)) beginRelease(v, kMuteFadeMs);
  }
}

void Engine::liveHit(int pad, double tick) {
  if (!running_ || tick_ < 0.0) return;
  lastLive_[static_cast<size_t>(pad)] = base_ + tick;
  if (recording_ && !songActive_) {
    RecEvent e;
    e.type = RecEvent::Hit;
    e.pad = static_cast<uint8_t>(pad);
    e.tick = static_cast<uint32_t>(std::max(0.0, tick));
    recorded_.push(e);
  }
}

void Engine::adopt(PatternData* pattern) {
  active_ = pattern;
  nextEvent_ = 0;
  if (!active_) return;
  if (tick_ >= patternLength()) tick_ = std::fmod(tick_, patternLength());
  while (nextEvent_ < active_->events.size() && static_cast<double>(active_->events[nextEvent_].tick) < tick_ - kEpsilon) {
    ++nextEvent_;
  }
}

bool Engine::nextSongPass() {
  if (!song_ || song_->steps.empty()) return false;
  ++songPass_;
  if (songStep_ >= static_cast<int>(song_->steps.size()) ||
      songPass_ >= std::max(1, song_->steps[static_cast<size_t>(songStep_)].repeats)) {
    songPass_ = 0;
    ++songStep_;
    if (songStep_ >= static_cast<int>(song_->steps.size())) {
      if (!song_->loop || songOnce_) return false;
      songStep_ = 0;
    }
  }
  const SongData::Step& step = song_->steps[static_cast<size_t>(songStep_)];
  active_ = song_->patterns[static_cast<size_t>(step.pattern)].get();
  return true;
}

void Engine::handle(const Command& command) {
  switch (command.type) {
    case Command::Trigger:
      startPad(command.pad, command.velocity, false);
      liveHit(command.pad, tick_);
      break;
    case Command::Release:
      if (play_[command.pad].mode != PlayMode::OneShot) releasePad(command.pad, false);
      if (running_ && recording_ && !songActive_ && tick_ >= 0.0) {
        RecEvent e;
        e.type = RecEvent::Release;
        e.pad = command.pad;
        e.tick = static_cast<uint32_t>(tick_);
        recorded_.push(e);
      }
      break;
    case Command::SetPad:
      play_[command.pad] = command.play;
      applyMix();
      break;
    case Command::Preview: {
      Voice& old = preview_[static_cast<size_t>(previewSlot_)];
      if (old.active && !old.releasing) beginRelease(old, kFastReleaseMs);
      previewSlot_ ^= 1;
      startVoice(preview_[static_cast<size_t>(previewSlot_)], command.play, -1, 1.0f);
      break;
    }
    case Command::StopPreview:
      for (Voice& v : preview_) {
        if (v.active && !v.releasing) beginRelease(v, kFastReleaseMs);
      }
      break;
    case Command::SetPattern: {
      PatternData* old = pattern_;
      pattern_ = command.pattern;
      if (!songActive_) adopt(pattern_);
      if (old) garbage_.push(old);
      break;
    }
    case Command::SetSong: {
      SongData* old = song_;
      song_ = command.song;
      if (songActive_) {
        if (song_->steps.empty()) {
          stopTransport();
        } else {
          songStep_ = std::min(songStep_, static_cast<int>(song_->steps.size()) - 1);
          const SongData::Step& step = song_->steps[static_cast<size_t>(songStep_)];
          songPass_ = std::min(songPass_, std::max(1, step.repeats) - 1);
          adopt(song_->patterns[static_cast<size_t>(step.pattern)].get());
        }
      }
      if (old) songGarbage_.push(old);
      break;
    }
    case Command::Play:
      songActive_ = false;
      active_ = pattern_;
      startTransport(command.flag != 0);
      break;
    case Command::PlaySong: {
      if (!song_ || song_->steps.empty()) break;
      songActive_ = true;
      songOnce_ = command.flag != 0;
      songStep_ = std::min(static_cast<int>(command.value), static_cast<int>(song_->steps.size()) - 1);
      songPass_ = 0;
      active_ = song_->patterns[static_cast<size_t>(song_->steps[static_cast<size_t>(songStep_)].pattern)].get();
      startTransport(false);
      break;
    }
    case Command::Stop:
      stopTransport();
      break;
    case Command::Tempo:
      bpm_ = std::clamp(command.value, 20.0f, 300.0f);
      break;
    case Command::Recording:
      recording_ = command.flag != 0;
      break;
    case Command::Metronome:
      metronome_ = command.flag != 0;
      break;
    case Command::RepeatGrid:
      repeatGrid_ = std::max(1, static_cast<int>(command.value));
      break;
    case Command::Repeat: {
      const bool wasAny = anyRepeat();
      repeat_[command.pad] = command.flag;
      if (command.flag) {
        startPad(command.pad, 1.0f, false);
        liveHit(command.pad, tick_);
        if (!wasAny) {
          const double grid = static_cast<double>(repeatGrid_);
          nextRepeat_ = (std::floor((clockTick() + grid * 0.5) / grid) + 1.0) * grid;
        }
      } else if (play_[command.pad].mode != PlayMode::OneShot) {
        releasePad(command.pad, false);
      }
      break;
    }
    case Command::Silence:
      repeat_.fill(0);
      for (PendingRelease& r : releases_) r.pad = -1;
      for (Voice& v : voices_) {
        if (v.active && !v.releasing) beginRelease(v, kFastReleaseMs);
      }
      for (Voice& v : preview_) {
        if (v.active && !v.releasing) beginRelease(v, kFastReleaseMs);
      }
      break;
    case Command::Master:
      masterTarget_ = command.value;
      masterStep_ = (masterTarget_ - master_) / static_cast<float>(kGainRampFrames);
      masterRamp_ = kGainRampFrames;
      break;
    case Command::Capture:
      capture_ = command.buffer;
      captureCap_ = command.count;
      captureAt_ = 0;
      break;
    case Command::StopCapture:
      capture_ = nullptr;
      captureOn_.store(false, std::memory_order_release);
      break;
    case Command::Stem:
      stem_ = static_cast<int>(command.value);
      applyMix();
      break;
  }
}

void Engine::startTransport(bool countIn) {
  running_ = true;
  base_ = 0.0;
  tick_ = countIn ? -static_cast<double>(kTicksPerBar) : 0.0;
  nextClick_ = tick_;
  nextEvent_ = 0;
  const double grid = static_cast<double>(repeatGrid_);
  nextRepeat_ = std::ceil(tick_ / grid) * grid;
  lastLive_.fill(-1e12);
}

void Engine::stopTransport() {
  for (PendingRelease& r : releases_) {
    if (r.pad >= 0) releasePad(r.pad, false);
    r.pad = -1;
  }
  running_ = false;
  songActive_ = false;
  active_ = pattern_;
  tick_ = 0.0;
  freeTick_ = 0.0;
  nextRepeat_ = 0.0;
}

void Engine::click(bool accent) {
  PadPlay p;
  p.sample = accent ? &clickHi_ : &clickLo_;
  p.start = 0;
  p.end = p.sample->frames();
  p.volumeDb = accent ? -4.0f : -8.0f;
  prepareGains(p);
  startVoice(clickVoice_, p, -1, 1.0f);
}

void Engine::fireEvent(const SeqEvent& e) {
  const int pad = e.pad;
  if (pad < 0 || pad >= kPads || !play_[static_cast<size_t>(pad)].sample) return;
  if (!seqAudible(pad)) return;
  const double abs = base_ + static_cast<double>(e.tick);
  if (std::fabs(abs - lastLive_[static_cast<size_t>(pad)]) < kLiveWindow) return;
  startPad(pad, 1.0f, true);
  if (e.length > 0 && play_[static_cast<size_t>(pad)].mode != PlayMode::OneShot) {
    for (PendingRelease& r : releases_) {
      if (r.pad < 0) {
        r.pad = pad;
        r.abs = abs + static_cast<double>(e.length);
        break;
      }
    }
  }
}

void Engine::fireDue() {
  const double cur = clockTick();
  if (running_) {
    while (cur >= nextClick_ - kEpsilon) {
      const double t = nextClick_;
      if (metronome_ || t < 0.0) {
        const double inBar = std::fmod(t + static_cast<double>(kTicksPerBar) * 1024.0, static_cast<double>(kTicksPerBar));
        click(inBar < kEpsilon);
      }
      nextClick_ += kPpq;
    }
    if (active_ && tick_ >= -kEpsilon) {
      while (nextEvent_ < active_->events.size() &&
             static_cast<double>(active_->events[nextEvent_].tick) <= tick_ + kEpsilon) {
        fireEvent(active_->events[nextEvent_]);
        ++nextEvent_;
      }
    }
    const double abs = absoluteTick();
    for (PendingRelease& r : releases_) {
      if (r.pad >= 0 && abs >= r.abs - kEpsilon) {
        releasePad(r.pad, false);
        r.pad = -1;
      }
    }
  }
  if (anyRepeat()) {
    const double grid = static_cast<double>(repeatGrid_);
    while (cur >= nextRepeat_ - kEpsilon) {
      for (int p = 0; p < kPads; ++p) {
        if (!repeat_[static_cast<size_t>(p)]) continue;
        startPad(p, 1.0f, false);
        liveHit(p, nextRepeat_);
      }
      nextRepeat_ += grid;
    }
  }
}

double Engine::nextDue() const {
  double due = kNever;
  if (running_) {
    due = std::min(due, nextClick_);
    if (tick_ >= 0.0) due = std::min(due, patternLength());
    if (active_ && nextEvent_ < active_->events.size()) {
      due = std::min(due, static_cast<double>(active_->events[nextEvent_].tick));
    }
    for (const PendingRelease& r : releases_) {
      if (r.pad >= 0) due = std::min(due, r.abs - base_);
    }
  }
  if (anyRepeat()) due = std::min(due, nextRepeat_);
  return due;
}

void Engine::advance(double ticks) {
  if (!running_) {
    freeTick_ += ticks;
    return;
  }
  tick_ += ticks;
  const double len = patternLength();
  if (tick_ >= len - kEpsilon) {
    tick_ = std::max(0.0, tick_ - len);
    base_ += len;
    nextEvent_ = 0;
    nextClick_ = 0.0;
    nextRepeat_ = 0.0;
    if (songActive_ && !nextSongPass()) stopTransport();
  }
}

void Engine::beginRelease(Voice& voice, float ms) {
  const float frames = std::max(1.0f, ms * 0.001f * kRate);
  voice.releasing = true;
  voice.inAttack = false;
  voice.releaseDec = std::max(voice.env, 1.0e-4f) / frames;
}

void Engine::releasePad(int pad, bool fast) {
  const float ms = fast ? kFastReleaseMs : std::max(play_[static_cast<size_t>(pad)].releaseMs, kFastReleaseMs);
  for (Voice& v : voices_) {
    if (v.active && !v.releasing && v.pad == pad) beginRelease(v, ms);
  }
}

void Engine::startPad(int pad, float velocity, bool fromSeq) {
  const PadPlay& p = play_[static_cast<size_t>(pad)];
  if (!p.sample || p.start + 2 >= p.end) return;

  releasePad(pad, true);
  if (p.chokeGroup > 0) {
    for (Voice& v : voices_) {
      if (v.active && !v.releasing && v.pad >= 0 && v.pad != pad &&
          play_[static_cast<size_t>(v.pad)].chokeGroup == p.chokeGroup) {
        beginRelease(v, kFastReleaseMs);
      }
    }
  }

  Voice* slot = nullptr;
  for (Voice& v : voices_) {
    if (!v.active) {
      slot = &v;
      break;
    }
  }
  if (!slot) {
    slot = &voices_[0];
    for (Voice& v : voices_) {
      if (v.age < slot->age) slot = &v;
    }
  }
  startVoice(*slot, p, pad, velocity);
  slot->fromSeq = fromSeq;
  lastPad_.store(pad, std::memory_order_relaxed);
}

void Engine::startVoice(Voice& v, const PadPlay& p, int pad, float velocity) {
  if (!p.sample || p.start + 2 >= p.end) return;
  v.active = true;
  v.releasing = false;
  v.fromSeq = false;
  v.pad = pad;
  v.sample = p.sample;
  v.start = p.start;
  v.end = p.end;
  v.span = static_cast<double>(p.end - p.start - 1);
  v.phase = 0.0;
  v.loop = p.mode == PlayMode::Loop;
  v.reverse = p.reverse;
  v.xfade = v.loop ? std::min(static_cast<double>(kLoopFadeSeconds * p.sample->sampleRate), v.span * 0.25) : 0.0;
  v.step = static_cast<double>(p.sample->sampleRate) / kOutputRate * std::pow(2.0, static_cast<double>(p.tune) / 12.0);

  v.vel = std::clamp(velocity, 0.0f, 1.0f);
  const float gain = p.lin * v.vel * kHeadroom;
  v.gainL = gain * p.cosA * 1.41421356f;
  v.gainR = gain * p.sinA * 1.41421356f;
  v.targetL = v.gainL;
  v.targetR = v.gainR;
  v.ramp = 0;

  v.inAttack = p.attackMs > 0.0f;
  v.attackInc = v.inAttack ? 1.0f / (p.attackMs * 0.001f * kRate) : 1.0f;
  v.env = v.inAttack ? 0.0f : 1.0f;
  v.decayMul = p.decayMs > 0.0f ? std::exp(-1.0f / (p.decayMs * 0.001f * kRate)) : 1.0f;
  v.releaseDec = 0.0f;
  v.fadeFrames = p.fadeMs * 0.001f * kRate;
  if (v.reverse) v.fadeFrames = std::max(v.fadeFrames, 0.002f * kRate);

  v.filter = p.filter;
  if (v.filter != FilterType::Off) {
    const float fc = std::clamp(p.cutoffHz, 20.0f, 0.45f * kRate);
    const float g = std::tan(kPi * fc / kRate);
    v.fk = 2.0f - 2.0f * std::clamp(p.resonance, 0.0f, 0.95f);
    v.fa1 = 1.0f / (1.0f + g * (g + v.fk));
    v.fa2 = g * v.fa1;
    v.fa3 = g * v.fa2;
  }
  for (int ch = 0; ch < 2; ++ch) {
    v.ic1[ch] = 0.0f;
    v.ic2[ch] = 0.0f;
  }
  v.played = 0;
  v.age = ++ageCounter_;
}

void Engine::retarget(Voice& v) {
  if (v.pad < 0) return;
  const PadPlay& p = play_[static_cast<size_t>(v.pad)];
  const float gain = p.lin * v.vel * kHeadroom;
  const float tl = gain * p.cosA * 1.41421356f;
  const float tr = gain * p.sinA * 1.41421356f;
  if (tl == v.targetL && tr == v.targetR) return;
  v.targetL = tl;
  v.targetR = tr;
  v.dL = (tl - v.gainL) / static_cast<float>(kGainRampFrames);
  v.dR = (tr - v.gainR) / static_cast<float>(kGainRampFrames);
  v.ramp = kGainRampFrames;
}

void Engine::read(const Voice& v, double phase, float& l, float& r) const {
  const double frame = v.reverse ? static_cast<double>(v.start) + v.span - phase : static_cast<double>(v.start) + phase;
  const size_t i0 = static_cast<size_t>(frame);
  const size_t i1 = std::min(i0 + 1, v.end - 1);
  const float frac = static_cast<float>(frame - static_cast<double>(i0));
  const int16_t* d = v.sample->data.data();
  if (v.sample->channels == 1) {
    const float a = d[i0] * kSampleScale;
    const float b = d[i1] * kSampleScale;
    l = r = a + (b - a) * frac;
  } else {
    const float al = d[i0 * 2] * kSampleScale;
    const float ar = d[i0 * 2 + 1] * kSampleScale;
    const float bl = d[i1 * 2] * kSampleScale;
    const float br = d[i1 * 2 + 1] * kSampleScale;
    l = al + (bl - al) * frac;
    r = ar + (br - ar) * frac;
  }
}

void Engine::renderVoice(Voice& v, float* mix, int frames, float& peak) {
  for (int i = 0; i < frames; ++i) {
    if (!v.loop && v.phase >= v.span) {
      v.active = false;
      return;
    }

    float l;
    float r;
    read(v, v.phase, l, r);
    if (v.loop && v.xfade > 0.0 && v.phase >= v.span - v.xfade) {
      float lb;
      float rb;
      read(v, v.phase - (v.span - v.xfade), lb, rb);
      const float t = static_cast<float>((v.phase - (v.span - v.xfade)) / v.xfade);
      l = l + (lb - l) * t;
      r = r + (rb - r) * t;
    }

    if (v.releasing) {
      v.env -= v.releaseDec;
      if (v.env <= 0.0f) {
        v.active = false;
        return;
      }
    } else if (v.inAttack) {
      v.env += v.attackInc;
      if (v.env >= 1.0f) {
        v.env = 1.0f;
        v.inAttack = false;
      }
    } else if (v.decayMul < 1.0f) {
      v.env *= v.decayMul;
      if (v.env < 0.0005f) {
        v.active = false;
        return;
      }
    }

    float g = v.env;
    if (v.fadeFrames > 0.0f) {
      float fade = std::min(1.0f, static_cast<float>(v.played) / v.fadeFrames);
      if (!v.loop) fade = std::min(fade, static_cast<float>((v.span - v.phase) / v.step) / v.fadeFrames);
      g *= fade;
    }
    ++v.played;

    if (v.filter != FilterType::Off) {
      float* io[2] = {&l, &r};
      for (int ch = 0; ch < 2; ++ch) {
        const float v0 = *io[ch];
        const float v3 = v0 - v.ic2[ch];
        const float v1 = v.fa1 * v.ic1[ch] + v.fa2 * v3;
        const float v2 = v.ic2[ch] + v.fa2 * v.ic1[ch] + v.fa3 * v3;
        v.ic1[ch] = 2.0f * v1 - v.ic1[ch];
        v.ic2[ch] = 2.0f * v2 - v.ic2[ch];
        *io[ch] = v.filter == FilterType::LowPass ? v2 : v0 - v.fk * v1 - v2;
      }
    }

    if (v.ramp > 0) {
      v.gainL += v.dL;
      v.gainR += v.dR;
      if (--v.ramp == 0) {
        v.gainL = v.targetL;
        v.gainR = v.targetR;
      }
    }
    const float ol = l * v.gainL * g;
    const float orr = r * v.gainR * g;
    mix[i * 2] += ol;
    mix[i * 2 + 1] += orr;
    peak = std::max(peak, std::max(std::fabs(ol), std::fabs(orr)));
    v.phase += v.step;
    if (v.loop && v.phase >= v.span) v.phase -= std::max(1.0, v.span - v.xfade);
  }
}

void Engine::render(int16_t* out, int frames) {
  Command c;
  while (commands_.pop(c)) handle(c);

  const double ticksPerFrame = static_cast<double>(bpm_) * kPpq / (60.0 * kOutputRate);
  float peakL = 0.0f;
  float peakR = 0.0f;
  bool clipped = false;
  int done = 0;
  while (done < frames) {
    int n = std::min(frames - done, kMaxBlock);
    const bool clocked = running_ || anyRepeat();
    if (clocked) {
      fireDue();
      const double due = nextDue();
      if (due < kNever) {
        const double framesToDue = std::ceil((due - clockTick()) / ticksPerFrame - kEpsilon);
        n = std::clamp(static_cast<int>(std::max(1.0, framesToDue)), 1, n);
      }
    }

    std::fill(mix_.begin(), mix_.begin() + n * 2, 0.0f);
    for (Voice& v : voices_) {
      if (!v.active) continue;
      retarget(v);
      float peak = 0.0f;
      renderVoice(v, mix_.data(), n, peak);
      if (v.pad >= 0) peaks_[static_cast<size_t>(v.pad)] = std::max(peaks_[static_cast<size_t>(v.pad)], peak);
    }
    float unused = 0.0f;
    for (Voice& v : preview_) {
      if (v.active) renderVoice(v, mix_.data(), n, unused);
    }
    const bool clicked = clickVoice_.active;
    if (clicked) {
      std::fill(clickMix_.begin(), clickMix_.begin() + n * 2, 0.0f);
      renderVoice(clickVoice_, clickMix_.data(), n, unused);
    }

    int16_t* o = out + done * 2;
    const bool capturing = capture_ != nullptr && captureAt_ < captureCap_;
    for (int i = 0; i < n; ++i) {
      if (masterRamp_ > 0) {
        master_ += masterStep_;
        if (--masterRamp_ == 0) master_ = masterTarget_;
      }
      const size_t li = static_cast<size_t>(i) * 2;
      if (capturing && captureAt_ < captureCap_) {
        capture_[captureAt_ * 2] = static_cast<int16_t>(std::lrintf(softClip(mix_[li] * master_) * 32767.0f));
        capture_[captureAt_ * 2 + 1] = static_cast<int16_t>(std::lrintf(softClip(mix_[li + 1] * master_) * 32767.0f));
        ++captureAt_;
      }
      if (clicked) {
        mix_[li] += clickMix_[li];
        mix_[li + 1] += clickMix_[li + 1];
      }
      const float l = mix_[li] * master_;
      const float r = mix_[li + 1] * master_;
      peakL = std::max(peakL, std::fabs(l));
      peakR = std::max(peakR, std::fabs(r));
      o[i * 2] = static_cast<int16_t>(std::lrintf(softClip(l) * 32767.0f));
      o[i * 2 + 1] = static_cast<int16_t>(std::lrintf(softClip(r) * 32767.0f));
    }
    if (clocked) advance(static_cast<double>(n) * ticksPerFrame);
    done += n;
  }
  clipped = peakL > 1.0f || peakR > 1.0f;
  if (capture_) {
    captureLen_.store(captureAt_, std::memory_order_release);
    if (captureAt_ >= captureCap_) {
      capture_ = nullptr;
      captureOn_.store(false, std::memory_order_release);
    }
  }

  for (size_t p = 0; p < peaks_.size(); ++p) {
    if (peaks_[p] > 0.0f) {
      raise(meters_[p], meterValue(peaks_[p]));
      peaks_[p] = 0.0f;
    }
  }
  raise(meterL_, meterValue(peakL));
  raise(meterR_, meterValue(peakR));
  if (clipped) clipped_.store(1, std::memory_order_relaxed);

  std::array<uint8_t, kPads> active{};
  const int watched = lastPad_.load(std::memory_order_relaxed);
  const Voice* newest = nullptr;
  for (const Voice& v : voices_) {
    if (!v.active || v.pad < 0) continue;
    active[static_cast<size_t>(v.pad)] = 1;
    if (v.pad == watched && !v.releasing && (!newest || v.age > newest->age)) newest = &v;
  }
  for (size_t p = 0; p < active.size(); ++p) playing_[p].store(active[p], std::memory_order_relaxed);
  if (newest) {
    const double frame = newest->reverse ? static_cast<double>(newest->start) + newest->span - newest->phase
                                         : static_cast<double>(newest->start) + newest->phase;
    lastPadPos_.store(static_cast<int32_t>(frame), std::memory_order_relaxed);
  } else {
    lastPadPos_.store(-1, std::memory_order_relaxed);
  }

  const Voice& pv = preview_[static_cast<size_t>(previewSlot_)];
  const double previewFrame = static_cast<double>(pv.start) + pv.phase;
  previewPos_.store(pv.active && !pv.releasing ? static_cast<int32_t>(previewFrame) : -1, std::memory_order_relaxed);

  uint8_t state = 0;
  if (running_) state |= kStateRunning;
  if (running_ && tick_ < 0.0) state |= kStateCountIn;
  transportState_.store(state, std::memory_order_relaxed);
  transportTick_.store(running_ ? static_cast<int32_t>(std::floor(tick_)) : 0, std::memory_order_relaxed);
  songStepOut_.store(songActive_ ? songStep_ : -1, std::memory_order_relaxed);
  songPassOut_.store(songActive_ ? songPass_ : 0, std::memory_order_relaxed);
}

}
