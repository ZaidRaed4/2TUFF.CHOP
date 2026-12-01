#include <SDL.h>

#include <cstdio>
#include <cstdlib>
#include <string>

#include "sdl_renderer.h"
#include "tuff/engine.h"
#include "tuff/library.h"
#include "tuff/ui/canvas.h"
#include "tuff/ui/pads_screen.h"
#include "tuff/version.h"

namespace {

constexpr int kScreenW = 960;
constexpr int kScreenH = 544;
constexpr int kMouseId = 1000;
constexpr int kKeyIdBase = 2000;

int keyToPad(SDL_Scancode code) {
  switch (code) {
    case SDL_SCANCODE_Z: return 0;
    case SDL_SCANCODE_X: return 1;
    case SDL_SCANCODE_C: return 2;
    case SDL_SCANCODE_V: return 3;
    case SDL_SCANCODE_A: return 4;
    case SDL_SCANCODE_S: return 5;
    case SDL_SCANCODE_D: return 6;
    case SDL_SCANCODE_F: return 7;
    case SDL_SCANCODE_Q: return 8;
    case SDL_SCANCODE_W: return 9;
    case SDL_SCANCODE_E: return 10;
    case SDL_SCANCODE_R: return 11;
    case SDL_SCANCODE_1: return 12;
    case SDL_SCANCODE_2: return 13;
    case SDL_SCANCODE_3: return 14;
    case SDL_SCANCODE_4: return 15;
    default: return -1;
  }
}

void audioCallback(void* userdata, Uint8* stream, int len) {
  static_cast<tuff::Engine*>(userdata)->render(reinterpret_cast<int16_t*>(stream), len / 4);
}

std::string sampleDir() {
  const char* home = std::getenv("HOME");
  return std::string(home ? home : ".") + "/2tuffchop/samples";
}

bool saveScreenshot(SDL_Renderer* renderer, const std::string& path) {
  SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, kScreenW, kScreenH, 32, SDL_PIXELFORMAT_ARGB8888);
  if (!surface) return false;
  const bool ok = SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_ARGB8888, surface->pixels, surface->pitch) == 0 &&
                  SDL_SaveBMP(surface, path.c_str()) == 0;
  SDL_FreeSurface(surface);
  return ok;
}

}

int main(int argc, char** argv) {
  std::string screenshotPath;
  for (int i = 1; i + 1 < argc; ++i) {
    if (std::string(argv[i]) == "--screenshot") screenshotPath = argv[i + 1];
  }

  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) {
    std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
    return 1;
  }

  tuff::Engine engine;
  const int wavs = tuff::loadLibrary(engine, sampleDir());
  std::printf("2Tuff.chop %s: %s\n", tuff::kVersion,
              wavs > 0 ? "loaded WAV files" : "using built-in kit");

  const std::string title = std::string("2Tuff.chop v") + tuff::kVersion + " (desktop)";
  SDL_Window* window = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, kScreenW,
                                        kScreenH, 0);
  if (!window) {
    std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
    SDL_Quit();
    return 1;
  }
  SDL_Renderer* sdl = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  if (!sdl) sdl = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
  if (!sdl) {
    std::fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  SDL_AudioSpec want{};
  want.freq = tuff::kOutputRate;
  want.format = AUDIO_S16SYS;
  want.channels = 2;
  want.samples = 256;
  want.callback = audioCallback;
  want.userdata = &engine;
  SDL_AudioSpec have{};
  const SDL_AudioDeviceID device = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
  if (device == 0) {
    std::fprintf(stderr, "No audio device: %s\n", SDL_GetError());
  } else {
    SDL_PauseAudioDevice(device, 0);
  }

  {
    SdlRenderer renderer(sdl);
    tuff::ui::Canvas canvas(renderer);
    if (!canvas.loadFonts(TUFF_FONT_DIR)) std::fprintf(stderr, "Some fonts failed to load from %s\n", TUFF_FONT_DIR);
    tuff::ui::PadsScreen screen(engine);
    screen.init(canvas);

    bool running = true;
    int frame = 0;
    while (running) {
      SDL_Event e;
      while (SDL_PollEvent(&e)) {
        switch (e.type) {
          case SDL_QUIT:
            running = false;
            break;
          case SDL_MOUSEBUTTONDOWN:
            if (e.button.button == SDL_BUTTON_LEFT) {
              screen.touchDown(kMouseId, static_cast<float>(e.button.x), static_cast<float>(e.button.y));
            }
            break;
          case SDL_MOUSEBUTTONUP:
            if (e.button.button == SDL_BUTTON_LEFT) screen.touchUp(kMouseId);
            break;
          case SDL_KEYDOWN: {
            if (e.key.repeat) break;
            const SDL_Scancode code = e.key.keysym.scancode;
            if (code == SDL_SCANCODE_ESCAPE) running = false;
            if (code == SDL_SCANCODE_LEFT) screen.bankPrev();
            if (code == SDL_SCANCODE_RIGHT) screen.bankNext();
            if (code == SDL_SCANCODE_SPACE) screen.playSelected(tuff::ui::PadsScreen::kSelectedTouchId);
            const int pad = keyToPad(code);
            if (pad >= 0) screen.padDown(pad, kKeyIdBase + static_cast<int>(code));
            break;
          }
          case SDL_KEYUP: {
            const SDL_Scancode code = e.key.keysym.scancode;
            if (code == SDL_SCANCODE_SPACE) screen.padUp(tuff::ui::PadsScreen::kSelectedTouchId);
            if (keyToPad(code) >= 0) screen.padUp(kKeyIdBase + static_cast<int>(code));
            break;
          }
          default:
            break;
        }
      }

      SDL_SetRenderDrawColor(sdl, 0x8e, 0x8e, 0x8c, 0xFF);
      SDL_RenderClear(sdl);
      screen.draw(canvas);
      if (!screenshotPath.empty() && ++frame == 10) {
        if (!saveScreenshot(sdl, screenshotPath)) std::fprintf(stderr, "Screenshot failed: %s\n", SDL_GetError());
        running = false;
      }
      SDL_RenderPresent(sdl);
    }
  }

  if (device != 0) SDL_CloseAudioDevice(device);
  SDL_DestroyRenderer(sdl);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
