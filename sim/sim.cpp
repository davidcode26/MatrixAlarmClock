// sim.cpp -- render the clock face on your Mac.
//
//   make                        build ./clocksim
//   ./clocksim                  frame.png  for the current time + sample weather
//   ./clocksim --time 7:30 --temp 58 --low 44 --high 71 --sky rain --rain 60
//   ./clocksim --alarm ring     (or listen) show the alarm screens
//   ./clocksim --date 2026-12-25 --time 9:05
//   ./clocksim --forecast       the 7-day forecast screen
//   ./clocksim --time 10:15:27 --gif slide.gif --seconds 15   clock -> forecast -> clock
//   ./clocksim --sunrise 6:34 --sunset 20:36   a summer day
//   ./clocksim --night          preview with the schedule's brightness (dim 11pm-7am)
//   ./clocksim --sheet          day.png: 12 times of day side by side
//   ./clocksim --time 21:30 --gif night.gif   20 s animation (stars, meteors)
//   ./clocksim --time 10:00 --gif day.gif --seconds 30   (birds)
//   ./clocksim --melody 2026-12-21   alarm-2026-12-21.wav: that day's wake-up tune
//   ./clocksim --melody 2026-12-21 --rainy   same tune with the thunder intro
//   ./clocksim --alarm ring --flash 0.8      lightning flash on the alarm screen
//
// Edit the drawing in lib/ClockCore/src/ClockFace.cpp, run `make` again, reopen the PNG.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <string>
#include <vector>

#include "ClockFace.h"
#include "Melody.h"
#include "png_writer.h"
#include "gif_writer.h"

using namespace cc;

static int kCell = 10;  // screen pixels per LED

// Paint one 64x64 frame as round LEDs into an image at (ox, oy).
static void paintLeds(std::vector<uint8_t> &img, int imgW, int ox, int oy, const Framebuffer &fb, float bright) {
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      RGB c = fb.get(x, y);
      float k = bright;
      for (int py = 0; py < kCell; py++)
        for (int px = 0; px < kCell; px++) {
          float dx = px + 0.5f - kCell / 2.0f, dy = py + 0.5f - kCell / 2.0f;
          float d = sqrtf(dx * dx + dy * dy);
          float cov = (kCell * 0.42f) + 0.5f - d;
          if (cov < 0) cov = 0;
          if (cov > 1) cov = 1;
          RGB off(22, 22, 24);
          RGB on = scale(c, k);
          RGB led = (on.r | on.g | on.b) ? on : off;
          RGB out = mix(RGB(6, 6, 7), led, cov);
          size_t i = ((size_t)(oy + y * kCell + py) * imgW + (ox + x * kCell + px)) * 3;
          img[i] = out.r; img[i + 1] = out.g; img[i + 2] = out.b;
        }
    }
}

// How a PWM brightness level looks to the eye (rough gamma 2.2), so night
// frames are previewed at a realistic level instead of near-black.
static float perceived(uint8_t level) { return powf(level / 255.0f, 1.0f / 2.2f); }

static Sky parseSky(const char *s) {
  if (!strcmp(s, "clear") || !strcmp(s, "sunny")) return Sky::Clear;
  if (!strcmp(s, "partly")) return Sky::PartlyCloudy;
  if (!strcmp(s, "cloudy")) return Sky::Cloudy;
  if (!strcmp(s, "fog")) return Sky::Fog;
  if (!strcmp(s, "rain")) return Sky::Rain;
  if (!strcmp(s, "storm")) return Sky::Storm;
  if (!strcmp(s, "snow")) return Sky::Snow;
  fprintf(stderr, "unknown sky '%s' (clear partly cloudy fog rain storm snow)\n", s);
  exit(1);
}

static void setTime(ClockState &st, const char *hhmm) {
  int h = 0, m = 0, sec = 0;
  if (sscanf(hhmm, "%d:%d:%d", &h, &m, &sec) < 1) { fprintf(stderr, "bad --time\n"); exit(1); }
  st.hour = h; st.minute = m; st.second = sec; st.msOfSecond = 0; st.timeValid = true;
}

int main(int argc, char **argv) {
  Schedule sch = defaultSchedule();
  ClockState st;
  time_t now = time(nullptr);
  struct tm lt = *localtime(&now);
  st.timeValid = true;
  st.hour = lt.tm_hour; st.minute = lt.tm_min; st.second = lt.tm_sec;
  st.weekday = lt.tm_wday; st.month = lt.tm_mon + 1; st.day = lt.tm_mday;
  st.millis = 1234;
  st.weatherValid = true;
  st.tempNow = 63; st.tempLow = 48; st.tempHigh = 74;
  st.sky = Sky::PartlyCloudy;
  st.precipChance = 10;
  st.sunriseMin = 7 * 60 + 23;  // San Antonio, Dec 20
  st.sunsetMin = 17 * 60 + 39;
  st.sunKnown = true;
  // a sample week for the forecast screen (today first)
  {
    struct { float lo, hi; Sky sky; } wk[7] = {
      {53, 65, Sky::Fog}, {48, 70, Sky::Clear}, {51, 73, Sky::PartlyCloudy}, {58, 69, Sky::Rain},
      {55, 62, Sky::Storm}, {44, 59, Sky::Cloudy}, {41, 63, Sky::Clear}};
    st.forecastDays = 7;
    for (int i = 0; i < 7; i++) st.forecast[i] = {(st.weekday + i) % 7, wk[i].lo, wk[i].hi, wk[i].sky};
  }

  bool night = false, sheet = false, rainy = false;
  std::string out = "frame.png", melodyDate, gifPath;
  float gifSeconds = 20;
  int gifFps = 12;

  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto next = [&]() -> const char * {
      if (i + 1 >= argc) { fprintf(stderr, "%s needs a value\n", a.c_str()); exit(1); }
      return argv[++i];
    };
    if (a == "--time") setTime(st, next());
    else if (a == "--date") {  // YYYY-MM-DD
      struct tm d = {};
      if (sscanf(next(), "%d-%d-%d", &d.tm_year, &d.tm_mon, &d.tm_mday) != 3) { fprintf(stderr, "use --date YYYY-MM-DD\n"); return 1; }
      d.tm_year -= 1900; d.tm_mon -= 1; d.tm_hour = 12;
      mktime(&d);
      st.weekday = d.tm_wday; st.month = d.tm_mon + 1; st.day = d.tm_mday;
      for (int k = 0; k < st.forecastDays; k++) st.forecast[k].weekday = (st.weekday + k) % 7;
    }
    else if (a == "--temp") st.tempNow = atof(next());
    else if (a == "--low") st.tempLow = atof(next());
    else if (a == "--high") st.tempHigh = atof(next());
    else if (a == "--sky") st.sky = parseSky(next());
    else if (a == "--wmo") st.sky = skyFromWmo(atoi(next()), st.precipChance);
    else if (a == "--rain") { st.precipChance = atoi(next()); if (st.precipChance >= 30) st.sky = skyFromWmo(3, st.precipChance); }
    else if (a == "--ms") st.millis = (uint32_t)atol(next());
    else if (a == "--alarm") {
      const char *v = next();
      st.alarm = !strcmp(v, "listen") ? AlarmPhase::Listening : AlarmPhase::Ringing;
      st.micLevel = 0.6f;
    }
    else if (a == "--sunset") {
      int h = 0, m = 0;
      sscanf(next(), "%d:%d", &h, &m);
      st.sunsetMin = h * 60 + m;
      st.sunKnown = true;
    }
    else if (a == "--sunrise") {
      int h = 0, m = 0;
      sscanf(next(), "%d:%d", &h, &m);
      st.sunriseMin = h * 60 + m;
      st.sunKnown = true;
    }
    else if (a == "--forecast") { st.second = 33; }   // a moment when the 7-day screen is showing
    else if (a == "--night") night = true;
    else if (a == "--rainy") rainy = true;
    else if (a == "--flash") st.flash = atof(next());
    else if (a == "--noweather") st.weatherValid = false;
    else if (a == "--sheet") sheet = true;
    else if (a == "--gif") gifPath = next();
    else if (a == "--seconds") gifSeconds = atof(next());
    else if (a == "--fps") gifFps = atoi(next());
    else if (a == "--melody") melodyDate = next();
    else if (a == "--out" || a == "-o") out = next();
    else { fprintf(stderr, "unknown option %s (see top of sim.cpp)\n", a.c_str()); return 1; }
  }

  // today's row of the forecast matches the clock screen
  if (st.forecastDays > 0) {
    st.forecast[0].low = st.tempLow;
    st.forecast[0].high = st.tempHigh;
    st.forecast[0].sky = st.sky;
  }

  // ---- melody to WAV
  if (!melodyDate.empty()) {
    int y, m, d;
    if (sscanf(melodyDate.c_str(), "%d-%d-%d", &y, &m, &d) != 3) { fprintf(stderr, "use YYYY-MM-DD\n"); return 1; }
    Melody mel;
    mel.begin(y, m, d, 16000, rainy);
    std::string wav = "alarm-" + melodyDate + (rainy ? "-rainy" : "") + ".wav";
    std::vector<int16_t> pcm;
    // three passes of the tune, getting louder, like the real alarm
    for (int pass = 0; pass < 3; pass++) {
      mel.restart(0.35f + 0.3f * pass);
      int16_t buf[256];
      while (!mel.finished()) {
        mel.render(buf, 256);
        pcm.insert(pcm.end(), buf, buf + 256);
      }
      pcm.insert(pcm.end(), 16000 * 2, 0);  // listening gap
    }
    FILE *f = fopen(wav.c_str(), "wb");
    uint32_t dataLen = (uint32_t)pcm.size() * 2, sr = 16000;
    auto w32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
    auto w16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f); w32(36 + dataLen); fwrite("WAVEfmt ", 1, 8, f);
    w32(16); w16(1); w16(1); w32(sr); w32(sr * 2); w16(2); w16(16);
    fwrite("data", 1, 4, f); w32(dataLen);
    fwrite(pcm.data(), 2, pcm.size(), f);
    fclose(f);
    printf("wrote %s  (%s)\n", wav.c_str(), mel.description());
    return 0;
  }

  Framebuffer fb;

  // ---- contact sheet across the day
  if (sheet) {
    struct Shot { const char *t; AlarmPhase a; };
    const Shot shots[] = {
      {"0:30", AlarmPhase::Off},  {"6:58", AlarmPhase::Off},     {"7:00", AlarmPhase::Ringing},
      {"7:01", AlarmPhase::Listening}, {"7:35", AlarmPhase::Off}, {"8:20", AlarmPhase::Off},
      {"12:00", AlarmPhase::Off}, {"15:10", AlarmPhase::Off},    {"18:45", AlarmPhase::Off},
      {"21:30", AlarmPhase::Off}, {"23:20", AlarmPhase::Off},    {"3:00", AlarmPhase::Off},
    };
    const int cols = 4, rows = 3, gap = 20, tile = 64 * kCell;
    int W = cols * tile + (cols + 1) * gap, H = rows * tile + (rows + 1) * gap;
    std::vector<uint8_t> img((size_t)W * H * 3, 30);
    for (int i = 0; i < 12; i++) {
      setTime(st, shots[i].t);
      st.alarm = shots[i].a;
      st.micLevel = 0.6f;
      renderScreen(fb, st, sch);
      int m = st.hour * 60 + st.minute;
      float b = (night && st.alarm == AlarmPhase::Off) ? perceived(sch.brightness(m)) : 1.0f;
      paintLeds(img, W, gap + (i % cols) * (tile + gap), gap + (i / cols) * (tile + gap), fb, b);
    }
    if (out == "frame.png") out = "day.png";
    writePng(out.c_str(), W, H, img);
    printf("wrote %s\n", out.c_str());
    return 0;
  }

  // ---- animated GIF: the clock runs in real time from --ms
  if (!gifPath.empty()) {
    kCell = 5;
    int W = 64 * kCell, H = 64 * kCell;
    GifWriter gif;
    if (!gif.begin(gifPath.c_str(), W, H, 100 / gifFps)) { fprintf(stderr, "cannot write %s\n", gifPath.c_str()); return 1; }
    std::vector<uint8_t> img((size_t)W * H * 3);
    int frames = (int)(gifSeconds * gifFps);
    uint32_t ms0 = st.millis;
    int sec0 = st.hour * 3600 + st.minute * 60 + st.second;
    for (int i = 0; i < frames; i++) {
      uint32_t dms = (uint32_t)(i * 1000 / gifFps);
      st.millis = ms0 + dms;
      int sec = (sec0 + dms / 1000) % 86400;
      st.hour = sec / 3600; st.minute = (sec / 60) % 60; st.second = sec % 60;
      st.msOfSecond = dms % 1000;
      renderScreen(fb, st, sch);
      int m = st.hour * 60 + st.minute;
      float b = (night && st.alarm == AlarmPhase::Off) ? perceived(sch.brightness(m)) : 1.0f;
      paintLeds(img, W, 0, 0, fb, b);
      gif.frame(img);
    }
    gif.end();
    printf("wrote %s  (%d frames, %.0f s)\n", gifPath.c_str(), frames, gifSeconds);
    return 0;
  }

  // ---- single frame
  renderScreen(fb, st, sch);
  int m = st.hour * 60 + st.minute;
  float b = (night && st.alarm == AlarmPhase::Off) ? perceived(sch.brightness(m)) : 1.0f;
  int W = 64 * kCell, H = 64 * kCell;
  std::vector<uint8_t> img((size_t)W * H * 3);
  paintLeds(img, W, 0, 0, fb, b);
  writePng(out.c_str(), W, H, img);
  printf("wrote %s  (%02d:%02d, brightness %d)\n", out.c_str(), st.hour, st.minute, (int)(b * 255));
  return 0;
}
