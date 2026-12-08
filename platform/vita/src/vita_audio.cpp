#include "vita_audio.h"

#include <psp2/audioout.h>
#include <psp2/kernel/cpu.h>

bool VitaAudio::start(tuff::Engine& engine) {
  engine_ = &engine;
  port_ = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, kFrames, tuff::kOutputRate, SCE_AUDIO_OUT_MODE_STEREO);
  if (port_ < 0) return false;
  int volume[2] = {SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB};
  sceAudioOutSetVolume(port_, static_cast<SceAudioOutChannelFlag>(SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH),
                       volume);

  running_.store(true);
  thread_ = sceKernelCreateThread("tuff_audio", &VitaAudio::threadEntry, 64, 0x10000, 0, SCE_KERNEL_CPU_MASK_USER_1,
                                  nullptr);
  if (thread_ < 0) {
    running_.store(false);
    sceAudioOutReleasePort(port_);
    port_ = -1;
    return false;
  }
  VitaAudio* self = this;
  sceKernelStartThread(thread_, sizeof(self), &self);
  return true;
}

void VitaAudio::stop() {
  if (thread_ >= 0) {
    running_.store(false);
    sceKernelWaitThreadEnd(thread_, nullptr, nullptr);
    sceKernelDeleteThread(thread_);
    thread_ = -1;
  }
  if (port_ >= 0) {
    sceAudioOutReleasePort(port_);
    port_ = -1;
  }
}

int VitaAudio::threadEntry(SceSize, void* argp) {
  VitaAudio* self = *static_cast<VitaAudio**>(argp);
  self->run();
  return 0;
}

void VitaAudio::run() {
  int current = 0;
  while (running_.load(std::memory_order_relaxed)) {
    int16_t* buffer = buffers_[current];
    engine_->renderLive(buffer, kFrames);
    sceAudioOutOutput(port_, buffer);
    current ^= 1;
  }
  sceAudioOutOutput(port_, nullptr);
}
