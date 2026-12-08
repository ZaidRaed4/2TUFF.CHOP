#pragma once

#include <map>
#include <string>

#include "tuff/engine.h"
#include "tuff/sequencer.h"

namespace tuff {

std::map<std::string, int> registerKit(Engine& engine);
void buildKit(Engine& engine);

int loadLibrary(Engine& engine, const std::string& sampleDir);
int addNewSamples(Engine& engine, const std::string& sampleDir);

struct Placement {
  int pad = -1;
  bool saved = false;
  std::string name;
  std::string path;
};

int firstEmptyPad(const Engine& engine, int preferBank);
std::string nextFreeName(const Engine& engine, const std::string& dir, const std::string& prefix);
Placement placeSample(Engine& engine, Sample sample, const std::string& dir, const std::string& prefix, int preferBank,
                      PlayMode mode);

bool saveProject(const Engine& engine, const Sequencer* sequencer, const std::string& path);
bool loadProject(Engine& engine, Sequencer* sequencer, const std::string& path);

}
