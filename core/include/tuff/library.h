#pragma once

#include <string>

#include "tuff/engine.h"

namespace tuff {

void buildKit(Engine& engine);

int loadLibrary(Engine& engine, const std::string& sampleDir);

}
