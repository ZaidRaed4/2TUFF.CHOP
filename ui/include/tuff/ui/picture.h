#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tuff::ui {

struct Picture {
  int size = 0;
  std::vector<uint8_t> rgba;
};

struct SavedCover {
  std::string name;
  Picture picture;
};

enum class PictureStatus : uint8_t { Ok, Unreadable, TooLarge };

std::vector<std::string> listPictures(const std::string& dir);
PictureStatus loadPicture(const std::string& path, const std::vector<int>& sizes, std::vector<Picture>& out);
Picture rounded(const Picture& picture, float radius);

bool saveCover(const std::string& path, const SavedCover& cover);
bool loadCover(const std::string& path, int size, SavedCover& cover);

}
