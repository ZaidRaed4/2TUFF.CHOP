#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace tuff {

constexpr int kOutputRate = 48000;

struct Sample {
  std::string name;
  int sampleRate = kOutputRate;
  int channels = 1;
  std::vector<int16_t> data;

  size_t frames() const { return channels > 0 ? data.size() / static_cast<size_t>(channels) : 0; }
  double seconds() const { return sampleRate > 0 ? static_cast<double>(frames()) / sampleRate : 0.0; }
};

bool loadWav(const std::string& path, Sample& out);

std::vector<float> computePeaks(const Sample& sample, size_t start, size_t end, int buckets);

}
