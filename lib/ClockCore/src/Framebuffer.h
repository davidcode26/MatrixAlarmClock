// Framebuffer.h -- 64x64 RGB canvas with antialiased drawing helpers.
// Pure C++ (no Arduino), shared by the firmware and the Mac simulator.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>

namespace cc {

struct RGB {
  uint8_t r, g, b;
  constexpr RGB(uint8_t r_ = 0, uint8_t g_ = 0, uint8_t b_ = 0) : r(r_), g(g_), b(b_) {}
  bool operator==(const RGB &o) const { return r == o.r && g == o.g && b == o.b; }
  bool operator!=(const RGB &o) const { return !(*this == o); }
};

inline RGB scale(RGB c, float k) {
  if (k < 0) k = 0;
  if (k > 1) k = 1;
  return RGB((uint8_t)(c.r * k + 0.5f), (uint8_t)(c.g * k + 0.5f), (uint8_t)(c.b * k + 0.5f));
}

inline RGB mix(RGB a, RGB b, float t) {
  if (t < 0) t = 0;
  if (t > 1) t = 1;
  return RGB((uint8_t)(a.r + (b.r - a.r) * t + 0.5f),
             (uint8_t)(a.g + (b.g - a.g) * t + 0.5f),
             (uint8_t)(a.b + (b.b - a.b) * t + 0.5f));
}

class Framebuffer {
 public:
  static const int W = 64;
  static const int H = 64;

  void clear(RGB c = RGB()) {
    for (int i = 0; i < W * H; i++) px_[i] = c;
  }

  inline bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < W && y < H; }

  inline RGB get(int x, int y) const { return inside(x, y) ? px_[y * W + x] : RGB(); }

  inline void set(int x, int y, RGB c) {
    if (inside(x, y)) px_[y * W + x] = c;
  }

  // Alpha-blend c over the existing pixel (alpha 0..1).
  inline void blend(int x, int y, RGB c, float alpha) {
    if (!inside(x, y) || alpha <= 0) return;
    if (alpha >= 1) { px_[y * W + x] = c; return; }
    px_[y * W + x] = mix(px_[y * W + x], c, alpha);
  }

  void fillRect(int x, int y, int w, int h, RGB c) {
    for (int j = y; j < y + h; j++)
      for (int i = x; i < x + w; i++) set(i, j, c);
  }

  void hline(int x, int y, int w, RGB c) { fillRect(x, y, w, 1, c); }
  void vline(int x, int y, int h, RGB c) { fillRect(x, y, 1, h, c); }

  // Antialiased filled disc. Coordinates are continuous (pixel centres at i+0.5).
  void disc(float cx, float cy, float r, RGB c, float alpha = 1.0f) {
    int x0 = (int)floorf(cx - r - 1), x1 = (int)ceilf(cx + r + 1);
    int y0 = (int)floorf(cy - r - 1), y1 = (int)ceilf(cy + r + 1);
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++) {
        float d = hypotf(x + 0.5f - cx, y + 0.5f - cy);
        float cov = r + 0.5f - d;
        if (cov > 0) blend(x, y, c, alpha * (cov > 1 ? 1 : cov));
      }
  }

  // Antialiased thick line segment (capsule).
  void line(float x0, float y0, float x1, float y1, float width, RGB c, float alpha = 1.0f) {
    float hw = width * 0.5f;
    int bx0 = (int)floorf(fminf(x0, x1) - hw - 1), bx1 = (int)ceilf(fmaxf(x0, x1) + hw + 1);
    int by0 = (int)floorf(fminf(y0, y1) - hw - 1), by1 = (int)ceilf(fmaxf(y0, y1) + hw + 1);
    float dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
    for (int y = by0; y <= by1; y++)
      for (int x = bx0; x <= bx1; x++) {
        float px = x + 0.5f, py = y + 0.5f;
        float t = len2 > 0 ? ((px - x0) * dx + (py - y0) * dy) / len2 : 0;
        if (t < 0) t = 0;
        if (t > 1) t = 1;
        float d = hypotf(px - (x0 + t * dx), py - (y0 + t * dy));
        float cov = hw + 0.5f - d;
        if (cov > 0) blend(x, y, c, alpha * (cov > 1 ? 1 : cov));
      }
  }

  // Filled triangle (pixel-centre sampling, 4x supersampled edges).
  void triangle(float ax, float ay, float bx, float by, float cx, float cy, RGB c, float alpha = 1.0f) {
    int x0 = (int)floorf(fminf(ax, fminf(bx, cx))), x1 = (int)ceilf(fmaxf(ax, fmaxf(bx, cx)));
    int y0 = (int)floorf(fminf(ay, fminf(by, cy))), y1 = (int)ceilf(fmaxf(ay, fmaxf(by, cy)));
    auto edge = [](float x0, float y0, float x1, float y1, float px, float py) {
      return (x1 - x0) * (py - y0) - (y1 - y0) * (px - x0);
    };
    float area = edge(ax, ay, bx, by, cx, cy);
    if (fabsf(area) < 1e-6f) return;
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++) {
        int hits = 0;
        for (int s = 0; s < 4; s++) {
          float px = x + 0.25f + 0.5f * (s & 1), py = y + 0.25f + 0.5f * (s >> 1);
          float w0 = edge(bx, by, cx, cy, px, py) / area;
          float w1 = edge(cx, cy, ax, ay, px, py) / area;
          float w2 = edge(ax, ay, bx, by, px, py) / area;
          if (w0 >= 0 && w1 >= 0 && w2 >= 0) hits++;
        }
        if (hits) blend(x, y, c, alpha * hits / 4.0f);
      }
  }

  const RGB *data() const { return px_; }

 private:
  RGB px_[W * H];
};

}  // namespace cc
