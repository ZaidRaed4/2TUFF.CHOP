#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>
#include <psp2/touch.h>
#include <vita2d.h>

#include <array>
#include <utility>

#include "tuff/engine.h"
#include "tuff/library.h"
#include "tuff/sequencer.h"
#include "tuff/ui/app.h"
#include "tuff/ui/canvas.h"
#include "vita_audio.h"
#include "vita_renderer.h"

extern "C" {
unsigned int _newlib_heap_size_user = 128 * 1024 * 1024;
}

namespace {

constexpr const char* kDataDir = "ux0:data/2tuffchop";
constexpr const char* kSampleDir = "ux0:data/2tuffchop/samples";
constexpr const char* kProjectDir = "ux0:data/2tuffchop/projects";
constexpr const char* kProjectFile = "ux0:data/2tuffchop/projects/autosave.2tc";
constexpr const char* kResampleDir = "ux0:data/2tuffchop/resample";
constexpr const char* kExportDir = "ux0:data/2tuffchop/exports";
constexpr const char* kCoverDir = "ux0:data/2tuffchop/covers";
constexpr const char* kAssetDir = "app0:assets/";

struct TouchState {
  std::array<int, SCE_TOUCH_MAX_REPORT> ids{};
  int count = 0;

  bool contains(int id) const {
    for (int i = 0; i < count; ++i) {
      if (ids[static_cast<size_t>(i)] == id) return true;
    }
    return false;
  }
};

const std::pair<unsigned int, tuff::ui::Button> kButtons[] = {
    {SCE_CTRL_CROSS, tuff::ui::Button::Cross},       {SCE_CTRL_CIRCLE, tuff::ui::Button::Circle},
    {SCE_CTRL_TRIANGLE, tuff::ui::Button::Triangle}, {SCE_CTRL_SQUARE, tuff::ui::Button::Square},
    {SCE_CTRL_LTRIGGER, tuff::ui::Button::L},        {SCE_CTRL_RTRIGGER, tuff::ui::Button::R},
    {SCE_CTRL_UP, tuff::ui::Button::Up},             {SCE_CTRL_DOWN, tuff::ui::Button::Down},
    {SCE_CTRL_LEFT, tuff::ui::Button::Left},         {SCE_CTRL_RIGHT, tuff::ui::Button::Right},
    {SCE_CTRL_SELECT, tuff::ui::Button::Select},     {SCE_CTRL_START, tuff::ui::Button::Start},
};

}

int main() {
  scePowerSetArmClockFrequency(444);
  sceIoMkdir(kDataDir, 0777);
  sceIoMkdir(kSampleDir, 0777);
  sceIoMkdir(kProjectDir, 0777);
  sceIoMkdir(kResampleDir, 0777);
  sceIoMkdir(kExportDir, 0777);
  sceIoMkdir(kCoverDir, 0777);

  tuff::Engine engine;
  tuff::Sequencer sequencer(engine);
  if (tuff::loadProject(engine, &sequencer, kProjectFile)) {
    tuff::addNewSamples(engine, kSampleDir);
  } else {
    tuff::loadLibrary(engine, kSampleDir);
  }
  sequencer.publish();

  vita2d_init_advanced_with_msaa(4 * 1024 * 1024, SCE_GXM_MULTISAMPLE_4X);
  vita2d_set_clear_color(RGBA8(0x8e, 0x8e, 0x8c, 0xFF));
  vita2d_set_vblank_wait(1);

  {
    VitaRenderer renderer;
    tuff::ui::Canvas canvas(renderer);
    canvas.loadAssets(kAssetDir);
    tuff::ui::App app(engine, sequencer, kProjectFile, kResampleDir, kExportDir, kCoverDir);
    app.init(canvas);

    VitaAudio audio;
    audio.start(engine);

    sceCtrlSetSamplingMode(SCE_CTRL_MODE_DIGITAL);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_START);

    SceCtrlData pad{};
    unsigned int previous = 0;
    TouchState before;

    for (;;) {
      sceCtrlPeekBufferPositive(0, &pad, 1);
      const unsigned int pressed = pad.buttons & ~previous;
      const unsigned int released = previous & ~pad.buttons;
      previous = pad.buttons;
      if ((pad.buttons & SCE_CTRL_SELECT) && (pressed & SCE_CTRL_START)) break;
      for (const auto& b : kButtons) {
        if (pressed & b.first) app.buttonDown(b.second);
        if (released & b.first) app.buttonUp(b.second);
      }

      SceTouchData back{};
      sceTouchPeek(SCE_TOUCH_PORT_BACK, &back, 1);
      app.setRepeat(back.reportNum > 0);

      SceTouchData touch{};
      sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1);
      TouchState now;
      now.count = static_cast<int>(touch.reportNum);
      for (int i = 0; i < now.count; ++i) {
        const SceTouchReport& r = touch.report[i];
        const float x = static_cast<float>(r.x) * 0.5f;
        const float y = static_cast<float>(r.y) * 0.5f;
        now.ids[static_cast<size_t>(i)] = r.id;
        if (before.contains(r.id)) {
          app.touchMove(r.id, x, y);
        } else {
          app.touchDown(r.id, x, y);
        }
      }
      for (int i = 0; i < before.count; ++i) {
        const int id = before.ids[static_cast<size_t>(i)];
        if (!now.contains(id)) app.touchUp(id);
      }
      before = now;

      vita2d_start_drawing();
      vita2d_clear_screen();
      app.draw(canvas);
      vita2d_end_drawing();
      vita2d_swap_buffers();
    }

    app.saveNow();
    audio.stop();
  }

  vita2d_fini();
  sceKernelExitProcess(0);
  return 0;
}
