#include "tuff/library.h"

#include <dirent.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace tuff {

namespace {

bool isWav(const std::string& name) {
  if (name.size() < 5) return false;
  std::string ext = name.substr(name.size() - 4);
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return ext == ".wav";
}

std::string padName(const std::string& file) {
  std::string base = file.substr(0, file.size() - 4);
  for (char& c : base) {
    c = c == ' ' ? '_' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }
  return base;
}

std::vector<std::string> listWavFiles(const std::string& dir) {
  std::vector<std::string> files;
  DIR* d = opendir(dir.c_str());
  if (!d) return files;
  while (dirent* entry = readdir(d)) {
    const std::string name = entry->d_name;
    if (!name.empty() && name[0] != '.' && isWav(name)) files.push_back(name);
  }
  closedir(d);
  std::sort(files.begin(), files.end());
  return files;
}

constexpr double kHoldAboveSeconds = 4.0;

void assignWav(Engine& engine, int pad, int sampleIndex, const std::string& file) {
  PadSettings& p = engine.pad(pad);
  p = PadSettings{};
  p.name = padName(file);
  p.sample = sampleIndex;
  if (engine.sample(sampleIndex)->seconds() > kHoldAboveSeconds) p.mode = PlayMode::NoteOn;
  engine.commitPad(pad);
}

int firstEmptyPadFrom(const Engine& engine, int from) {
  for (int p = from; p < Engine::kPads; ++p) {
    if (!engine.padLoaded(p)) return p;
  }
  return -1;
}

}

int firstEmptyPad(const Engine& engine, int preferBank) {
  const int bank = std::clamp(preferBank, 0, Engine::kBanks - 1);
  for (int i = 0; i < Engine::kPadsPerBank; ++i) {
    const int p = bank * Engine::kPadsPerBank + i;
    if (!engine.padLoaded(p)) return p;
  }
  return firstEmptyPadFrom(engine, 0);
}

std::string nextFreeName(const Engine& engine, const std::string& dir, const std::string& prefix) {
  const std::set<std::string> known = engine.knownSources();
  char name[32];
  for (int n = 1; n <= 999; ++n) {
    std::snprintf(name, sizeof(name), "%s%03d", prefix.c_str(), n);
    const std::string path = dir + "/" + name + ".wav";
    if (known.count("file:" + path)) continue;
    if (FILE* f = std::fopen(path.c_str(), "rb")) {
      std::fclose(f);
      continue;
    }
    return name;
  }
  return prefix + "999";
}

Placement placeSample(Engine& engine, Sample sample, const std::string& dir, const std::string& prefix, int preferBank,
                      PlayMode mode) {
  Placement out;
  out.name = nextFreeName(engine, dir, prefix);
  out.path = dir + "/" + out.name + ".wav";
  sample.name = out.name + ".WAV";
  sample.source = "file:" + out.path;
  out.saved = saveWav(out.path, sample);
  const double seconds = sample.seconds();
  const int index = engine.addSample(std::move(sample));
  out.pad = firstEmptyPad(engine, preferBank);
  if (out.pad >= 0) {
    PadSettings& p = engine.pad(out.pad);
    p = PadSettings{};
    p.name = out.name;
    p.sample = index;
    p.mode = mode == PlayMode::OneShot && seconds > kHoldAboveSeconds ? PlayMode::NoteOn : mode;
    engine.commitPad(out.pad);
  }
  return out;
}

int loadLibrary(Engine& engine, const std::string& sampleDir) {
  int loaded = 0;
  for (const std::string& file : listWavFiles(sampleDir)) {
    if (loaded >= Engine::kPads) break;
    Sample s;
    if (!loadWav(sampleDir + "/" + file, s)) continue;
    assignWav(engine, loaded, engine.addSample(std::move(s)), file);
    ++loaded;
  }
  if (loaded == 0) buildKit(engine);
  return loaded;
}

int addNewSamples(Engine& engine, const std::string& sampleDir) {
  const std::set<std::string> known = engine.knownSources();

  int added = 0;
  int pad = 0;
  for (const std::string& file : listWavFiles(sampleDir)) {
    const std::string path = sampleDir + "/" + file;
    if (known.count("file:" + path)) continue;
    pad = firstEmptyPadFrom(engine, pad);
    if (pad < 0) break;
    Sample s;
    if (!loadWav(path, s)) continue;
    assignWav(engine, pad, engine.addSample(std::move(s)), file);
    ++added;
  }
  return added;
}

}
