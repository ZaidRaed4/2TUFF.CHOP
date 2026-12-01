#pragma once

#include <atomic>
#include <cstdint>

#include <psp2/kernel/threadmgr.h>

#include "tuff/engine.h"

class VitaAudio {
public:
  static constexpr int kFrames = 256;

  bool start(tuff::Engine& engine);
  void stop();

private:
  static int threadEntry(SceSize args, void* argp);
  void run();

  tuff::Engine* engine_ = nullptr;
  int port_ = -1;
  SceUID thread_ = -1;
  std::atomic<bool> running_{false};
  int16_t buffers_[2][kFrames * 2] = {};
};
