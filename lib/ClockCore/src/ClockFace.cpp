// ClockFace.cpp -- 24-hour rounded-square ring + weather + temperature bar.
//
// Layout (64x64):
//   outer edge   1 px black frame, then a 2 px rounded-square ring = 24 hours,
//                noon at top, clockwise,
//                midnight at bottom. Coloured by schedule segment, white
//                pointer = now. Hour ticks just inside; schedule hours labelled.
//   top-left     weather icon (18x18)
//   top-right    current temperature, coloured hot/cold
//   middle       low..high bar with a pointer at the current temperature
//   bottom       small digital time
#include "ClockFace.h"
#include "Font3x5.h"
#include <stdio.h>

namespace cc {

// ----------------------------------------------------------------- ring path
// Rounded square centred on (32,32). h = half size of the centre line,
// r = corner radius. Parameter t runs 0..1 clockwise starting at top centre.
namespace {

const float kCx = 32.0f, kCy = 32.0f;
const float kRingH = 30.0f;  // centre line 2 px in -> ring on pixels 1-2, pixel 0 left black for the pointer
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

void drawBell(Framebuffer &fb, int ox, int oy, uint32_t ms) {
  float tilt = ((ms / 180) % 2) ? 0.9f : -0.9f;
  RGB gold(255, 200, 0), shine(255, 240, 150);
  float cx = ox + 9 + tilt, top = oy + 3;
  fb.disc(cx, top + 0.5f, 1.2f, gold);
  fb.disc(cx, top + 6, 4.6f, gold);
  fb.triangle(cx - 4.6f, top + 6, cx + 4.6f, top + 6, cx - 7, top + 12.5f, gold);
  fb.triangle(cx + 4.6f, top + 6, cx + 7, top + 12.5f, cx - 7, top + 12.5f, gold);
  fb.line(cx - 7.5f, top + 12.8f, cx + 7.5f, top + 12.8f, 1.4f, gold);
  fb.disc(cx - tilt * 1.5f, top + 14.8f, 1.6f, shine);
  fb.line(cx - 2.2f, top + 4, cx - 3.2f, top + 9, 1.0f, shine, 0.7f);
  // ringing waves
  if ((ms / 360) % 2) {
    fb.line(ox + 0.5f, oy + 5, ox + 0.5f, oy + 10, 1, RGB(255, 120, 0));
    fb.line(ox + 17.5f, oy + 5, ox + 17.5f, oy + 10, 1, RGB(255, 120, 0));
  }
}

void drawMic(Framebuffer &fb, int ox, int oy, float level) {
  RGB body(230, 230, 240), green(40, 230, 90);
  fb.disc(ox + 9, oy + 4.5f, 3.2f, body);
  fb.fillRect(ox + 6, oy + 4, 7, 6, body);
  fb.disc(ox + 9, oy + 9.5f, 3.2f, body);
  fb.line(ox + 4, oy + 9, ox + 4, oy + 10.5f, 1, body);
  fb.line(ox + 14, oy + 9, ox + 14, oy + 10.5f, 1, body);
  fb.line(ox + 4.5f, oy + 12, ox + 13.5f, oy + 12, 1, body);
  fb.line(ox + 9, oy + 13, ox + 9, oy + 15.5f, 1, body);
  fb.line(ox + 6, oy + 16, ox + 12, oy + 16, 1, body);
  // level bar under the mic
  int w = (int)(level * 18 + 0.5f);
  if (w > 18) w = 18;
  fb.fillRect(ox, oy + 18, 18, 1, RGB(25, 50, 30));
  fb.fillRect(ox, oy + 18, w, 1, green);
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

void renderClock(Framebuffer &fb, const ClockState &st, const Schedule &base) {
  if (!gRing.ready) gRing.build();
  const Schedule sch = st.sunKnown ? base.withSun(st.sunriseMin, st.sunsetMin) : base;
  fb.clear();

  int nowMinBg = st.hour * 60 + st.minute;
  bool darkSky = st.skyOverride >= 0 ? st.skyOverride == 1
                                    : st.timeValid && (nowMinBg < sch.sunriseMin || nowMinBg >= sch.sunsetMin);
  if (st.timeValid) {
    // Holiday theme if today has one, otherwise the everyday sky.
    Season season = st.seasonOverride >= 0 ? (Season)st.seasonOverride : seasonFor(st.year, st.month, st.day);
    SeasonContext sc{st.millis, darkSky, st.year, st.month, st.day, st.hour * 60 + st.minute};
    if (!drawSeason(fb, season, sc)) {
      if (darkSky) { drawStars(fb, st.millis); drawMeteor(fb, st.millis); }
      else drawBirds(fb, st.millis);
    }
  }

  int nowMin = st.hour * 60 + st.minute;
  float nowHours = st.hour + st.minute / 60.0f + st.second / 3600.0f;
  int curSeg = st.timeValid ? sch.segmentAt(nowMin) : -1;
  bool ringing = st.alarm != AlarmPhase::Off;

  // ---- ring
  float pulse = ringing ? 0.55f + 0.45f * sinf(st.millis / 1000.0f * 2 * kPi * 1.5f) : 1.0f;
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      uint8_t c = gRing.cov[y * 64 + x];
      if (!c) continue;
      float t = gRing.t16[y * 64 + x] / 65535.0f;
      float hrs = t * 24.0f + 12.0f;
      int m = ((int)(hrs * 60.0f)) % (24 * 60);
      int si = sch.segmentAt(m);
      RGB col = si >= 0 ? sch.segments[si].color : RGB(60, 60, 60);
      float k = (si == curSeg) ? 1.0f : 0.38f;
      if (ringing) k = pulse;
      fb.blend(x, y, scale(col, k), c / 255.0f);
    }

  // ---- hour ticks (inside the ring)
  for (int h = 0; h < 24; h++) {
    float x, y;
    bool major = (h % 6 == 0);
    ringPoint(hourToT((float)h), 2.0f, x, y);
    fb.blend((int)floorf(x), (int)floorf(y), RGB(110, 110, 110), major ? 1.0f : 0.6f);
    if (major) {
      ringPoint(hourToT((float)h), 3.0f, x, y);
      fb.blend((int)floorf(x), (int)floorf(y), RGB(110, 110, 110), 0.8f);
    }
  }

  // ---- sunrise / sunset: a gold half-sun resting on the inside of the ring
  auto sunMark = [&](int minuteOfDay) {
    float t = hourToT(minuteOfDay / 60.0f);
    float cx, cy;
    ringPoint(t, 2.3f, cx, cy);             // sits on the ring's inner edge
    fb.disc(cx, cy, 1.8f, RGB(255, 185, 20));
    fb.disc(cx, cy, 0.8f, RGB(255, 240, 150));
  };
  sunMark(sch.sunriseMin);
  sunMark(sch.sunsetMin);

  // ---- hour labels: schedule boundaries + noon
  // Each label sits on the whole-hour tick at or before its colour change,
  // so a change that falls mid-hour (sunset at 5:39) visibly comes after
  // its "5" label.
  // If that spot would cover other text (the date line in summer, say), the
  // label slides along the ring to the nearest clear spot.
  struct Box { int x0, y0, x1, y1; };
  static const Box kBusy[] = {
    {4, 47, 60, 53},   // day / date / time line
    {9, 40, 56, 46},   // low and high numbers
    {9, 31, 55, 38},   // temperature bar and its pointer
    {9, 9, 30, 30},    // weather icon
    {30, 12, 54, 23},  // current temperature (two digits + degree sign)
  };
  auto clear = [&](float cx, float cy, int w) {
    int x0 = (int)floorf(cx - w / 2.0f + 0.5f), y0 = (int)floorf(cy - 2.5f + 0.5f);
    for (const Box &b : kBusy)
      if (x0 <= b.x1 && x0 + w - 1 >= b.x0 && y0 <= b.y1 && y0 + 4 >= b.y0) return false;
    return true;
  };
  auto label = [&](int minuteOfDay, RGB col) {
    int hour24 = minuteOfDay / 60;
    int h12 = hour24 % 12;
    if (h12 == 0) h12 = 12;
    char buf[4];
    snprintf(buf, sizeof(buf), "%d", h12);
    int w = textWidth(buf);
    float x, y;
    for (int step = 0; step <= 30; step++) {  // try 0, -0.1 h, +0.1 h, -0.2 h ... up to 1.5 h away
      float off = (step % 2 ? -1.0f : 1.0f) * ((step + 1) / 2) * 0.1f;
      ringPoint(hourToT(hour24 + off), 5.0f, x, y);
      if (clear(x, y, w)) break;
      if (step == 30) ringPoint(hourToT((float)hour24), 5.0f, x, y);
    }
    drawTextCentered(fb, x, y, buf, col);
  };
  label(sch.wakeMin, sch.colors[SEG_MORNING]);
  label(sch.sunsetMin, sch.colors[SEG_EVENING]);
  label(sch.bedMin, sch.colors[SEG_SLEEP]);
  label(12 * 60, RGB(150, 150, 150));

  // ---- current-time pointer: a bright white bar cutting across the black
  // frame and the ring, ending in an inward arrow head.
  if (st.timeValid) {
    float t = hourToT(nowHours);
    float ox, oy, ix, iy, lx, ly, rx, ry, tx, ty;
    const RGB white(255, 255, 255);
    ringPoint(t, -1.5f, ox, oy);           // outer frame pixel (row 0)
    ringPoint(t, 2.2f, ix, iy);            // just inside the ring
    fb.line(ox, oy, ix, iy, 2.6f, white);  // ~3 px wide bar
    ringPoint(t - 0.016f, 1.6f, lx, ly);   // arrow head base
    ringPoint(t + 0.016f, 1.6f, rx, ry);
    ringPoint(t, 6.2f, tx, ty);            // arrow tip
    fb.triangle(lx, ly, rx, ry, tx, ty, white);
  }

  // ---- top-left: weather icon, or alarm bell / mic while ringing
  const int iconX = 11, iconY = 11;
  bool dark = darkSky;
  if (st.alarm == AlarmPhase::Ringing) drawBell(fb, iconX, iconY, st.millis);
  else if (st.alarm == AlarmPhase::Listening) drawMic(fb, iconX, iconY, st.micLevel);
  else if (st.weatherValid) drawWeatherIcon(fb, iconX, iconY, st, dark);

  if (st.weatherValid) {
    char buf[8];
    // ---- top-right: current temperature, big
    snprintf(buf, sizeof(buf), "%d", (int)lroundf(st.tempNow));
    RGB tc = tempColor(st.tempNow);
    int w = textWidth(buf, 2);
    int right = (w > 16) ? 54 : 51;   // 3-digit temps shift right, clear of the icon
    int x = right - w;
    drawText(fb, x, 13, buf, tc, 2);
    drawText(fb, x + w + 1, 13, "*", tc);  // degree sign

    // ---- middle: low..high bar with pointer
    const int barX0 = 11, barX1 = 52, barY = 37;
    float lo = st.tempLow, hi = st.tempHigh;
    if (hi - lo < 1) hi = lo + 1;
    for (int bx = barX0; bx <= barX1; bx++) {
      float f = lo + (hi - lo) * (bx - barX0) / (float)(barX1 - barX0);
      RGB c = tempColor(f);
      fb.set(bx, barY, c);
      fb.set(bx, barY + 1, scale(c, 0.55f));
    }
    float u = (st.tempNow - lo) / (hi - lo);
    if (u < 0) u = 0;
    if (u > 1) u = 1;
    float px = barX0 + u * (barX1 - barX0) + 0.5f;
    fb.triangle(px - 2.6f, barY - 5.0f, px + 2.6f, barY - 5.0f, px, barY - 0.4f, RGB(255, 255, 255));
    fb.vline((int)floorf(px), barY - 1, 4, RGB(255, 255, 255));

    snprintf(buf, sizeof(buf), "%d", (int)lroundf(st.tempLow));
    drawText(fb, barX0, barY + 4, buf, tempColor(st.tempLow));
    snprintf(buf, sizeof(buf), "%d", (int)lroundf(st.tempHigh));
    drawText(fb, barX1 + 1 - textWidth(buf), barY + 4, buf, tempColor(st.tempHigh));
  }

  // ---- lightning: wash the whole panel toward blue-white
  if (st.flash > 0.02f) {
    float a = st.flash * 0.75f;
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 64; x++) fb.blend(x, y, RGB(210, 225, 255), a * (fb.get(x, y) == RGB() ? 0.55f : 0.35f));
  }

  // ---- bottom line: day, date and time, e.g. "SUN 12/20 12:30"
  if (st.timeValid) {
    static const char *kDays[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    char date[8], time[8];
    int h12 = st.hour % 12;
    if (h12 == 0) h12 = 12;
    snprintf(date, sizeof(date), "%d/%d", st.month, st.day);
    snprintf(time, sizeof(time), "%d:%02d", h12, st.minute);
    const char *dayName = kDays[(st.weekday % 7 + 7) % 7];
    const int gap = 3;
    int w = textWidth(dayName) + gap + textWidth(date) + gap + textWidth(time);
    int x = 32 - w / 2;
    const int y = 48;
    RGB timeCol = curSeg >= 0 ? mix(sch.segments[curSeg].color, RGB(255, 255, 255), 0.6f) : RGB(200, 200, 200);
    x = drawText(fb, x, y, dayName, RGB(255, 175, 70)) - 1 + gap;
    x = drawText(fb, x, y, date, RGB(185, 185, 200)) - 1 + gap;
    drawText(fb, x, y, time, timeCol);
  }
}

// ------------------------------------------------------------ forecast screen
// Seven rows of 9 px: day, icon, low, a bar placing the day's range within
// the week's, high. Today's row is highlighted.
// Temperature as text for the narrow forecast columns: 100-199 use a
// 1-pixel "1" so triple digits fit the same space as two.
static void tempText(char *buf, size_t n, float f) {
  int v = (int)lroundf(f);
  if (v >= 100 && v < 200) snprintf(buf, n, "|%02d", v - 100);
  else snprintf(buf, n, "%d", v);
}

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
  const int barX0 = 32, barX1 = 48;  // leaves room for triple-digit highs
  for (int i = 0; i < n; i++) {
    const ForecastDay &d = st.forecast[i];
    int y0 = 1 + i * 9;
    if (i == 0) fb.fillRect(0, y0 - 1, 64, 9, RGB(45, 45, 70));  // today
    char buf[8];
    drawText(fb, 1, y0 + 2, kDays[(d.weekday % 7 + 7) % 7], i == 0 ? RGB(255, 190, 90) : RGB(220, 140, 60));
    drawMiniIcon(fb, 13, y0, d.sky);
    tempText(buf, sizeof(buf), d.low);
    drawText(fb, 30 - textWidth(buf), y0 + 2, buf, tempColor(d.low));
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

float forecastSlide(const ClockState &st, const Schedule &sch) {
  if (!st.timeValid || st.forecastDays <= 0 || st.alarm != AlarmPhase::Off) return 0;
  if (sch.isNight(st.hour * 60 + st.minute)) return 0;
  const float kShowAt = 30, kShowFor = 15, kSlide = 0.7f;  // seconds
  float s = st.second + st.msOfSecond / 1000.0f;
  if (s < kShowAt || s >= kShowAt + kShowFor) return 0;
  float in = (s - kShowAt) / kSlide, out = (kShowAt + kShowFor - s) / kSlide;
  float p = fminf(1.0f, fminf(in, out));
  return p < 0 ? 0 : p;
}

void renderScreen(Framebuffer &fb, const ClockState &st, const Schedule &sch) {
  float p = forecastSlide(st, sch);
  if (p <= 0) { renderClock(fb, st, sch); return; }
  if (p >= 1) { renderForecast(fb, st); return; }
  static Framebuffer clockFb, fcFb;
  renderClock(clockFb, st, sch);
  renderForecast(fcFb, st);
  float e = p < 0.5f ? 4 * p * p * p : 1 - powf(-2 * p + 2, 3) / 2;  // ease in-out
  int off = (int)lroundf(e * 64);
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      int sx = x + off;
      fb.set(x, y, sx < 64 ? clockFb.get(sx, y) : fcFb.get(sx - 64, y));
    }
}

}  // namespace cc
