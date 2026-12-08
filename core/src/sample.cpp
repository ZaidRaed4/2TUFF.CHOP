#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"

#include "tuff/sample.h"

#include <algorithm>
#include <cstdlib>
#include <utility>
#include <vector>

namespace tuff {

bool loadWav(const std::string& path, Sample& out) {
  drwav wav;
  if (!drwav_init_file(&wav, path.c_str(), nullptr)) return false;
  const unsigned int channels = wav.channels;
  const unsigned int rate = wav.sampleRate;
  const drwav_uint64 frames = wav.totalPCMFrameCount;
  if (frames < 2 || channels == 0 || rate == 0) {
    drwav_uninit(&wav);
    return false;
  }

  const unsigned int keep = channels >= 2 ? 2 : 1;
  std::vector<int16_t> data;
  try {
    data.resize(static_cast<size_t>(frames) * keep);
  } catch (...) {
    drwav_uninit(&wav);
    return false;
  }

  drwav_uint64 got = 0;
  if (channels <= 2) {
    got = drwav_read_pcm_frames_s16(&wav, frames, data.data());
  } else {
    constexpr drwav_uint64 kChunk = 4096;
    std::vector<drwav_int16> chunk(static_cast<size_t>(kChunk) * channels);
    while (got < frames) {
      const drwav_uint64 n = drwav_read_pcm_frames_s16(&wav, std::min(kChunk, frames - got), chunk.data());
      if (n == 0) break;
      for (drwav_uint64 f = 0; f < n; ++f) {
        for (unsigned int c = 0; c < keep; ++c) data[static_cast<size_t>(got + f) * keep + c] = chunk[f * channels + c];
      }
      got += n;
    }
  }
  drwav_uninit(&wav);
  if (got < 2) return false;
  data.resize(static_cast<size_t>(got) * keep);

  out.sampleRate = static_cast<int>(rate);
  out.channels = static_cast<int>(keep);
  out.data = std::move(data);

  const size_t slash = path.find_last_of("/:\\");
  out.name = slash == std::string::npos ? path : path.substr(slash + 1);
  out.source = "file:" + path;
  return true;
}

struct WavWriter::Impl {
  drwav wav{};
  bool open = false;
  bool failed = false;
};

WavWriter::WavWriter() : impl_(std::make_unique<Impl>()) {}

WavWriter::~WavWriter() { close(); }

bool WavWriter::open(const std::string& path, int channels, int sampleRate) {
  close();
  drwav_data_format format{};
  format.container = drwav_container_riff;
  format.format = DR_WAVE_FORMAT_PCM;
  format.channels = static_cast<drwav_uint32>(channels);
  format.sampleRate = static_cast<drwav_uint32>(sampleRate);
  format.bitsPerSample = 16;
  impl_->open = drwav_init_file_write(&impl_->wav, path.c_str(), &format, nullptr) == DRWAV_TRUE;
  impl_->failed = !impl_->open;
  written_ = 0;
  return impl_->open;
}

bool WavWriter::write(const int16_t* frames, size_t count) {
  if (!impl_->open || impl_->failed) return false;
  const drwav_uint64 n = drwav_write_pcm_frames(&impl_->wav, count, frames);
  written_ += n;
  if (n != count) impl_->failed = true;
  return !impl_->failed;
}

bool WavWriter::close() {
  if (!impl_->open) return false;
  impl_->open = false;
  const bool ok = drwav_uninit(&impl_->wav) == DRWAV_SUCCESS;
  return ok && !impl_->failed;
}

bool WavWriter::isOpen() const { return impl_->open; }

bool saveWav(const std::string& path, const Sample& sample) {
  if (sample.channels < 1 || sample.data.empty()) return false;
  WavWriter writer;
  if (!writer.open(path, sample.channels, sample.sampleRate)) return false;
  const bool wrote = writer.write(sample.data.data(), sample.frames());
  return writer.close() && wrote;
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
