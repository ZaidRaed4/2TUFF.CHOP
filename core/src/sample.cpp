#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"

#include "tuff/sample.h"

#include <algorithm>
#include <cstdlib>

namespace tuff {

bool loadWav(const std::string& path, Sample& out) {
  unsigned int channels = 0;
  unsigned int rate = 0;
  drwav_uint64 frames = 0;
  drwav_int16* pcm = drwav_open_file_and_read_pcm_frames_s16(path.c_str(), &channels, &rate, &frames, nullptr);
  if (!pcm) return false;
  if (frames < 2 || channels == 0 || rate == 0) {
    drwav_free(pcm, nullptr);
    return false;
  }

  const unsigned int keep = channels >= 2 ? 2 : 1;
  out.sampleRate = static_cast<int>(rate);
  out.channels = static_cast<int>(keep);
  out.data.resize(static_cast<size_t>(frames) * keep);
  for (drwav_uint64 f = 0; f < frames; ++f) {
    for (unsigned int c = 0; c < keep; ++c) {
      out.data[static_cast<size_t>(f) * keep + c] = pcm[f * channels + c];
    }
  }
  drwav_free(pcm, nullptr);

  const size_t slash = path.find_last_of("/:\\");
  out.name = slash == std::string::npos ? path : path.substr(slash + 1);
  return true;
}

std::vector<float> computePeaks(const Sample& sample, size_t start, size_t end, int buckets) {
  std::vector<float> peaks(static_cast<size_t>(std::max(buckets, 0)), 0.0f);
  const size_t total = sample.frames();
  if (buckets <= 0 || total == 0) return peaks;
  if (end == 0 || end > total) end = total;
  if (start >= end) return peaks;

  const size_t length = end - start;
  const int channels = sample.channels;
  float maxPeak = 0.0f;
  for (int b = 0; b < buckets; ++b) {
    const size_t from = start + length * static_cast<size_t>(b) / static_cast<size_t>(buckets);
    size_t to = start + length * static_cast<size_t>(b + 1) / static_cast<size_t>(buckets);
    if (to <= from) to = from + 1;
    int peak = 0;
    for (size_t f = from; f < to && f < end; ++f) {
      for (int c = 0; c < channels; ++c) {
        peak = std::max(peak, std::abs(static_cast<int>(sample.data[f * channels + c])));
      }
    }
    peaks[b] = static_cast<float>(peak) / 32768.0f;
    maxPeak = std::max(maxPeak, peaks[b]);
  }
  if (maxPeak > 0.0f) {
    for (float& p : peaks) p /= maxPeak;
  }
  return peaks;
}

}
