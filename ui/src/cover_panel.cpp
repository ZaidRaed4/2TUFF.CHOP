#include "tuff/ui/cover_panel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace tuff::ui {

namespace {

constexpr int kCoverPixels = 96;
constexpr int kPreviewPixels = 216;
constexpr float kCoverRadius = 6.0f;
constexpr float kPreviewRadius = 13.0f;
constexpr int kLoadDelayFrames = 12;
constexpr int kOpenDelayFrames = 2;
constexpr float kCardX = 160.0f;
constexpr float kCardY = 70.0f;
constexpr float kCardW = 640.0f;
constexpr float kCardH = 404.0f;
constexpr float kX0 = 184.0f;
constexpr float kX1 = 776.0f;
constexpr float kTop = 124.0f;
constexpr float kListX = 424.0f;
constexpr float kRowH = 40.0f;
constexpr int kRows = 6;
constexpr float kGoY = 398.0f;
constexpr float kGoH = 56.0f;
constexpr float kDragStart = 12.0f;
const Color kFadedInk = rgb(0x111111, 90);

Picture loadAsset(const std::string& path, int size) {
  std::vector<Picture> pictures;
  if (loadPicture(path, {size}, pictures) == PictureStatus::Ok) return pictures[0];
  Picture blank;
  blank.size = size;
  blank.rgba.resize(static_cast<size_t>(size) * size * 4);
  for (size_t i = 0; i < blank.rgba.size(); i += 4) {
    blank.rgba[i] = kInk.r;
    blank.rgba[i + 1] = kInk.g;
    blank.rgba[i + 2] = kInk.b;
    blank.rgba[i + 3] = 255;
  }
  return blank;
}

const char* statusText(PictureStatus status) {
  return status == PictureStatus::TooLarge ? "PICTURE IS TOO LARGE" : "CAN'T READ PICTURE";
}

bool inside(float x, float y, float rx, float ry, float rw, float rh) {
  return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

}

CoverPanel::CoverPanel(std::string dir, std::string savePath) : dir_(std::move(dir)), savePath_(std::move(savePath)) {}

void CoverPanel::init(Canvas& canvas) {
  defaultCover_ = loadAsset(canvas.assetDir() + "art/cover_96.png", kCoverPixels);
  defaultPreview_ = loadAsset(canvas.assetDir() + "art/cover_216.png", kPreviewPixels);
  Picture current = defaultCover_;
  SavedCover saved;
  if (!savePath_.empty() && loadCover(savePath_, kCoverPixels, saved)) {
    usedName_ = saved.name;
    current = std::move(saved.picture);
  }
  coverTex_ = canvas.texture(kCoverPixels, kCoverPixels, rounded(current, kCoverRadius).rgba, true);
  previewTex_ = canvas.texture(kPreviewPixels, kPreviewPixels, rounded(defaultPreview_, kPreviewRadius).rgba, true);
}

void CoverPanel::open() {
  files_ = listPictures(dir_);
  visible_ = true;
  touchId_ = kNoTouch;
  scroll_ = 0;
  loaded_ = -1;
  const auto used = std::find(files_.begin(), files_.end(), usedName_);
  select(used == files_.end() ? 0 : static_cast<int>(used - files_.begin()) + 1);
  if (loadIn_ > 0) loadIn_ = kOpenDelayFrames;
}

void CoverPanel::close() {
  visible_ = false;
  files_.clear();
}

int CoverPanel::maxScroll() const { return std::max(0, count() - kRows); }

void CoverPanel::select(int index) {
  index = std::clamp(index, 0, count() - 1);
  if (index != selected_ || loaded_ < 0) loadIn_ = kLoadDelayFrames;
  selected_ = index;
  if (index == 0) load();
  scroll_ = std::clamp(scroll_, std::max(0, index - kRows + 1), std::min(index, maxScroll()));
}

void CoverPanel::load() {
  loadIn_ = 0;
  if (loaded_ == selected_) return;
  loaded_ = selected_;
  if (selected_ == 0) {
    status_ = PictureStatus::Ok;
    cover_ = defaultCover_;
    preview_ = defaultPreview_;
  } else {
    std::vector<Picture> pictures;
    status_ = loadPicture(dir_ + "/" + files_[static_cast<size_t>(selected_ - 1)], {kCoverPixels, kPreviewPixels}, pictures);
    if (status_ != PictureStatus::Ok) return;
    cover_ = std::move(pictures[0]);
    preview_ = std::move(pictures[1]);
  }
  previewChanged_ = true;
}

void CoverPanel::use() {
  load();
  if (status_ != PictureStatus::Ok) return;
  usedName_ = selected_ == 0 ? std::string() : files_[static_cast<size_t>(selected_ - 1)];
  coverChanged_ = true;
  if (!savePath_.empty()) {
    if (selected_ == 0) {
      std::remove(savePath_.c_str());
    } else if (!saveCover(savePath_, {usedName_, cover_})) {
      message_ = "COVER NOT SAVED";
    }
  }
  close();
}

std::string CoverPanel::consumeMessage() { return std::exchange(message_, {}); }

void CoverPanel::update(Canvas& canvas) {
  if (visible_ && loadIn_ > 0 && --loadIn_ == 0) load();
  if (coverChanged_) canvas.updateTexture(coverTex_, kCoverPixels, kCoverPixels, rounded(cover_, kCoverRadius).rgba);
  if (previewChanged_) {
    canvas.updateTexture(previewTex_, kPreviewPixels, kPreviewPixels, rounded(preview_, kPreviewRadius).rgba);
  }
  coverChanged_ = false;
  previewChanged_ = false;
}

void CoverPanel::touchDown(int id, float x, float y) {
  if (!inside(x, y, kCardX - 10.0f, kCardY - 10.0f, kCardW + 20.0f, kCardH + 20.0f)) {
    close();
  } else if (inside(x, y, kX0, kGoY, kX1 - kX0, kGoH)) {
    use();
  } else if (touchId_ == kNoTouch && inside(x, y, kListX, kTop, kX1 - kListX, kRowH * kRows)) {
    touchId_ = id;
    touchStart_ = y;
    touchScroll_ = scroll_;
    dragging_ = false;
  }
}

void CoverPanel::touchMove(int id, float y) {
  if (!visible_ || id != touchId_) return;
  const float moved = touchStart_ - y;
  if (std::fabs(moved) > kDragStart) dragging_ = true;
  if (dragging_) scroll_ = std::clamp(touchScroll_ + static_cast<int>(std::lround(moved / kRowH)), 0, maxScroll());
}

void CoverPanel::touchUp(int id) {
  if (id != touchId_) return;
  touchId_ = kNoTouch;
  if (!visible_ || dragging_) return;
  const int index = scroll_ + static_cast<int>((touchStart_ - kTop) / kRowH);
  if (index < count()) select(index);
}

void CoverPanel::buttonDown(Button b) {
  switch (b) {
    case Button::Up: select(selected_ - 1); break;
    case Button::Down: select(selected_ + 1); break;
    case Button::L:
    case Button::Left: select(selected_ - kRows); break;
    case Button::R:
    case Button::Right: select(selected_ + kRows); break;
    case Button::Cross: use(); break;
    case Button::Circle: close(); break;
    default: break;
  }
}

void CoverPanel::draw(Canvas& c) {
  if (!visible_) return;
  c.rect(0.0f, 0.0f, 960.0f, 544.0f, kScrim);
  c.roundRect(kCardX - 10.0f, kCardY - 10.0f, kCardW + 20.0f, kCardH + 20.0f, 24.0f, kSleeveFill);
  c.roundRectStroke(kCardX - 10.0f, kCardY - 10.0f, kCardW + 20.0f, kCardH + 20.0f, 24.0f, 1.5f, kSleeveLine);
  c.roundRect(kCardX, kCardY, kCardW, kCardH, 16.0f, kCard);

  const int pictures = static_cast<int>(files_.size());
  const float tx = kX0 + c.text(FontId::Display, 24, kX0, 106.0f, kInk, "COVER") + 10.0f;
  c.text(FontId::MonoBold, 11, tx, 106.0f, kInk, pictures == 1 ? "/ 1 PICTURE" : fmti("/ %d PICTURES", pictures));

  const bool loading = loaded_ != selected_;
  const bool ok = loading || status_ == PictureStatus::Ok;
  if (!loading && ok) {
    c.image(previewTex_, kX0, kTop, kPreviewPixels, kPreviewPixels, kWhite);
  } else {
    c.roundRect(kX0, kTop, kPreviewPixels, kPreviewPixels, kPreviewRadius, kInk);
    c.text(FontId::MonoBold, 12, kX0 + kPreviewPixels * 0.5f, centerBaseline(kTop + kPreviewPixels * 0.5f, 12), kCard,
           loading ? "LOADING" : statusText(status_), Align::Center);
  }
  c.text(FontId::MonoBold, 10, kX0 + kPreviewPixels * 0.5f, kTop + kPreviewPixels + 20.0f, kMuted, "PREVIEW", Align::Center);

  const bool scrolls = maxScroll() > 0;
  const float listRight = scrolls ? kX1 - 14.0f : kX1;
  for (int i = scroll_; i < std::min(count(), scroll_ + kRows); ++i) {
    const float y = kTop + static_cast<float>(i - scroll_) * kRowH;
    const float mid = y + kRowH * 0.5f;
    const bool active = i == selected_;
    if (active) c.roundRect(kListX, y + 2.0f, listRight - kListX, kRowH - 4.0f, 10.0f, kInk);
    const std::string file = i == 0 ? std::string() : files_[static_cast<size_t>(i - 1)];
    float right = listRight - 14.0f;
    if (file == usedName_) {
      right -= c.text(FontId::MonoBold, 10, right, centerBaseline(mid, 10), active ? kOnInk : kMuted, "IN USE", Align::Right) +
               12.0f;
    }
    const std::string label = i == 0 ? "2TUFF CD (DEFAULT)" : upper(file);
    c.text(FontId::MonoBold, 13, kListX + 14.0f, centerBaseline(mid, 13), active ? kCard : kInk,
           c.fit(FontId::MonoBold, 13, label, right - kListX - 14.0f));
  }
  if (scrolls) {
    const float track = kRowH * kRows - 4.0f;
    const float thumb = track * kRows / static_cast<float>(count());
    const float at = (track - thumb) * static_cast<float>(scroll_) / static_cast<float>(maxScroll());
    c.roundRect(kX1 - 6.0f, kTop + 2.0f, 6.0f, track, 3.0f, rgb(0x111111, 24));
    c.roundRect(kX1 - 6.0f, kTop + 2.0f + at, 6.0f, thumb, 3.0f, kInk);
  }
  if (files_.empty()) {
    c.text(FontId::MonoBold, 11, kListX + 14.0f, kTop + 76.0f, kInk, "ADD YOUR OWN PNG, JPG OR BMP PICTURES");
    c.text(FontId::MonoBold, 11, kListX + 14.0f, kTop + 96.0f, kInk, "TO THIS FOLDER:");
    c.text(FontId::MonoBold, 11, kListX + 14.0f, kTop + 122.0f, kMuted,
           c.fit(FontId::MonoBold, 11, dir_ + "/", kX1 - kListX - 14.0f));
  }

  c.dashedLine(kX0, kGoY - 12.0f, kX1, 1.5f, 4.0f, 3.0f, kDash);
  const Color go = ok ? kInk : kFadedInk;
  c.roundRect(kX0, kGoY, kX1 - kX0, kGoH, 14.0f, go);
  const float mid = kGoY + kGoH * 0.5f;
  c.text(FontId::Display, 22, kX0 + 20.0f, centerBaseline(mid, 22), kCard, ok ? "USE THIS COVER" : "PICK ANOTHER PICTURE");
  const float hint = centerBaseline(mid, 10);
  float rx = kX1 - 20.0f;
  rx -= c.text(FontId::MonoBold, 10, rx, hint, kOnInk, "CANCEL", Align::Right) + 16.0f;
  circleIcon(c, rx, hint - 9.0f, 10.0f, kOnInk, go);
  if (ok) {
    rx -= 10.0f;
    rx -= c.text(FontId::MonoBold, 10, rx, hint, kOnInk, "USE ·", Align::Right) + 15.0f;
    crossIcon(c, rx, hint - 8.5f, 8.5f, kOnInk);
  }
}

}
