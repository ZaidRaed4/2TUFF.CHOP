#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace tuff {

constexpr int kOutputRate = 48000;

struct Sample {
  std::string name;
  std::string source;
  int sampleRate = kOutputRate;
  int channels = 1;
  std::vector<int16_t> data;

  size_t frames() const { return channels > 0 ? data.size() / static_cast<size_t>(channels) : 0; }
  double seconds() const { return sampleRate > 0 ? static_cast<double>(frames()) / sampleRate : 0.0; }
};

bool loadWav(const std::string& path, Sample& out);
bool saveWav(const std::string& path, const Sample& sample);

class WavWriter {
public:
  WavWriter();
  ~WavWriter();
  WavWriter(const WavWriter&) = delete;
  WavWriter& operator=(const WavWriter&) = delete;

  bool open(const std::string& path, int channels, int sampleRate);
  bool write(const int16_t* frames, size_t count);
  bool close();
  bool isOpen() const;
  uint64_t framesWritten() const { return written_; }

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  uint64_t written_ = 0;
};

std::vector<float> computePeaks(const Sample& sample, size_t start, size_t end, int buckets);

}
