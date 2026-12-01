#include "tuff/library.h"

#include <dirent.h>

#include <algorithm>
#include <cctype>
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

}

int loadLibrary(Engine& engine, const std::string& sampleDir) {
  int loaded = 0;
  for (const std::string& file : listWavFiles(sampleDir)) {
    if (loaded >= Engine::kPads) break;
    Sample s;
    if (!loadWav(sampleDir + "/" + file, s)) continue;
    const int index = engine.addSample(std::move(s));
    PadSettings& p = engine.pad(loaded);
    p = PadSettings{};
    p.name = padName(file);
    p.sample = index;
    ++loaded;
  }
  if (loaded == 0) buildKit(engine);
  return loaded;
}

}
