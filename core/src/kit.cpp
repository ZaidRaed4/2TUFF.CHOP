#include "tuff/library.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace tuff {

namespace {

constexpr float kTwoPi = 6.28318530718f;
constexpr float kRate = static_cast<float>(kOutputRate);

struct Noise {
  uint32_t state = 0x9E3779B9u;
  float operator()() {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<float>(state) * (2.0f / 4294967295.0f) - 1.0f;
  }
};

struct OnePole {
  float a = 0.0f;
  float z = 0.0f;
  explicit OnePole(float cutoffHz) : a(1.0f - std::exp(-kTwoPi * cutoffHz / kRate)) {}
  float lp(float x) {
    z += a * (x - z);
    return z;
  }
  float hp(float x) { return x - lp(x); }
};

float midiHz(int note) { return 440.0f * std::pow(2.0f, static_cast<float>(note - 69) / 12.0f); }
float wrap(float ph) { return ph - std::floor(ph); }
float square(float ph) { return wrap(ph) < 0.5f ? 1.0f : -1.0f; }
float saw(float ph) { return 2.0f * wrap(ph) - 1.0f; }

template <typename F>
Sample render(const char* name, float seconds, F fn) {
  Sample s;
  s.name = name;
  s.sampleRate = kOutputRate;
  s.channels = 1;
  const int n = static_cast<int>(seconds * kRate);
  std::vector<float> buf(static_cast<size_t>(n));
  float peak = 0.0f;
  for (int i = 0; i < n; ++i) {
    buf[static_cast<size_t>(i)] = fn(static_cast<float>(i) / kRate);
    peak = std::max(peak, std::fabs(buf[static_cast<size_t>(i)]));
  }
  const float gain = peak > 0.0f ? 0.89f / peak : 0.0f;
  const int fade = std::min(n, static_cast<int>(0.005f * kRate));
  s.data.resize(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    float x = buf[static_cast<size_t>(i)] * gain;
    if (i >= n - fade) x *= static_cast<float>(n - i) / static_cast<float>(fade);
    s.data[static_cast<size_t>(i)] = static_cast<int16_t>(std::lrintf(x * 32767.0f));
  }
  s.source = std::string("kit:") + name;
  return s;
}

Sample kick(const char* name, float f0, float f1, float pitchTau, float decay, float length) {
  float phase = 0.0f;
  Noise noise;
  return render(name, length, [=](float t) mutable {
    const float f = f1 + (f0 - f1) * std::exp(-t / pitchTau);
    phase += kTwoPi * f / kRate;
    const float body = std::sin(phase) * std::exp(-t / decay);
    const float click = noise() * std::exp(-t / 0.002f) * 0.25f;
    return std::tanh(1.6f * (body + click));
  });
}

Sample snare() {
  Noise noise;
  OnePole hp(1800.0f);
  float p1 = 0.0f;
  float p2 = 0.0f;
  return render("KIT_SNARE", 0.45f, [=](float t) mutable {
    p1 += kTwoPi * 185.0f / kRate;
    p2 += kTwoPi * 330.0f / kRate;
    const float tone = std::sin(p1) * std::exp(-t / 0.06f) * 0.6f + std::sin(p2) * std::exp(-t / 0.04f) * 0.3f;
    const float hiss = hp.hp(noise()) * std::exp(-t / 0.16f);
    return tone + hiss * 0.9f;
  });
}

Sample clap() {
  Noise noise;
  OnePole hp(900.0f);
  OnePole lp(5000.0f);
  return render("KIT_CLAP", 0.5f, [=](float t) mutable {
    const float x = lp.lp(hp.hp(noise()));
    float env = 0.0f;
    const float starts[3] = {0.0f, 0.011f, 0.022f};
    for (float s0 : starts) {
      if (t >= s0) env = std::max(env, std::exp(-(t - s0) / 0.004f));
    }
    if (t >= 0.022f) env = std::max(env, 0.7f * std::exp(-(t - 0.022f) / 0.13f));
    return x * env;
  });
}

Sample hat(const char* name, float decay, float length) {
  Noise noise;
  OnePole hp1(7000.0f);
  OnePole hp2(7000.0f);
  float ph[6] = {0.0f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f};
  const float freqs[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};
  return render(name, length, [=](float t) mutable {
    float metal = 0.0f;
    for (int k = 0; k < 6; ++k) {
      ph[k] += freqs[k] * 1.7f / kRate;
      metal += square(ph[k]);
    }
    const float x = hp2.hp(hp1.hp(metal * 0.15f + noise() * 0.5f));
    return x * std::exp(-t / decay);
  });
}

Sample rim() {
  Noise noise;
  float p1 = 0.0f;
  float p2 = 0.0f;
  return render("KIT_RIM", 0.15f, [=](float t) mutable {
    p1 += kTwoPi * 1700.0f / kRate;
    p2 += kTwoPi * 480.0f / kRate;
    return std::sin(p1) * std::exp(-t / 0.012f) + std::sin(p2) * std::exp(-t / 0.02f) * 0.6f +
           noise() * std::exp(-t / 0.004f) * 0.4f;
  });
}

Sample shaker() {
  Noise noise;
  OnePole hp(4000.0f);
  OnePole lp(9000.0f);
  return render("KIT_SHAKER", 0.2f, [=](float t) mutable {
    const float x = lp.lp(hp.hp(noise()));
    const float env = t < 0.01f ? t / 0.01f : std::exp(-(t - 0.01f) / 0.05f);
    return x * env;
  });
}

Sample tom() {
  float phase = 0.0f;
  return render("KIT_TOM", 0.7f, [=](float t) mutable {
    const float f = 95.0f + 60.0f * std::exp(-t / 0.05f);
    phase += kTwoPi * f / kRate;
    return std::sin(phase) * std::exp(-t / 0.3f);
  });
}

Sample cowbell() {
  float p1 = 0.0f;
  float p2 = 0.0f;
  OnePole hp(600.0f);
  OnePole lp(3500.0f);
  return render("KIT_COWBELL", 0.5f, [=](float t) mutable {
    p1 += 562.0f / kRate;
    p2 += 845.0f / kRate;
    const float x = lp.lp(hp.hp(square(p1) + square(p2)));
    const float env = 0.6f * std::exp(-t / 0.02f) + 0.4f * std::exp(-t / 0.15f);
    return x * env;
  });
}

Sample bass() {
  float phase = 0.0f;
  return render("KIT_BASS", 1.4f, [=](float t) mutable {
    phase += kTwoPi * 55.0f / kRate;
    const float x = std::sin(phase) + 0.25f * std::sin(2.0f * phase);
    const float env = std::min(1.0f, t / 0.005f) * std::exp(-t / 0.7f);
    return std::tanh(2.2f * x) * env;
  });
}

Sample stab() {
  const int notes[4] = {60, 63, 67, 70};
  float ph[4] = {0.0f, 0.25f, 0.5f, 0.75f};
  float z = 0.0f;
  return render("KIT_STAB", 0.8f, [=](float t) mutable {
    float x = 0.0f;
    for (int k = 0; k < 4; ++k) {
      ph[k] += midiHz(notes[k]) / kRate;
      x += saw(ph[k]);
    }
    const float cutoff = 300.0f + 4000.0f * std::exp(-t / 0.12f);
    const float a = 1.0f - std::exp(-kTwoPi * cutoff / kRate);
    z += a * (x * 0.25f - z);
    return z * std::min(1.0f, t / 0.003f) * std::exp(-t / 0.25f);
  });
}

Sample keys(const char* name, std::vector<int> notes) {
  return render(name, 2.2f, [notes](float t) {
    float x = 0.0f;
    for (int m : notes) {
      const float w = kTwoPi * midiHz(m) * t;
      x += std::sin(w) + 0.3f * std::sin(2.0f * w) * std::exp(-t / 0.3f) +
           0.08f * std::sin(14.0f * w) * std::exp(-t / 0.015f);
    }
    return x * std::min(1.0f, t / 0.004f) * std::exp(-t / 1.1f);
  });
}

}

static Sample makeBreak(const Engine& engine, int kick, int snare, int hatClosed, int hatOpen, int rim) {
  constexpr int kBpm = 92;
  constexpr int kSteps = 32;
  const size_t stepFrames = static_cast<size_t>(kOutputRate) * 60 / kBpm / 4;
  const size_t length = stepFrames * kSteps;

  struct Hit {
    int step;
    int sample;
    float gain;
  };
  std::vector<Hit> hits = {
      {0, kick, 1.0f},     {4, snare, 0.9f},    {9, snare, 0.3f},  {10, kick, 0.9f},  {12, snare, 0.9f},
      {7, rim, 0.4f},      {16, kick, 1.0f},    {20, snare, 0.9f}, {23, kick, 0.8f},  {26, kick, 0.9f},
      {28, snare, 0.9f},   {31, snare, 0.35f},  {30, hatOpen, 0.5f},
  };
  for (int step = 0; step < kSteps; step += 2) {
    if (step != 30) hits.push_back({step, hatClosed, 0.45f});
  }

  std::vector<float> mix(length, 0.0f);
  for (const Hit& h : hits) {
    const Sample* s = engine.sample(h.sample);
    if (!s) continue;
    const size_t offset = stepFrames * static_cast<size_t>(h.step);
    for (size_t i = 0; i < s->frames() && offset + i < length; ++i) {
      mix[offset + i] += static_cast<float>(s->data[i]) / 32768.0f * h.gain;
    }
  }

  float peak = 0.0f;
  for (float v : mix) peak = std::max(peak, std::fabs(v));
  const float gain = peak > 0.0f ? 0.89f / peak : 0.0f;
  Sample out;
  out.name = "KIT_BREAK_92";
  out.source = "kit:KIT_BREAK_92";
  out.sampleRate = kOutputRate;
  out.channels = 1;
  out.data.resize(length);
  for (size_t i = 0; i < length; ++i) out.data[i] = static_cast<int16_t>(std::lrintf(mix[i] * gain * 32767.0f));
  return out;
}

std::map<std::string, int> registerKit(Engine& engine) {
  std::map<std::string, int> out;
  auto add = [&engine, &out](Sample s) {
    const std::string source = s.source;
    out[source] = engine.addSample(std::move(s));
  };
  add(kick("KIT_KICK", 150.0f, 45.0f, 0.04f, 0.35f, 0.6f));
  add(kick("KIT_KICK_2", 180.0f, 55.0f, 0.025f, 0.18f, 0.4f));
  add(snare());
  add(clap());
  add(hat("KIT_HAT_CLOSED", 0.035f, 0.15f));
  add(hat("KIT_HAT_OPEN", 0.28f, 0.7f));
  add(rim());
  add(shaker());
  add(tom());
  add(cowbell());
  add(bass());
  add(stab());
  add(keys("KIT_KEYS_CM9", {48, 51, 55, 58, 62}));
  add(keys("KIT_KEYS_ABMAJ7", {44, 48, 51, 55}));
  add(keys("KIT_KEYS_FM9", {41, 44, 48, 51, 55}));
  add(keys("KIT_KEYS_G7", {43, 47, 50, 53, 58}));
  add(makeBreak(engine, out["kit:KIT_KICK"], out["kit:KIT_SNARE"], out["kit:KIT_HAT_CLOSED"], out["kit:KIT_HAT_OPEN"],
                out["kit:KIT_RIM"]));
  return out;
}

void buildKit(Engine& engine) {
  const std::map<std::string, int> kit = registerKit(engine);
  auto assign = [&engine, &kit](int pad, const char* source, const char* name, int choke = 0,
                                PlayMode mode = PlayMode::OneShot, float releaseMs = 30.0f) {
    const auto it = kit.find(std::string("kit:") + source);
    if (it == kit.end()) return;
    PadSettings& p = engine.pad(pad);
    p = PadSettings{};
    p.name = name;
    p.sample = it->second;
    p.chokeGroup = choke;
    p.mode = mode;
    p.releaseMs = releaseMs;
    engine.commitPad(pad);
  };

  assign(0, "KIT_KICK", "KICK");
  assign(1, "KIT_KICK_2", "KICK.2");
  assign(2, "KIT_SNARE", "SNARE");
  assign(3, "KIT_CLAP", "CLAP");
  assign(4, "KIT_HAT_CLOSED", "HAT.C", 1);
  assign(5, "KIT_HAT_OPEN", "HAT.O", 1);
  assign(6, "KIT_RIM", "RIM");
  assign(7, "KIT_SHAKER", "SHKR");
  assign(8, "KIT_TOM", "TOM");
  assign(9, "KIT_COWBELL", "COWB");
  assign(10, "KIT_BASS", "BASS");
  assign(11, "KIT_STAB", "STAB");
  assign(12, "KIT_KEYS_CM9", "KEYS.1", 0, PlayMode::NoteOn, 120.0f);
  assign(13, "KIT_KEYS_ABMAJ7", "KEYS.2", 0, PlayMode::NoteOn, 120.0f);
  assign(14, "KIT_KEYS_FM9", "KEYS.3", 0, PlayMode::NoteOn, 120.0f);
  assign(15, "KIT_KEYS_G7", "KEYS.4", 0, PlayMode::NoteOn, 120.0f);
  assign(Engine::kPadsPerBank, "KIT_BREAK_92", "BREAK");
}

}
