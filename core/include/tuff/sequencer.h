#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "tuff/engine.h"

namespace tuff {

enum class Quantize : uint8_t { Off, Eighth, Sixteenth, SixteenthTriplet, ThirtySecond };

int quantizeTicks(Quantize q);
const char* quantizeName(Quantize q);

struct Step {
  uint32_t tick = 0;
  uint8_t pad = 0;
  uint16_t length = 24;
  uint16_t pass = 0;
};

struct Sequence {
  int bars = 2;
  std::vector<Step> events;
  uint32_t length() const { return static_cast<uint32_t>(bars) * kTicksPerBar; }
};

struct SongStep {
  uint8_t sequence = 0;
  uint8_t repeats = 1;
};

struct Song {
  std::vector<SongStep> steps;
  bool loop = false;
};

enum class PlayTarget : uint8_t { Sequence, Song };

class Sequencer {
public:
  static constexpr int kSequences = 16;
  static constexpr int kMinBars = 1;
  static constexpr int kMaxBars = 8;
  static constexpr uint16_t kStepLength = 24;
  static constexpr int kMaxSongSteps = 64;
  static constexpr int kMaxRepeats = 16;

  explicit Sequencer(Engine& engine);

  void update();
  void publish();
  void publishSong();
  bool consumeChanged();

  const Song& song() const { return song_; }
  void insertStep(int at, SongStep step);
  void removeStep(int at);
  void setStep(int at, SongStep step);
  void setSongLoop(bool on);
  void setSong(const Song& song);
  uint32_t songTicks() const;
  uint32_t songTicksBefore(int step) const;
  PlayTarget target() const { return target_; }
  void setTarget(PlayTarget target) { target_ = target; }
  int songStart() const { return songStart_; }
  void setSongStart(int step);
  int songStep() const { return engine_.songStep(); }
  int songPass() const { return engine_.songPass(); }
  bool songPlaying() const { return engine_.songStep() >= 0; }
  double songPosition() const;
  int songSequence() const;
  void playSongFrom(int step);

  int current() const { return current_; }
  void select(int index);
  Sequence& sequence(int index) { return seqs_[static_cast<size_t>(index)]; }
  const Sequence& sequence(int index) const { return seqs_[static_cast<size_t>(index)]; }
  const Sequence& active() const { return seqs_[static_cast<size_t>(current_)]; }

  float bpm() const { return bpm_; }
  void setBpm(float bpm);
  int swing() const { return swing_; }
  void setSwing(int swing);
  Quantize quantize() const { return quantize_; }
  void setQuantize(Quantize q);
  bool metronome() const { return metronome_; }
  void setMetronome(bool on);
  bool countIn() const { return countIn_; }
  void setCountIn(bool on);
  void setBars(int bars);

  bool playing() const { return engine_.transportRunning(); }
  bool countingIn() const { return engine_.countingIn(); }
  double position() const { return engine_.transportTick(); }
  void play();
  void stop();
  void togglePlay();
  bool recording() const { return recording_; }
  void setRecording(bool on);
  void toggleRecording();

  int undo();
  int clearPad(int pad);
  void clearSequence();
  bool hasStep(int pad, uint32_t tick) const;
  void toggleStep(int pad, uint32_t tick);
  void tap(double ms);

private:
  struct Open {
    bool active = false;
    uint32_t raw = 0;
    uint32_t tick = 0;
  };

  void startPass();
  void merge(const RecEvent& e);
  uint32_t swung(uint32_t tick) const;
  PatternData* build(const Sequence& s) const;
  Sequence& activeMutable() { return seqs_[static_cast<size_t>(current_)]; }
  void sortActive();

  Engine& engine_;
  std::array<Sequence, kSequences> seqs_{};
  int current_ = 0;
  float bpm_ = 92.0f;
  int swing_ = 50;
  Quantize quantize_ = Quantize::Sixteenth;
  bool metronome_ = true;
  bool countIn_ = true;
  bool recording_ = false;
  uint16_t pass_ = 0;
  uint16_t lastPass_ = 0;
  std::array<Open, Engine::kPads> open_{};
  std::vector<double> taps_;
  bool changed_ = false;
  Song song_;
  bool songPublished_ = false;
  PlayTarget target_ = PlayTarget::Sequence;
  int songStart_ = 0;
};

}
