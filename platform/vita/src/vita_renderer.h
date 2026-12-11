#pragma once

#include <vector>

#include <vita2d.h>

#include "tuff/ui/renderer.h"

class VitaRenderer : public tuff::ui::Renderer {
public:
  ~VitaRenderer() override;

  void drawTriangles(const tuff::ui::Vertex* vertices, int count) override;
  int createTexture(int width, int height, const uint8_t* rgba, bool smooth) override;
  bool updateTexture(int texture, int width, int height, const uint8_t* rgba) override;
  void drawQuads(int texture, const tuff::ui::TexQuad* quads, int count, tuff::ui::Color tint) override;

private:
  std::vector<vita2d_texture*> textures_;
};
