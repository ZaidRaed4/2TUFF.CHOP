#include <SDL.h>
#include <sys/stat.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "sdl_renderer.h"
#include "tuff/engine.h"
#include "tuff/library.h"
#include "tuff/sequencer.h"
#include "tuff/ui/app.h"
#include "tuff/ui/canvas.h"
#include "tuff/version.h"

namespace {

using tuff::ui::Button;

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

bool keyToButton(SDL_Scancode code, Button& out) {
  switch (code) {
    case SDL_SCANCODE_SPACE: out = Button::Cross; return true;
    case SDL_SCANCODE_BACKSPACE: out = Button::Circle; return true;
    case SDL_SCANCODE_T: out = Button::Triangle; return true;
    case SDL_SCANCODE_G: out = Button::Square; return true;
    case SDL_SCANCODE_LEFT: out = Button::L; return true;
    case SDL_SCANCODE_RIGHT: out = Button::R; return true;
    case SDL_SCANCODE_UP: out = Button::Up; return true;
    case SDL_SCANCODE_DOWN: out = Button::Down; return true;
    case SDL_SCANCODE_COMMA: out = Button::Left; return true;
    case SDL_SCANCODE_PERIOD: out = Button::Right; return true;
    case SDL_SCANCODE_M: out = Button::Select; return true;
    case SDL_SCANCODE_TAB: out = Button::Select; return true;
    case SDL_SCANCODE_RETURN: out = Button::Start; return true;
    default: return false;
  }
}

bool nameToButton(const std::string& name, Button& out) {
  const std::pair<const char*, Button> names[] = {
      {"CROSS", Button::Cross}, {"CIRCLE", Button::Circle}, {"TRIANGLE", Button::Triangle},
      {"SQUARE", Button::Square}, {"L", Button::L}, {"R", Button::R}, {"UP", Button::Up}, {"DOWN", Button::Down},
      {"LEFT", Button::Left}, {"RIGHT", Button::Right}, {"SELECT", Button::Select}, {"START", Button::Start},
  };
  for (const auto& n : names) {
    if (name == n.first) {
      out = n.second;
      return true;
    }
  }
  return false;
}

void audioCallback(void* userdata, Uint8* stream, int len) {
  static_cast<tuff::Engine*>(userdata)->renderLive(reinterpret_cast<int16_t*>(stream), len / 4);
}

std::string dataDir() {
  const char* home = std::getenv("HOME");
  return std::string(home ? home : ".") + "/2tuffchop";
}

bool saveScreenshot(SDL_Renderer* renderer, const std::string& path) {
  SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, kScreenW, kScreenH, 32, SDL_PIXELFORMAT_ARGB8888);
  if (!surface) return false;
  const bool ok = SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_ARGB8888, surface->pixels, surface->pitch) == 0 &&
                  SDL_SaveBMP(surface, path.c_str()) == 0;
  SDL_FreeSurface(surface);
  return ok;
}

std::vector<std::string> splitList(const std::string& list) {
  std::vector<std::string> out;
  size_t start = 0;
  while (start <= list.size()) {
    const size_t comma = list.find(',', start);
    out.push_back(list.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
    if (comma == std::string::npos) break;
    start = comma + 1;
  }
  return out;
}

std::vector<std::string> splitTap(const std::string& s) {
  std::vector<std::string> out;
  const size_t colon = s.find(':');
  if (colon == std::string::npos) return out;
  out.push_back(s.substr(0, colon));
  out.push_back(s.substr(colon + 1));
  return out;
}

void applyPress(tuff::ui::App& app, const std::string& item) {
  constexpr int kScriptId = 3000;
  Button b;
  if (nameToButton(item, b)) {
    app.buttonDown(b);
    app.buttonUp(b);
  } else if (item.rfind("TAP:", 0) == 0) {
    const std::vector<std::string> xy = splitTap(item.substr(4));
    if (xy.size() == 2) {
      app.touchDown(kScriptId, static_cast<float>(std::atof(xy[0].c_str())), static_cast<float>(std::atof(xy[1].c_str())));
      app.touchUp(kScriptId);
    }
  } else if (item.rfind("PAD", 0) == 0 && item.size() > 3) {
    const int pad = std::atoi(item.c_str() + 3) - 1;
    if (pad >= 0 && pad < tuff::Engine::kPadsPerBank) {
      app.padKeyDown(pad, kScriptId);
      app.padKeyUp(kScriptId);
    }
  }
}

}

int main(int argc, char** argv) {
  const std::string sampleDir = dataDir() + "/samples";
  std::string projectPath = dataDir() + "/projects/autosave.2tc";
  std::string resampleDir = dataDir() + "/resample";
  std::string exportDir = dataDir() + "/exports";
  std::string coverDir = dataDir() + "/covers";
  std::string screenshotPath;
  std::vector<std::string> presses;
  for (int i = 1; i + 1 < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--screenshot") screenshotPath = argv[i + 1];
    if (arg == "--press") presses = splitList(argv[i + 1]);
    if (arg == "--project") projectPath = argv[i + 1];
    if (arg == "--resample") resampleDir = argv[i + 1];
    if (arg == "--exports") exportDir = argv[i + 1];
    if (arg == "--covers") coverDir = argv[i + 1];
  }
  mkdir(dataDir().c_str(), 0755);
  mkdir((dataDir() + "/projects").c_str(), 0755);
  mkdir(resampleDir.c_str(), 0755);
  mkdir(exportDir.c_str(), 0755);
  mkdir(coverDir.c_str(), 0755);

  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) {
    std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
    return 1;
  }

  tuff::Engine engine;
  tuff::Sequencer sequencer(engine);
  if (tuff::loadProject(engine, &sequencer, projectPath)) {
    const int added = tuff::addNewSamples(engine, sampleDir);
    std::printf("2Tuff.chop %s: loaded project %s (+%d new WAV)\n", tuff::kVersion, projectPath.c_str(), added);
  } else {
    const int wavs = tuff::loadLibrary(engine, sampleDir);
    std::printf("2Tuff.chop %s: %s\n", tuff::kVersion, wavs > 0 ? "loaded WAV files" : "using built-in kit");
  }
  sequencer.publish();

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
    if (!canvas.loadAssets(TUFF_ASSET_DIR)) std::fprintf(stderr, "Some fonts failed to load from %sfonts/\n", TUFF_ASSET_DIR);
    tuff::ui::App app(engine, sequencer, projectPath, resampleDir, exportDir, coverDir);
    app.init(canvas);
    bool running = true;
    bool mouseDown = false;
    int frame = 0;
    size_t nextPress = 0;
    while (running) {
      SDL_Event e;
      while (SDL_PollEvent(&e)) {
        switch (e.type) {
          case SDL_QUIT:
            running = false;
            break;
          case SDL_MOUSEBUTTONDOWN:
            if (e.button.button == SDL_BUTTON_LEFT) {
              mouseDown = true;
              app.touchDown(kMouseId, static_cast<float>(e.button.x), static_cast<float>(e.button.y));
            }
            break;
          case SDL_MOUSEMOTION:
            if (mouseDown) app.touchMove(kMouseId, static_cast<float>(e.motion.x), static_cast<float>(e.motion.y));
            break;
          case SDL_MOUSEBUTTONUP:
            if (e.button.button == SDL_BUTTON_LEFT) {
              mouseDown = false;
              app.touchUp(kMouseId);
            }
            break;
          case SDL_KEYDOWN: {
            if (e.key.repeat) break;
            const SDL_Scancode code = e.key.keysym.scancode;
            if (code == SDL_SCANCODE_ESCAPE) running = false;
            if (code == SDL_SCANCODE_LSHIFT) app.setRepeat(true);
            Button b;
            if (keyToButton(code, b)) app.buttonDown(b);
            const int pad = keyToPad(code);
            if (pad >= 0) app.padKeyDown(pad, kKeyIdBase + static_cast<int>(code));
            break;
          }
          case SDL_KEYUP: {
            const SDL_Scancode code = e.key.keysym.scancode;
            if (code == SDL_SCANCODE_LSHIFT) app.setRepeat(false);
            Button b;
            if (keyToButton(code, b)) app.buttonUp(b);
            if (keyToPad(code) >= 0) app.padKeyUp(kKeyIdBase + static_cast<int>(code));
            break;
          }
          default:
            break;
        }
      }

      SDL_SetRenderDrawColor(sdl, 0x8e, 0x8e, 0x8c, 0xFF);
      SDL_RenderClear(sdl);
      app.draw(canvas);
      if (nextPress < presses.size()) applyPress(app, presses[nextPress++]);
      if (!screenshotPath.empty() && ++frame == static_cast<int>(presses.size()) + 10) {
        if (!saveScreenshot(sdl, screenshotPath)) std::fprintf(stderr, "Screenshot failed: %s\n", SDL_GetError());
        running = false;
      }
      SDL_RenderPresent(sdl);
    }
    app.saveNow();
  }

  if (device != 0) SDL_CloseAudioDevice(device);
  SDL_DestroyRenderer(sdl);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
