#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>
#include <vita2d.h>

#include "tuff/version.h"

extern "C" {
unsigned int _newlib_heap_size_user = 128 * 1024 * 1024;
}

int main() {
  scePowerSetArmClockFrequency(444);

  vita2d_init();
  vita2d_set_clear_color(RGBA8(0x12, 0x12, 0x14, 0xFF));
  vita2d_pgf* font = vita2d_load_default_pgf();

  sceCtrlSetSamplingMode(SCE_CTRL_MODE_DIGITAL);
  SceCtrlData pad{};

  for (;;) {
    sceCtrlPeekBufferPositive(0, &pad, 1);
    if (pad.buttons & SCE_CTRL_START) break;

    vita2d_start_drawing();
    vita2d_clear_screen();
    vita2d_pgf_draw_text(font, 40, 70, RGBA8(0xFF, 0xFF, 0xFF, 0xFF), 2.0f, "2Tuff.chop");
    vita2d_pgf_draw_textf(font, 40, 115, RGBA8(0xA0, 0xA0, 0xA8, 0xFF), 1.0f,
                          "v%s  -  scaffold build  -  press START to exit", tuff::kVersion);
    vita2d_end_drawing();
    vita2d_swap_buffers();
  }

  vita2d_wait_rendering_done();
  vita2d_free_pgf(font);
  vita2d_fini();
  sceKernelExitProcess(0);
  return 0;
}
