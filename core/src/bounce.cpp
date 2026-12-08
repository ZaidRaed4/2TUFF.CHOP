#include "tuff/bounce.h"

#include <dirent.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <utility>

namespace tuff {

namespace {

constexpr int kLoud = 33;
constexpr size_t kPreFrames = 960;
constexpr size_t kChunk = 2048;
constexpr double kBudgetMs = 12.0;
constexpr int kWaitPollLimit = 120;
constexpr size_t kLeadFrames = 240;
constexpr size_t kTrailFrames = 480;
constexpr float kNormalizeTo = 0.966f;
constexpr long kStopSpins = 20000000;

int frameLevel(const int16_t* d, size_t f) {
  return std::max(std::abs(static_cast<int>(d[f * 2])), std::abs(static_cast<int>(d[f * 2 + 1])));
}

std::string fileSafe(const std::string& s) {
  std::string out;
  for (char ch : s) {
    const unsigned char c = static_cast<unsigned char>(ch);
    if (std::isalnum(c)) {
      out += static_cast<char>(std::toupper(c));
    } else if (ch == '.' || ch == '-' || ch == '_') {
      out += ch;
    } else {
      out += '_';
    }
  }
  return out.empty() ? "PAD" : out;
}

size_t lastLoud(const std::vector<int16_t>& d, size_t frames) {
  for (size_t f = frames; f > 0; --f) {
    if (frameLevel(d.data(), f - 1) > kLoud) return f;
  }
  return 0;
}

}

Bounce::Bounce(Engine& engine, Sequencer& sequencer, std::string exportDir)
    : engine_(engine),
      seq_(sequencer),
      exportDir_(std::move(exportDir)),
      scratch_(kChunk * 2, 0),
      gained_(kChunk * 2, 0),
      peaks_(kPeakBuckets, 0.0f) {}

Bounce::~Bounce() {
  if (rendering()) {
    restore();
    writer_.close();
    removeFiles();
  }
  if (live()) {
    engine_.stopCapture();
    long spins = 0;
    while (engine_.capturing() && spins < kStopSpins) ++spins;
    if (engine_.capturing()) {
      auto* orphan = new std::vector<int16_t>(std::move(buffer_));
      (void)orphan;
    }
  }
}

double Bounce::ticksPerFrame() const { return static_cast<double>(seq_.bpm()) * kPpq / (60.0 * kOutputRate); }

size_t Bounce::frameAt(double ticks) const {
  return static_cast<size_t>(std::max(0.0, std::ceil(ticks / ticksPerFrame() - 1e-7)));
}

double Bounce::plannedSeconds(const BounceSettings& s) const {
  if (s.source == BounceSource::Live) return kMaxSeconds;
  if (s.source == BounceSource::Song) return static_cast<double>(frameAt(seq_.songTicks())) / kOutputRate;
  const double len = static_cast<double>(seq_.active().length());
  const int passes = std::clamp(s.passes, 1, 16);
  const size_t frames = s.seamless ? frameAt(len * (passes + 1)) - frameAt(len) : frameAt(len * passes);
  return static_cast<double>(frames) / kOutputRate;
}

std::vector<int> Bounce::stemPads(const BounceSettings& s) const {
  std::set<int> seqs;
  if (s.source == BounceSource::Song) {
    for (const SongStep& st : seq_.song().steps) seqs.insert(st.sequence);
  } else {
    seqs.insert(seq_.current());
  }
  bool anySolo = false;
  for (int p = 0; p < Engine::kPads; ++p) anySolo = anySolo || (engine_.padLoaded(p) && engine_.pad(p).solo);
  std::set<int> pads;
  for (int index : seqs) {
    const Sequence& sq = seq_.sequence(index);
    for (const Step& st : sq.events) {
      if (st.tick >= sq.length() || !engine_.padLoaded(st.pad)) continue;
      const PadSettings& p = engine_.pad(st.pad);
      if (anySolo ? p.solo : !p.mute) pads.insert(st.pad);
    }
  }
  return std::vector<int>(pads.begin(), pads.end());
}

std::string Bounce::exportBase(const BounceSettings& s) const {
  char seqName[16];
  std::snprintf(seqName, sizeof(seqName), "SEQ%02d", seq_.current() + 1);
  const std::string prefix = s.source == BounceSource::Song ? std::string("SONG") : std::string(seqName);
  std::vector<std::string> names;
  if (DIR* d = opendir(exportDir_.c_str())) {
    while (dirent* e = readdir(d)) names.emplace_back(e->d_name);
    closedir(d);
  }
  char base[48];
  for (int n = 1; n <= 999; ++n) {
    std::snprintf(base, sizeof(base), "%s_%03d", prefix.c_str(), n);
    const std::string b = base;
    bool taken = false;
    for (const std::string& name : names) {
      if (name.compare(0, b.size(), b) == 0 && (name.size() == b.size() || name[b.size()] == '.' || name[b.size()] == '_')) {
        taken = true;
        break;
      }
    }
    if (!taken) return b;
  }
  return prefix + "_999";
}

std::string Bounce::jobPath(int job) const {
  const int pad = jobs_[static_cast<size_t>(job)];
  if (pad < 0) return exportDir_ + "/" + base_ + ".wav";
  return exportDir_ + "/" + base_ + "_" + padLabel(pad) + "_" + fileSafe(engine_.pad(pad).name) + ".wav";
}

int Bounce::jobPad() const {
  if (job_ < 0 || job_ >= static_cast<int>(jobs_.size())) return -1;
  return jobs_[static_cast<size_t>(job_)];
}

void Bounce::removeFiles() {
  for (const std::string& f : files_) std::remove(f.c_str());
  files_.clear();
  if (!path_.empty()) std::remove(path_.c_str());
  path_.clear();
}

void Bounce::reset() {
  state_ = State::Idle;
  std::vector<int16_t>().swap(buffer_);
  rendered_ = 0;
  captureStart_ = 0;
  captureEnd_ = 0;
  totalFrames_ = 0;
  stopAt_ = 0;
  stopSent_ = false;
  captured_ = 0;
  peakFrames_ = 0;
  peaked_ = 0;
  waitPolls_ = 0;
  discard_ = false;
  peakDb_ = -120.0f;
  std::fill(peaks_.begin(), peaks_.end(), 0.0f);
  result_ = Sample{};
  error_.clear();
  jobs_.clear();
  job_ = 0;
  measuring_ = false;
  passesDone_ = 0;
  passesTotal_ = 1;
  measuredPeak_ = 0;
  writtenPeak_ = 0;
  gain_ = 1.0f;
  base_.clear();
  path_.clear();
  files_.clear();
}

void Bounce::fail(const std::string& message) {
  if (rendering()) restore();
  if (writer_.isOpen()) writer_.close();
  removeFiles();
  std::vector<int16_t>().swap(buffer_);
  error_ = message;
  state_ = State::Failed;
}

bool Bounce::start(const BounceSettings& settings) {
  if (state_ != State::Idle && state_ != State::Done && state_ != State::Failed) return false;
  reset();
  settings_ = settings;
  settings_.passes = std::clamp(settings_.passes, 1, 16);
  const bool file = settings_.dest == BounceDest::File;

  if (settings_.source == BounceSource::Live) {
    if (file) {
      fail("LIVE ONLY RECORDS TO A PAD");
      return false;
    }
    const size_t frames = static_cast<size_t>(kMaxSeconds * kOutputRate);
    buffer_.assign(frames * 2, 0);
    peakFrames_ = frames;
    engine_.startCapture(buffer_.data(), frames);
    if (!engine_.capturing()) {
      fail("COULD NOT START RECORDING");
      return false;
    }
    state_ = State::Capturing;
    return true;
  }

  const size_t tail = static_cast<size_t>(kTailSeconds * kOutputRate);
  if (settings_.source == BounceSource::Song) {
    if (seq_.song().steps.empty()) {
      fail("SONG IS EMPTY");
      return false;
    }
    captureStart_ = 0;
    captureEnd_ = frameAt(seq_.songTicks());
    totalFrames_ = captureEnd_ + tail;
  } else {
    const double len = static_cast<double>(seq_.active().length());
    if (settings_.seamless) {
      captureStart_ = frameAt(len);
      captureEnd_ = frameAt(len * (settings_.passes + 1));
      totalFrames_ = captureEnd_;
    } else {
      captureStart_ = 0;
      captureEnd_ = frameAt(len * settings_.passes);
      totalFrames_ = captureEnd_ + tail;
    }
  }
  stopAt_ = captureEnd_;
  peakFrames_ = totalFrames_ - captureStart_;

  if (file) {
    if (settings_.stems) {
      jobs_ = stemPads(settings_);
      if (jobs_.empty()) {
        fail("NO PADS PLAY HERE");
        return false;
      }
    } else {
      jobs_ = {-1};
    }
    measuring_ = settings_.normalize && !settings_.stems;
    passesTotal_ = static_cast<int>(jobs_.size()) * (measuring_ ? 2 : 1);
    base_ = exportBase(settings_);
  } else {
    if (static_cast<double>(captureEnd_ - captureStart_) > kMaxSeconds * kOutputRate) {
      fail("TOO LONG FOR A PAD · MAX 60s");
      return false;
    }
    buffer_.assign(peakFrames_ * 2, 0);
  }
  engine_.requestOffline();
  state_ = State::Waiting;
  return true;
}

void Bounce::begin() {
  const bool file = settings_.dest == BounceDest::File;
  rendered_ = 0;
  stopSent_ = false;
  peaked_ = 0;
  std::fill(peaks_.begin(), peaks_.end(), 0.0f);
  if (file) {
    buffer_.clear();
    if (!measuring_) {
      path_ = jobPath(job_);
      if (!writer_.open(path_, 2, kOutputRate)) {
        state_ = State::Rendering;
        fail("COULD NOT CREATE " + path_.substr(path_.find_last_of('/') + 1));
        return;
      }
    }
  }
  engine_.stop();
  engine_.silence();
  if (settings_.source == BounceSource::Song) {
    seq_.publishSong();
  } else {
    seq_.publish();
  }
  engine_.setMetronome(false);
  engine_.setRecording(false);
  engine_.setStem(file ? jobPad() : -1);
  engine_.render(scratch_.data(), static_cast<int>(kPreFrames));
  if (settings_.source == BounceSource::Song) {
    engine_.playSong(0, true);
  } else {
    engine_.play(false);
  }
  state_ = State::Rendering;
}

void Bounce::restore() {
  engine_.stop();
  engine_.silence();
  engine_.setStem(-1);
  engine_.setMetronome(seq_.metronome());
  engine_.setRecording(seq_.recording());
  engine_.endOffline();
}

void Bounce::addPeaks(const int16_t* data, size_t first, size_t count) {
  if (peakFrames_ == 0) return;
  for (size_t i = 0; i < count; ++i) {
    const size_t b = std::min((first + i) * kPeakBuckets / peakFrames_, static_cast<size_t>(kPeakBuckets - 1));
    peaks_[b] = std::max(peaks_[b], static_cast<float>(frameLevel(data, i)) / 32768.0f);
  }
}

void Bounce::consume(const int16_t* data, size_t first, size_t count) {
  const size_t end = first + count;
  const size_t from = std::max(first, captureStart_);
  if (from >= end) return;
  const int16_t* src = data + (from - first) * 2;
  const size_t c0 = from - captureStart_;
  const size_t n = end - from;

  if (settings_.dest == BounceDest::Pad) {
    std::memcpy(&buffer_[c0 * 2], src, n * 2 * sizeof(int16_t));
    addPeaks(src, c0, n);
    return;
  }
  if (measuring_) {
    for (size_t i = 0; i < n; ++i) measuredPeak_ = std::max(measuredPeak_, frameLevel(src, i));
    addPeaks(src, c0, n);
    return;
  }
  const int16_t* out = src;
  if (gain_ != 1.0f) {
    for (size_t i = 0; i < n * 2; ++i) {
      gained_[i] = static_cast<int16_t>(std::clamp(std::lrintf(static_cast<float>(src[i]) * gain_), -32768L, 32767L));
    }
    out = gained_.data();
  }
  for (size_t i = 0; i < n; ++i) writtenPeak_ = std::max(writtenPeak_, frameLevel(out, i));
  addPeaks(out, c0, n);
  const size_t keep = captureEnd_ - captureStart_;
  const size_t body = c0 < keep ? std::min(n, keep - c0) : 0;
  if (body > 0 && !writer_.write(out, body)) {
    fail("COULD NOT WRITE THE FILE · CARD FULL?");
    return;
  }
  if (body < n) buffer_.insert(buffer_.end(), out + body * 2, out + n * 2);
}

void Bounce::finishPass() {
  if (settings_.dest == BounceDest::Pad) {
    finish();
    return;
  }
  ++passesDone_;
  if (measuring_) {
    gain_ = measuredPeak_ > 0 ? kNormalizeTo * 32767.0f / static_cast<float>(measuredPeak_) : 1.0f;
    measuring_ = false;
    begin();
    return;
  }
  const size_t tailFrames = buffer_.size() / 2;
  const size_t last = lastLoud(buffer_, tailFrames);
  const size_t keep = last > 0 ? std::min(tailFrames, last + kTrailFrames) : 0;
  if (keep > 0 && !writer_.write(buffer_.data(), keep)) {
    fail("COULD NOT WRITE THE FILE · CARD FULL?");
    return;
  }
  captured_ = static_cast<size_t>(writer_.framesWritten());
  if (!writer_.close()) {
    fail("COULD NOT WRITE THE FILE · CARD FULL?");
    return;
  }
  files_.push_back(path_);
  path_.clear();
  ++job_;
  if (job_ < static_cast<int>(jobs_.size())) {
    begin();
    return;
  }
  restore();
  peakDb_ = writtenPeak_ > 0 ? 20.0f * std::log10(static_cast<float>(writtenPeak_) / 32767.0f) : -120.0f;
  std::vector<int16_t>().swap(buffer_);
  job_ = static_cast<int>(jobs_.size()) - 1;
  state_ = State::Done;
}

void Bounce::step(int maxFrames) {
  switch (state_) {
    case State::Waiting:
      if (engine_.offlineReady() || ++waitPolls_ > kWaitPollLimit) begin();
      return;
    case State::Rendering: {
      const auto t0 = std::chrono::steady_clock::now();
      size_t budget = static_cast<size_t>(std::max(maxFrames, 1));
      while (state_ == State::Rendering && budget > 0) {
        if (rendered_ >= totalFrames_) {
          finishPass();
          continue;
        }
        size_t n = std::min({kChunk, totalFrames_ - rendered_, budget});
        if (!stopSent_ && rendered_ < stopAt_) n = std::min(n, stopAt_ - rendered_);
        engine_.render(scratch_.data(), static_cast<int>(n));
        consume(scratch_.data(), rendered_, n);
        rendered_ += n;
        budget -= n;
        if (!stopSent_ && rendered_ >= stopAt_) {
          engine_.stop();
          stopSent_ = true;
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (ms > kBudgetMs) break;
      }
      if (state_ == State::Rendering && rendered_ >= totalFrames_) finishPass();
      return;
    }
    case State::Capturing: {
      const size_t len = engine_.captureFrames();
      if (len > peaked_) addPeaks(&buffer_[peaked_ * 2], peaked_, len - peaked_);
      peaked_ = std::max(peaked_, len);
      if (!engine_.capturing()) {
        captured_ = engine_.captureFrames();
        finish();
      }
      return;
    }
    case State::Stopping: {
      const size_t len = engine_.captureFrames();
      if (len > peaked_) addPeaks(&buffer_[peaked_ * 2], peaked_, len - peaked_);
      peaked_ = std::max(peaked_, len);
      if (!engine_.capturing()) {
        captured_ = engine_.captureFrames();
        if (discard_) {
          reset();
        } else {
          finish();
        }
      }
      return;
    }
    default:
      return;
  }
}

void Bounce::stopLive() {
  if (state_ != State::Capturing) return;
  engine_.stopCapture();
  state_ = State::Stopping;
}

void Bounce::cancel() {
  switch (state_) {
    case State::Waiting:
    case State::Rendering:
      restore();
      if (writer_.isOpen()) writer_.close();
      removeFiles();
      reset();
      break;
    case State::Capturing:
      engine_.stopCapture();
      discard_ = true;
      state_ = State::Stopping;
      break;
    case State::Stopping:
      discard_ = true;
      break;
    default:
      reset();
      break;
  }
}

void Bounce::finish() {
  const bool offline = settings_.source != BounceSource::Live;
  if (offline) restore();

  const int16_t* d = buffer_.data();
  size_t start = 0;
  size_t end = offline ? totalFrames_ - captureStart_ : captured_;
  if (offline) {
    const size_t keep = captureEnd_ - captureStart_;
    if (end > keep) {
      size_t last = keep;
      for (size_t f = end; f > keep; --f) {
        if (frameLevel(d, f - 1) > kLoud) {
          last = f;
          break;
        }
      }
      end = last > keep ? std::min(end, last + kTrailFrames) : keep;
    }
  } else {
    size_t first = end;
    for (size_t f = 0; f < end; ++f) {
      if (frameLevel(d, f) > kLoud) {
        first = f;
        break;
      }
    }
    if (first >= end) {
      fail("NOTHING WAS RECORDED");
      return;
    }
    size_t last = first;
    for (size_t f = end; f > first; --f) {
      if (frameLevel(d, f - 1) > kLoud) {
        last = f;
        break;
      }
    }
    start = first > kLeadFrames ? first - kLeadFrames : 0;
    end = std::min(end, last + kTrailFrames);
  }
  if (end <= start + 1) {
    fail("NOTHING WAS RECORDED");
    return;
  }

  int peak = 0;
  for (size_t f = start; f < end; ++f) peak = std::max(peak, frameLevel(d, f));
  if (peak == 0) {
    fail("NOTHING WAS RECORDED");
    return;
  }

  result_ = Sample{};
  result_.sampleRate = kOutputRate;
  result_.channels = 2;
  result_.data.assign(buffer_.begin() + static_cast<std::ptrdiff_t>(start * 2), buffer_.begin() + static_cast<std::ptrdiff_t>(end * 2));
  std::vector<int16_t>().swap(buffer_);

  if (settings_.normalize) {
    const float gain = kNormalizeTo * 32767.0f / static_cast<float>(peak);
    for (int16_t& s : result_.data) {
      s = static_cast<int16_t>(std::clamp(std::lrintf(static_cast<float>(s) * gain), -32768L, 32767L));
    }
    peak = static_cast<int>(std::lround(std::min(32767.0f, static_cast<float>(peak) * gain)));
  }
  peakDb_ = 20.0f * std::log10(static_cast<float>(peak) / 32767.0f);

  std::fill(peaks_.begin(), peaks_.end(), 0.0f);
  const size_t frames = result_.frames();
  for (size_t f = 0; f < frames; ++f) {
    const size_t b = std::min(f * kPeakBuckets / frames, static_cast<size_t>(kPeakBuckets - 1));
    peaks_[b] = std::max(peaks_[b], static_cast<float>(frameLevel(result_.data.data(), f)) / 32768.0f);
  }
  state_ = State::Done;
}

float Bounce::progress() const {
  switch (state_) {
    case State::Rendering: {
      if (totalFrames_ == 0) return 0.0f;
      const double done = static_cast<double>(passesDone_) * totalFrames_ + static_cast<double>(rendered_);
      return static_cast<float>(std::min(1.0, done / (static_cast<double>(passesTotal_) * totalFrames_)));
    }
    case State::Capturing:
    case State::Stopping:
      return static_cast<float>(engine_.captureFrames()) / static_cast<float>(kMaxSeconds * kOutputRate);
    case State::Done:
      return 1.0f;
    default:
      return 0.0f;
  }
}

double Bounce::elapsedSeconds() const {
  if (state_ == State::Rendering) {
    return rendered_ > captureStart_ ? static_cast<double>(std::min(rendered_, captureEnd_) - captureStart_) / kOutputRate : 0.0;
  }
  if (live()) return static_cast<double>(engine_.captureFrames()) / kOutputRate;
  if (state_ == State::Done) {
    return settings_.dest == BounceDest::File ? static_cast<double>(captured_) / kOutputRate : result_.seconds();
  }
  return 0.0;
}

double Bounce::totalSeconds() const {
  if (live()) return kMaxSeconds;
  if (state_ == State::Done) return elapsedSeconds();
  return static_cast<double>(captureEnd_ - captureStart_) / kOutputRate;
}

Sample Bounce::takeResult() {
  Sample out = std::move(result_);
  reset();
  return out;
}

}
