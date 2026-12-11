#pragma once

#include <cstdint>
#include <string>

#include "tuff/engine.h"
#include "tuff/sequencer.h"
#include "tuff/ui/bounce_panel.h"
#include "tuff/ui/canvas.h"
#include "tuff/ui/chop_screen.h"
#include "tuff/ui/cover_panel.h"
#include "tuff/ui/edit_screen.h"
#include "tuff/ui/mix_screen.h"
#include "tuff/ui/pads_screen.h"
#include "tuff/ui/seq_screen.h"
#include "tuff/ui/song_screen.h"
#include "tuff/ui/style.h"
#include "tuff/ui/tabs.h"

namespace tuff::ui {

class App {
public:
  App(Engine& engine, Sequencer& sequencer, std::string projectPath, std::string resampleDir, std::string exportDir,
      std::string coverDir);

  void init(Canvas& canvas);
  void draw(Canvas& canvas);
  bool saveNow();

  void touchDown(int id, float x, float y);
  void touchMove(int id, float x, float y);
  void touchUp(int id);
  void buttonDown(Button b);
  void buttonUp(Button b);
  void padKeyDown(int localPad, int id);
  void padKeyUp(int id);
  void setRepeat(bool on);

private:
  enum class Screen { Pads, Chop, Edit, Seq, Song, Mix };

  void switchTo(Screen screen);
  bool onTab() const;
  Tab currentTab() const;
  void openTab(Tab tab);
  void openChop();
  void openEdit();
  void openSeq();
  void openSong();
  void openMix();
  void closeEdit();
  void backToPads();
  void togglePlay();
  void openBounce();
  void openCover();
  void handle(BouncePanel::Action action);
  void handle(ChopScreen::Action action);
  void handle(EditScreen::Action action);
  void markDirty();
  void showToast(const std::string& text);

  Engine& engine_;
  Sequencer& seq_;
  std::string projectPath_;
  PadsScreen pads_;
  ChopScreen chop_;
  EditScreen edit_;
  SeqScreen seqScreen_;
  SongScreen songScreen_;
  MixScreen mixScreen_;
  BouncePanel bounce_;
  CoverPanel cover_;
  TabBar tabs_;
  Screen screen_ = Screen::Pads;
  uint32_t frame_ = 0;
  int grainTex_ = -1;
  std::string toast_;
  uint32_t toastUntil_ = 0;
  bool dirty_ = false;
  uint32_t dirtyFrame_ = 0;
};

}
