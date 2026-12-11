#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_NO_STDIO
#include "stb_image.h"

#include "tuff/ui/picture.h"

#include <dirent.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace tuff::ui {

namespace {

constexpr long kMaxFileBytes = 32L * 1024 * 1024;
constexpr int64_t kMaxPixels = 4096LL * 3072LL;
constexpr int kSamplesPerPixel = 8;
constexpr const char* kCoverMagic = "2TUFFCOVER\t1\t";

using Bytes = std::unique_ptr<uint8_t, decltype(&std::free)>;

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool isPicture(const std::string& name) {
  const size_t dot = name.rfind('.');
  if (dot == std::string::npos || dot == 0) return false;
  const std::string ext = lower(name.substr(dot));
  return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp";
}

PictureStatus readFile(const std::string& path, Bytes& data, size_t& size) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return PictureStatus::Unreadable;
  std::fseek(f, 0, SEEK_END);
  const long length = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  PictureStatus status = PictureStatus::Ok;
  if (length <= 0) {
    status = PictureStatus::Unreadable;
  } else if (length > kMaxFileBytes) {
    status = PictureStatus::TooLarge;
  } else {
    size = static_cast<size_t>(length);
    data.reset(static_cast<uint8_t*>(std::malloc(size)));
    if (!data) {
      status = PictureStatus::TooLarge;
    } else if (std::fread(data.get(), 1, size, f) != size) {
      status = PictureStatus::Unreadable;
    }
  }
  std::fclose(f);
  return status;
}

uint32_t readInt(const uint8_t* p, int bytes, bool little) {
  uint32_t v = 0;
  for (int i = 0; i < bytes; ++i) v = (v << 8) | p[little ? bytes - 1 - i : i];
  return v;
}

int tiffOrientation(const uint8_t* tiff, size_t size) {
  if (size < 8) return 1;
  const bool little = tiff[0] == 'I';
  const size_t ifd = readInt(tiff + 4, 4, little);
  if (ifd > size - 2) return 1;
  const size_t count = readInt(tiff + ifd, 2, little);
  for (size_t i = 0; i < count; ++i) {
    const size_t at = ifd + 2 + i * 12;
    if (at + 12 > size) break;
    if (readInt(tiff + at, 2, little) != 0x0112) continue;
    const int value = static_cast<int>(readInt(tiff + at + 8, 2, little));
    return value >= 1 && value <= 8 ? value : 1;
  }
  return 1;
}

int jpegOrientation(const uint8_t* data, size_t size) {
  if (size < 4 || data[0] != 0xFF || data[1] != 0xD8) return 1;
  size_t at = 2;
  while (at + 4 <= size && data[at] == 0xFF) {
    const uint8_t marker = data[at + 1];
    if (marker == 0xDA) break;
    const size_t length = readInt(data + at + 2, 2, false);
    if (length < 2 || at + 2 + length > size) break;
    if (marker == 0xE1 && length >= 8 && std::memcmp(data + at + 4, "Exif\0\0", 6) == 0) {
      return tiffOrientation(data + at + 10, length - 8);
    }
    at += 2 + length;
  }
  return 1;
}

Picture shrink(const uint8_t* pixels, int width, int height, int size) {
  const int full = std::min(width, height);
  const int step = std::max(1, full / (size * kSamplesPerPixel));
  const int side = full / step;
  const int x0 = (width - full) / 2;
  const int y0 = (height - full) / 2;
  const double scale = static_cast<double>(side) / size;

  Picture out;
  out.size = size;
  out.rgba.resize(static_cast<size_t>(size) * size * 4);
  for (int y = 0; y < size; ++y) {
    const double top = y * scale;
    const double bottom = top + scale;
    const int rowEnd = std::min(side, static_cast<int>(std::ceil(bottom)));
    for (int x = 0; x < size; ++x) {
      const double left = x * scale;
      const double right = left + scale;
      const int colEnd = std::min(side, static_cast<int>(std::ceil(right)));
      float sum[4] = {0.0f, 0.0f, 0.0f, 0.0f};
      float weight = 0.0f;
      for (int sy = static_cast<int>(top); sy < rowEnd; ++sy) {
        const float wy = static_cast<float>(std::min(bottom, sy + 1.0) - std::max(top, static_cast<double>(sy)));
        const uint8_t* row = pixels + (static_cast<size_t>(y0 + sy * step) * width + x0) * 4;
        for (int sx = static_cast<int>(left); sx < colEnd; ++sx) {
          const float wx = static_cast<float>(std::min(right, sx + 1.0) - std::max(left, static_cast<double>(sx)));
          const uint8_t* p = row + static_cast<size_t>(sx) * step * 4;
          const float w = wx * wy;
          const float a = w * static_cast<float>(p[3]);
          sum[0] += a * static_cast<float>(p[0]);
          sum[1] += a * static_cast<float>(p[1]);
          sum[2] += a * static_cast<float>(p[2]);
          sum[3] += a;
          weight += w;
        }
      }
      uint8_t* o = out.rgba.data() + (static_cast<size_t>(y) * size + x) * 4;
      for (int i = 0; i < 3; ++i) {
        o[i] = sum[3] > 0.0f ? static_cast<uint8_t>(std::min(255.0f, sum[i] / sum[3] + 0.5f)) : 0;
      }
      o[3] = weight > 0.0f ? static_cast<uint8_t>(std::min(255.0f, sum[3] / weight + 0.5f)) : 0;
    }
  }
  return out;
}

Picture oriented(const Picture& in, int orientation) {
  if (orientation <= 1) return in;
  Picture out = in;
  const int last = in.size - 1;
  for (int y = 0; y < in.size; ++y) {
    for (int x = 0; x < in.size; ++x) {
      const bool swap = orientation >= 5;
      int sx = swap ? y : x;
      int sy = swap ? x : y;
      if (orientation == 2 || orientation == 3 || orientation == 7 || orientation == 8) sx = last - sx;
      if (orientation == 3 || orientation == 4 || orientation == 6 || orientation == 7) sy = last - sy;
      std::memcpy(out.rgba.data() + (static_cast<size_t>(y) * in.size + x) * 4,
                  in.rgba.data() + (static_cast<size_t>(sy) * in.size + sx) * 4, 4);
    }
  }
  return out;
}

}

std::vector<std::string> listPictures(const std::string& dir) {
  std::vector<std::string> files;
  DIR* d = opendir(dir.c_str());
  if (!d) return files;
  while (dirent* entry = readdir(d)) {
    const std::string name = entry->d_name;
    if (!name.empty() && name[0] != '.' && isPicture(name)) files.push_back(name);
  }
  closedir(d);
  std::sort(files.begin(), files.end(), [](const std::string& a, const std::string& b) {
    const std::string la = lower(a);
    const std::string lb = lower(b);
    return la != lb ? la < lb : a < b;
  });
  return files;
}

PictureStatus loadPicture(const std::string& path, const std::vector<int>& sizes, std::vector<Picture>& out) {
  out.clear();
  Bytes data(nullptr, &std::free);
  size_t size = 0;
  const PictureStatus read = readFile(path, data, size);
  if (read != PictureStatus::Ok) return read;

  int w = 0;
  int h = 0;
  int channels = 0;
  const int length = static_cast<int>(size);
  if (!stbi_info_from_memory(data.get(), length, &w, &h, &channels) || w <= 0 || h <= 0) {
    return PictureStatus::Unreadable;
  }
  if (static_cast<int64_t>(w) * h > kMaxPixels) return PictureStatus::TooLarge;
  const std::unique_ptr<uint8_t, decltype(&stbi_image_free)> pixels(
      stbi_load_from_memory(data.get(), length, &w, &h, &channels, 4), &stbi_image_free);
  if (!pixels) {
    const char* reason = stbi_failure_reason();
    return reason && std::strcmp(reason, "outofmem") == 0 ? PictureStatus::TooLarge : PictureStatus::Unreadable;
  }
  const int orientation = jpegOrientation(data.get(), size);
  for (int target : sizes) out.push_back(oriented(shrink(pixels.get(), w, h, target), orientation));
  return PictureStatus::Ok;
}

Picture rounded(const Picture& picture, float radius) {
  Picture out = picture;
  const float side = static_cast<float>(picture.size);
  for (int y = 0; y < picture.size; ++y) {
    for (int x = 0; x < picture.size; ++x) {
      const float px = static_cast<float>(x) + 0.5f;
      const float py = static_cast<float>(y) + 0.5f;
      const float dx = std::max(std::max(radius - px, px - (side - radius)), 0.0f);
      const float dy = std::max(std::max(radius - py, py - (side - radius)), 0.0f);
      if (dx <= 0.0f || dy <= 0.0f) continue;
      const float a = std::clamp(radius - std::sqrt(dx * dx + dy * dy) + 0.5f, 0.0f, 1.0f);
      uint8_t& alpha = out.rgba[(static_cast<size_t>(y) * picture.size + x) * 4 + 3];
      alpha = static_cast<uint8_t>(static_cast<float>(alpha) * a);
    }
  }
  return out;
}

bool saveCover(const std::string& path, const SavedCover& cover) {
  const std::string tmp = path + ".tmp";
  FILE* f = std::fopen(tmp.c_str(), "wb");
  if (!f) return false;
  const std::string header = kCoverMagic + cover.name + "\n";
  const std::vector<uint8_t>& rgba = cover.picture.rgba;
  bool ok = std::fwrite(header.data(), 1, header.size(), f) == header.size() &&
            std::fwrite(rgba.data(), 1, rgba.size(), f) == rgba.size();
  ok = std::fclose(f) == 0 && ok;
  if (ok) {
    std::remove(path.c_str());
    ok = std::rename(tmp.c_str(), path.c_str()) == 0;
  }
  if (!ok) std::remove(tmp.c_str());
  return ok;
}

bool loadCover(const std::string& path, int size, SavedCover& cover) {
  Bytes data(nullptr, &std::free);
  size_t length = 0;
  if (readFile(path, data, length) != PictureStatus::Ok) return false;
  const size_t magic = std::strlen(kCoverMagic);
  if (length <= magic || std::memcmp(data.get(), kCoverMagic, magic) != 0) return false;
  const uint8_t* name = data.get() + magic;
  const uint8_t* end = data.get() + length;
  const uint8_t* newline = std::find(name, end, static_cast<uint8_t>('\n'));
  if (newline == end) return false;
  const uint8_t* pixels = newline + 1;
  if (static_cast<size_t>(end - pixels) != static_cast<size_t>(size) * size * 4) return false;
  cover.name.assign(reinterpret_cast<const char*>(name), static_cast<size_t>(newline - name));
  cover.picture.size = size;
  cover.picture.rgba.assign(pixels, end);
  return true;
}

}
