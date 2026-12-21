// Seasons.cpp -- date rules and animated backgrounds for holidays.
#include "Seasons.h"
#include <math.h>
#include <string.h>

namespace cc {

namespace {

const float kPi = 3.14159265f;

// ------------------------------------------------------------------ dates
// Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm).
long dayNumber(int y, int m, int d) {
  y -= m <= 2;
  long era = (y >= 0 ? y : y - 399) / 400;
  long yoe = y - era * 400;
  long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}
int weekday(int y, int m, int d) { return (int)((dayNumber(y, m, d) % 7 + 11) % 7); }  // 0 = Sunday

int daysInMonth(int y, int m) {
  static const int dm[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
  return m == 2 && leap ? 29 : dm[m - 1];
}

// nth (1-based) given weekday of a month, as a day number
long nthWeekday(int y, int m, int wd, int n) {
  int first = weekday(y, m, 1);
  int d = 1 + (wd - first + 7) % 7 + (n - 1) * 7;
  return dayNumber(y, m, d);
}
long lastWeekday(int y, int m, int wd) {
  int last = daysInMonth(y, m);
  int lw = weekday(y, m, last);
  return dayNumber(y, m, last - (lw - wd + 7) % 7);
}

// Western Easter Sunday (anonymous Gregorian algorithm)
long easter(int y) {
  int a = y % 19, b = y / 100, c = y % 100, d = b / 4, e = b % 4, f = (b + 8) / 25, g = (b - f + 1) / 3;
  int h = (19 * a + b - d - g + 15) % 30, i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7;
  int m = (a + 11 * h + 22 * l) / 451;
  int month = (h + l - 7 * m + 114) / 31, day = ((h + l - 7 * m + 114) % 31) + 1;
  return dayNumber(y, month, day);
}

// Hanukkah first evening (sundown) by year, from hebcal.com / chabad.org.
// Add new years here as they are published.
struct HanukkahStart { int y, m, d; };
const HanukkahStart kHanukkah[] = {
  {2025, 12, 14}, {2026, 12, 4}, {2027, 12, 24}, {2028, 12, 12}, {2029, 12, 1}, {2030, 12, 20},
};

// Fiesta San Antonio: 11 days ending on the last Sunday of April
// (matches the published dates: 2026 Apr 16-26, 2027 Apr 15-25, 2028 Apr 20-30).
bool inFiesta(int y, long dn) {
  long end = lastWeekday(y, 4, 0);
  return dn >= end - 10 && dn <= end;
}

// ------------------------------------------------------------------ drawing helpers
inline uint32_t hash32(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
  return x;
}
inline float h01(uint32_t x) { return (hash32(x) & 0xFFFFFF) / 16777216.0f; }

// Background art stays inside the ring (pixels 4..59) and is drawn at
// reduced brightness so the clock face on top stays easy to read.
const float kBg = 0.95f;
// Inside the ring: the 60x60 area within it (rows/columns 2-61), with
// rounded corners following the ring's own curve.
inline bool inner(int x, int y) {
  const float half = 29.5f, r = 6.0f;
  float dx = fabsf(x + 0.5f - 32.0f) - (half - r), dy = fabsf(y + 0.5f - 32.0f) - (half - r);
  if (dx > r || dy > r) return false;
  if (dx < 0 || dy < 0) return true;
  return dx * dx + dy * dy <= r * r;
}
inline void put(Framebuffer &fb, int x, int y, RGB c, float a = 1.0f) {
  if (inner(x, y)) fb.blend(x, y, scale(c, kBg), a);
}

// Sprites: rows of characters, each char picks a colour from a palette
// ('.' = transparent). Drawn centred on (cx, cy).
struct Pal { char ch; RGB c; };
void sprite(Framebuffer &fb, float cx, float cy, const char *const *rows, int nrows, const Pal *pal, int npal,
            float alpha = 1.0f, bool flipX = false) {
  int w = (int)strlen(rows[0]);
  int x0 = (int)floorf(cx - w / 2.0f), y0 = (int)floorf(cy - nrows / 2.0f);
  for (int r = 0; r < nrows; r++)
    for (int c = 0; c < w; c++) {
      char ch = rows[r][flipX ? w - 1 - c : c];
      if (ch == '.') continue;
      for (int p = 0; p < npal; p++)
        if (pal[p].ch == ch) { put(fb, x0 + c, y0 + r, pal[p].c, alpha); break; }
    }
}
#define SPRITE(fb, x, y, rows, pal, ...) sprite(fb, x, y, rows, sizeof(rows) / sizeof(rows[0]), pal, sizeof(pal) / sizeof(pal[0]), ##__VA_ARGS__)

// A particle that drifts down (or up) through the inner area and wraps.
struct Drift { float x, y; };
Drift drift(uint32_t i, float t, float speed, float sway, bool up = false, uint32_t salt = 0) {
  float x0 = 5 + h01(i * 7 + 1 + salt) * 54;
  float ph = h01(i * 7 + 2 + salt) * 70;
  float v = speed * (0.6f + 0.8f * h01(i * 7 + 3 + salt));
  float y = fmodf(ph + t * v, 70.0f) - 5;
  if (up) y = 64 - y;
  float x = x0 + sway * sinf(t * (0.6f + h01(i * 7 + 4 + salt)) + i);
  return {x, y};
}

void stars(Framebuffer &fb, uint32_t ms, int n = 22) {
  for (uint32_t i = 0; i < (uint32_t)n; i++) {
    int x = 5 + (int)(h01(i * 5 + 101) * 54), y = 5 + (int)(h01(i * 5 + 102) * 54);
    float tw = 0.5f + 0.5f * sinf(ms * 0.001f * (0.5f + 1.5f * h01(i * 5 + 103)) * 2 * kPi + i);
    put(fb, x, y, RGB(220, 230, 255), (0.25f + 0.4f * h01(i * 5 + 104)) * tw);
  }
}

// ---- fireworks: a burst every ~0.9 s, each lasting 2 s
void fireworks(Framebuffer &fb, uint32_t ms, const RGB *cols, int ncol) {
  const uint32_t every = 700, life = 2400;
  uint32_t first = ms > life ? (ms - life) / every : 0;
  for (uint32_t k = first; k <= ms / every; k++) {
    uint32_t start = k * every;
    if (ms < start) continue;
    float age = (ms - start) / 1000.0f;
    if (age > life / 1000.0f) continue;
    float cx = 12 + h01(k * 11 + 1) * 40, cy = 12 + h01(k * 11 + 2) * 24;
    RGB col = cols[hash32(k * 11 + 3) % ncol];
    if (age < 0.45f) {  // rocket rising
      float p = age / 0.45f;
      put(fb, (int)cx, (int)(60 - (60 - cy) * p), RGB(255, 220, 150), 0.9f);
      continue;
    }
    float a = age - 0.45f;
    float fade = 1.0f - a / 1.95f;
    int n = 20;
    for (int j = 0; j < n; j++) {
      float ang = j * 2 * kPi / n + h01(k) * 0.4f;
      float r = 14 * (1 - expf(-a * 2.4f));
      float x = cx + cosf(ang) * r, y = cy + sinf(ang) * r + 4 * a * a;  // gravity
      put(fb, (int)floorf(x), (int)floorf(y), mix(col, RGB(255, 255, 255), fade * 0.3f), fade);
      put(fb, (int)floorf(x - cosf(ang)), (int)floorf(y - sinf(ang)), col, fade * 0.6f);  // trail
      put(fb, (int)floorf(x - 2 * cosf(ang)), (int)floorf(y - 2 * sinf(ang)), col, fade * 0.3f);
    }
    if (a < 0.15f) put(fb, (int)cx, (int)cy, RGB(255, 255, 255), 1.0f);
  }
}

void confetti(Framebuffer &fb, float t, const RGB *cols, int ncol, int n, uint32_t salt) {
  for (int i = 0; i < n; i++) {
    Drift d = drift(i, t, 9, 1.5f, false, salt);
    RGB c = cols[hash32(i * 3 + salt) % ncol];
    bool flip = fmodf(t * 4 + i, 2.0f) < 1.0f;  // tumbling
    put(fb, (int)d.x, (int)d.y, c);
    if (flip) put(fb, (int)d.x + 1, (int)d.y, c, 0.8f);
  }
}

// The open band across the face that things fly through (sleigh, paper
// plane): between the weather and the date. The clock face moves the date up
// when the alarm rings, so the band moves up with it.
float skyLane(const SeasonContext &c) { return c.ringing ? 31.0f : 39.0f; }

// Papel picado: a string of cut-paper flags sagging across the top, fluttering
void papelPicado(Framebuffer &fb, float t, const RGB *cols, int ncol) {
  for (int x = 4; x < 60; x++) {
    float sag = 2.0f * sinf((x - 4) / 56.0f * kPi);
    put(fb, x, (int)(2 + sag), RGB(200, 200, 200), 0.5f);
  }
  int idx = 0;
  for (int fx = 6; fx < 56; fx += 7, idx++) {
    float sag = 2.0f * sinf((fx + 2 - 4) / 56.0f * kPi);
    int top = (int)(3 + sag);
    float flutter = sinf(t * 3 + idx * 1.3f);
    RGB c = cols[idx % ncol];
    for (int r = 0; r < 5; r++)
      for (int c2 = 0; c2 < 5; c2++) {
        bool hole = r == 2 && (c2 == 1 || c2 == 3);  // cut-out pattern
        bool notch = r == 4 && (c2 % 2 == 1);        // zig-zag hem
        if (hole || notch) continue;
        int sx = fx + c2 + (r >= 3 ? (int)lroundf(flutter * 0.8f) : 0);
        put(fb, sx, top + r, c, 0.9f);
      }
  }
}

// ------------------------------------------------------------------ sprites
const char *const kHeart[] = {".#.#.", "#####", "#####", ".###.", "..#.."};
const char *const kHeartSmall[] = {"#.#", "###", ".#."};
const char *const kShamrock[] = {".#.#.", "##.##", ".###.", "..#..", ".#..."};
const char *const kEgg[] = {".##.", "####", "aaaa", "####", "bbbb", ".##."};
const char *const kBunny[] = {".#.#...", ".#.#...", ".###...", "####.##", ".#####.", ".##.##."};
const char *const kTie[] = {".k.", "kkk", ".s.", "sss", "sks", "sss", ".s."};
const char *const kFlower[] = {".p.p.", "ppypp", ".ppp.", "..g..", ".gg.."};
const char *const kPoppy[] = {".r.", "rkr", ".r."};
const char *const kPencil[] = {"pyyyyyk"};
const char *const kApple[] = {".g", "rr", "rr"};
const char *const kPlane[] = {"w....", "www..", "wwwww", ".ww..", "w...."};
const char *const kBatUp[] = {"#.....#", "##.#.##", ".#####.", "...#..."};
const char *const kBatDown[] = {".......", "..###..", "#######", "#..#..#"};
const char *const kPumpkin[] = {"..g..", ".ooo.", "oyoyo", "ooooo", "oyyyo", ".ooo."};
const char *const kGhost[] = {".www.", "wwwww", "wkwkw", "wwwww", "wwwww", "w.w.w"};
const char *const kLeaf[] = {"..#..", "#.#.#", "#####", ".###.", "..#.."};   // maple
const char *const kLeaf2[] = {".##", "###", "##."};                              // oak-ish
const char *const kTurkey[] = {
  "r.o.y.r", ".roooy.", "royooyr", "..bbh..", "..bbbw.", "..b.b..", "..y.y..",
};
const char *const kSleigh[] = {
  ".b.b..........", "bbbbb.b.b....r", "b.b.bbbbbrrrrr", "b.b.b.b.b.rrr.", "...........ggg",
};

const Pal kPalHeart[] = {{'#', RGB(255, 60, 120)}};
const Pal kPalHeart2[] = {{'#', RGB(255, 140, 180)}};
const Pal kPalShamrock[] = {{'#', RGB(40, 200, 80)}};
const Pal kPalBunny[] = {{'#', RGB(235, 235, 245)}};
const Pal kPalFlower[] = {{'p', RGB(255, 120, 190)}, {'y', RGB(255, 230, 80)}, {'g', RGB(60, 170, 70)}};
const Pal kPalFlower2[] = {{'p', RGB(190, 130, 255)}, {'y', RGB(255, 230, 80)}, {'g', RGB(60, 170, 70)}};
const Pal kPalPoppy[] = {{'r', RGB(230, 30, 40)}, {'k', RGB(40, 20, 20)}};
const Pal kPalPencil[] = {{'p', RGB(255, 140, 160)}, {'y', RGB(255, 200, 40)}, {'k', RGB(90, 70, 50)}};
const Pal kPalApple[] = {{'g', RGB(60, 200, 60)}, {'r', RGB(230, 40, 40)}};
const Pal kPalPlane[] = {{'w', RGB(235, 240, 255)}};
const Pal kPalBat[] = {{'#', RGB(120, 70, 160)}};
const Pal kPalPumpkin[] = {{'g', RGB(60, 170, 60)}, {'o', RGB(255, 120, 0)}, {'y', RGB(255, 230, 90)}};
const Pal kPalGhost[] = {{'w', RGB(220, 225, 240)}, {'k', RGB(30, 30, 40)}};
const Pal kPalTurkey[] = {{'r', RGB(200, 60, 30)}, {'o', RGB(240, 140, 30)}, {'y', RGB(250, 200, 60)},
                          {'b', RGB(120, 70, 40)}, {'h', RGB(230, 40, 40)}, {'w', RGB(255, 200, 60)}};
const Pal kPalSleigh[] = {{'b', RGB(150, 100, 60)}, {'r', RGB(220, 30, 40)}, {'g', RGB(230, 190, 60)}};

// ------------------------------------------------------------------ themes
void themeNewYear(Framebuffer &fb, const SeasonContext &c) {
  static const RGB cols[] = {RGB(255, 80, 80), RGB(80, 200, 255), RGB(255, 220, 60), RGB(180, 90, 255), RGB(80, 255, 140)};
  fireworks(fb, c.ms, cols, 5);
  static const RGB gold[] = {RGB(255, 210, 80), RGB(255, 240, 170)};
  confetti(fb, c.ms / 1000.0f, gold, 2, 10, 900);
}

void themeValentine(Framebuffer &fb, const SeasonContext &c) {
  float t = c.ms / 1000.0f;
  for (int i = 0; i < 13; i++) {
    Drift d = drift(i, t, 5, 2.0f, true, 200);
    if (i % 2 == 0) SPRITE(fb, d.x, d.y, kHeart, kPalHeart);
    else SPRITE(fb, d.x, d.y, kHeartSmall, kPalHeart2, 0.9f);
  }
}

void themeMardiGras(Framebuffer &fb, const SeasonContext &c) {
  static const RGB cols[] = {RGB(150, 60, 220), RGB(40, 190, 80), RGB(250, 200, 40)};
  float t = c.ms / 1000.0f;
  for (int s = 0; s < 3; s++) {  // three bead swags across the top, gently swaying
    float x0 = 4 + s * 19, x1 = x0 + 18, sway = 1.2f * sinf(t * 1.6f + s * 2.1f);
    for (int b = 0; b < 12; b++) {
      float u = (b + 0.5f) / 12.0f;
      float x = x0 + (x1 - x0) * u + sway * sinf(u * kPi);
      float y = 2.5f + 5.0f * sinf(u * kPi);
      put(fb, (int)x, (int)y, cols[(b + s) % 3]);
      put(fb, (int)x, (int)y + 1, cols[(b + s) % 3], 0.35f);
    }
  }
  confetti(fb, t, cols, 3, 14, 300);
}

void themeStPatrick(Framebuffer &fb, const SeasonContext &c) {
  float t = c.ms / 1000.0f;
  for (int i = 0; i < 11; i++) {
    Drift d = drift(i, t, 6, 2.5f, false, 400);
    SPRITE(fb, d.x, d.y, kShamrock, kPalShamrock);
  }
  for (int i = 0; i < 8; i++) {  // twinkling gold coins
    int x = 6 + (int)(h01(i + 450) * 52), y = 6 + (int)(h01(i + 470) * 52);
    float tw = 0.5f + 0.5f * sinf(t * 3 + i * 1.7f);
    put(fb, x, y, RGB(255, 210, 60), tw);
    put(fb, x + 1, y, RGB(255, 180, 40), tw * 0.7f);
  }
}

void themeEaster(Framebuffer &fb, const SeasonContext &c) {
  float t = c.ms / 1000.0f;
  static const RGB pastel[] = {RGB(255, 170, 200), RGB(170, 220, 255), RGB(200, 255, 170), RGB(255, 240, 150), RGB(210, 180, 255)};
  for (int i = 0; i < 9; i++) {
    Drift d = drift(i, t, 4, 1.5f, false, 500);
    RGB body = pastel[i % 5], s1 = pastel[(i + 2) % 5], s2 = pastel[(i + 3) % 5];
    const Pal pal[] = {{'#', body}, {'a', s1}, {'b', s2}};
    SPRITE(fb, d.x, d.y, kEgg, pal);
  }
  // a bunny hops across the bottom every 12 s
  float p = fmodf(t, 12.0f) / 6.0f;
  if (p < 1) {
    float x = -4 + p * 72, hop = fabsf(sinf(p * kPi * 7)) * 3;
    SPRITE(fb, x, 57 - hop, kBunny, kPalBunny);  // hops stay under the date
  }
}

void themeFiesta(Framebuffer &fb, const SeasonContext &c) {
  static const RGB cols[] = {RGB(255, 60, 140), RGB(255, 200, 40), RGB(40, 200, 255), RGB(120, 230, 60), RGB(255, 120, 30), RGB(180, 90, 255)};
  float t = c.ms / 1000.0f;
  papelPicado(fb, t, cols, 6);
  confetti(fb, t, cols, 6, 20, 600);
}

void themeCinco(Framebuffer &fb, const SeasonContext &c) {
  static const RGB cols[] = {RGB(0, 170, 80), RGB(240, 240, 240), RGB(220, 30, 40)};
  float t = c.ms / 1000.0f;
  papelPicado(fb, t, cols, 3);
  confetti(fb, t, cols, 3, 12, 650);
}

void themeMothersDay(Framebuffer &fb, const SeasonContext &c) {
  float t = c.ms / 1000.0f;
  for (int i = 0; i < 12; i++) {
    Drift d = drift(i, t, 3.5f, 2.5f, true, 700);
    if (i % 2) SPRITE(fb, d.x, d.y, kFlower, kPalFlower);
    else SPRITE(fb, d.x, d.y, kFlower, kPalFlower2);
  }
}

void themeMemorial(Framebuffer &fb, const SeasonContext &c) {
  float t = c.ms / 1000.0f;
  for (int i = 0; i < 11; i++) {
    Drift d = drift(i, t, 2.5f, 3.0f, false, 800);
    SPRITE(fb, d.x, d.y, kPoppy, kPalPoppy, 0.9f);
  }
}

void themeFathersDay(Framebuffer &fb, const SeasonContext &c) {
  float t = c.ms / 1000.0f;
  static const RGB ties[] = {RGB(40, 110, 220), RGB(30, 160, 150), RGB(110, 80, 200)};
  for (int i = 0; i < 9; i++) {
    Drift d = drift(i, t, 4, 2.0f, false, 850);
    const Pal pal[] = {{'k', RGB(220, 220, 230)}, {'s', ties[i % 3]}};
    SPRITE(fb, d.x, d.y, kTie, pal);
  }
}

void themeJuly4(Framebuffer &fb, const SeasonContext &c) {
  static const RGB cols[] = {RGB(255, 50, 50), RGB(240, 240, 255), RGB(60, 110, 255)};
  fireworks(fb, c.ms, cols, 3);
}

void themeBackToSchool(Framebuffer &fb, const SeasonContext &c) {
  float t = c.ms / 1000.0f;
  for (int i = 0; i < 9; i++) {
    Drift d = drift(i, t, 4, 1.5f, false, 900);
    if (i % 3 == 2) SPRITE(fb, d.x, d.y, kApple, kPalApple);
    else SPRITE(fb, d.x, d.y, kPencil, kPalPencil);
  }
  float p = fmodf(t + 3, 10.0f) / 5.0f;  // paper airplane glides across every 10 s
  if (p < 1) SPRITE(fb, -4 + p * 72, skyLane(c) - 2 + 4 * p + 1.5f * sinf(p * 9), kPlane, kPalPlane);  // open band above the date
}

void themeHalloween(Framebuffer &fb, const SeasonContext &c) {
  float t = c.ms / 1000.0f;
  for (int i = 0; i < 5; i++) {  // bats
    float p = fmodf(t * (0.09f + 0.04f * h01(i + 1000)) + h01(i + 1010), 1.0f);
    float x = -6 + p * 76, y = 10 + h01(i + 1020) * 26 + 4 * sinf(t * 2 + i);
    bool up = ((c.ms / 140) + i) % 2;
    if (up) SPRITE(fb, x, y, kBatUp, kPalBat);
    else SPRITE(fb, x, y, kBatDown, kPalBat);
  }
  // jack-o'-lanterns in the lower corners, flickering
  float fl = 0.75f + 0.25f * sinf(t * 9) * sinf(t * 5.3f);
  SPRITE(fb, 9, 55, kPumpkin, kPalPumpkin, fl);
  SPRITE(fb, 55, 55, kPumpkin, kPalPumpkin, fl);
  if (c.dark)  // ghosts float up at night
    for (int i = 0; i < 2; i++) {
      Drift d = drift(i, t, 2.5f, 4.0f, true, 1100);
      SPRITE(fb, d.x, d.y, kGhost, kPalGhost, 0.55f);
    }
}

void themeDiaDeMuertos(Framebuffer &fb, const SeasonContext &c) {
  float t = c.ms / 1000.0f;
  for (int i = 0; i < 26; i++) {  // marigold petals
    Drift d = drift(i, t, 5, 2.0f, false, 1200);
    RGB col = i % 3 ? RGB(255, 150, 0) : RGB(255, 200, 40);
    put(fb, (int)d.x, (int)d.y, col);
    if (i % 2) put(fb, (int)d.x + 1, (int)d.y + 1, col, 0.7f);
  }
  static const int candleX[4] = {8, 13, 51, 56};  // in the bottom corners, clear of the text
  for (int k = 0; k < 4; k++) {
    int x = candleX[k];
    for (int y = 55; y < 59; y++) put(fb, x, y, RGB(240, 235, 220));
    float fl = 0.6f + 0.4f * sinf(t * 11 + k * 2) * sinf(t * 7.1f + k);
    put(fb, x, 54, RGB(255, 210, 60), fl);
    put(fb, x, 53, RGB(255, 140, 30), fl * 0.6f);
  }
}

void themeVeterans(Framebuffer &fb, const SeasonContext &c) {
  float t = c.ms / 1000.0f;
  for (int i = 0; i < 14; i++) {  // slowly rising stars
    Drift d = drift(i, t, 2, 1.0f, true, 1300);
    RGB col = i % 3 == 0 ? RGB(230, 60, 60) : (i % 3 == 1 ? RGB(240, 240, 255) : RGB(80, 120, 255));
    int x = (int)d.x, y = (int)d.y;
    put(fb, x, y, col); put(fb, x - 1, y, col, 0.6f); put(fb, x + 1, y, col, 0.6f);
    put(fb, x, y - 1, col, 0.6f); put(fb, x, y + 1, col, 0.4f);
  }
}

void themeThanksgiving(Framebuffer &fb, const SeasonContext &c) {
  float t = c.ms / 1000.0f;
  static const RGB leafCols[] = {RGB(230, 90, 20), RGB(200, 40, 30), RGB(240, 170, 30), RGB(150, 80, 30)};
  for (int i = 0; i < 14; i++) {
    Drift d = drift(i, t, 5, 3.0f, false, 1400);
    const Pal pal[] = {{'#', leafCols[i % 4]}};
    if (i % 2) SPRITE(fb, d.x, d.y, kLeaf, pal);
    else SPRITE(fb, d.x, d.y, kLeaf2, pal);
  }
  // a turkey strolls along the bottom every 16 s, bobbing its head
  float p = fmodf(t, 16.0f) / 9.0f;
  if (p < 1) {
    float x = 66 - p * 72;
    float bob = ((c.ms / 220) % 2) ? 0 : 1;
    SPRITE(fb, x, 56 + bob, kTurkey, kPalTurkey);
  }
}

void themeHanukkah(Framebuffer &fb, const SeasonContext &c) {
  float t = c.ms / 1000.0f;
  // a new night starts at sunset; before sunrise it is still the previous night
  int night = hanukkahNight(c.year, c.month, c.day, c.dark && c.minuteOfDay >= 12 * 60);
  // silver/blue sparkles
  for (int i = 0; i < 12; i++) {
    int x = 6 + (int)(h01(i + 1500) * 52), y = 6 + (int)(h01(i + 1520) * 40);
    float tw = 0.5f + 0.5f * sinf(t * 2.5f + i * 2.3f);
    put(fb, x, y, i % 2 ? RGB(120, 170, 255) : RGB(220, 230, 255), tw * 0.8f);
  }
  // menorah in the open band under the date: 8 candles + a taller shamash in
  // the middle, base on row 57. While the alarm rings, its shaking menorah
  // icon takes this spot instead.
  if (c.ringing) return;
  const RGB gold(220, 180, 70), wax(160, 200, 255);
  const int x0 = 20, base = 57;
  for (int x = x0; x <= x0 + 24; x++) put(fb, x, base, gold);
  for (int k = 0; k < 9; k++) {
    int x = x0 + k * 3;
    int top = (k == 4) ? base - 6 : base - 4;
    for (int y = top; y < base; y++) put(fb, x, y, wax);
    // candles are added right to left, one more each night; the shamash lights them
    int pos = k < 4 ? k : (k > 4 ? k - 1 : -1);  // 0..7 left to right, -1 shamash
    bool lit = (k == 4 && night > 0) || (pos >= 0 && pos >= 8 - night);
    if (lit) {
      float fl = 0.7f + 0.3f * sinf(t * 10 + k * 1.9f);
      put(fb, x, top - 1, RGB(255, 220, 80), fl);
      put(fb, x, top - 2, RGB(255, 150, 40), fl * 0.6f);
    }
  }
}

void themeChristmas(Framebuffer &fb, const SeasonContext &c) {
  float t = c.ms / 1000.0f;
  for (int i = 0; i < 40; i++) {  // snow, some bigger flakes
    Drift d = drift(i, t, 4, 1.8f, false, 1600);
    float a = 0.6f + 0.4f * h01(i + 1650);
    put(fb, (int)d.x, (int)d.y, RGB(240, 245, 255), a);
    if (i % 4 == 0) { put(fb, (int)d.x + 1, (int)d.y, RGB(240, 245, 255), a * 0.7f); put(fb, (int)d.x, (int)d.y + 1, RGB(240, 245, 255), a * 0.7f); }
  }
  // string lights sagging across the top, twinkling
  static const RGB bulbs[] = {RGB(255, 50, 50), RGB(50, 220, 80), RGB(255, 200, 40), RGB(70, 140, 255)};
  for (int x = 5; x < 59; x++) {
    float sag = 2.5f * sinf((x - 5) / 54.0f * kPi);
    int y = (int)(3 + sag);  // rows 3-8, above the weather
    put(fb, x, y, RGB(50, 120, 60), 0.9f);
    if ((x - 5) % 5 == 2) {
      int b = (x - 5) / 5;
      bool on = ((c.ms / 600) + b) % 3 != 0;
      put(fb, x, y + 1, bulbs[b % 4], on ? 1.0f : 0.3f);
      put(fb, x + 1, y + 1, bulbs[b % 4], on ? 0.8f : 0.2f);
      put(fb, x, y + 2, bulbs[b % 4], on ? 0.8f : 0.2f);
      put(fb, x + 1, y + 2, bulbs[b % 4], on ? 0.6f : 0.15f);
    }
  }
  // Santa's sleigh crosses the sky every 20 s
  float p = fmodf(t + 5, 20.0f) / 7.0f;
  // (in the open band between the weather and the date; higher while the
  // alarm rings, when the date moves up)
  if (p < 1) SPRITE(fb, 70 - p * 80, skyLane(c) + 1.5f * sinf(p * 6), kSleigh, kPalSleigh, 1.0f, false);  // reindeer lead (sprite faces left)
}


// ---- birthday: balloons on strings drift up, confetti falls, and your age
// floats in big rainbow digits along the bottom
void themeBirthday(Framebuffer &fb, const SeasonContext &c) {
  float t = c.ms / 1000.0f;
  static const RGB cols[] = {RGB(255, 70, 90), RGB(255, 200, 40), RGB(80, 170, 255), RGB(120, 220, 90), RGB(200, 110, 255), RGB(255, 140, 40)};
  confetti(fb, t, cols, 6, 16, 1700);
  for (int i = 0; i < 6; i++) {
    Drift d = drift(i, t, 4, 2.0f, true, 1750);
    RGB col = cols[i % 6];
    int x = (int)d.x, y = (int)d.y;
    for (int dy = -2; dy <= 2; dy++)
      for (int dx = -2; dx <= 2; dx++)
        if (dx * dx * 4 + dy * dy * 3 <= 14) put(fb, x + dx, y + dy, col);
    put(fb, x - 1, y - 1, RGB(255, 255, 255), 0.6f);     // shine
    put(fb, x, y + 3, col, 0.8f);                        // knot
    for (int k = 4; k < 8; k++) put(fb, x + ((k / 2) % 2), y + k, RGB(200, 200, 200), 0.5f);  // string
  }
  int age = c.birthYear > 0 ? c.year - c.birthYear : 0;
  if (age > 0 && age < 150 && !c.ringing) {  // while ringing, the cake icon has the spot
    char buf[4];
    int n = age >= 100 ? 3 : (age >= 10 ? 2 : 1);
    for (int k = 0; k < n; k++) { buf[n - 1 - k] = '0' + age % 10; age /= 10; }
    buf[n] = 0;
    // big digits, drawn from a tiny 3x5 font at 2x, each a different colour
    static const uint8_t digits[10][5] = {{7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 3, 1, 7}, {5, 5, 7, 1, 1},
                                          {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 2, 2}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};
    int w = n * 8 - 2, x0 = 32 - w / 2;
    float bob = sinf(t * 2) * 1.2f;
    for (int k = 0; k < n; k++) {
      RGB col = cols[(k + (c.ms / 700)) % 6];
      const uint8_t *g = digits[buf[k] - '0'];
      for (int r = 0; r < 5; r++)
        for (int q = 0; q < 3; q++)
          if (g[r] & (4 >> q))
            for (int yy = 0; yy < 2; yy++)
              for (int xx = 0; xx < 2; xx++)
                put(fb, x0 + k * 8 + q * 2 + xx, (int)(50 + bob) + r * 2 + yy, col);
    }
  }
}

// ---- alarm icons ------------------------------------------------------------
void tri(Framebuffer &fb, float ax, float ay, float bx, float by, float cx, float cy, RGB c) { fb.triangle(ax, ay, bx, by, cx, cy, c); }

void iconSunrise(Framebuffer &fb, float x, float y, uint32_t ms) {
  float glow = 0.5f + 0.5f * sinf(ms / 1000.0f * 2 * kPi * 0.4f);
  for (int i = 0; i < 7; i++) {
    float a = kPi + (i + 0.5f) * kPi / 7;
    fb.line(x + cosf(a) * 5.5f, y + 3 + sinf(a) * 5.5f, x + cosf(a) * (7.5f + glow), y + 3 + sinf(a) * (7.5f + glow), 1.0f,
            RGB(255, 170, 40), 0.8f);
  }
  for (int yy = -2; yy <= 3; yy++)
    for (int xx = -5; xx <= 5; xx++)
      if (xx * xx + (yy - 3) * (yy - 3) <= 25) fb.set((int)x + xx, (int)y + yy, mix(RGB(255, 120, 20), RGB(255, 220, 80), (3 - yy) / 6.0f));
  fb.hline((int)x - 8, (int)y + 4, 17, RGB(255, 140, 60));
}

void iconCake(Framebuffer &fb, float x, float y, uint32_t ms) {
  fb.fillRect((int)x - 7, (int)y - 1, 15, 7, RGB(150, 85, 45));         // cake
  fb.fillRect((int)x - 7, (int)y - 2, 15, 2, RGB(255, 240, 245));       // frosting
  for (int k = -6; k <= 6; k += 3) fb.set((int)x + k, (int)y, RGB(255, 240, 245));  // drips
  fb.hline((int)x - 7, (int)y + 2, 15, RGB(255, 120, 170));             // filling
  fb.hline((int)x - 8, (int)y + 6, 17, RGB(180, 180, 190));             // plate
  static const RGB candle[3] = {RGB(90, 170, 255), RGB(255, 120, 170), RGB(120, 220, 90)};
  for (int k = 0; k < 3; k++) {
    int cx = (int)x - 4 + k * 4;
    fb.vline(cx, (int)y - 5, 3, candle[k]);
    bool fl = ((ms / 120) + k) % 2;
    fb.set(cx, (int)y - 6, fl ? RGB(255, 220, 60) : RGB(255, 150, 30));
    fb.set(cx, (int)y - 7, RGB(255, 120, 20));
  }
}

void iconTree(Framebuffer &fb, float x, float y, uint32_t ms) {
  const RGB g(30, 160, 60);
  tri(fb, x, y - 7, x - 4, y - 2, x + 4, y - 2, g);
  tri(fb, x, y - 4, x - 6, y + 2, x + 6, y + 2, g);
  tri(fb, x, y - 1, x - 8, y + 6, x + 8, y + 6, g);
  fb.fillRect((int)x - 1, (int)y + 6, 2, 2, RGB(120, 70, 30));
  fb.disc(x, y - 7.5f, 1.2f, RGB(255, 220, 40));
  static const float ox[] = {-2, 2, -4, 3, -1, -6, 5, 1};
  static const float oy[] = {-3, -3, 0, 0, 2, 5, 5, 4};
  static const RGB orn[] = {RGB(255, 50, 50), RGB(70, 140, 255), RGB(255, 210, 40), RGB(240, 240, 255)};
  for (int i = 0; i < 8; i++) {
    bool on = ((ms / 300) + i) % 3 != 0;
    fb.set((int)(x + ox[i]), (int)(y + oy[i]), on ? orn[i % 4] : scale(orn[i % 4], 0.4f));
  }
}

void iconPumpkin(Framebuffer &fb, float x, float y, uint32_t ms) {
  const RGB o(255, 120, 0), od(200, 80, 0);
  fb.disc(x - 3.5f, y + 1, 4.5f, od); fb.disc(x + 3.5f, y + 1, 4.5f, od); fb.disc(x, y + 1, 5.5f, o);
  fb.fillRect((int)x - 1, (int)y - 7, 2, 3, RGB(60, 150, 50));
  float fl = 0.7f + 0.3f * sinf(ms * 0.02f) * sinf(ms * 0.013f);
  // carved face: dark cut-outs with a flickering candle glow inside
  RGB eye = mix(RGB(90, 30, 0), RGB(255, 240, 140), fl);
  tri(fb, x - 5, y + 0.5f, x - 0.8f, y + 0.5f, x - 2.9f, y - 3, eye);
  tri(fb, x + 0.8f, y + 0.5f, x + 5, y + 0.5f, x + 2.9f, y - 3, eye);
  for (int k = -4; k <= 4; k++) {
    fb.set((int)x + k, (int)y + 3, eye);
    if (k % 2 == 0) fb.set((int)x + k, (int)y + 4, eye);
  }
}

void iconHeart(Framebuffer &fb, float x, float y, uint32_t ms) {
  float s = 1.0f + 0.12f * sinf(ms / 1000.0f * 2 * kPi * 1.2f);  // heartbeat
  const RGB r(255, 50, 90);
  fb.disc(x - 3.2f * s, y - 2, 3.6f * s, r); fb.disc(x + 3.2f * s, y - 2, 3.6f * s, r);
  tri(fb, x - 6.8f * s, y - 1, x + 6.8f * s, y - 1, x, y + 6.5f * s, r);
  fb.disc(x - 4, y - 3.5f, 1.0f, RGB(255, 190, 210));
}

void iconShamrock(Framebuffer &fb, float x, float y, uint32_t) {
  const RGB g(40, 200, 80), gd(20, 140, 50);
  // three heart-shaped leaves (two lobes each) around the centre
  for (int k = 0; k < 3; k++) {
    float a = -kPi / 2 + k * 2 * kPi / 3, lx = x + cosf(a) * 4.2f, ly = y - 1.5f + sinf(a) * 4.2f;
    float px = -sinf(a), py = cosf(a);
    fb.disc(lx + px * 1.5f, ly + py * 1.5f, 2.1f, g);
    fb.disc(lx - px * 1.5f, ly - py * 1.5f, 2.1f, g);
    fb.disc((lx + x) / 2, (ly + y - 1.5f) / 2, 1.3f, g);
  }
  fb.disc(x, y - 1.5f, 1.0f, gd);
  fb.line(x, y + 1, x + 2, y + 7, 1.2f, gd);
}

void iconEgg(Framebuffer &fb, float x, float y, uint32_t) {
  for (int yy = -7; yy <= 7; yy++)
    for (int xx = -6; xx <= 6; xx++) {
      float ry = yy < 0 ? 7.5f : 6.5f;
      if ((xx * xx) / 30.0f + (yy * yy) / (ry * ry) <= 1.0f) {
        RGB c = RGB(170, 220, 255);
        if (yy == -2 || yy == -1) c = RGB(255, 150, 200);
        if (yy == 3 || yy == 4) c = (xx + yy) % 2 ? RGB(255, 240, 120) : RGB(200, 255, 170);
        fb.set((int)x + xx, (int)y + yy, c);
      }
    }
}

void iconTurkey(Framebuffer &fb, float x, float y, uint32_t ms) {
  static const RGB fan[] = {RGB(200, 60, 30), RGB(240, 150, 30), RGB(250, 210, 60), RGB(240, 150, 30), RGB(200, 60, 30)};
  for (int i = 0; i < 5; i++) {
    float a = kPi + (i + 0.5f) * kPi / 5;
    fb.disc(x + cosf(a) * 5, y + 1 + sinf(a) * 5, 2.4f, fan[i]);
  }
  fb.disc(x, y + 2, 4, RGB(130, 75, 40));
  bool bob = (ms / 250) % 2;
  fb.disc(x + 3, y - 2 + bob, 1.8f, RGB(150, 95, 60));
  fb.set((int)x + 5, (int)y - 2 + bob, RGB(255, 200, 40));
  fb.set((int)x + 4, (int)y - 1 + bob, RGB(230, 40, 40));
  fb.vline((int)x - 1, (int)y + 6, 2, RGB(250, 200, 60)); fb.vline((int)x + 1, (int)y + 6, 2, RGB(250, 200, 60));
}

void iconFlag(Framebuffer &fb, float x, float y, uint32_t ms) {
  float t = ms / 1000.0f;
  for (int col = 0; col < 15; col++) {
    int wave = (int)lroundf(sinf(t * 4 - col * 0.5f) * 0.8f);
    for (int row = 0; row < 10; row++) {
      RGB c = (row % 2 == 0) ? RGB(220, 40, 50) : RGB(240, 240, 245);
      if (col < 7 && row < 5) c = ((col + row) % 2 == 0 && col % 2 == 1) ? RGB(255, 255, 255) : RGB(40, 70, 200);
      fb.set((int)x - 7 + col, (int)y - 5 + row + wave, c);
    }
  }
  fb.vline((int)x - 8, (int)y - 6, 14, RGB(200, 200, 200));
}

void iconMenorah(Framebuffer &fb, float x, float y, uint32_t ms) {
  const RGB gold(230, 190, 80);
  fb.hline((int)x - 8, (int)y + 2, 17, gold);
  fb.vline((int)x, (int)y + 2, 5, gold);
  fb.hline((int)x - 3, (int)y + 7, 7, gold);
  for (int k = -4; k <= 4; k++) {
    int cx = (int)x + k * 2;
    int top = k == 0 ? (int)y - 5 : (int)y - 3;
    fb.vline(cx, top, (int)y + 2 - top, RGB(170, 200, 255));
    bool fl = ((ms / 110) + k) % 2;
    fb.set(cx, top - 1, fl ? RGB(255, 220, 70) : RGB(255, 160, 40));
  }
}

void iconBurst(Framebuffer &fb, float x, float y, uint32_t ms) {
  static const RGB cols[] = {RGB(255, 80, 80), RGB(80, 200, 255), RGB(255, 220, 60), RGB(180, 90, 255), RGB(80, 255, 140)};
  float spin = ms / 1000.0f;
  float grow = fmodf(ms / 900.0f, 1.0f);
  for (int i = 0; i < 10; i++) {
    float a = spin + i * 2 * kPi / 10, r = 3 + 4.5f * grow;
    fb.line(x + cosf(a) * (r - 2.5f), y + sinf(a) * (r - 2.5f), x + cosf(a) * r, y + sinf(a) * r, 1.0f, cols[i % 5], 1 - grow * 0.5f);
  }
  fb.disc(x, y, 1.5f, RGB(255, 255, 255));
}

void iconMask(Framebuffer &fb, float x, float y, uint32_t ms) {
  const RGB p(150, 60, 220), gold(250, 200, 40);
  fb.disc(x - 3.5f, y, 4.2f, p); fb.disc(x + 3.5f, y, 4.2f, p);
  fb.disc(x - 3.5f, y, 1.6f, RGB(0, 0, 0)); fb.disc(x + 3.5f, y, 1.6f, RGB(0, 0, 0));
  fb.hline((int)x - 7, (int)y - 4, 15, gold);
  float sway = sinf(ms / 300.0f);
  fb.line(x + 6, y - 3, x + 8 + sway, y - 8, 1.2f, RGB(40, 190, 80));
  fb.line(x + 5, y - 3, x + 5 + sway, y - 9, 1.0f, gold);
}

void iconFlower(Framebuffer &fb, float x, float y, uint32_t ms, const RGB *petals, int n, RGB center) {
  float spin = ms / 2500.0f;
  for (int i = 0; i < 8; i++) {
    float a = spin + i * kPi / 4;
    fb.disc(x + cosf(a) * 4, y + sinf(a) * 4, 2.6f, petals[i % n]);
  }
  fb.disc(x, y, 2.6f, center);
}

void iconPapel(Framebuffer &fb, float x, float y, uint32_t ms) {
  static const RGB cols[] = {RGB(0, 170, 80), RGB(240, 240, 240), RGB(220, 30, 40)};
  fb.line(x - 8, y - 6, x + 8, y - 6, 1.0f, RGB(200, 200, 200));
  for (int k = 0; k < 3; k++) {
    int fx = (int)x - 7 + k * 5;
    int fl = (int)lroundf(sinf(ms / 250.0f + k) * 0.8f);
    for (int r = 0; r < 10; r++)
      for (int q = 0; q < 4; q++) {
        if ((r == 3 || r == 5) && (q == 1 || q == 2)) continue;  // cut-outs
        if (r == 9 && q % 2) continue;
        fb.set(fx + q + (r > 5 ? fl : 0), (int)y - 5 + r, cols[k]);
      }
  }
}

void iconTulips(Framebuffer &fb, float x, float y, uint32_t ms) {
  static const RGB cols[] = {RGB(255, 100, 170), RGB(190, 120, 255), RGB(255, 80, 80)};
  for (int k = 0; k < 3; k++) {
    float fx = x - 5 + k * 5, sway = sinf(ms / 600.0f + k) * 0.6f;
    fb.line(fx, y + 7, fx + sway, y - 1, 1.0f, RGB(60, 170, 70));
    fb.disc(fx + sway, y - 3 - (k == 1 ? 2 : 0), 2.4f, cols[k]);
    fb.set((int)(fx + sway), (int)(y - 6 - (k == 1 ? 2 : 0)), cols[k]);
  }
}

void iconTie(Framebuffer &fb, float x, float y, uint32_t) {
  const RGB b(40, 110, 220), s(140, 190, 255);
  tri(fb, x - 3, y - 7, x + 3, y - 7, x, y - 4, b);
  tri(fb, x - 1.5f, y - 4, x + 1.5f, y - 4, x - 3.5f, y + 5, b);
  tri(fb, x + 1.5f, y - 4, x + 3.5f, y + 5, x - 3.5f, y + 5, b);
  tri(fb, x - 3.5f, y + 5, x + 3.5f, y + 5, x, y + 8, b);
  for (int k = -2; k <= 6; k += 3) fb.line(x - 3, y + k + 1, x + 3, y + k - 1, 1.0f, s, 0.8f);
}

void iconApple(Framebuffer &fb, float x, float y, uint32_t) {
  fb.disc(x - 2.2f, y + 1, 4.5f, RGB(220, 35, 40)); fb.disc(x + 2.2f, y + 1, 4.5f, RGB(220, 35, 40));
  fb.disc(x - 3, y - 1, 1.2f, RGB(255, 140, 140));
  fb.line(x, y - 3, x + 1, y - 6, 1.0f, RGB(110, 70, 30));
  fb.disc(x + 3, y - 5.5f, 1.6f, RGB(60, 190, 60));
}

void iconMarigold(Framebuffer &fb, float x, float y, uint32_t ms) {
  static const RGB petals[] = {RGB(255, 150, 0), RGB(255, 190, 30)};
  iconFlower(fb, x, y - 1, ms, petals, 2, RGB(200, 90, 0));
  fb.disc(x, y - 1, 1.4f, RGB(255, 120, 0));
}

void iconBell(Framebuffer &fb, float x, float y, uint32_t) {
  RGB gold(255, 200, 0), shine(255, 240, 150);
  fb.disc(x, y - 6.5f, 1.2f, gold);
  fb.disc(x, y - 2, 4.4f, gold);
  tri(fb, x - 4.4f, y - 2, x + 4.4f, y - 2, x - 7, y + 4.5f, gold);
  tri(fb, x + 4.4f, y - 2, x + 7, y + 4.5f, x - 7, y + 4.5f, gold);
  fb.line(x - 7.5f, y + 4.8f, x + 7.5f, y + 4.8f, 1.4f, gold);
  fb.disc(x, y + 6.8f, 1.6f, shine);
}
}  // namespace

// ------------------------------------------------------------------ public
static const char *const kNames[] = {
  "none", "newyear", "valentine", "mardigras", "stpatrick", "easter", "fiesta", "cinco", "mothersday",
  "memorial", "fathersday", "july4", "school", "halloween", "muertos", "veterans", "thanksgiving",
  "hanukkah", "christmas", "birthday",
};

const char *seasonName(Season s) { return kNames[(int)s]; }

Season seasonFromName(const char *name) {
  for (int i = 0; i < (int)Season::Count; i++)
    if (!strcmp(name, kNames[i])) return (Season)i;
  return Season::None;
}

int hanukkahNight(int y, int m, int d, bool afterSunset) {
  long dn = dayNumber(y, m, d);
  for (const HanukkahStart &h : kHanukkah) {
    long start = dayNumber(h.y, h.m, h.d);
    long night = dn - start + (afterSunset ? 1 : 0);  // nights begin at sundown
    if (night >= 1 && night <= 8) return (int)night;
  }
  return 0;
}

// Is day `dn` part of the long weekend around a fixed-date federal holiday
// (day number h)? A holiday on Saturday is observed Friday and on Sunday is
// observed Monday, so the observed day and its weekend count too:
//   Fri: Fri-Sun   Sat: Fri-Sun   Sun: Sat-Mon   Mon: Sat-Mon   Tue-Thu: the day
bool holidayWeekend(long dn, long h) {
  int wd = (int)((h % 7 + 11) % 7);  // 0 = Sunday
  long a = h, b = h;
  if (wd == 5) b = h + 2;
  else if (wd == 6) { a = h - 1; b = h + 1; }
  else if (wd == 0) { a = h - 1; b = h + 1; }
  else if (wd == 1) a = h - 2;
  return dn >= a && dn <= b;
}

Season seasonFor(int y, int m, int d, int bm, int bd) {
  long dn = dayNumber(y, m, d);
  if (bm >= 1 && bm <= 12 && bd >= 1) {
    int bday = bd;
    if (bm == 2 && bd == 29 && daysInMonth(y, 2) == 28) bday = 28;  // leap-day birthdays
    if (m == bm && d == bday) return Season::Birthday;
  }
  auto between = [&](int m0, int d0, int m1, int d1) { return dn >= dayNumber(y, m0, d0) && dn <= dayNumber(y, m1, d1); };

  // New Year's Eve, plus New Year's Day's long weekend (Dec 30 - Jan 3 at most)
  if ((m == 12 && d == 31) || holidayWeekend(dn, dayNumber(m == 12 ? y + 1 : y, 1, 1))) return Season::NewYear;
  if (m == 2 && d == 14) return Season::Valentine;            // the day itself always wins
  long fat = easter(y) - 47;                                   // Fat Tuesday
  if (dn >= fat - 6 && dn <= fat) return Season::MardiGras;
  if (between(2, 7, 2, 13)) return Season::Valentine;
  if (between(3, 10, 3, 17)) return Season::StPatrick;
  long es = easter(y);
  if (dn >= es - 7 && dn <= es) return Season::Easter;
  if (inFiesta(y, dn)) return Season::Fiesta;
  if (between(5, 1, 5, 5)) return Season::CincoDeMayo;
  long mom = nthWeekday(y, 5, 0, 2);
  if (dn >= mom - 6 && dn <= mom) return Season::MothersDay;
  long mem = lastWeekday(y, 5, 1);
  if (dn >= mem - 2 && dn <= mem) return Season::MemorialDay;
  long dad = nthWeekday(y, 6, 0, 3);
  if (dn >= dad - 6 && dn <= dad) return Season::FathersDay;
  if (between(7, 1, 7, 4) || holidayWeekend(dn, dayNumber(y, 7, 4))) return Season::July4;
  if (between(8, 1, 8, 20)) return Season::BackToSchool;
  if (between(10, 24, 10, 31)) return Season::Halloween;
  if (between(11, 1, 11, 2)) return Season::DiaDeMuertos;
  if (holidayWeekend(dn, dayNumber(y, 11, 11))) return Season::VeteransDay;
  long turkey = nthWeekday(y, 11, 4, 4);
  if (dn >= turkey - 6 && dn <= turkey + 3) return Season::Thanksgiving;  // through the long weekend
  long xmas = dayNumber(y, 12, 25);
  int xwd = weekday(y, 12, 25);
  long observed = xwd == 6 ? xmas - 1 : (xwd == 0 ? xmas + 1 : xmas);
  if ((m == 12 && (d == 24 || d == 25)) || dn == observed) return Season::Christmas;  // Eve, Day, day off first
  if (hanukkahNight(y, m, d, true) > 0 || hanukkahNight(y, m, d, false) > 0) return Season::Hanukkah;
  if (between(12, 1, 12, 25) || holidayWeekend(dn, xmas)) return Season::Christmas;  // + Christmas weekend
  return Season::None;
}

bool drawSeason(Framebuffer &fb, Season s, const SeasonContext &c) {
  // Most themes keep the night stars underneath.
  if (c.dark && s != Season::None && s != Season::Hanukkah) stars(fb, c.ms);
  switch (s) {
    case Season::NewYear: themeNewYear(fb, c); break;
    case Season::Valentine: themeValentine(fb, c); break;
    case Season::MardiGras: themeMardiGras(fb, c); break;
    case Season::StPatrick: themeStPatrick(fb, c); break;
    case Season::Easter: themeEaster(fb, c); break;
    case Season::Fiesta: themeFiesta(fb, c); break;
    case Season::CincoDeMayo: themeCinco(fb, c); break;
    case Season::MothersDay: themeMothersDay(fb, c); break;
    case Season::MemorialDay: themeMemorial(fb, c); break;
    case Season::FathersDay: themeFathersDay(fb, c); break;
    case Season::July4: themeJuly4(fb, c); break;
    case Season::BackToSchool: themeBackToSchool(fb, c); break;
    case Season::Halloween: themeHalloween(fb, c); break;
    case Season::DiaDeMuertos: themeDiaDeMuertos(fb, c); break;
    case Season::VeteransDay: themeVeterans(fb, c); break;
    case Season::Thanksgiving: themeThanksgiving(fb, c); break;
    case Season::Hanukkah:
      if (c.dark) stars(fb, c.ms, 10);
      themeHanukkah(fb, c);
      break;
    case Season::Christmas: themeChristmas(fb, c); break;
    case Season::Birthday: themeBirthday(fb, c); break;
    default: return false;
  }
  return true;
}

void drawAlarmIcon(Framebuffer &fb, Season s, int cx, int cy, uint32_t ms, int age) {
  (void)age;
  // shake in bursts: 0.7 s of wiggling, 0.5 s rest, with a little hop
  uint32_t ph = ms % kShakePeriodMs;
  float dx = 0, dy = 0;
  if (ph < kShakeMs) {
    dx = sinf(ph * kWiggleRadPerMs) * 1.6f;
    dy = -fabsf(sinf(ph * 0.0045f)) * 1.5f;
  }
  float x = cx + dx, y = cy + dy;
  static const RGB fiesta[] = {RGB(255, 60, 140), RGB(255, 200, 40), RGB(40, 200, 255), RGB(120, 230, 60), RGB(255, 120, 30), RGB(180, 90, 255)};
  switch (s) {
    case Season::Birthday: iconCake(fb, x, y, ms); break;
    case Season::Christmas: iconTree(fb, x, y, ms); break;
    case Season::Halloween: iconPumpkin(fb, x, y, ms); break;
    case Season::Valentine: iconHeart(fb, x, y, ms); break;
    case Season::StPatrick: iconShamrock(fb, x, y, ms); break;
    case Season::Easter: iconEgg(fb, x, y, ms); break;
    case Season::Thanksgiving: iconTurkey(fb, x, y, ms); break;
    case Season::July4: case Season::MemorialDay: case Season::VeteransDay: iconFlag(fb, x, y, ms); break;
    case Season::Hanukkah: iconMenorah(fb, x, y, ms); break;
    case Season::NewYear: iconBurst(fb, x, y, ms); break;
    case Season::MardiGras: iconMask(fb, x, y, ms); break;
    case Season::Fiesta: iconFlower(fb, x, y, ms, fiesta, 6, RGB(255, 230, 80)); break;
    case Season::CincoDeMayo: iconPapel(fb, x, y, ms); break;
    case Season::DiaDeMuertos: iconMarigold(fb, x, y, ms); break;
    case Season::MothersDay: iconTulips(fb, x, y, ms); break;
    case Season::FathersDay: iconTie(fb, x, y, ms); break;
    case Season::BackToSchool: iconApple(fb, x, y, ms); break;
    case Season::None: iconSunrise(fb, cx, cy, ms); break;   // gentle, no shaking
    default: iconBell(fb, x, y, ms); break;
  }
}

}  // namespace cc
