#pragma once

#include <string>
#include <vector>

#include "tuff/ui/canvas.h"
#include "tuff/ui/picture.h"
#include "tuff/ui/style.h"

namespace tuff::ui {

class CoverPanel {
public:
  CoverPanel(std::string dir, std::string savePath);

  void init(Canvas& canvas);
  int texture() const { return coverTex_; }
  void open();
  bool visible() const { return visible_; }
  void update(Canvas& canvas);
  void draw(Canvas& c);
  void touchDown(int id, float x, float y);
  void touchMove(int id, float y);
  void touchUp(int id);
  void buttonDown(Button b);
  std::string consumeMessage();

private:
  static constexpr int kNoTouch = -1000;

  int count() const { return static_cast<int>(files_.size()) + 1; }
  int maxScroll() const;
  void select(int index);
  void load();
  void use();
  void close();

  std::string dir_;
  std::string savePath_;
  Picture defaultCover_;
  Picture defaultPreview_;
  Picture cover_;
  Picture preview_;
  PictureStatus status_ = PictureStatus::Ok;
  std::string usedName_;
  std::string message_;
  std::vector<std::string> files_;
  bool visible_ = false;
  bool coverChanged_ = false;
  bool previewChanged_ = false;
  int selected_ = 0;
  int loaded_ = 0;
  int loadIn_ = 0;
  int scroll_ = 0;
  int touchId_ = kNoTouch;
  int touchScroll_ = 0;
  float touchStart_ = 0.0f;
  bool dragging_ = false;
  int coverTex_ = -1;
  int previewTex_ = -1;
};

}
