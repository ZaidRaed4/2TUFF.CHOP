#include "vita_renderer.h"

#include <cstring>

namespace {

unsigned int pack(tuff::ui::Color c) { return RGBA8(c.r, c.g, c.b, c.a); }

void copyPixels(vita2d_texture* t, int width, int height, const uint8_t* rgba) {
  const unsigned int stride = vita2d_texture_get_stride(t);
  auto* dst = static_cast<uint8_t*>(vita2d_texture_get_datap(t));
  for (int y = 0; y < height; ++y) {
    std::memcpy(dst + static_cast<size_t>(y) * stride, rgba + static_cast<size_t>(y) * width * 4,
                static_cast<size_t>(width) * 4);
  }
}

}

VitaRenderer::~VitaRenderer() {
  vita2d_wait_rendering_done();
  for (vita2d_texture* t : textures_) {
    if (t) vita2d_free_texture(t);
  }
}

void VitaRenderer::drawTriangles(const tuff::ui::Vertex* vertices, int count) {
  if (count <= 0) return;
  auto* out = static_cast<vita2d_color_vertex*>(
      vita2d_pool_memalign(static_cast<unsigned int>(count) * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex)));
  if (!out) return;
  for (int i = 0; i < count; ++i) {
    out[i].x = vertices[i].x;
    out[i].y = vertices[i].y;
    out[i].z = 0.5f;
    out[i].color = pack(vertices[i].c);
  }
  vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, out, static_cast<size_t>(count));
}

int VitaRenderer::createTexture(int width, int height, const uint8_t* rgba, bool smooth) {
  vita2d_texture* t = vita2d_create_empty_texture(static_cast<unsigned int>(width), static_cast<unsigned int>(height));
  if (!t) return -1;
  copyPixels(t, width, height, rgba);
  const SceGxmTextureFilter filter = smooth ? SCE_GXM_TEXTURE_FILTER_LINEAR : SCE_GXM_TEXTURE_FILTER_POINT;
  vita2d_texture_set_filters(t, filter, filter);
  textures_.push_back(t);
  return static_cast<int>(textures_.size()) - 1;
}

bool VitaRenderer::updateTexture(int texture, int width, int height, const uint8_t* rgba) {
  if (texture < 0 || texture >= static_cast<int>(textures_.size())) return false;
  vita2d_texture* t = textures_[static_cast<size_t>(texture)];
  if (vita2d_texture_get_width(t) != static_cast<unsigned int>(width) ||
      vita2d_texture_get_height(t) != static_cast<unsigned int>(height)) {
    return false;
  }
  copyPixels(t, width, height, rgba);
  return true;
}

void VitaRenderer::drawQuads(int texture, const tuff::ui::TexQuad* quads, int count, tuff::ui::Color tint) {
  if (texture < 0 || texture >= static_cast<int>(textures_.size()) || count <= 0) return;
  const unsigned int n = static_cast<unsigned int>(count) * 6;
  auto* v = static_cast<vita2d_texture_vertex*>(
      vita2d_pool_memalign(n * sizeof(vita2d_texture_vertex), sizeof(vita2d_texture_vertex)));
  if (!v) return;
  for (int i = 0; i < count; ++i) {
    const tuff::ui::TexQuad& q = quads[i];
    vita2d_texture_vertex* o = v + i * 6;
    o[0] = {q.x0, q.y0, 0.5f, q.u0, q.v0};
    o[1] = {q.x1, q.y0, 0.5f, q.u1, q.v0};
    o[2] = {q.x1, q.y1, 0.5f, q.u1, q.v1};
    o[3] = {q.x0, q.y0, 0.5f, q.u0, q.v0};
    o[4] = {q.x1, q.y1, 0.5f, q.u1, q.v1};
    o[5] = {q.x0, q.y1, 0.5f, q.u0, q.v1};
  }
  vita2d_draw_array_textured(textures_[static_cast<size_t>(texture)], SCE_GXM_PRIMITIVE_TRIANGLES, v, n, pack(tint));
}
