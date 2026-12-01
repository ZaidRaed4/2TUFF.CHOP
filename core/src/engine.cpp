#include "tuff/engine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace tuff {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kFastReleaseMs = 3.0f;
constexpr float kHeadroom = 0.7f;
constexpr float kSampleScale = 1.0f / 32768.0f;

float softClip(float x) {
  const float a = std::fabs(x);
  if (a <= 0.8f) return x;
  const float y = 0.8f + 0.2f * std::tanh((a - 0.8f) / 0.2f);
  return x < 0.0f ? -y : y;
}

}

std::string padLabel(int pad) {
  char buf[8];
  std::snprintf(buf, sizeof(buf), "%c%02d", 'A' + pad / Engine::kPadsPerBank, pad % Engine::kPadsPerBank + 1);
  return buf;
}

Engine::Engine() : mix_(static_cast<size_t>(kMaxBlock) * 2, 0.0f) {
  for (auto& p : playing_) p.store(0, std::memory_order_relaxed);
  samples_.reserve(static_cast<size_t>(kPads) * 2);
}

int Engine::addSample(Sample sample) {
  samples_.push_back(std::move(sample));
  return static_cast<int>(samples_.size()) - 1;
}

const Sample* Engine::sample(int index) const {
  if (index < 0 || index >= static_cast<int>(samples_.size())) return nullptr;
  return &samples_[static_cast<size_t>(index)];
}

bool Engine::padLoaded(int index) const {
  if (index < 0 || index >= kPads) return false;
  const Sample* s = sample(pads_[static_cast<size_t>(index)].sample);
  return s && s->frames() >= 2;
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

void Engine::handle(const Command& command) {
  if (command.type == Command::Trigger) {
    startVoice(command.pad, command.velocity);
  } else if (pads_[command.pad].mode == PlayMode::NoteOn) {
    releasePad(command.pad, false);
  }
}

void Engine::beginRelease(Voice& voice, float ms) {
  const float frames = std::max(1.0f, ms * 0.001f * static_cast<float>(kOutputRate));
  voice.releasing = true;
  voice.inAttack = false;
  voice.releaseDec = std::max(voice.env, 1.0e-4f) / frames;
}

void Engine::releasePad(int pad, bool fast) {
  const float ms = fast ? kFastReleaseMs : pads_[static_cast<size_t>(pad)].releaseMs;
  for (Voice& v : voices_) {
    if (v.active && !v.releasing && v.pad == pad) beginRelease(v, ms);
  }
}

void Engine::startVoice(int pad, float velocity) {
  const PadSettings& p = pads_[static_cast<size_t>(pad)];
  const Sample* s = sample(p.sample);
  if (!s || s->frames() < 2) return;

  const size_t end = (p.end == 0 || p.end > s->frames()) ? s->frames() : p.end;
  if (p.start + 1 >= end) return;

  releasePad(pad, true);
  if (p.chokeGroup > 0) {
    for (Voice& v : voices_) {
      if (v.active && !v.releasing && v.pad != pad &&
          pads_[static_cast<size_t>(v.pad)].chokeGroup == p.chokeGroup) {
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

  Voice& v = *slot;
  v.active = true;
  v.releasing = false;
  v.pad = pad;
  v.sample = s;
  v.pos = static_cast<double>(p.start);
  v.end = end;
  v.step = static_cast<double>(s->sampleRate) / kOutputRate * std::pow(2.0, static_cast<double>(p.tune) / 12.0);

  const float gain = std::pow(10.0f, p.volumeDb / 20.0f) * std::clamp(velocity, 0.0f, 1.0f) * kHeadroom;
  const float angle = (std::clamp(p.pan, -1.0f, 1.0f) + 1.0f) * kPi * 0.25f;
  v.gainL = gain * std::cos(angle) * 1.41421356f;
  v.gainR = gain * std::sin(angle) * 1.41421356f;

  v.inAttack = p.attackMs > 0.0f;
  v.attackInc = v.inAttack ? 1.0f / (p.attackMs * 0.001f * static_cast<float>(kOutputRate)) : 1.0f;
  v.env = v.inAttack ? 0.0f : 1.0f;
  v.decayMul = p.decayMs > 0.0f ? std::exp(-1.0f / (p.decayMs * 0.001f * static_cast<float>(kOutputRate))) : 1.0f;
  v.releaseDec = 0.0f;
  v.age = ++ageCounter_;
}

void Engine::renderVoice(Voice& v, float* mix, int frames) {
  const int16_t* d = v.sample->data.data();
  const int channels = v.sample->channels;
  const double last = static_cast<double>(v.end - 1);

  for (int i = 0; i < frames; ++i) {
    if (v.pos >= last) {
      v.active = false;
      return;
    }
    const size_t idx = static_cast<size_t>(v.pos);
    const float frac = static_cast<float>(v.pos - static_cast<double>(idx));
    float l;
    float r;
    if (channels == 1) {
      const float a = d[idx] * kSampleScale;
      const float b = d[idx + 1] * kSampleScale;
      l = r = a + (b - a) * frac;
    } else {
      const int16_t* p0 = d + idx * 2;
      const float al = p0[0] * kSampleScale;
      const float ar = p0[1] * kSampleScale;
      const float bl = p0[2] * kSampleScale;
      const float br = p0[3] * kSampleScale;
      l = al + (bl - al) * frac;
      r = ar + (br - ar) * frac;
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

    mix[i * 2] += l * v.gainL * v.env;
    mix[i * 2 + 1] += r * v.gainR * v.env;
    v.pos += v.step;
  }
}

void Engine::render(int16_t* out, int frames) {
  Command c;
  while (commands_.pop(c)) handle(c);

  int done = 0;
  while (done < frames) {
    const int n = std::min(frames - done, kMaxBlock);
    std::fill(mix_.begin(), mix_.begin() + n * 2, 0.0f);
    for (Voice& v : voices_) {
      if (v.active) renderVoice(v, mix_.data(), n);
    }
    int16_t* o = out + done * 2;
    for (int i = 0; i < n * 2; ++i) {
      o[i] = static_cast<int16_t>(std::lrintf(softClip(mix_[static_cast<size_t>(i)]) * 32767.0f));
    }
    done += n;
  }

  std::array<uint8_t, kPads> active{};
  for (const Voice& v : voices_) {
    if (v.active && v.pad >= 0) active[static_cast<size_t>(v.pad)] = 1;
  }
  for (size_t p = 0; p < active.size(); ++p) playing_[p].store(active[p], std::memory_order_relaxed);
}

}
