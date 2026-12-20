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
inline bool inner(int x, int y) { return x >= 4 && x < 60 && y >= 4 && y < 60; }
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

// Papel picado: a string of cut-paper flags across the top, fluttering.
void papelPicado(Framebuffer &fb, float t, const RGB *cols, int ncol) {
  for (int x = 5; x < 59; x++) {
    float sag = 3.0f * sinf((x - 5) / 54.0f * kPi);
    put(fb, x, (int)(7 + sag), RGB(200, 200, 200), 0.5f);
  }
  int idx = 0;
  for (int fx = 7; fx < 56; fx += 7, idx++) {
    float sag = 3.0f * sinf((fx + 2 - 5) / 54.0f * kPi);
    int top = (int)(8 + sag);
    float flutter = sinf(t * 3 + idx * 1.3f);
    RGB c = cols[idx % ncol];
    for (int r = 0; r < 6; r++)
      for (int c2 = 0; c2 < 5; c2++) {
        bool hole = (r == 2 || r == 3) && (c2 == 1 || c2 == 3);  // cut-out pattern
        bool notch = r == 5 && (c2 % 2 == 1);                    // zig-zag hem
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
  for (int s = 0; s < 3; s++) {  // three swinging bead strands
    float ax = 14 + s * 18, swing = 0.35f * sinf(t * 1.6f + s * 2.1f);
    for (int b = 0; b < 12; b++) {
      float r = 4 + b * 1.6f, ang = kPi / 2 + swing * (b / 12.0f);
      put(fb, (int)(ax + cosf(ang) * r * 0.6f), (int)(5 + sinf(ang) * r), cols[(b + s) % 3]);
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
    float x = -4 + p * 72, hop = fabsf(sinf(p * kPi * 7)) * 5;
    SPRITE(fb, x, 56 - hop, kBunny, kPalBunny);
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
  if (p < 1) SPRITE(fb, -4 + p * 72, 25 + 4 * p + 1.5f * sinf(p * 9), kPlane, kPalPlane);  // open band under the icons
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
  // menorah in the open band between the weather row and the temperature bar:
  // 8 candles + a taller shamash in the middle, base on row 31
  const RGB gold(220, 180, 70), wax(160, 200, 255);
  const int x0 = 32, base = 31;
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
    int y = (int)(6 + sag);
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
  if (p < 1) SPRITE(fb, 70 - p * 80, 27 + 1.5f * sinf(p * 6), kSleigh, kPalSleigh, 1.0f, true);  // open band
}

}  // namespace

// ------------------------------------------------------------------ public
static const char *const kNames[] = {
  "none", "newyear", "valentine", "mardigras", "stpatrick", "easter", "fiesta", "cinco", "mothersday",
  "memorial", "fathersday", "july4", "school", "halloween", "muertos", "veterans", "thanksgiving",
  "hanukkah", "christmas",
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

Season seasonFor(int y, int m, int d) {
  long dn = dayNumber(y, m, d);
  auto between = [&](int m0, int d0, int m1, int d1) { return dn >= dayNumber(y, m0, d0) && dn <= dayNumber(y, m1, d1); };

  if ((m == 12 && d == 31) || (m == 1 && d == 1)) return Season::NewYear;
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
  if (between(7, 1, 7, 4)) return Season::July4;
  if (between(8, 1, 8, 20)) return Season::BackToSchool;
  if (between(10, 24, 10, 31)) return Season::Halloween;
  if (between(11, 1, 11, 2)) return Season::DiaDeMuertos;
  if (m == 11 && d == 11) return Season::VeteransDay;
  long turkey = nthWeekday(y, 11, 4, 4);
  if (dn >= turkey - 6 && dn <= turkey) return Season::Thanksgiving;
  if (m == 12 && (d == 24 || d == 25)) return Season::Christmas;  // Christmas Eve/Day first
  if (hanukkahNight(y, m, d, true) > 0 || hanukkahNight(y, m, d, false) > 0) return Season::Hanukkah;
  if (between(12, 1, 12, 25)) return Season::Christmas;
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
    default: return false;
  }
  return true;
}

}  // namespace cc
