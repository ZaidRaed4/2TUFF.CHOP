#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "tuff/sample.h"
#include "tuff/spsc_queue.h"

namespace tuff {

enum class PlayMode : uint8_t { OneShot, NoteOn, Loop };
enum class FilterType : uint8_t { Off, LowPass, HighPass };

constexpr int kPpq = 96;
constexpr int kTicksPerBar = kPpq * 4;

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
  float fadeMs = 0.0f;
  PlayMode mode = PlayMode::OneShot;
  bool reverse = false;
  FilterType filter = FilterType::Off;
  float cutoffHz = 20000.0f;
  float resonance = 0.0f;
  int chokeGroup = 0;
  bool mute = false;
  bool solo = false;
};

struct SeqEvent {
  uint32_t tick = 0;
  uint8_t pad = 0;
  uint16_t length = 0;
};

struct PatternData {
  uint32_t length = kTicksPerBar * 2;
  std::vector<SeqEvent> events;
};

struct SongData {
  struct Step {
    int pattern = 0;
    int repeats = 1;
  };
  std::vector<std::unique_ptr<PatternData>> patterns;
  std::vector<Step> steps;
  bool loop = false;
};

struct RecEvent {
  enum Type : uint8_t { Hit, Release };
  Type type = Hit;
  uint8_t pad = 0;
  uint32_t tick = 0;
};

class Engine {
public:
  static constexpr int kBanks = 4;
  static constexpr int kPadsPerBank = 16;
  static constexpr int kPads = kBanks * kPadsPerBank;
  static constexpr int kVoices = 32;
  static constexpr int kMaxBlock = 1024;
  static constexpr float kMeterUnity = 16384.0f;

  Engine();
  ~Engine();
  Engine(const Engine&) = delete;
  Engine& operator=(const Engine&) = delete;

  int addSample(Sample sample);
  const Sample* sample(int index) const;
  int sampleCount() const { return static_cast<int>(samples_.size()); }
  void rememberSource(const std::string& source) { knownSources_.insert(source); }
  std::set<std::string> knownSources() const;

  PadSettings& pad(int index) { return pads_[static_cast<size_t>(index)]; }
  const PadSettings& pad(int index) const { return pads_[static_cast<size_t>(index)]; }
  bool padLoaded(int index) const;
  size_t padEnd(int index) const;
  bool commitPad(int pad);

  void trigger(int pad, float velocity);
  void release(int pad);
  bool padPlaying(int pad) const;

  void preview(const Sample* sample, size_t start, size_t end);
  void stopPreview();
  void silence();
  int previewPosition() const;
  int padPosition(int pad) const;

  void setPattern(PatternData* pattern);
  void setSong(SongData* song);
  void collectGarbage();
  void play(bool countIn);
  void playSong(int fromStep, bool once = false);
  void stop();
  void setStem(int pad);
  void startCapture(int16_t* buffer, size_t frames);
  void stopCapture();
  size_t captureFrames() const { return captureLen_.load(std::memory_order_acquire); }
  bool capturing() const { return captureOn_.load(std::memory_order_acquire); }
  void setTempo(float bpm);
  void setRecording(bool on);
  void setMetronome(bool on);
  void setRepeatGrid(int ticks);
  void noteRepeat(int pad, bool on);
  bool popRecorded(RecEvent& out);
  bool transportRunning() const;
  bool countingIn() const;
  double transportTick() const;
  int songStep() const;
  int songPass() const;

  static constexpr float kMasterMinDb = -60.0f;
  static constexpr float kMasterMaxDb = 6.0f;
  void setMaster(float db);
  float masterDb() const { return masterDb_; }
  float padMeter(int pad);
  void masterMeter(float& left, float& right, bool& clipped);

  void render(int16_t* out, int frames);
  void renderLive(int16_t* out, int frames);
  void requestOffline();
  bool offlineReady() const;
  void endOffline();

private:
  struct PadPlay {
    const Sample* sample = nullptr;
    size_t start = 0;
    size_t end = 0;
    float volumeDb = 0.0f;
    float pan = 0.0f;
    float tune = 0.0f;
    float attackMs = 0.0f;
    float decayMs = 0.0f;
    float releaseMs = 30.0f;
    float fadeMs = 0.0f;
    PlayMode mode = PlayMode::OneShot;
    bool reverse = false;
    FilterType filter = FilterType::Off;
    float cutoffHz = 20000.0f;
    float resonance = 0.0f;
    int chokeGroup = 0;
    bool mute = false;
    bool solo = false;
    float lin = 1.0f;
    float cosA = 0.70710678f;
    float sinA = 0.70710678f;
  };

  struct Command {
    enum Type : uint8_t {
      Trigger,
      Release,
      SetPad,
      Preview,
      StopPreview,
      SetPattern,
      Play,
      Stop,
      Tempo,
      Recording,
      Metronome,
      RepeatGrid,
      Repeat,
      Silence,
      SetSong,
      PlaySong,
      Master,
      Capture,
      StopCapture,
      Stem
    };
    Type type = Trigger;
    uint8_t pad = 0;
    uint8_t flag = 0;
    float velocity = 0.0f;
    float value = 0.0f;
    PatternData* pattern = nullptr;
    SongData* song = nullptr;
    int16_t* buffer = nullptr;
    size_t count = 0;
    PadPlay play;
  };

  struct Voice {
    bool active = false;
    bool releasing = false;
    bool inAttack = false;
    bool loop = false;
    bool reverse = false;
    bool fromSeq = false;
    int pad = -1;
    int ramp = 0;
    const Sample* sample = nullptr;
    size_t start = 0;
    size_t end = 0;
    double phase = 0.0;
    double span = 0.0;
    double xfade = 0.0;
    double step = 1.0;
    float gainL = 0.0f;
    float gainR = 0.0f;
    float vel = 1.0f;
    float targetL = 0.0f;
    float targetR = 0.0f;
    float dL = 0.0f;
    float dR = 0.0f;
    float env = 0.0f;
    float attackInc = 1.0f;
    float decayMul = 1.0f;
    float releaseDec = 0.0f;
    float fadeFrames = 0.0f;
    FilterType filter = FilterType::Off;
    float fk = 2.0f;
    float fa1 = 0.0f;
    float fa2 = 0.0f;
    float fa3 = 0.0f;
    float ic1[2] = {0.0f, 0.0f};
    float ic2[2] = {0.0f, 0.0f};
    uint32_t played = 0;
    uint32_t age = 0;
  };

  struct PendingRelease {
    int pad = -1;
    double abs = 0.0;
  };

  static void prepareGains(PadPlay& play);

  void read(const Voice& voice, double phase, float& l, float& r) const;
  void handle(const Command& command);
  void startPad(int pad, float velocity, bool fromSeq);
  void startVoice(Voice& voice, const PadPlay& play, int pad, float velocity);
  void releasePad(int pad, bool fast);
  void beginRelease(Voice& voice, float ms);
  void retarget(Voice& voice);
  void renderVoice(Voice& voice, float* mix, int frames, float& peak);
  bool seqAudible(int pad) const;
  void applyMix();

  double patternLength() const;
  double absoluteTick() const;
  double clockTick() const;
  bool anyRepeat() const;
  void adopt(PatternData* pattern);
  bool nextSongPass();
  void startTransport(bool countIn);
  void stopTransport();
  void fireDue();
  double nextDue() const;
  void advance(double ticks);
  void fireEvent(const SeqEvent& e);
  void liveHit(int pad, double tick);
  void click(bool accent);

  std::vector<std::unique_ptr<Sample>> samples_;
  std::set<std::string> knownSources_;
  std::array<PadSettings, kPads> pads_;
  std::array<PadPlay, kPads> play_;
  std::array<Voice, kVoices> voices_;
  std::array<Voice, 2> preview_;
  int previewSlot_ = 0;
  Voice clickVoice_;
  Sample clickHi_;
  Sample clickLo_;
  std::array<std::atomic<uint8_t>, kPads> playing_;
  std::atomic<int32_t> previewPos_{-1};
  std::atomic<int32_t> lastPad_{-1};
  std::atomic<int32_t> lastPadPos_{-1};
  SpscQueue<Command, 512> commands_;
  SpscQueue<RecEvent, 256> recorded_;
  SpscQueue<PatternData*, 64> garbage_;
  SpscQueue<SongData*, 32> songGarbage_;
  std::vector<float> mix_;
  std::vector<float> clickMix_;
  uint32_t ageCounter_ = 0;
  int16_t* capture_ = nullptr;
  size_t captureCap_ = 0;
  size_t captureAt_ = 0;
  std::atomic<size_t> captureLen_{0};
  std::atomic<bool> captureOn_{false};

  bool anySolo_ = false;
  int stem_ = -1;
  float masterDb_ = 0.0f;
  float master_ = 1.0f;
  float masterTarget_ = 1.0f;
  float masterStep_ = 0.0f;
  int masterRamp_ = 0;
  std::array<float, kPads> peaks_{};
  std::array<std::atomic<uint16_t>, kPads> meters_;
  std::atomic<uint16_t> meterL_{0};
  std::atomic<uint16_t> meterR_{0};
  std::atomic<uint8_t> clipped_{0};
  std::atomic<uint32_t> offlineGen_{0};
  std::atomic<uint32_t> offlineAck_{0};

  PatternData* pattern_ = nullptr;
  PatternData* active_ = nullptr;
  SongData* song_ = nullptr;
  bool songActive_ = false;
  bool songOnce_ = false;
  int songStep_ = 0;
  int songPass_ = 0;
  std::atomic<int32_t> songStepOut_{-1};
  std::atomic<int32_t> songPassOut_{0};
  size_t nextEvent_ = 0;
  bool running_ = false;
  bool recording_ = false;
  bool metronome_ = false;
  float bpm_ = 120.0f;
  double tick_ = 0.0;
  double freeTick_ = 0.0;
  double nextClick_ = 0.0;
  double nextRepeat_ = 0.0;
  double base_ = 0.0;
  int repeatGrid_ = 24;
  std::array<uint8_t, kPads> repeat_{};
  std::array<double, kPads> lastLive_{};
  std::array<PendingRelease, 32> releases_{};
  std::atomic<uint8_t> transportState_{0};
  std::atomic<int32_t> transportTick_{0};
};

std::string padLabel(int pad);

}
