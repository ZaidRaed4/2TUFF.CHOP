#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "tuff/engine.h"
#include "tuff/sample.h"
#include "tuff/sequencer.h"

namespace tuff {

enum class BounceSource : uint8_t { Sequence, Song, Live };
enum class BounceDest : uint8_t { Pad, File };

struct BounceSettings {
  BounceDest dest = BounceDest::Pad;
  BounceSource source = BounceSource::Sequence;
  int passes = 1;
  bool seamless = true;
  bool normalize = true;
  bool stems = false;
};

class Bounce {
public:
  enum class State : uint8_t { Idle, Waiting, Rendering, Capturing, Stopping, Done, Failed };

  static constexpr double kMaxSeconds = 60.0;
  static constexpr double kTailSeconds = 2.0;
  static constexpr int kPeakBuckets = 120;

  Bounce(Engine& engine, Sequencer& sequencer, std::string exportDir = "");
  ~Bounce();
  Bounce(const Bounce&) = delete;
  Bounce& operator=(const Bounce&) = delete;

  double plannedSeconds(const BounceSettings& settings) const;
  std::vector<int> stemPads(const BounceSettings& settings) const;
  std::string exportBase(const BounceSettings& settings) const;
  bool start(const BounceSettings& settings);
  void step(int maxFrames);
  void stopLive();
  void cancel();

  State state() const { return state_; }
  bool live() const { return state_ == State::Capturing || state_ == State::Stopping; }
  bool rendering() const { return state_ == State::Waiting || state_ == State::Rendering; }
  float progress() const;
  double elapsedSeconds() const;
  double totalSeconds() const;
  const BounceSettings& settings() const { return settings_; }
  const std::vector<float>& peaks() const { return peaks_; }
  float peakDb() const { return peakDb_; }
  const std::string& error() const { return error_; }
  const std::vector<std::string>& files() const { return files_; }
  const std::string& base() const { return base_; }
  bool measuring() const { return measuring_; }
  int job() const { return job_; }
  int jobCount() const { return static_cast<int>(jobs_.size()); }
  int jobPad() const;
  Sample takeResult();
  void reset();

private:
  double ticksPerFrame() const;
  size_t frameAt(double ticks) const;
  void fail(const std::string& message);
  void begin();
  void restore();
  void finish();
  void finishPass();
  void consume(const int16_t* data, size_t first, size_t count);
  void addPeaks(const int16_t* data, size_t first, size_t count);
  std::string jobPath(int job) const;
  void removeFiles();

  Engine& engine_;
  Sequencer& seq_;
  std::string exportDir_;
  BounceSettings settings_;
  State state_ = State::Idle;
  std::vector<int16_t> buffer_;
  std::vector<int16_t> scratch_;
  std::vector<int16_t> gained_;
  size_t rendered_ = 0;
  size_t captureStart_ = 0;
  size_t captureEnd_ = 0;
  size_t totalFrames_ = 0;
  size_t stopAt_ = 0;
  bool stopSent_ = false;
  size_t captured_ = 0;
  size_t peakFrames_ = 0;
  size_t peaked_ = 0;
  int waitPolls_ = 0;
  bool discard_ = false;
  float peakDb_ = -120.0f;
  std::vector<float> peaks_;
  Sample result_;
  std::string error_;

  std::vector<int> jobs_;
  int job_ = 0;
  bool measuring_ = false;
  int passesDone_ = 0;
  int passesTotal_ = 1;
  int measuredPeak_ = 0;
  int writtenPeak_ = 0;
  float gain_ = 1.0f;
  std::string base_;
  std::string path_;
  WavWriter writer_;
  std::vector<std::string> files_;
};

}
