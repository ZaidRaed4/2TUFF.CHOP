#include "sdl_renderer.h"

namespace {

SDL_Color toSdl(tuff::ui::Color c) { return SDL_Color{c.r, c.g, c.b, c.a}; }

}

SdlRenderer::SdlRenderer(SDL_Renderer* renderer) : renderer_(renderer) {
  SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
}

SdlRenderer::~SdlRenderer() {
  for (SDL_Texture* t : textures_) {
    if (t) SDL_DestroyTexture(t);
  }
}

void SdlRenderer::drawTriangles(const tuff::ui::Vertex* vertices, int count) {
  if (count <= 0) return;
  buffer_.resize(static_cast<size_t>(count));
  for (int i = 0; i < count; ++i) {
    SDL_Vertex& v = buffer_[static_cast<size_t>(i)];
    v.position = SDL_FPoint{vertices[i].x, vertices[i].y};
    v.color = toSdl(vertices[i].c);
    v.tex_coord = SDL_FPoint{0.0f, 0.0f};
  }
  SDL_RenderGeometry(renderer_, nullptr, buffer_.data(), count, nullptr, 0);
}

int SdlRenderer::createTexture(int width, int height, const uint8_t* rgba, bool smooth) {
  SDL_Texture* t = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, width, height);
  if (!t) return -1;
  SDL_UpdateTexture(t, nullptr, rgba, width * 4);
  SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
  SDL_SetTextureScaleMode(t, smooth ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
  textures_.push_back(t);
  return static_cast<int>(textures_.size()) - 1;
}

bool SdlRenderer::updateTexture(int texture, int width, int height, const uint8_t* rgba) {
  if (texture < 0 || texture >= static_cast<int>(textures_.size())) return false;
  SDL_Texture* t = textures_[static_cast<size_t>(texture)];
  int w = 0;
  int h = 0;
  if (SDL_QueryTexture(t, nullptr, nullptr, &w, &h) != 0 || w != width || h != height) return false;
  return SDL_UpdateTexture(t, nullptr, rgba, width * 4) == 0;
}

void SdlRenderer::drawQuads(int texture, const tuff::ui::TexQuad* quads, int count, tuff::ui::Color tint) {
  if (texture < 0 || texture >= static_cast<int>(textures_.size()) || count <= 0) return;
  const SDL_Color c = toSdl(tint);
  buffer_.resize(static_cast<size_t>(count) * 6);
  for (int i = 0; i < count; ++i) {
    const tuff::ui::TexQuad& q = quads[i];
    SDL_Vertex* o = buffer_.data() + i * 6;
    o[0] = SDL_Vertex{SDL_FPoint{q.x0, q.y0}, c, SDL_FPoint{q.u0, q.v0}};
    o[1] = SDL_Vertex{SDL_FPoint{q.x1, q.y0}, c, SDL_FPoint{q.u1, q.v0}};
    o[2] = SDL_Vertex{SDL_FPoint{q.x1, q.y1}, c, SDL_FPoint{q.u1, q.v1}};
    o[3] = SDL_Vertex{SDL_FPoint{q.x0, q.y0}, c, SDL_FPoint{q.u0, q.v0}};
    o[4] = SDL_Vertex{SDL_FPoint{q.x1, q.y1}, c, SDL_FPoint{q.u1, q.v1}};
    o[5] = SDL_Vertex{SDL_FPoint{q.x0, q.y1}, c, SDL_FPoint{q.u0, q.v1}};
  }
  SDL_RenderGeometry(renderer_, textures_[static_cast<size_t>(texture)], buffer_.data(), count * 6, nullptr, 0);
}
