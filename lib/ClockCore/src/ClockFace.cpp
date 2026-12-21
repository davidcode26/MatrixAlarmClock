// ClockFace.cpp -- 24-hour rounded-square ring + weather + time.
//
// Layout (64x64):
//   outer edge   a 2 px rounded-square ring = 24 hours, noon at top,
//                clockwise, midnight at bottom. Coloured by schedule segment
//                with half-hour blends; the current hour's number just inside it.
//                Wake, sunset and bed hours labelled just inside.
//   top-left     weather icon (18x18)
//   top-right    current temperature (2x digits), today's high and low under it
//   middle       analog hands: a 24-hour hand (same angle as the ring) and a
//                minute hand, antialiased, over the day and date
//   bottom       open for the theme; the shaking alarm icon while ringing
//   Foreground pieces get a thin black outline so they read over the themes.
#include "ClockFace.h"
#include "Font3x5.h"
#include <stdio.h>

namespace cc {

// ----------------------------------------------------------------- ring path
// Rounded square centred on (32,32). h = half size of the centre line,
// r = corner radius. Parameter t runs 0..1 clockwise starting at top centre.
namespace {

const float kCx = 32.0f, kCy = 32.0f;
const float kRingH = 31.0f;  // centre line 1 px in -> ring on the two outermost pixels
const float kRingR = 8.0f;
const float kPi = 3.14159265f;

struct Path {
  float h, r, S, L;
  Path(float h_, float r_) : h(h_), r(r_ < 0.5f ? 0.5f : r_) {
    S = 2 * (h - r);
    L = 4 * S + 2 * kPi * r;
  }

};

// Proper arc helper (kept outside the struct so it can use r).
inline void arcPoint(float cx, float cy, float r, float a, float &x, float &y) {
  x = cx + r * cosf(a);
  y = cy + r * sinf(a);
}

// Path point at parameter t, pushed `inset` pixels toward the centre.
void ringPoint(float t, float inset, float &x, float &y) {
  float h = kRingH - inset;
  float r = kRingR - inset;
  if (r < 0.5f) r = 0.5f;
  float S = 2 * (h - r), q = kPi / 2 * r, L = 4 * S + 4 * q;
  // Keep the same *angular* layout for every inset: map t on the outer path.
  // Use the outer path's arc-length split so ticks line up radially.
  Path outer(kRingH, kRingR);
  t -= floorf(t);
  float d = t * outer.L;
  float oh = outer.S / 2, oq = kPi / 2 * outer.r;
  float sx = S / outer.S, sq = q / oq;
  auto seg = [&](float len) { float v = d; d -= len; return v; };
  (void)L;
  float v;
  if ((v = seg(oh)) < oh) { x = kCx + v * sx; y = kCy - h; return; }
  if ((v = seg(oq)) < oq) { arcPoint(kCx + h - r, kCy - h + r, r, -kPi / 2 + v * sq / r, x, y); return; }
  if ((v = seg(outer.S)) < outer.S) { x = kCx + h; y = kCy - h + r + v * sx; return; }
  if ((v = seg(oq)) < oq) { arcPoint(kCx + h - r, kCy + h - r, r, v * sq / r, x, y); return; }
  if ((v = seg(outer.S)) < outer.S) { x = kCx + h - r - v * sx; y = kCy + h; return; }
  if ((v = seg(oq)) < oq) { arcPoint(kCx - h + r, kCy + h - r, r, kPi / 2 + v * sq / r, x, y); return; }
  if ((v = seg(outer.S)) < outer.S) { x = kCx - h; y = kCy + h - r - v * sx; return; }
  if ((v = seg(oq)) < oq) { arcPoint(kCx - h + r, kCy - h + r, r, kPi + v * sq / r, x, y); return; }
  v = seg(oh);
  x = kCx - h + r + v * sx; y = kCy - h;
}

// Nearest point on the outer centre-line path to (px,py): returns t and distance.
void nearestOnRing(float px, float py, float &tOut, float &distOut) {
  Path P(kRingH, kRingR);
  float h = P.h, r = P.r, S = P.S, q = kPi / 2 * r, half = S / 2;
  float best = 1e9f, bestD = 0;

  auto trySeg = [&](float x0, float y0, float x1, float y1, float start, float len) {
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    float u = ((px - x0) * dx + (py - y0) * dy) / l2;
    if (u < 0) u = 0;
    if (u > 1) u = 1;
    float d = hypotf(px - (x0 + u * dx), py - (y0 + u * dy));
    if (d < best) { best = d; bestD = start + u * len; }
  };
  auto tryArc = [&](float cx, float cy, float a0, float start) {
    float a = atan2f(py - cy, px - cx);
    // bring a into [a0, a0 + 2pi)
    while (a < a0) a += 2 * kPi;
    while (a >= a0 + 2 * kPi) a -= 2 * kPi;
    float u = a - a0;
    if (u > kPi / 2) u = (u - kPi / 2 < 2 * kPi - u) ? kPi / 2 : 0;
    float x = cx + r * cosf(a0 + u), y = cy + r * sinf(a0 + u);
    float d = hypotf(px - x, py - y);
    if (d < best) { best = d; bestD = start + u * r; }
  };

  float s = 0;
  trySeg(kCx, kCy - h, kCx + h - r, kCy - h, s, half); s += half;
  tryArc(kCx + h - r, kCy - h + r, -kPi / 2, s); s += q;
  trySeg(kCx + h, kCy - h + r, kCx + h, kCy + h - r, s, S); s += S;
  tryArc(kCx + h - r, kCy + h - r, 0, s); s += q;
  trySeg(kCx + h - r, kCy + h, kCx - h + r, kCy + h, s, S); s += S;
  tryArc(kCx - h + r, kCy + h - r, kPi / 2, s); s += q;
  trySeg(kCx - h, kCy + h - r, kCx - h, kCy - h + r, s, S); s += S;
  tryArc(kCx - h + r, kCy - h + r, kPi, s); s += q;
  trySeg(kCx - h + r, kCy - h, kCx, kCy - h, s, half);

  tOut = bestD / P.L;
  if (tOut >= 1) tOut -= 1;
  distOut = best;
}

// Per-pixel ring coverage + parameter, computed once.
struct RingCache {
  bool ready = false;
  uint8_t cov[64 * 64];   // 0..255
  uint16_t t16[64 * 64];  // t * 65535
  void build() {
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 64; x++) {
        float t, d;
        nearestOnRing(x + 0.5f, y + 0.5f, t, d);
        float c = 1.0f + 0.5f - d;  // ring half-width 1.0
        if (c < 0) c = 0;
        if (c > 1) c = 1;
        cov[y * 64 + x] = (uint8_t)(c * 255);
        t16[y * 64 + x] = (uint16_t)(t * 65535);
      }
    ready = true;
  }
};
RingCache gRing;

// Hours -> ring parameter. Noon at top, clockwise.
inline float hourToT(float hours) {
  float t = (hours - 12.0f) / 24.0f;
  return t - floorf(t);
}

// Hour number text: 1-12 twice round (noon and midnight are both 12).
void hourLabel(int h, char *lb, size_t n) {
  int hh = h % 12 == 0 ? 12 : h % 12;
  snprintf(lb, n, "%d", hh);
}

// Centre of the hour number for whole hour h (0..23): on a square just inside
// the ring, six hours to a side, with 3, 9, 15 and 21 tucked into the corners.
void numPoint(int h, float &x, float &y) {
  const float E = 26.0f, C = 25.0f;  // edge and corner distance from the centre
  static const float cx[4] = {-1, 1, 1, -1}, cy[4] = {-1, -1, 1, 1};
  int k = ((h - 9) % 24 + 24) % 24;  // hours since the top-left corner
  int side = k / 6, step = k % 6;
  float ax = cx[side] * C, ay = cy[side] * C;
  float bx = cx[(side + 1) % 4] * C, by = cy[(side + 1) % 4] * C;
  float f = step / 6.0f;
  x = ax + (bx - ax) * f;
  y = ay + (by - ay) * f;
  if (step) {  // along a side: sit on the edge line
    if (side == 0) y = -E; else if (side == 1) x = E; else if (side == 2) y = E; else x = -E;
  }
  x += kCx;
  y += kCy;
  // keep a wide number (10, 11, 12) clear of the rounded corners
  if (x < 9) x = 9;
  if (x > 55) x = 55;
}

// Temperature colour: purple-blue (cold) .. red (hot).
RGB tempColor(float f) {
  struct Stop { float f; RGB c; };
  static const Stop stops[] = {
    {30, RGB(140, 110, 255)}, {45, RGB(0, 190, 255)}, {60, RGB(40, 220, 120)},
    {72, RGB(255, 220, 0)},  {85, RGB(255, 120, 0)}, {98, RGB(255, 20, 20)},
  };
  const int n = sizeof(stops) / sizeof(stops[0]);
  if (f <= stops[0].f) return stops[0].c;
  for (int i = 1; i < n; i++)
    if (f <= stops[i].f) return mix(stops[i - 1].c, stops[i].c, (f - stops[i - 1].f) / (stops[i].f - stops[i - 1].f));
  return stops[n - 1].c;
}

// -------------------------------------------------------------------- icons
const RGB kSun(255, 200, 0), kSunCore(255, 235, 80), kMoon(235, 225, 170);
const RGB kCloud(205, 215, 230), kCloudDark(120, 130, 150), kRain(70, 160, 255);
const RGB kBolt(255, 230, 0), kSnow(255, 255, 255);

void drawSun(Framebuffer &fb, float cx, float cy, float r, uint32_t ms) {
  float spin = (ms % 12000) / 12000.0f * 2 * kPi / 8;  // slow ray rotation
  for (int i = 0; i < 8; i++) {
    float a = spin + i * kPi / 4;
    fb.line(cx + cosf(a) * (r + 1.8f), cy + sinf(a) * (r + 1.8f),
            cx + cosf(a) * (r + 3.6f), cy + sinf(a) * (r + 3.6f), 1.2f, kSun);
  }
  fb.disc(cx, cy, r, kSun);
  fb.disc(cx - r * 0.25f, cy - r * 0.25f, r * 0.55f, kSunCore, 0.8f);
}

void drawMoon(Framebuffer &fb, float cx, float cy, float r, bool flip = false) {
  float sx = flip ? -1.0f : 1.0f;
  // crescent: moon disc, then cut with a background-coloured disc
  int x0 = (int)(cx - r - 2), x1 = (int)(cx + r + 2), y0 = (int)(cy - r - 2), y1 = (int)(cy + r + 2);
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      float px = x + 0.5f, py = y + 0.5f;
      float a = r + 0.5f - hypotf(px - cx, py - cy);
      float b = hypotf(px - (cx + sx * r * 0.55f), py - (cy - r * 0.35f)) - (r * 0.85f) + 0.5f;
      float c = fminf(a, b);
      if (c > 0) fb.blend(x, y, kMoon, c > 1 ? 1 : c);
    }
  if (!flip) fb.disc(cx - r * 0.45f, cy + r * 0.25f, 0.8f, RGB(200, 190, 140), 0.7f);
}

void drawCloud(Framebuffer &fb, float x, float y, float s, RGB body, RGB shade) {
  // x,y = top-left of an approx 16s x 9s cloud
  fb.disc(x + 4.5f * s, y + 6.0f * s, 3.6f * s, shade);
  fb.disc(x + 8.5f * s, y + 4.2f * s, 4.4f * s, shade);
  fb.disc(x + 12.2f * s, y + 6.2f * s, 3.4f * s, shade);
  fb.fillRect((int)(x + 4.5f * s), (int)(y + 6.0f * s), (int)(7.7f * s + 1), (int)(3.6f * s), shade);
  fb.disc(x + 4.5f * s, y + 5.3f * s, 3.2f * s, body);
  fb.disc(x + 8.5f * s, y + 3.6f * s, 4.0f * s, body);
  fb.disc(x + 12.2f * s, y + 5.6f * s, 3.0f * s, body);
  fb.fillRect((int)(x + 4.5f * s), (int)(y + 5.5f * s), (int)(7.7f * s + 1), (int)(3.0f * s), body);
}

void drawWeatherIcon(Framebuffer &fb, int ox, int oy, const ClockState &st, bool dark) {
  uint32_t ms = st.millis;
  switch (st.sky) {
    case Sky::Clear:
      if (dark) drawMoon(fb, ox + 9, oy + 9, 6.5f);
      else drawSun(fb, ox + 9, oy + 9, 4.6f, ms);
      break;
    case Sky::PartlyCloudy:
      if (dark) drawMoon(fb, ox + 11.5f, oy + 5, 5.2f, true);
      else drawSun(fb, ox + 12, oy + 6, 3.4f, ms);
      drawCloud(fb, ox, oy + 6, 1.0f, kCloud, kCloudDark);
      break;
    case Sky::Cloudy:
      drawCloud(fb, ox + 3, oy + 1, 0.8f, RGB(150, 160, 180), RGB(90, 100, 120));
      drawCloud(fb, ox, oy + 5, 1.05f, kCloud, kCloudDark);
      break;
    case Sky::Fog: {
      drawCloud(fb, ox + 1, oy - 1, 0.95f, RGB(185, 190, 205), RGB(110, 115, 135));
      // two wavy mist bands drifting slowly sideways
      float drift = (ms % 4000) / 4000.0f * 2 * kPi;
      for (int band = 0; band < 2; band++) {
        float y0 = oy + 12.0f + band * 4.5f;
        float px = 0, py = 0;
        for (int i = 0; i <= 16; i++) {
          float x = ox + 1 + band * 2 + i * (band ? 0.85f : 1.0f);
          float y = y0 + 0.75f * sinf(i * 0.5f + drift + band * 2.0f);
          if (i) fb.line(px, py, x, y, 1.0f, RGB(150, 165, 190), band ? 0.75f : 1.0f);
          px = x; py = y;
        }
      }
      break;
    }
    case Sky::Rain: {
      drawCloud(fb, ox, oy, 1.05f, RGB(170, 180, 200), RGB(90, 100, 125));
      float fall = (ms % 900) / 900.0f * 3.0f;  // drops slide down
      for (int i = 0; i < 3; i++) {
        float dx = ox + 4.5f + i * 4.5f, dy = oy + 12 + fall + (i % 2) * 1.5f;
        fb.line(dx + 1.0f, dy, dx, dy + 3.2f, 1.7f, kRain);
      }
      break;
    }
    case Sky::Storm:
      drawCloud(fb, ox, oy, 1.05f, RGB(130, 135, 155), RGB(70, 75, 95));
      fb.triangle(ox + 10.5f, oy + 9, ox + 5.5f, oy + 15, ox + 9.5f, oy + 15, kBolt);
      fb.triangle(ox + 8, oy + 14.2f, ox + 12, oy + 14.2f, ox + 6.5f, oy + 20, kBolt);
      break;
    case Sky::Snow:
      drawCloud(fb, ox, oy, 1.05f, kCloud, kCloudDark);
      for (int i = 0; i < 3; i++) fb.disc(ox + 4.5f + i * 4.5f, oy + 14.5f + (i % 2) * 2, 1.3f, kSnow);
      break;
  }
}



// ------------------------------------------------------------- background
// Drawn first, so the ring, icons and numbers all sit on top of it.
// Everything is a pure function of the millisecond clock, so the simulator
// can render any moment exactly.

inline uint32_t hash32(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
  return x;
}
inline float h01(uint32_t x) { return (hash32(x) & 0xFFFFFF) / 16777216.0f; }

// Keep background art inside the ring (pixels 4..59).
inline bool inner(float x, float y) { return x >= 4 && x < 60 && y >= 4 && y < 60; }

void drawStars(Framebuffer &fb, uint32_t ms) {
  static const RGB tints[3] = {RGB(255, 255, 255), RGB(170, 195, 255), RGB(255, 225, 175)};
  for (uint32_t i = 0; i < 28; i++) {
    int x = 5 + (int)(h01(i * 5 + 1) * 54);
    int y = 5 + (int)(h01(i * 5 + 2) * 54);
    float base = 0.25f + 0.45f * h01(i * 5 + 3);
    float rate = 0.4f + 1.6f * h01(i * 5 + 4);
    float tw = 0.55f + 0.45f * sinf(ms * 0.001f * rate * 2 * kPi + i * 1.7f);
    RGB c = tints[hash32(i * 5 + 5) % 3];
    fb.set(x, y, scale(c, base * tw));
  }
}

// About one meteor every 15-30 s, streaking diagonally downward for ~0.8 s.
void drawMeteor(Framebuffer &fb, uint32_t ms) {
  const uint32_t cycle = 14000;
  uint32_t idx = ms / cycle, t = ms % cycle;
  uint32_t k = idx * 13 + 7;
  if (h01(k) > 0.55f) return;                       // no meteor this cycle
  const uint32_t dur = 800;
  uint32_t start = (uint32_t)(h01(k + 1) * (cycle - dur));
  if (t < start || t >= start + dur) return;
  float p = (t - start) / (float)dur;
  bool toLeft = h01(k + 2) < 0.5f;
  float ang = (0.12f + 0.22f * h01(k + 3));         // 7-20 degrees below horizontal
  float dx = cosf(ang) * (toLeft ? -1 : 1), dy = sinf(ang);
  // Cross the open band between the icons and the temperature bar.
  float x0 = toLeft ? 50 + h01(k + 4) * 8 : 6 + h01(k + 4) * 8;
  float y0 = 23 + h01(k + 5) * 3;
  float travel = 44;
  float hx = x0 + dx * travel * p, hy = y0 + dy * travel * p;
  float fade = p < 0.12f ? p / 0.12f : 1.0f - (p - 0.12f) / 0.88f * 0.85f;  // flash on, fade out
  const int tail = 13;
  for (int i = tail; i >= 0; i--) {
    float x = hx - dx * i * 0.9f, y = hy - dy * i * 0.9f;
    if (!inner(x, y)) continue;
    float u = i / (float)tail;
    float a = fade * (1.0f - u) * (1.0f - u * 0.3f);
    RGB c = i == 0 ? RGB(255, 255, 255) : mix(RGB(255, 255, 255), RGB(70, 110, 255), u);
    fb.blend((int)floorf(x), (int)floorf(y), c, a);
  }
  // soft glow around the head
  if (inner(hx, hy)) fb.disc(hx, hy, 0.9f, RGB(200, 220, 255), 0.35f * fade);
}

// A small flock (1-3 birds) crosses the sky every half minute or so.
void drawBirds(Framebuffer &fb, uint32_t ms) {
  const uint32_t cycle = 28000;
  uint32_t idx = ms / cycle, t = ms % cycle;
  uint32_t k = idx * 17 + 3;
  if (h01(k) > 0.7f) return;
  const uint32_t dur = 9000 + (uint32_t)(h01(k + 1) * 4000);
  uint32_t start = (uint32_t)(h01(k + 2) * (cycle - dur - 1200));
  int n = 1 + (int)(h01(k + 3) * 3);
  bool toLeft = h01(k + 4) < 0.5f;
  float yBase = 8 + h01(k + 5) * 40;
  static const RGB body(235, 240, 255), beak(255, 150, 30);
  for (int b = 0; b < n; b++) {
    int32_t tb = (int32_t)t - (int32_t)start - b * 450;  // each bird a little behind
    if (tb < 0 || tb >= (int32_t)dur) continue;
    float p = tb / (float)dur;
    float x = toLeft ? 66 - p * 72 : -2 + p * 72;
    float y = yBase + (b % 2 ? 3 : -2) * (b > 0) + 1.3f * sinf(p * 2 * kPi * 2 + b);
    int frame = ((tb / 130) + b) % 6;               // flap, flap, glide
    int wing = frame < 4 ? (frame == 0 ? -1 : frame == 2 ? 1 : 0) : -1;
    int cx = (int)floorf(x), cy = (int)floorf(y);
    auto px = [&](int ox, int oy, RGB c) { if (inner(cx + ox, cy + oy)) fb.set(cx + ox, cy + oy, c); };
    px(0, 0, body);                                 // body
    px(-1, 0, body); px(1, 0, body);
    px(-2, wing, body); px(2, wing, body);          // wing tips
    px(toLeft ? -3 : 3, 0, beak);                   // beak leads the way
    if (wing == -1) { px(-1, -1, body); px(1, -1, body); }
  }
}

// ------------------------------------------------------- forecast screen icons
// Small (9x8) versions of the weather icons for the 7-day list.
void drawMiniIcon(Framebuffer &fb, float ox, float oy, Sky sky) {
  const RGB cloud(205, 215, 230), shade(120, 130, 150), dark(140, 145, 165), darkShade(75, 80, 100);
  switch (sky) {
    case Sky::Clear:
      for (int i = 0; i < 8; i++) {
        float a = i * kPi / 4;
        fb.line(ox + 4.5f + cosf(a) * 3.0f, oy + 4 + sinf(a) * 3.0f, ox + 4.5f + cosf(a) * 3.9f, oy + 4 + sinf(a) * 3.9f,
                0.9f, kSun, 0.85f);
      }
      fb.disc(ox + 4.5f, oy + 4, 2.1f, kSun);
      break;
    case Sky::PartlyCloudy:
      fb.disc(ox + 6.0f, oy + 2.6f, 2.0f, kSun);
      drawCloud(fb, ox - 0.5f, oy + 2.3f, 0.5f, cloud, shade);
      break;
    case Sky::Cloudy:
      drawCloud(fb, ox - 0.3f, oy + 1.2f, 0.58f, cloud, shade);
      break;
    case Sky::Fog:
      for (int i = 0; i < 3; i++) fb.line(ox + 0.5f + (i % 2), oy + 1.5f + i * 2.5f, ox + 8.5f - (i % 2), oy + 1.5f + i * 2.5f, 1.0f, RGB(160, 170, 190));
      break;
    case Sky::Rain:
      drawCloud(fb, ox - 0.3f, oy + 0.4f, 0.52f, RGB(175, 185, 205), RGB(90, 100, 125));
      for (int i = 0; i < 3; i++) fb.line(ox + 2.0f + i * 2.5f + 0.6f, oy + 5.6f, ox + 2.0f + i * 2.5f, oy + 7.6f, 1.0f, kRain);
      break;
    case Sky::Storm:
      drawCloud(fb, ox - 0.3f, oy + 0.4f, 0.52f, dark, darkShade);
      fb.triangle(ox + 5.2f, oy + 4.2f, ox + 2.8f, oy + 6.6f, ox + 4.8f, oy + 6.6f, kBolt);
      fb.triangle(ox + 4.0f, oy + 6.2f, ox + 6.0f, oy + 6.2f, ox + 3.6f, oy + 8.6f, kBolt);
      break;
    case Sky::Snow:
      drawCloud(fb, ox - 0.3f, oy + 0.4f, 0.52f, cloud, shade);
      for (int i = 0; i < 3; i++) fb.set((int)(ox + 2 + i * 2.5f), (int)(oy + 6 + (i % 2)), kSnow);
      break;
  }
}
}  // namespace

// ---------------------------------------------------------------- public API
// Rain icon when rain is likely enough to matter:
//  - a chance of rain of kRainChance % or more (peak hourly chance for the day), or
//  - real rain in the forecast code (61-67 rain, 80-82 showers).
// Drizzle codes (51-57) alone count as cloudy: they are often a stray hour of mist.
static const int kRainChance = 30;

Sky skyFromWmo(int code, int precip) {
  if (code >= 95) return Sky::Storm;
  bool snow = (code >= 71 && code <= 77) || code == 85 || code == 86;
  if (snow) return Sky::Snow;
  bool rain = (code >= 61 && code <= 67) || (code >= 80 && code <= 82);
  if (rain || precip >= kRainChance) return Sky::Rain;
  if (code == 0) return Sky::Clear;
  if (code <= 2) return Sky::PartlyCloudy;
  if (code == 45 || code == 48) return Sky::Fog;
  return Sky::Cloudy;  // 3 overcast, 51-57 drizzle, anything else
}

// Copies a foreground layer onto the frame with a 1 px black outline around
// it, so text and icons stay readable over the holiday backgrounds.
static void overlayOutlined(Framebuffer &fb, const Framebuffer &layer, float outline = 0.85f) {
  // One 64-bit mask per row of "solid" pixels; the outline is that mask grown
  // by one pixel in every direction, minus the solid pixels themselves.
  // Working on bits keeps this cheap enough to run several times a frame.
  static uint8_t on[64 * 64];
  uint64_t solid[64];
  int y0 = 64, y1 = -1;
  for (int y = 0; y < 64; y++) {
    uint64_t row = 0;
    for (int x = 0; x < 64; x++) {
      RGB c = layer.get(x, y);
      uint8_t m = c.r > c.g ? c.r : c.g;
      if (c.b > m) m = c.b;
      on[y * 64 + x] = m;
      if (m >= 40) row |= 1ULL << x;
      if (m && y < y0) y0 = y;
      if (m) y1 = y;
    }
    solid[y] = row;
  }
  if (y1 < 0) return;
  if (outline > 0)
    for (int y = (y0 > 0 ? y0 - 1 : 0); y <= (y1 < 63 ? y1 + 1 : 63); y++) {
      uint64_t grown = 0;
      for (int dy = -1; dy <= 1; dy++) {
        int ny = y + dy;
        if (ny < 0 || ny > 63) continue;
        uint64_t r = solid[ny];
        grown |= r | (r << 1) | (r >> 1);
      }
      uint64_t edge = grown & ~solid[y];
      while (edge) {
        int x = __builtin_ctzll(edge);
        edge &= edge - 1;
        fb.blend(x, y, RGB(0, 0, 0), outline);
      }
    }
  for (int y = y0; y <= y1; y++)
    for (int x = 0; x < 64; x++) {
      uint8_t m = on[y * 64 + x];
      if (!m) continue;
      fb.blend(x, y, layer.get(x, y), m >= 40 ? 1.0f : m / 40.0f);
    }
}

// Ring colour at a minute of the day: the segment colour, blended over half
// an hour centred on each change (wake, sunrise, sunset, bed).
static RGB ringColorAt(const Schedule &sch, float minute) {
  const float kBlend = 30.0f;
  int si = sch.segmentAt(((int)minute + 1440) % 1440);
  RGB col = si >= 0 ? sch.segments[si].color : RGB(60, 60, 60);
  for (int i = 0; i < sch.numSegments; i++) {
    const Segment &sg = sch.segments[i];
    if (sg.startMin == sg.endMin) continue;  // empty (e.g. sun up before wake time)
    float d = minute - sg.startMin;
    while (d > 720) d -= 1440;
    while (d < -720) d += 1440;
    if (fabsf(d) < kBlend / 2) {
      int prev = sch.segmentAt((sg.startMin - 1 + 1440) % 1440);
      RGB from = prev >= 0 ? sch.segments[prev].color : col;
      float u = (d + kBlend / 2) / kBlend;
      u = u * u * (3 - 2 * u);  // smooth
      return mix(from, sg.color, u);
    }
  }
  return col;
}

// temperatures as text; 100-199 use a narrow "1" so triple digits fit
static void tempText(char *buf, size_t n, float f) {
  int v = (int)lroundf(f);
  if (v >= 100 && v < 200) snprintf(buf, n, "|%02d", (v - 100) % 100);
  else snprintf(buf, n, "%d", v);
}

void renderClock(Framebuffer &fb, const ClockState &st, const Schedule &base) {
  const bool ringing = st.alarm != AlarmPhase::Off;
  if (!gRing.ready) gRing.build();
  const Schedule sch = st.sunKnown ? base.withSun(st.sunriseMin, st.sunsetMin) : base;
  fb.clear();

  int nowMin = st.hour * 60 + st.minute;
  bool darkSky = st.skyOverride >= 0 ? st.skyOverride == 1
                                    : st.timeValid && (nowMin < sch.sunriseMin || nowMin >= sch.sunsetMin);
  Season season = Season::None;
  if (st.timeValid) {
    season = st.seasonOverride >= 0 ? (Season)st.seasonOverride
                                    : seasonFor(st.year, st.month, st.day, st.birthMonth, st.birthDay);
    SeasonContext sc{st.millis, darkSky, st.year, st.month, st.day, nowMin, st.birthYear, ringing};
    if (!drawSeason(fb, season, sc)) {
      if (darkSky) { drawStars(fb, st.millis); drawMeteor(fb, st.millis); }
      else drawBirds(fb, st.millis);
    }
  }


  // ---- ring: constant colours, gently pulsing while the alarm rings
  float ringK = ringing ? 0.65f + 0.35f * sinf(st.millis / 1000.0f * 2 * kPi * 0.8f) : 0.9f;
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      uint8_t c = gRing.cov[y * 64 + x];
      if (!c) continue;
      float t = gRing.t16[y * 64 + x] / 65535.0f;
      float minute = fmodf(t * 1440.0f + 720.0f, 1440.0f);
      fb.blend(x, y, scale(ringColorAt(sch, minute), ringK), c / 255.0f);
    }



  // ---- foreground: weather, date and hour labels, each with a black outline
  static Framebuffer layer;
  // Weather: the icon with today's high and low stacked beside it, the
  // pair centred across the face.
  char hiTxt[8] = "", loTxt[8] = "";
  tempText(hiTxt, sizeof(hiTxt), st.tempHigh);
  tempText(loTxt, sizeof(loTxt), st.tempLow);
  const int colW = 4 + (textWidth(hiTxt) > textWidth(loTxt) ? textWidth(hiTxt) : textWidth(loTxt));
  const int wxBlock = 32 - (18 + 3 + colW) / 2;
  // Two arrangements. Normally the weather sits in the upper part of the face
  // and the date in the lower part, spread evenly around the hands' centre.
  // When something takes the bottom (the ringing alarm's icon, the menorah,
  // the birthday age) everything moves up: the weather to the top and the
  // date just under the centre, leaving the bottom clear for it.
  const bool bottomArt = ringing || season == Season::Hanukkah || (season == Season::Birthday && st.birthYear > 0);
  const int iconX = wxBlock, iconY = bottomArt ? 10 : 13;  // weather icon, 18 x 18
  // rows 2-9: the themes' garlands (and the current hour's number, midday)
  const int tempY = iconY + 1;
  const int dateY = bottomArt ? 37 : 47;
  // what's on the face; the hour numbers stay clear of boxes 3 and up
  struct Box { int x0, y0, x1, y1; };
  Box busy[7] = {};
  int nBusy = 0;
  busy[nBusy++] = {iconX, iconY, iconX + 18, iconY + 18};
  busy[nBusy++] = {iconX + 21, tempY + 1, iconX + 21 + colW, tempY + 15};  // high and low
  busy[nBusy++] = {14, dateY, 50, dateY + 5};
  int alarmX = 32, alarmY = 54;              // themed alarm icon, bottom middle
  if (ringing) busy[nBusy++] = {alarmX - 9, alarmY - 8, alarmX + 9, alarmY + 7};
  // themes with something fixed at the bottom (the menorah, the birthday age)
  else if (season == Season::Hanukkah || (season == Season::Birthday && st.birthYear > 0))
    busy[nBusy++] = {18, 46, 46, 60};

  // weather icon
  if (st.weatherValid) {
    layer.clear();
    drawWeatherIcon(layer, iconX, iconY, st, darkSky);
    overlayOutlined(fb, layer, 0.6f);
  }

  layer.clear();
  if (st.weatherValid) {
    // today's high and low beside the icon: warm up-arrow over cool down-arrow
    const RGB up(255, 150, 70), down(90, 170, 255);
    int cx = iconX + 21, hy = iconY + 3, ly = iconY + 10;
    layer.set(cx + 1, hy + 1, up); layer.hline(cx, hy + 2, 3, up);
    drawText(layer, cx + 4, hy, hiTxt, tempColor(st.tempHigh));
    layer.hline(cx, ly + 2, 3, down); layer.set(cx + 1, ly + 3, down);
    drawText(layer, cx + 4, ly, loTxt, tempColor(st.tempLow));
  }

  if (st.timeValid) {
    // day and date
    static const char *kDays[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    char date[8];
    snprintf(date, sizeof(date), "%d/%d", st.month, st.day);
    const char *dayName = kDays[(st.weekday % 7 + 7) % 7];
    int dw = textWidth(dayName) + 4 + textWidth(date);
    int dx = 32 - dw / 2;
    dx = drawText(layer, dx, dateY, dayName, RGB(255, 175, 70)) - 1 + 4;
    drawText(layer, dx, dateY, date, RGB(185, 185, 200));

    // the current hour's number (1-12) on the ring, in place of its mark,
    // tinted like the 24-hour hand with the colour of this part of the day
    {
      int h = st.hour;
      char lb[4];
      hourLabel(h, lb, sizeof(lb));
      float x, y;
      numPoint(h, x, y);
      // the ringing alarm icon, the menorah and the birthday age sit over the
      // bottom of the ring: leave the number out if one would cover it
      bool covered = false;
      for (int b = 3; b < nBusy; b++)
        if (x + 3 > busy[b].x0 && x - 3 < busy[b].x1 && y + 3 > busy[b].y0 && y - 3 < busy[b].y1) covered = true;
      int si = sch.segmentAt((st.hour * 60 + st.minute) % 1440);
      RGB seg = si >= 0 ? sch.segments[si].color : RGB(200, 200, 200);
      if (!covered) drawTextCentered(layer, x, y, lb, mix(seg, RGB(255, 255, 255), 0.35f));
    }
  }
  overlayOutlined(fb, layer);

  // ---- analog hands, from the centre of the ring
  //  * 24-hour hand: points at now on the ring (noon up, midnight down), its
  //    tip just inside the ring, tinted with the colour of the part of the day
  //  * minute hand: an ordinary minute hand (0 at the top), thinner and white
  // Both antialiased, drawn on top of the weather, date and hour number with
  // a dark outline that cuts them cleanly out of whatever they cross (under
  // the weather they were lost behind the cloud).
  if (st.timeValid) {
    const float cx = 32.0f, cy = 32.0f;
    float sec = st.second + st.msOfSecond / 1000.0f;
    float minutes = st.minute + sec / 60.0f;
    float hours = st.hour + minutes / 60.0f;
    float tipX, tipY;
    ringPoint(hourToT(hours), 9.5f, tipX, tipY);  // direction to now on the ring
    // a short tail behind the centre, like a real hand
    float dx = tipX - cx, dy = tipY - cy, len = sqrtf(dx * dx + dy * dy);
    float ux = dx / len, uy = dy / len;
    // short hour hand, long minute hand, as on an ordinary clock (the hour
    // hand still aims at its true spot on the rounded-square ring)
    const float hLen = 13.0f;
    tipX = cx + ux * hLen;
    tipY = cy + uy * hLen;
    float ma = minutes / 60.0f * 2 * kPi;
    float mx = sinf(ma), my = -cosf(ma);
    const float mLen = 22.0f;  // reaches nearly to the ring
    int si = sch.segmentAt(((int)(hours * 60)) % 1440);
    RGB seg = si >= 0 ? sch.segments[si].color : RGB(200, 200, 200);
    RGB hourCol = mix(seg, RGB(255, 255, 255), 0.35f);
    RGB minCol(240, 242, 250);
    // outlines first
    fb.line(cx - ux * 3, cy - uy * 3, tipX, tipY, 4.4f, RGB(0, 0, 0), 0.75f);
    fb.line(cx - mx * 3, cy - my * 3, cx + mx * mLen, cy + my * mLen, 3.4f, RGB(0, 0, 0), 0.75f);
    // 24-hour hand (under the minute hand)
    fb.line(cx - ux * 3, cy - uy * 3, tipX, tipY, 2.4f, hourCol);
    // minute hand
    fb.line(cx - mx * 3, cy - my * 3, cx + mx * mLen, cy + my * mLen, 1.4f, minCol);
    // hub
    fb.disc(cx, cy, 2.3f, RGB(0, 0, 0), 0.8f);
    fb.disc(cx, cy, 1.5f, hourCol);
  }

  // ---- alarm: a themed icon shaking at the bottom, with the mic level under it
  if (ringing) {
    layer.clear();
    drawAlarmIcon(layer, season, alarmX, alarmY, st.millis, st.birthYear ? st.year - st.birthYear : 0);
    if (st.alarm == AlarmPhase::Listening || st.micLevel > 0.02f) {
      int lw = (int)lroundf(fminf(1.0f, st.micLevel) * 16);
      layer.hline(alarmX - 8, alarmY + 7, 16, RGB(25, 60, 35));   // row 61, just inside the ring
      layer.hline(alarmX - 8, alarmY + 7, lw, RGB(40, 230, 90));
    }
    overlayOutlined(fb, layer, 0.7f);
  }

  // ---- lightning on thunder mornings: wash the panel toward blue-white
  if (st.flash > 0.02f) {
    float a = st.flash * 0.75f;
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 64; x++) fb.blend(x, y, RGB(210, 225, 255), a * (fb.get(x, y) == RGB() ? 0.55f : 0.35f));
  }
}

// ------------------------------------------------------------ forecast screen
// Seven rows of 9 px: day, icon, low, a bar placing the day's range within
// the week's, high. Today's row is highlighted.
// Temperature as text for the narrow forecast columns: 100-199 use a
// 1-pixel "1" so triple digits fit the same space as two.
void renderForecast(Framebuffer &fb, const ClockState &st) {
  fb.clear();
  if (st.forecastDays <= 0) return;
  static const char *kDays[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  int n = st.forecastDays > 7 ? 7 : st.forecastDays;
  float wkLo = 1e9f, wkHi = -1e9f;
  for (int i = 0; i < n; i++) {
    wkLo = fminf(wkLo, st.forecast[i].low);
    wkHi = fmaxf(wkHi, st.forecast[i].high);
  }
  if (wkHi - wkLo < 1) wkHi = wkLo + 1;
  bool wideLow = false;
  for (int i = 0; i < n; i++) wideLow |= lroundf(st.forecast[i].low) >= 100;
  // leaves room for triple-digit highs; a (rare) triple-digit low shifts the bar right
  const int barX0 = wideLow ? 34 : 32, barX1 = 48;
  for (int i = 0; i < n; i++) {
    const ForecastDay &d = st.forecast[i];
    int y0 = 1 + i * 9;
    char buf[8];
    const char *dn = kDays[(d.weekday % 7 + 7) % 7];
    RGB dc = i == 0 ? RGB(255, 200, 100) : RGB(220, 140, 60);
    drawText(fb, 1, y0 + 2, dn, dc);
    if (i == 0) fb.hline(1, y0 + 8, textWidth(dn), dc);  // today, at the top: underlined
    drawMiniIcon(fb, 13, y0, d.sky);
    tempText(buf, sizeof(buf), d.low);
    int lx = (wideLow ? 32 : 30) - textWidth(buf);
    drawText(fb, lx, y0 + 2, buf, tempColor(d.low));
    // weekly range bar: dim track, coloured span for this day
    fb.hline(barX0, y0 + 4, barX1 - barX0 + 1, RGB(35, 35, 45));
    int a = barX0 + (int)lroundf((d.low - wkLo) / (wkHi - wkLo) * (barX1 - barX0));
    int b = barX0 + (int)lroundf((d.high - wkLo) / (wkHi - wkLo) * (barX1 - barX0));
    if (b <= a) b = a + 1;
    for (int x = a; x <= b; x++) {
      float f = wkLo + (wkHi - wkLo) * (x - barX0) / (float)(barX1 - barX0);
      RGB c = tempColor(f);
      fb.set(x, y0 + 4, c);
      fb.set(x, y0 + 3, scale(c, 0.45f));
      fb.set(x, y0 + 5, scale(c, 0.45f));
    }
    tempText(buf, sizeof(buf), d.high);
    drawText(fb, 63 - textWidth(buf), y0 + 2, buf, tempColor(d.high));
  }
}

// The clock and the forecast are stacked on one tall strip, with a short
// panel between them showing the current temperature: clock (rows 0-63),
// temperature (kGapH rows), forecast. Every minute from :30 to :45 the strip
// scrolls smoothly up to the forecast, the temperature passing through the
// middle on the way, and back down the same way.
namespace {
const int kGapH = 24;
const float kScrollS = 1.6f;  // the whole scroll, one way
float easeInOut(float p) { return p < 0.5f ? 4 * p * p * p : 1 - powf(-2 * p + 2, 3) / 2; }
// strip position (rows scrolled) u seconds into the trip
float stripPos(float u) {
  if (u <= 0) return 0;
  if (u >= kScrollS) return 64 + kGapH;
  return easeInOut(u / kScrollS) * (64 + kGapH);
}
float forecastPos(const ClockState &st, const Schedule &sch) {
  if (!st.timeValid || st.forecastDays <= 0 || st.alarm != AlarmPhase::Off) return 0;
  if (sch.isNight(st.hour * 60 + st.minute)) return 0;
  const float kShowAt = 30, kShowFor = 15;  // seconds
  float s = st.second + st.msOfSecond / 1000.0f;
  if (s < kShowAt || s >= kShowAt + kShowFor) return 0;
  return fminf(stripPos(s - kShowAt), stripPos(kShowAt + kShowFor - s));
}

void renderNowTemp(Framebuffer &fb, const ClockState &st) {
  fb.clear();
  if (!st.weatherValid) return;
  char buf[8];
  snprintf(buf, sizeof(buf), "%d", (int)lroundf(st.tempNow));
  RGB tc = tempColor(st.tempNow);
  int w = textWidth(buf, 2) + 1 + textWidth("*");
  int x = 32 - w / 2, y = (kGapH - 10) / 2;
  x = drawText(fb, x, y, buf, tc, 2);
  drawText(fb, x - 1, y, "*", tc);
}
}  // namespace

float forecastSlide(const ClockState &st, const Schedule &sch) {
  return forecastPos(st, sch) / (64.0f + kGapH);
}

void renderScreen(Framebuffer &fb, const ClockState &st, const Schedule &sch) {
  float pos = forecastPos(st, sch);
  if (pos <= 0) { renderClock(fb, st, sch); return; }
  if (pos >= 64 + kGapH) { renderForecast(fb, st); return; }
  static Framebuffer clockFb, nowFb, fcFb;
  int off = (int)lroundf(pos);
  if (off < 64) renderClock(clockFb, st, sch);
  renderNowTemp(nowFb, st);
  if (off + 64 > 64 + kGapH) renderForecast(fcFb, st);
  for (int y = 0; y < 64; y++) {
    int sy = y + off;
    for (int x = 0; x < 64; x++) {
      RGB c = sy < 64 ? clockFb.get(x, sy) : sy < 64 + kGapH ? nowFb.get(x, sy - 64) : fcFb.get(x, sy - 64 - kGapH);
      fb.set(x, y, c);
    }
  }
}

}  // namespace cc
