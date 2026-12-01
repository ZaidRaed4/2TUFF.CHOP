#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>
#include <psp2/touch.h>
#include <vita2d.h>

#include <array>

#include "tuff/engine.h"
#include "tuff/library.h"
#include "tuff/ui/canvas.h"
#include "tuff/ui/pads_screen.h"
#include "vita_audio.h"
#include "vita_renderer.h"

extern "C" {
unsigned int _newlib_heap_size_user = 128 * 1024 * 1024;
}

namespace {

constexpr const char* kDataDir = "ux0:data/2tuffchop";
constexpr const char* kSampleDir = "ux0:data/2tuffchop/samples";
constexpr const char* kFontDir = "app0:assets/fonts/";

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

}

int main() {
  scePowerSetArmClockFrequency(444);
  sceIoMkdir(kDataDir, 0777);
  sceIoMkdir(kSampleDir, 0777);

  tuff::Engine engine;
  tuff::loadLibrary(engine, kSampleDir);

  vita2d_init_advanced_with_msaa(4 * 1024 * 1024, SCE_GXM_MULTISAMPLE_4X);
  vita2d_set_clear_color(RGBA8(0x8e, 0x8e, 0x8c, 0xFF));
  vita2d_set_vblank_wait(1);

  {
    VitaRenderer renderer;
    tuff::ui::Canvas canvas(renderer);
    canvas.loadFonts(kFontDir);
    tuff::ui::PadsScreen screen(engine);
    screen.init(canvas);

    VitaAudio audio;
    audio.start(engine);

    sceCtrlSetSamplingMode(SCE_CTRL_MODE_DIGITAL);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);

    SceCtrlData pad{};
    unsigned int previous = 0;
    TouchState before;

    for (;;) {
      sceCtrlPeekBufferPositive(0, &pad, 1);
      const unsigned int pressed = pad.buttons & ~previous;
      const unsigned int released = previous & ~pad.buttons;
      previous = pad.buttons;
      if (pressed & SCE_CTRL_START) break;
      if (pressed & SCE_CTRL_LTRIGGER) screen.bankPrev();
      if (pressed & SCE_CTRL_RTRIGGER) screen.bankNext();
      if (pressed & SCE_CTRL_CROSS) screen.playSelected(tuff::ui::PadsScreen::kSelectedTouchId);
      if (released & SCE_CTRL_CROSS) screen.padUp(tuff::ui::PadsScreen::kSelectedTouchId);

      SceTouchData touch{};
      sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1);
      TouchState now;
      now.count = static_cast<int>(touch.reportNum);
      for (int i = 0; i < now.count; ++i) {
        const SceTouchReport& r = touch.report[i];
        now.ids[static_cast<size_t>(i)] = r.id;
        if (!before.contains(r.id)) {
          screen.touchDown(r.id, static_cast<float>(r.x) * 0.5f, static_cast<float>(r.y) * 0.5f);
        }
      }
      for (int i = 0; i < before.count; ++i) {
        const int id = before.ids[static_cast<size_t>(i)];
        if (!now.contains(id)) screen.touchUp(id);
      }
      before = now;

      vita2d_start_drawing();
      vita2d_clear_screen();
      screen.draw(canvas);
      vita2d_end_drawing();
      vita2d_swap_buffers();
    }

    audio.stop();
  }

  vita2d_fini();
  sceKernelExitProcess(0);
  return 0;
}
