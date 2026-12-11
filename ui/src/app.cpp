#include "tuff/ui/app.h"

#include <utility>

#include "tuff/library.h"
#include "tuff/ui/art.h"

namespace tuff::ui {

namespace {

constexpr uint32_t kToastFrames = 150;
constexpr uint32_t kSaveDelayFrames = 45;

std::string coverPathFor(const std::string& projectPath) {
  if (projectPath.empty()) return {};
  const size_t slash = projectPath.find_last_of("/:");
  const size_t dot = projectPath.rfind('.');
  const bool hasExtension = dot != std::string::npos && (slash == std::string::npos || dot > slash + 1);
  return (hasExtension ? projectPath.substr(0, dot) : projectPath) + ".cover";
}

}

App::App(Engine& engine, Sequencer& sequencer, std::string projectPath, std::string resampleDir, std::string exportDir,
         std::string coverDir)
    : engine_(engine),
      seq_(sequencer),
      projectPath_(std::move(projectPath)),
      pads_(engine, sequencer),
      chop_(engine),
      edit_(engine),
      seqScreen_(engine, sequencer),
      songScreen_(engine, sequencer),
      mixScreen_(engine, sequencer),
      bounce_(engine, sequencer, std::move(resampleDir), std::move(exportDir)),
      cover_(std::move(coverDir), coverPathFor(projectPath_)) {}

void App::init(Canvas& canvas) {
  grainTex_ = canvas.texture(128, 128, art::grain(128, 0x2f1a9u), true);
  cover_.init(canvas);
  pads_.init(cover_.texture());
}

bool App::saveNow() {
  dirty_ = false;
  if (projectPath_.empty()) return false;
  return saveProject(engine_, &seq_, projectPath_);
}

void App::markDirty() {
  dirty_ = true;
  dirtyFrame_ = frame_;
}

void App::showToast(const std::string& text) {
  toast_ = text;
  toastUntil_ = frame_ + kToastFrames;
}

void App::setRepeat(bool on) { pads_.setRepeat(on); }

void App::switchTo(Screen screen) {
  pads_.releaseAll();
  engine_.silence();
  screen_ = screen;
}

bool App::onTab() const {
  return screen_ == Screen::Pads || screen_ == Screen::Seq || screen_ == Screen::Song || screen_ == Screen::Mix;
}

Tab App::currentTab() const {
  if (screen_ == Screen::Seq) return Tab::Seq;
  if (screen_ == Screen::Song) return Tab::Song;
  if (screen_ == Screen::Mix) return Tab::Mix;
  return Tab::Pads;
}

void App::openTab(Tab tab) {
  if (tab == currentTab()) return;
  switch (tab) {
    case Tab::Pads:
      backToPads();
      break;
    case Tab::Seq:
      openSeq();
      break;
    case Tab::Song:
      openSong();
      break;
    case Tab::Mix:
      openMix();
      break;
  }
}

void App::openChop() {
  if (!engine_.padLoaded(pads_.selected())) return;
  chop_.open(pads_.selected());
  switchTo(Screen::Chop);
}

void App::openEdit() {
  if (!engine_.padLoaded(pads_.selected())) return;
  edit_.open(pads_.selected());
  switchTo(Screen::Edit);
}

void App::openSeq() {
  seqScreen_.open(pads_.bank(), pads_.selected());
  switchTo(Screen::Seq);
}

void App::openSong() {
  songScreen_.open();
  switchTo(Screen::Song);
}

void App::openMix() {
  const int pad = screen_ == Screen::Seq ? seqScreen_.selected() : pads_.selected();
  mixScreen_.open(pad / Engine::kPadsPerBank, pad);
  switchTo(Screen::Mix);
}

void App::closeEdit() {
  pads_.refreshPad(edit_.pad());
  switchTo(Screen::Pads);
}

void App::backToPads() {
  if (screen_ == Screen::Seq) pads_.focus(seqScreen_.selected());
  if (screen_ == Screen::Mix) pads_.focus(mixScreen_.selected());
  switchTo(Screen::Pads);
}

void App::togglePlay() {
  if (!seq_.playing()) {
    if (screen_ == Screen::Seq) seq_.setTarget(PlayTarget::Sequence);
    if (screen_ == Screen::Song) seq_.setTarget(PlayTarget::Song);
    if (seq_.target() == PlayTarget::Song && seq_.song().steps.empty()) {
      if (screen_ == Screen::Song) {
        showToast("SONG IS EMPTY · ADD A STEP FIRST");
        return;
      }
      seq_.setTarget(PlayTarget::Sequence);
    }
  }
  seq_.togglePlay();
}

void App::openBounce() {
  int pad = pads_.selected();
  if (screen_ == Screen::Seq) pad = seqScreen_.selected();
  if (screen_ == Screen::Mix) pad = mixScreen_.selected();
  pads_.releaseAll();
  bounce_.open(pad / Engine::kPadsPerBank);
}

void App::openCover() {
  pads_.releaseAll();
  cover_.open();
}

void App::handle(BouncePanel::Action action) {
  if (action != BouncePanel::Action::Chop) return;
  const int pad = bounce_.resultPad();
  if (pad < 0 || !engine_.padLoaded(pad)) return;
  pads_.refreshPad(pad);
  pads_.focus(pad);
  chop_.open(pad);
  switchTo(Screen::Chop);
}

void App::handle(EditScreen::Action action) {
  if (action == EditScreen::Action::Back) {
    closeEdit();
  } else if (action == EditScreen::Action::Deleted) {
    const int bank = edit_.pad() / Engine::kPadsPerBank;
    for (int i = 0; i < Engine::kPadsPerBank; ++i) pads_.refreshPad(bank * Engine::kPadsPerBank + i);
    pads_.focus(edit_.pad());
    showToast(edit_.consumeMessage());
    markDirty();
    switchTo(Screen::Pads);
  }
}

void App::handle(ChopScreen::Action action) {
  if (action == ChopScreen::Action::Back) {
    switchTo(Screen::Pads);
  } else if (action == ChopScreen::Action::Chopped) {
    const int bank = chop_.chopBank();
    for (int i = 0; i < Engine::kPadsPerBank; ++i) pads_.refreshPad(bank * Engine::kPadsPerBank + i);
    pads_.focus(bank * Engine::kPadsPerBank);
    showToast(std::string("CHOPPED ") + std::to_string(chop_.chopCount()) + " SLICES TO BANK " +
              static_cast<char>('A' + bank));
    markDirty();
    switchTo(Screen::Pads);
  }
}

void App::touchDown(int id, float x, float y) {
  if (bounce_.visible()) {
    handle(bounce_.touchDown(id, x, y));
    return;
  }
  if (cover_.visible()) {
    cover_.touchDown(id, x, y);
    return;
  }
  if (bounce_.bannerHit(x, y)) {
    bounce_.stopLive();
    return;
  }
  if (onTab()) {
    const int tab = tabs_.hit(x, y);
    if (tab >= 0) {
      openTab(static_cast<Tab>(tab));
      return;
    }
  }
  switch (screen_) {
    case Screen::Pads:
      if (pads_.coverHit(x, y)) {
        openCover();
      } else {
        pads_.touchDown(id, x, y);
      }
      break;
    case Screen::Chop:
      handle(chop_.touchDown(id, x, y));
      break;
    case Screen::Edit:
      handle(edit_.touchDown(id, x, y));
      break;
    case Screen::Seq: {
      const SeqScreen::Action a = seqScreen_.touchDown(id, x, y);
      if (a == SeqScreen::Action::Back) backToPads();
      if (a == SeqScreen::Action::Bounce) openBounce();
      break;
    }
    case Screen::Song: {
      const SongScreen::Action a = songScreen_.touchDown(id, x, y);
      if (a == SongScreen::Action::Back) backToPads();
      if (a == SongScreen::Action::Bounce) openBounce();
      break;
    }
    case Screen::Mix: {
      const MixScreen::Action a = mixScreen_.touchDown(id, x, y);
      if (a == MixScreen::Action::Back) backToPads();
      if (a == MixScreen::Action::Bounce) openBounce();
      break;
    }
  }
}

void App::touchMove(int id, float x, float y) {
  cover_.touchMove(id, y);
  if (screen_ == Screen::Chop) chop_.touchMove(id, x, y);
  if (screen_ == Screen::Edit) edit_.touchMove(id, x, y);
  if (screen_ == Screen::Seq) seqScreen_.touchMove(id, x, y);
  if (screen_ == Screen::Song) songScreen_.touchMove(id, x, y);
  if (screen_ == Screen::Mix) mixScreen_.touchMove(id, x, y);
}

void App::touchUp(int id) {
  cover_.touchUp(id);
  pads_.touchUp(id);
  chop_.touchUp(id);
  edit_.touchUp(id);
  seqScreen_.touchUp(id);
  songScreen_.touchUp(id);
  mixScreen_.touchUp(id);
}

void App::buttonDown(Button b) {
  if (bounce_.visible()) {
    handle(bounce_.buttonDown(b));
    return;
  }
  if (cover_.visible()) {
    cover_.buttonDown(b);
    return;
  }
  if (b == Button::Start) {
    togglePlay();
    return;
  }
  if (b == Button::Select && onTab()) {
    openTab(static_cast<Tab>((static_cast<int>(currentTab()) + 1) % TabBar::kCount));
    return;
  }
  switch (screen_) {
    case Screen::Chop:
      handle(chop_.buttonDown(b));
      return;
    case Screen::Edit:
      handle(edit_.buttonDown(b));
      return;
    case Screen::Seq:
      if (seqScreen_.buttonDown(b) == SeqScreen::Action::Back) backToPads();
      return;
    case Screen::Song:
      if (songScreen_.buttonDown(b) == SongScreen::Action::Back) backToPads();
      return;
    case Screen::Mix:
      if (mixScreen_.buttonDown(b) == MixScreen::Action::Back) backToPads();
      return;
    case Screen::Pads:
      break;
  }
  switch (b) {
    case Button::Cross:
      pads_.playSelected(PadsScreen::kSelectedTouchId);
      break;
    case Button::Circle:
      seq_.toggleRecording();
      if (seq_.recording() && seq_.target() == PlayTarget::Song) showToast("REC ONLY RECORDS IN SEQ MODE");
      break;
    case Button::Triangle:
      openChop();
      break;
    case Button::Square:
      openEdit();
      break;
    case Button::L:
      pads_.bankPrev();
      break;
    case Button::R:
      pads_.bankNext();
      break;
    default:
      break;
  }
}

void App::buttonUp(Button b) {
  edit_.buttonUp(b);
  seqScreen_.buttonUp(b);
  songScreen_.buttonUp(b);
  mixScreen_.buttonUp(b);
  if (b == Button::Cross) pads_.padUp(PadsScreen::kSelectedTouchId);
}

void App::padKeyDown(int localPad, int id) {
  if (cover_.visible()) return;
  if (screen_ == Screen::Pads) {
    pads_.padDown(localPad, id);
  } else if (screen_ == Screen::Chop && localPad < chop_.sliceCount()) {
    chop_.auditionSlice(localPad);
  }
}

void App::padKeyUp(int id) { pads_.padUp(id); }

void App::draw(Canvas& c) {
  ++frame_;
  seq_.update();
  if (seq_.consumeChanged()) markDirty();
  if (edit_.consumeChanged()) markDirty();
  if (pads_.consumeChanged()) markDirty();
  if (mixScreen_.consumeChanged()) markDirty();
  std::string message = seqScreen_.consumeMessage();
  if (!message.empty()) showToast(message);
  message = songScreen_.consumeMessage();
  if (!message.empty()) showToast(message);
  message = cover_.consumeMessage();
  if (!message.empty()) showToast(message);
  cover_.update(c);
  bounce_.update();
  if (bounce_.consumeChanged()) {
    if (bounce_.resultPad() >= 0) pads_.refreshPad(bounce_.resultPad());
    markDirty();
  }
  if (dirty_ && frame_ - dirtyFrame_ >= kSaveDelayFrames) {
    if (!saveNow() && !projectPath_.empty()) showToast("SAVE FAILED");
  }

  c.rect(0.0f, 0.0f, 960.0f, 544.0f, kBg);
  c.tiled(grainTex_, 0.0f, 0.0f, 960.0f, 544.0f, 128.0f, kWhite);
  switch (screen_) {
    case Screen::Pads:
      pads_.draw(c);
      break;
    case Screen::Chop:
      chop_.draw(c, frame_);
      break;
    case Screen::Edit:
      edit_.draw(c, frame_);
      break;
    case Screen::Seq:
      seqScreen_.draw(c, frame_);
      break;
    case Screen::Song:
      songScreen_.draw(c, frame_);
      break;
    case Screen::Mix:
      mixScreen_.draw(c, frame_);
      break;
  }
  if (screen_ == Screen::Pads) {
    tabs_.draw(c, 504.0f, 48.0f, Tab::Pads);
  } else if (onTab()) {
    tabs_.draw(c, 24.0f, 44.0f, currentTab());
  }
  cover_.draw(c);
  bounce_.draw(c, frame_);
  bounce_.drawBanner(c, frame_);
  if (frame_ < toastUntil_ && !toast_.empty() && !bounce_.visible() && !bounce_.recordingLive()) {
    const float w = c.textWidth(FontId::MonoBold, 12, toast_) + 40.0f;
    const float x = 480.0f - w * 0.5f;
    const float y = 492.0f;
    c.roundRect(x - 4.0f, y - 4.0f, w + 8.0f, 44.0f, 22.0f, kSleeveRing);
    c.roundRect(x, y, w, 36.0f, 18.0f, kInk);
    c.text(FontId::MonoBold, 12, 480.0f, centerBaseline(y + 18.0f, 12), kCard, toast_, Align::Center);
  }
  c.flush();
}

}
