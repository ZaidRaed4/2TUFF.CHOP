#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "tuff/library.h"

namespace tuff {

namespace {

constexpr const char* kMagic = "2TUFFCHOP";
constexpr int kVersion = 3;

std::vector<std::string> split(const std::string& s, char sep) {
  std::vector<std::string> out;
  size_t start = 0;
  while (true) {
    const size_t at = s.find(sep, start);
    out.push_back(s.substr(start, at == std::string::npos ? std::string::npos : at - start));
    if (at == std::string::npos) break;
    start = at + 1;
  }
  return out;
}

bool readAll(const std::string& path, std::string& out) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  char buf[4096];
  size_t n = 0;
  out.clear();
  while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
  std::fclose(f);
  return true;
}

double number(const std::map<std::string, std::string>& kv, const char* key, double fallback) {
  const auto it = kv.find(key);
  if (it == kv.end() || it->second.empty()) return fallback;
  return std::strtod(it->second.c_str(), nullptr);
}

bool writeFile(const std::string& path, const std::string& text) {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size() && std::fflush(f) == 0;
  std::fclose(f);
  return ok;
}

}

bool saveProject(const Engine& engine, const Sequencer* sequencer, const std::string& path) {
  std::string text = std::string(kMagic) + "\t" + std::to_string(kVersion) + "\n";
  char line[2048];
  for (int pad = 0; pad < Engine::kPads; ++pad) {
    if (!engine.padLoaded(pad)) continue;
    const PadSettings& p = engine.pad(pad);
    const Sample* s = engine.sample(p.sample);
    std::snprintf(line, sizeof(line),
                  "PAD\t%d\tname=%s\tsrc=%s\tstart=%llu\tend=%llu\tvol=%.6g\tpan=%.6g\ttune=%.6g\tatk=%.6g\tdec=%.6g\t"
                  "rel=%.6g\tfade=%.6g\tmode=%d\trev=%d\tflt=%d\tcut=%.6g\tres=%.6g\tchoke=%d\tmute=%d\tsolo=%d\n",
                  pad, p.name.c_str(), s->source.c_str(), static_cast<unsigned long long>(p.start),
                  static_cast<unsigned long long>(p.end), p.volumeDb, p.pan, p.tune, p.attackMs, p.decayMs,
                  p.releaseMs, p.fadeMs, static_cast<int>(p.mode), p.reverse ? 1 : 0, static_cast<int>(p.filter),
                  p.cutoffHz, p.resonance, p.chokeGroup, p.mute ? 1 : 0, p.solo ? 1 : 0);
    text += line;
  }
  std::snprintf(line, sizeof(line), "MIX\tmaster=%.6g\n", engine.masterDb());
  text += line;
  for (const std::string& source : engine.knownSources()) {
    if (source.rfind("file:", 0) == 0) text += "SEEN\tsrc=" + source + "\n";
  }
  if (sequencer) {
    std::snprintf(line, sizeof(line),
                  "SEQSET\tbpm=%.6g\tswing=%d\tquant=%d\tmetro=%d\tcountin=%d\tcurrent=%d\ttarget=%d\tsongstart=%d\n",
                  sequencer->bpm(), sequencer->swing(), static_cast<int>(sequencer->quantize()),
                  sequencer->metronome() ? 1 : 0, sequencer->countIn() ? 1 : 0, sequencer->current(),
                  sequencer->target() == PlayTarget::Song ? 1 : 0, sequencer->songStart());
    text += line;
    const Song& song = sequencer->song();
    if (!song.steps.empty() || song.loop) {
      text += "SONG\tloop=" + std::to_string(song.loop ? 1 : 0) + "\tsteps=";
      for (size_t k = 0; k < song.steps.size(); ++k) {
        if (k > 0) text += ",";
        text += std::to_string(song.steps[k].sequence) + ":" + std::to_string(song.steps[k].repeats);
      }
      text += "\n";
    }
    for (int i = 0; i < Sequencer::kSequences; ++i) {
      const Sequence& s = sequencer->sequence(i);
      if (s.events.empty() && s.bars == 2) continue;
      text += "SEQ\t" + std::to_string(i) + "\tbars=" + std::to_string(s.bars) + "\tev=";
      for (size_t k = 0; k < s.events.size(); ++k) {
        const Step& st = s.events[k];
        if (k > 0) text += ",";
        text += std::to_string(st.tick) + ":" + std::to_string(st.pad) + ":" + std::to_string(st.length);
      }
      text += "\n";
    }
  }
  const std::string tmp = path + ".tmp";
  if (writeFile(tmp, text)) {
    std::remove(path.c_str());
    if (std::rename(tmp.c_str(), path.c_str()) == 0) return true;
    std::remove(tmp.c_str());
  }
  return writeFile(path, text);
}

bool loadProject(Engine& engine, Sequencer* sequencer, const std::string& path) {
  std::string text;
  if (!readAll(path, text)) return false;
  std::vector<std::string> lines = split(text, '\n');
  if (lines.empty() || lines[0].rfind(kMagic, 0) != 0) return false;

  std::map<std::string, int> sources;
  bool kitLoaded = false;
  int pendingCurrent = 0;
  int pendingSongStart = 0;
  PlayTarget pendingTarget = PlayTarget::Sequence;
  Song pendingSong;
  for (size_t li = 1; li < lines.size(); ++li) {
    std::string line = lines[li];
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const std::vector<std::string> fields = split(line, '\t');
    if (fields.size() < 2) continue;

    std::map<std::string, std::string> kv;
    for (size_t i = 1; i < fields.size(); ++i) {
      const size_t eq = fields[i].find('=');
      if (eq != std::string::npos) kv[fields[i].substr(0, eq)] = fields[i].substr(eq + 1);
    }

    if (fields[0] == "MIX") {
      engine.setMaster(static_cast<float>(number(kv, "master", 0.0)));
      continue;
    }

    if (fields[0] == "SEEN") {
      if (!kv["src"].empty()) engine.rememberSource(kv["src"]);
      continue;
    }

    if (fields[0] == "SEQSET") {
      if (sequencer) {
        sequencer->setBpm(static_cast<float>(number(kv, "bpm", 92.0)));
        sequencer->setSwing(static_cast<int>(number(kv, "swing", 50.0)));
        sequencer->setQuantize(static_cast<Quantize>(std::clamp(static_cast<int>(number(kv, "quant", 2.0)), 0, 4)));
        sequencer->setMetronome(number(kv, "metro", 1.0) != 0.0);
        sequencer->setCountIn(number(kv, "countin", 1.0) != 0.0);
        pendingCurrent = static_cast<int>(number(kv, "current", 0.0));
        pendingTarget = number(kv, "target", 0.0) != 0.0 ? PlayTarget::Song : PlayTarget::Sequence;
        pendingSongStart = static_cast<int>(number(kv, "songstart", 0.0));
      }
      continue;
    }

    if (fields[0] == "SONG") {
      pendingSong.loop = number(kv, "loop", 0.0) != 0.0;
      pendingSong.steps.clear();
      for (const std::string& item : split(kv["steps"], ',')) {
        const std::vector<std::string> parts = split(item, ':');
        if (parts.size() != 2) continue;
        SongStep st;
        st.sequence = static_cast<uint8_t>(std::clamp(std::atoi(parts[0].c_str()), 0, Sequencer::kSequences - 1));
        st.repeats = static_cast<uint8_t>(std::clamp(std::atoi(parts[1].c_str()), 1, Sequencer::kMaxRepeats));
        if (static_cast<int>(pendingSong.steps.size()) < Sequencer::kMaxSongSteps) pendingSong.steps.push_back(st);
      }
      continue;
    }

    if (fields[0] == "SEQ") {
      const int index = std::atoi(fields[1].c_str());
      if (!sequencer || index < 0 || index >= Sequencer::kSequences) continue;
      Sequence& s = sequencer->sequence(index);
      s.bars = std::clamp(static_cast<int>(number(kv, "bars", 2.0)), Sequencer::kMinBars, Sequencer::kMaxBars);
      s.events.clear();
      for (const std::string& item : split(kv["ev"], ',')) {
        const std::vector<std::string> parts = split(item, ':');
        if (parts.size() != 3) continue;
        Step st;
        st.tick = static_cast<uint32_t>(std::strtoul(parts[0].c_str(), nullptr, 10));
        const int pad = std::atoi(parts[1].c_str());
        if (pad < 0 || pad >= Engine::kPads) continue;
        st.pad = static_cast<uint8_t>(pad);
        st.length = static_cast<uint16_t>(std::strtoul(parts[2].c_str(), nullptr, 10));
        s.events.push_back(st);
      }
      std::stable_sort(s.events.begin(), s.events.end(), [](const Step& a, const Step& b) { return a.tick < b.tick; });
      continue;
    }

    if (fields[0] != "PAD" || fields.size() < 3) continue;
    const int pad = std::atoi(fields[1].c_str());
    if (pad < 0 || pad >= Engine::kPads) continue;
    const std::string src = kv["src"];
    if (!sources.count(src)) {
      if (src.rfind("kit:", 0) == 0 && !kitLoaded) {
        for (const auto& entry : registerKit(engine)) sources[entry.first] = entry.second;
        kitLoaded = true;
      } else if (src.rfind("file:", 0) == 0) {
        Sample s;
        if (loadWav(src.substr(5), s)) sources[src] = engine.addSample(std::move(s));
      }
    }
    const auto found = sources.find(src);
    if (found == sources.end()) continue;

    PadSettings& p = engine.pad(pad);
    p = PadSettings{};
    p.name = kv["name"];
    p.sample = found->second;
    p.start = static_cast<size_t>(std::strtoull(kv["start"].c_str(), nullptr, 10));
    p.end = static_cast<size_t>(std::strtoull(kv["end"].c_str(), nullptr, 10));
    p.volumeDb = static_cast<float>(number(kv, "vol", 0.0));
    p.pan = static_cast<float>(number(kv, "pan", 0.0));
    p.tune = static_cast<float>(number(kv, "tune", 0.0));
    p.attackMs = static_cast<float>(number(kv, "atk", 0.0));
    p.decayMs = static_cast<float>(number(kv, "dec", 0.0));
    p.releaseMs = static_cast<float>(number(kv, "rel", 30.0));
    p.fadeMs = static_cast<float>(number(kv, "fade", 0.0));
    p.mode = static_cast<PlayMode>(std::clamp(static_cast<int>(number(kv, "mode", 0.0)), 0, 2));
    p.reverse = number(kv, "rev", 0.0) != 0.0;
    p.filter = static_cast<FilterType>(std::clamp(static_cast<int>(number(kv, "flt", 0.0)), 0, 2));
    p.cutoffHz = static_cast<float>(number(kv, "cut", 20000.0));
    p.resonance = static_cast<float>(number(kv, "res", 0.0));
    p.chokeGroup = static_cast<int>(number(kv, "choke", 0.0));
    p.mute = number(kv, "mute", 0.0) != 0.0;
    p.solo = number(kv, "solo", 0.0) != 0.0;
    engine.commitPad(pad);
  }
  if (sequencer) {
    sequencer->select(pendingCurrent);
    sequencer->setSong(pendingSong);
    sequencer->setSongStart(pendingSongStart);
    sequencer->setTarget(pendingTarget);
  }
  return true;
}

}
