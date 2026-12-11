#pragma once

#include <SDL.h>

#include <vector>

#include "tuff/ui/renderer.h"

class SdlRenderer : public tuff::ui::Renderer {
public:
  explicit SdlRenderer(SDL_Renderer* renderer);
  ~SdlRenderer() override;

  void drawTriangles(const tuff::ui::Vertex* vertices, int count) override;
  int createTexture(int width, int height, const uint8_t* rgba, bool smooth) override;
  bool updateTexture(int texture, int width, int height, const uint8_t* rgba) override;
  void drawQuads(int texture, const tuff::ui::TexQuad* quads, int count, tuff::ui::Color tint) override;

private:
  SDL_Renderer* renderer_;
  std::vector<SDL_Texture*> textures_;
  std::vector<SDL_Vertex> buffer_;
};
