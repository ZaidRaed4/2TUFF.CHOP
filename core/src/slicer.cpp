#include "tuff/slicer.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace tuff {

namespace {

constexpr size_t kHop = 256;
constexpr size_t kPreRoll = 32;
constexpr float kEmphasis = 0.97f;

float mono(const Sample& s, size_t frame) {
  if (s.channels == 1) return static_cast<float>(s.data[frame]);
  const size_t i = frame * 2;
  return 0.5f * (static_cast<float>(s.data[i]) + static_cast<float>(s.data[i + 1]));
}

float emphasized(const Sample& s, size_t frame) {
  const float prev = frame > 0 ? mono(s, frame - 1) : 0.0f;
  return std::fabs(mono(s, frame) - kEmphasis * prev);
}

struct Onset {
  size_t frame;
  float strength;
};

}

std::vector<size_t> equalRegions(size_t frames, int count) {
  std::vector<size_t> markers;
  count = std::max(count, 1);
  for (int i = 0; i < count; ++i) {
    markers.push_back(frames * static_cast<size_t>(i) / static_cast<size_t>(count));
  }
  return markers;
}

std::vector<size_t> detectOnsets(const Sample& s, int sensitivity, int maxSlices) {
  std::vector<size_t> markers{0};
  const size_t frames = s.frames();
  if (frames < kHop * 4 || maxSlices < 2) return markers;

  const size_t hops = frames / kHop;
  std::vector<float> db(hops, -100.0f);
  float peak = -100.0f;
  float previous = 0.0f;
  for (size_t h = 0; h < hops; ++h) {
    double sum = 0.0;
    for (size_t f = h * kHop; f < (h + 1) * kHop; ++f) {
      const float raw = mono(s, f);
      const double x = (raw - kEmphasis * previous) / 32768.0;
      previous = raw;
      sum += x * x;
    }
    db[h] = static_cast<float>(10.0 * std::log10(sum / kHop + 1e-10));
    peak = std::max(peak, db[h]);
  }

  const float floorDb = peak - 45.0f;
  const float threshold = 3.0f + static_cast<float>(100 - std::clamp(sensitivity, 0, 100)) * 0.15f;
  const size_t minGapHops = std::max<size_t>(1, static_cast<size_t>(0.06 * s.sampleRate / kHop));

  std::vector<Onset> onsets;
  size_t last = 0;
  for (size_t h = 1; h < hops; ++h) {
    const size_t from = h >= 3 ? h - 3 : 0;
    float ref = 0.0f;
    for (size_t k = from; k < h; ++k) ref += db[k];
    ref /= static_cast<float>(h - from);
    const float rise = db[h] - ref;
    if (db[h] < floorDb || rise < threshold || h - last < minGapHops) continue;

    float hopPeak = 0.0f;
    for (size_t f = h * kHop; f < (h + 1) * kHop; ++f) hopPeak = std::max(hopPeak, emphasized(s, f));
    size_t pos = h * kHop;
    for (size_t f = (h - 1) * kHop; f < (h + 1) * kHop; ++f) {
      if (emphasized(s, f) >= hopPeak * 0.3f) {
        pos = f;
        break;
      }
    }
    pos = pos > kPreRoll ? pos - kPreRoll : 0;
    onsets.push_back({pos, rise});
    last = h;
  }

  const size_t keep = static_cast<size_t>(maxSlices - 1);
  if (onsets.size() > keep) {
    std::sort(onsets.begin(), onsets.end(), [](const Onset& a, const Onset& b) { return a.strength > b.strength; });
    onsets.resize(keep);
  }
  for (const Onset& o : onsets) markers.push_back(o.frame);
  normalizeMarkers(markers, frames, static_cast<size_t>(0.01 * s.sampleRate));
  return markers;
}

size_t snapToZeroCrossing(const Sample& s, size_t frame, size_t radius) {
  const size_t frames = s.frames();
  if (frame == 0 || frame >= frames) return frame;
  for (size_t d = 0; d <= radius; ++d) {
    const size_t candidates[2] = {frame + d, frame >= d ? frame - d : 0};
    for (size_t c : candidates) {
      if (c < 1 || c >= frames) continue;
      const float a = mono(s, c - 1);
      const float b = mono(s, c);
      if ((a <= 0.0f && b > 0.0f) || (a >= 0.0f && b < 0.0f)) return c;
    }
  }
  return frame;
}

void normalizeMarkers(std::vector<size_t>& markers, size_t frames, size_t minGap) {
  std::sort(markers.begin(), markers.end());
  std::vector<size_t> out{0};
  for (size_t m : markers) {
    if (m == 0) continue;
    if (frames > minGap && m >= frames - minGap) continue;
    if (m - out.back() < minGap) continue;
    out.push_back(m);
  }
  markers.swap(out);
}

}
