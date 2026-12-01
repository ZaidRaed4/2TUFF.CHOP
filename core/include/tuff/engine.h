#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "tuff/sample.h"
#include "tuff/spsc_queue.h"

namespace tuff {

enum class PlayMode : uint8_t { OneShot, NoteOn };

struct PadSettings {
  std::string name;
  int sample = -1;
  size_t start = 0;
  size_t end = 0;
  float volumeDb = 0.0f;
  float pan = 0.0f;
  float tune = 0.0f;
  float attackMs = 0.0f;
  float decayMs = 0.0f;
  float releaseMs = 30.0f;
  PlayMode mode = PlayMode::OneShot;
  int chokeGroup = 0;
};

class Engine {
public:
  static constexpr int kBanks = 4;
  static constexpr int kPadsPerBank = 16;
  static constexpr int kPads = kBanks * kPadsPerBank;
  static constexpr int kVoices = 32;
  static constexpr int kMaxBlock = 1024;

  Engine();

  int addSample(Sample sample);
  const Sample* sample(int index) const;
  int sampleCount() const { return static_cast<int>(samples_.size()); }

  PadSettings& pad(int index) { return pads_[static_cast<size_t>(index)]; }
  const PadSettings& pad(int index) const { return pads_[static_cast<size_t>(index)]; }
  bool padLoaded(int index) const;

  void trigger(int pad, float velocity);
  void release(int pad);
  bool padPlaying(int pad) const;

  void render(int16_t* out, int frames);

private:
  struct Command {
    enum Type : uint8_t { Trigger, Release };
    Type type = Trigger;
    uint8_t pad = 0;
    float velocity = 0.0f;
  };

  struct Voice {
    bool active = false;
    bool releasing = false;
    bool inAttack = false;
    int pad = -1;
    const Sample* sample = nullptr;
    double pos = 0.0;
    double step = 1.0;
    size_t end = 0;
    float gainL = 0.0f;
    float gainR = 0.0f;
    float env = 0.0f;
    float attackInc = 1.0f;
    float decayMul = 1.0f;
    float releaseDec = 0.0f;
    uint32_t age = 0;
  };

  void handle(const Command& command);
  void startVoice(int pad, float velocity);
  void releasePad(int pad, bool fast);
  void beginRelease(Voice& voice, float ms);
  void renderVoice(Voice& voice, float* mix, int frames);

  std::vector<Sample> samples_;
  std::array<PadSettings, kPads> pads_;
  std::array<Voice, kVoices> voices_;
  std::array<std::atomic<uint8_t>, kPads> playing_;
  SpscQueue<Command, 256> commands_;
  std::vector<float> mix_;
  uint32_t ageCounter_ = 0;
};

std::string padLabel(int pad);

}
