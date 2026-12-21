// sim.cpp -- render the clock face on your Mac.
//
//   make                        build ./clocksim
//   ./clocksim                  frame.png  for the current time + sample weather
//   ./clocksim --time 7:30 --temp 58 --low 44 --high 71 --sky rain --rain 60
//   ./clocksim --alarm ring     (or listen) show the alarm screens
//   ./clocksim --date 2026-12-25 --time 9:05
//   ./clocksim --forecast       the 7-day forecast screen
//   ./clocksim --season halloween --time 21:00   one holiday theme (see Seasons.h for names)
//   ./clocksim --birthday 1980-12-20   your birthday theme (shows the age)
//   ./clocksim --seasons        seasons.png: every theme, day and night
//   ./clocksim --season-tour tour.gif            every theme for 3 s each
//   ./clocksim --time 10:15:27 --gif slide.gif --seconds 15   clock -> forecast -> clock
//   ./clocksim --sunrise 6:34 --sunset 20:36   a summer day
//   ./clocksim --night          preview with the schedule's brightness (dim 11pm-7am)
//   ./clocksim --sheet          day.png: 12 times of day side by side
//   ./clocksim --time 21:30 --gif night.gif   20 s animation (stars, meteors)
//   ./clocksim --time 10:00 --gif day.gif --seconds 30   (birds)
//   ./clocksim --music 2026-12-21   alarm-2026-12-21.wav: what the alarm plays that morning
//                                   (a themed song on holidays, else the ambient music)
//   ./clocksim --music 2026-12-21 --rainy          with thunder (songs) or rain (ambient)
//   ./clocksim --music 2026-06-10 --birthday 1984-06-10   the birthday song
//   ./clocksim --music 2026-12-20 --seconds 300    five minutes of ambient
//   ./clocksim --aec-test speech.wav   echo-cancel + voice-detect test with a
//                                      recording of you saying "okay, I'm up"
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
#include "EchoCanceller.h"
#include "Music.h"
#include "Seasons.h"
#include "VoiceDetector.h"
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
  st.weekday = lt.tm_wday; st.year = lt.tm_year + 1900; st.month = lt.tm_mon + 1; st.day = lt.tm_mday;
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

  bool night = false, sheet = false, rainy = false, seasonsSheet = false;
  float droneLevel = 0.7f;
  std::string seasonTour;
  std::string out = "frame.png", melodyDate, gifPath;
  float gifSeconds = 20;
  std::string aecSpeech, aecFile;
  bool secondsGiven = false;
  int aecDelay = 608, aecTaps = 512, aecRate = 8000;  // taps at 16 kHz: 256 at the clock's 8 kHz
  float aecBand = 1200, aecMu = 0.5f;
  float aecDrive = 1.4f, vadK = 1.8f, vadMs = 240, vadRef = 3.0f, vadLow = 1400;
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
      st.weekday = d.tm_wday; st.year = d.tm_year + 1900; st.month = d.tm_mon + 1; st.day = d.tm_mday;
      for (int k = 0; k < st.forecastDays; k++) st.forecast[k].weekday = (st.weekday + k) % 7;
    }
    else if (a == "--temp") st.tempNow = atof(next());
    else if (a == "--low") st.tempLow = atof(next());
    else if (a == "--high") st.tempHigh = atof(next());
    else if (a == "--sky") st.sky = parseSky(next());
    else if (a == "--wmo") st.sky = skyFromWmo(atoi(next()), st.precipChance);
    else if (a == "--rain") { st.precipChance = atoi(next()); if (st.precipChance >= 30) st.sky = skyFromWmo(3, st.precipChance); }
    else if (a == "--ms") st.millis = (uint32_t)atol(next());
    else if (a == "--msec") st.msOfSecond = atoi(next());
    else if (a == "--level") droneLevel = (float)atof(next());  // ambient loudness, as kDroneLevel on the clock  // fraction of the second (e.g. mid-scroll)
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
    else if (a == "--hot") {  // a San Antonio heat wave, to check triple digits fit
      struct { float lo, hi; Sky sky; } wk[7] = {
        {81, 104, Sky::Clear}, {82, 106, Sky::Clear}, {100, 109, Sky::Clear}, {79, 101, Sky::PartlyCloudy},
        {77, 99, Sky::Storm}, {75, 97, Sky::Rain}, {78, 102, Sky::Clear}};
      for (int k = 0; k < 7; k++) { st.forecast[k].low = wk[k].lo; st.forecast[k].high = wk[k].hi; st.forecast[k].sky = wk[k].sky; }
      st.tempNow = 103; st.tempLow = 81; st.tempHigh = 104; st.sky = Sky::Clear;
    }
    else if (a == "--season") {
      const char *v = next();
      st.seasonOverride = (int)seasonFromName(v);
      if (st.seasonOverride == 0 && strcmp(v, "none")) { fprintf(stderr, "unknown season %s\n", v); return 1; }
    }
    else if (a == "--birthday") {  // YYYY-MM-DD (year 0 = no age)
      if (sscanf(next(), "%d-%d-%d", &st.birthYear, &st.birthMonth, &st.birthDay) != 3) { fprintf(stderr, "use --birthday YYYY-MM-DD\n"); return 1; }
    }
    else if (a == "--seasons") seasonsSheet = true;
    else if (a == "--season-tour") seasonTour = next();
    else if (a == "--night") night = true;
    else if (a == "--rainy") rainy = true;
    else if (a == "--flash") st.flash = atof(next());
    else if (a == "--noweather") st.weatherValid = false;
    else if (a == "--sheet") sheet = true;
    else if (a == "--gif") gifPath = next();
    else if (a == "--seconds") { gifSeconds = atof(next()); secondsGiven = true; }
    else if (a == "--fps") gifFps = atoi(next());
    else if (a == "--melody" || a == "--music") melodyDate = next();
    else if (a == "--aec-test") aecSpeech = next();
    else if (a == "--aec-file") aecFile = next();
    else if (a == "--aec-mu") aecMu = atof(next());  // a capture from the clock (tools/capture_audio.py)
    else if (a == "--aec-delay") aecDelay = atoi(next());  // speaker-to-mic delay in samples
    else if (a == "--aec-taps") aecTaps = atoi(next());    // echo filter length
    else if (a == "--aec-rate") aecRate = atoi(next());
    else if (a == "--aec-drive") aecDrive = atof(next());
    else if (a == "--aec-band") aecBand = atof(next());    // cancel echo above this (Hz); 0 = full band
    else if (a == "--vad-k") vadK = atof(next());          // voice detector ratio threshold
    else if (a == "--vad-ms") vadMs = atof(next());        // ms of voice needed
    else if (a == "--vad-ref") vadRef = atof(next());
    else if (a == "--vad-band") vadLow = atof(next());    // low edge of the speech band (Hz)  // speaker distortion: tanh drive (0 = clean)    // 8000 (as on the clock) or 16000
    else if (a == "--out" || a == "-o") out = next();
    else { fprintf(stderr, "unknown option %s (see top of sim.cpp)\n", a.c_str()); return 1; }
  }

  // today's row of the forecast matches the clock screen
  if (st.forecastDays > 0 && st.forecast[0].high < 100) {
    st.forecast[0].low = st.tempLow;
    st.forecast[0].high = st.tempHigh;
    st.forecast[0].sky = st.sky;
  }

  auto writeWav = [](const std::string &path, const std::vector<int16_t> &pcm) {
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) return;
    uint32_t dataLen = (uint32_t)pcm.size() * 2, sr = 16000;
    auto w32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
    auto w16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f); w32(36 + dataLen); fwrite("WAVEfmt ", 1, 8, f);
    w32(16); w16(1); w16(1); w32(sr); w32(sr * 2); w16(2); w16(16);
    fwrite("data", 1, 4, f); w32(dataLen);
    fwrite(pcm.data(), 2, pcm.size(), f);
    fclose(f);
  };

  // ---- the alarm's music for a date, to WAV
  if (!melodyDate.empty()) {
    int y, m, d;
    if (sscanf(melodyDate.c_str(), "%d-%d-%d", &y, &m, &d) != 3) { fprintf(stderr, "use YYYY-MM-DD\n"); return 1; }
    Season se = st.seasonOverride >= 0 ? (Season)st.seasonOverride : seasonFor(y, m, d, st.birthMonth, st.birthDay);
    std::string wav = out != "frame.png" ? out : "alarm-" + melodyDate + (rainy ? "-rainy" : "") + ".wav";
    std::vector<int16_t> pcm;
    int16_t buf[256];
    ThemeSong song;
    AlarmBell bell;  // rings with the shaking icon, as on the clock
    bell.begin(16000);
    auto msAt = [&]() { return (uint32_t)(pcm.size() / 16); };
    if (song.begin(se, y, m, d, 16000, rainy)) {
      // three rounds, getting louder, with the listening gaps, like the real alarm
      for (int pass = 0; pass < 3; pass++) {
        song.restart(0.35f + 0.3f * pass);
        while (!song.finished()) {
          song.render(buf, 256);
          bell.add(buf, 256, msAt(), (0.35f + 0.3f * pass) / 0.7f);
          pcm.insert(pcm.end(), buf, buf + 256);
        }
        for (int k = 0; k < 16000 * 3 / 256; k++) {  // the listening pause: just the bell
          memset(buf, 0, sizeof(buf));
          bell.add(buf, 256, msAt(), (0.35f + 0.3f * pass) / 0.7f);
          pcm.insert(pcm.end(), buf, buf + 256);
        }
      }
      printf("wrote %s  (%s theme: %s)\n", wav.c_str(), seasonName(se), song.description());
    } else {
      Ambient amb;
      amb.begin(y, m, d, 16000, rainy);
      float secs = secondsGiven ? gifSeconds : 150;
      int total = (int)(secs * 16000);
      for (int i = 0; i < total; i += 256) {
        amb.setLevel(droneLevel);  // steady, like the clock (kDroneLevel there)
        amb.render(buf, 256);
        bell.add(buf, 256, msAt(), 0.8f);
        pcm.insert(pcm.end(), buf, buf + 256);
      }
      printf("wrote %s  (%.0f s of %s)\n", wav.c_str(), secs, amb.description());
    }
    writeWav(wav, pcm);
    return 0;
  }

  // ---- replay a capture from the clock through the clock's own listening code
  if (!aecFile.empty()) {
    FILE *f = fopen(aecFile.c_str(), "rb");
    if (!f) { fprintf(stderr, "can't open %s\n", aecFile.c_str()); return 1; }
    fseek(f, 44, SEEK_SET);
    std::vector<int16_t> ref, mic;
    int16_t fr[3];
    while (fread(fr, 2, 3, f) == 3) { ref.push_back(fr[0]); mic.push_back((int16_t)(((int)fr[1] + fr[2]) / 2)); }
    fclose(f);
    const int n = (int)ref.size() / 256 * 256;
    HalfRate rh, mh;
    HighPass4 rb(8000, 1200), mb(8000, 1200);
    EchoCanceller aec;
    aec.begin(8000, [](size_t z) { return calloc(1, z); }, aecTaps / 2, 400);
    aec.mu = aecMu;
    VoiceDetector song, pause;
    song.begin(8000); song.setBand(1400, 3500); song.minZcr = 0.16f; song.maxZcr = 0.9f; song.minRms = 30;
    song.voiceMsToTrigger = vadMs; song.ratioK = vadK; song.refK = vadRef; song.ignoreMs = 2000;
    pause.begin(8000); pause.setBand(1400, 3500); pause.minZcr = 0.16f; pause.maxZcr = 0.9f; pause.minRms = 20;
    pause.snrRatio = 2.2f; pause.voiceMsToTrigger = 300; pause.ignoreMs = 300;
    int16_t r8[128], m8[128], rB[128], mB[128], c8[128];
    double sm = 0, sc = 0, smf = 0;
    std::vector<int16_t> out(n / 2);
    for (int i = 0; i < n; i += 256) {
      rh.process(&ref[i], r8, 256); mh.process(&mic[i], m8, 256);
      rb.process(r8, rB, 128); mb.process(m8, mB, 128);
      aec.process(r8, m8, rB, mB, c8, 128);
      memcpy(&out[i / 2], c8, 256);
      for (int k = 0; k < 128; k++) { sm += (double)mB[k] * mB[k]; sc += (double)c8[k] * c8[k]; }
      bool music = false;
      for (int k = 0; k < 128 && !music; k++) music = ref[i + 2 * k] != 0;
      float t = i / 16000.0f;
      if (music && !aec.ready()) song.startWindow();  // as the clock does (echoReady)
      else if (music) { if (song.feed(c8, mB, rB, 128)) { printf("  voice heard over music at %.2f s\n", t); song.startWindow(); } }
      else if (pause.feed(c8, 128)) { printf("  voice heard in silence at %.2f s\n", t); pause.startWindow(); }
      if ((i + 256) % 16000 < 256) {
        printf("%5.1f s: band echo removed %5.1f dB (mic %6.0f, left %6.0f rms), delay %s %d, meter %.2f\n", t,
               10 * log10((sm + 1) / (sc + 1)), sqrt(sm / 8000), sqrt(sc / 8000), aec.delaySamples() >= 0 ? "found" : "guess",
               aec.delaySamples() >= 0 ? aec.delaySamples() * 2 : aec.bestLagSamples() * 2, music ? song.level() : pause.level());
        sm = sc = 0;
      }
    }
    (void)smf;
    std::vector<int16_t> up(n);
    for (int i = 0; i < n; i++) up[i] = out[i / 2];
    writeWav("aec-file-clean.wav", up);
    printf("wrote aec-file-clean.wav (speech band after echo cancelling)\n");
    return 0;
  }

  // ---- echo cancellation + voice detection test
  if (!aecSpeech.empty()) {
    // speech recording: 16 kHz mono 16-bit WAV
    std::vector<int16_t> speech;
    {
      FILE *f = fopen(aecSpeech.c_str(), "rb");
      if (!f) { fprintf(stderr, "can't open %s\n", aecSpeech.c_str()); return 1; }
      fseek(f, 44, SEEK_SET);
      int16_t v;
      while (fread(&v, 2, 1, f) == 1) speech.push_back(v);
      fclose(f);
    }
    const int sr = 16000, total = 75 * sr / 256 * 256;
    const int speakAt[2] = {50 * sr, 64 * sr};
    // Synthetic room: speaker 5 cm from the mics (loud, slightly distorted
    // direct sound after 38 ms of buffering), a few reflections, and a reverb
    // tail longer than the echo filter can model.
    std::vector<float> ir(1800, 0.0f);
    const int lat = aecDelay;
    ir[0] = 1.0f; ir[23] = 0.35f; ir[61] = -0.22f; ir[140] = 0.15f; ir[233] = -0.1f;
    uint32_t r = 12345;
    auto rnd = [&]() { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (int32_t)r / 2147483648.0f; };
    for (int k = 250; k < 1800; k++) ir[k] = 0.06f * rnd() * expf(-(k - 250) / 500.0f);
    Ambient amb;
    amb.begin(st.year, st.month, st.day, sr, rainy);
    amb.setFadeSeconds(8);
    amb.setLevel(1.0f);
    std::vector<int16_t> ref(total), mic(total), clean(total);
    // --season NAME: test with that theme's song instead (played back to
    // back at full volume, like the alarm while it plays)
    ThemeSong songT;
    bool useSong = st.seasonOverride > 0 && songT.begin((Season)st.seasonOverride, st.year, st.month, st.day, sr, rainy);
    if (useSong) { songT.restart(1.0f); printf("music: %s\n", songT.description()); }
    for (int i = 0; i < total; i += 256) {
      if (useSong) {
        if (songT.finished()) songT.restart(1.0f);
        songT.render(&ref[i], 256);
      } else {
        amb.render(&ref[i], 256);
      }
    }
    std::vector<float> spk(total);
    for (int i = 0; i < total; i++) { float x = ref[i] / 32768.0f; spk[i] = aecDrive > 0 ? tanhf(aecDrive * x) / aecDrive : x; }
    double eEcho = 0, eSpeech = 0;
    int nSpeech = 0;
    for (int i = 0; i < total; i++) {
      float e = 0;
      for (int k = 0; k < 1800; k++) {
        int j = i - lat - k;
        if (j < 0) break;
        if (ir[k] != 0) e += ir[k] * spk[j];
      }
      e *= 0.9f * 32768.0f;        // echo at the mics: close to full scale
      float v = 0;
      for (int s = 0; s < 2; s++) {
        int j = i - speakAt[s];
        if (j >= 0 && j < (int)speech.size()) v = speech[j] * (s == 0 ? 0.12f : 0.06f);  // 2nd time: quieter
      }
      if (i > 10 * sr && i < speakAt[0]) eEcho += (double)e * e;
      if (v != 0) { eSpeech += (double)v * v; nSpeech++; }
      float m = e + v + rnd() * 40.0f;
      mic[i] = (int16_t)fmaxf(-32768, fminf(32767, m));
    }
    printf("echo %.1f dB above the speech (full band)\n",
           10 * log10((eEcho / (speakAt[0] - 10 * sr)) / (eSpeech / (nSpeech ? nSpeech : 1))));
    // the clock halves the rate before echo cancelling (see HalfRate)
    const int dec = aecRate == 8000 ? 2 : 1, ar = sr / dec;
    std::vector<int16_t> refA(total / dec), micA(total / dec), cleanA(total / dec);
    if (dec == 2) {
      HalfRate h1, h2;
      h1.process(ref.data(), refA.data(), total);
      h2.process(mic.data(), micA.data(), total);
    } else { refA = ref; micA = mic; }
    auto run = [&](bool useAec, const char *label) {
      EchoCanceller aec;
      aec.begin(ar, [](size_t n) { return calloc(1, n); }, aecTaps * 2 / dec);
      VoiceDetector vad;
      vad.begin(ar);
      vad.setBand(vadLow, 3500);
      vad.minZcr = 0.08f * sr / ar; vad.maxZcr = fminf(0.95f, 0.45f * sr / ar);  // crossings per sample scale with the rate
      vad.minRms = 30;
      vad.voiceMsToTrigger = vadMs;
      vad.ignoreMs = 2000;
      vad.ratioK = vadK;
      vad.refK = vadRef;
      vad.startWindow();
      int firstTrigger = -1, falseAt = -1, lastSpeak = -1;
      std::vector<int> hits;
      const int totalA = total / dec, blk = 256 / dec;
      // the clock cancels echo in the speech band only (see EchoCanceller.h)
      std::vector<int16_t> refB(totalA), micB(totalA);
      { HighPass4 h1((float)ar, aecBand), h2((float)ar, aecBand);
        h1.process(refA.data(), refB.data(), totalA); h2.process(micA.data(), micB.data(), totalA); }
      for (int i = 0; i < totalA; i += blk) {
        if (useAec) {
          if (aecBand > 0) aec.process(&refA[i], &micA[i], &refB[i], &micB[i], &cleanA[i], blk);
          else aec.process(&refA[i], &micA[i], &cleanA[i], blk);
        }
        else memcpy(&cleanA[i], &micA[i], blk * 2);
        const int16_t *mv = aecBand > 0 ? &micB[i] : &micA[i], *rv = aecBand > 0 ? &refB[i] : &refA[i];
        bool trig;
        if (useAec && !aec.ready()) { vad.startWindow(); trig = false; }  // as the clock does (echoReady)
        else trig = useAec ? vad.feed(&cleanA[i], mv, rv, blk) : vad.feed(&cleanA[i], blk);
        // (adaptation keeps running during speech: freezing it on false alarms made them snowball)
        if (trig) {
          int at = i * dec;
          bool real = false;
          for (int s = 0; s < 2; s++) if (at >= speakAt[s] && at < speakAt[s] + 3 * sr) { real = true; lastSpeak = s; }
          if (real) hits.push_back(at);
          else if (falseAt < 0) falseAt = at;
          if (firstTrigger < 0) firstTrigger = at;
          vad.startWindow();  // keep listening, to count everything
          (void)lastSpeak;
        }
      }
      printf("%-16s", label);
      if (useAec) printf(" delay found %d (true %d), ERLE %.1f dB,", aec.delaySamples() * dec, lat, aec.erleDb());
      printf(" false trigger: %s", falseAt < 0 ? "none" : "");
      if (falseAt >= 0) printf("at %.1f s", falseAt / (float)sr);
      for (int s = 0; s < 2; s++) {
        int when = -1;
        for (int h : hits) if (h >= speakAt[s] && h < speakAt[s] + 3 * sr) { when = h; break; }
        if (when < 0) printf(", voice %d: missed", s + 1);
        else printf(", voice %d: %.2f s", s + 1, (when - speakAt[s]) / (float)sr);
      }
      printf("\n");
    };
    run(false, "without AEC:");
    run(true, "with AEC:");
    writeWav("aec-mic.wav", mic);
    writeWav("aec-ref.wav", ref);
    for (int i = 0; i < total; i++) clean[i] = cleanA[i / dec];  // back to 16 kHz (sample-and-hold) for listening
    writeWav("aec-clean.wav", clean);
    printf("wrote aec-mic.wav (what the mics hear) and aec-clean.wav (after echo cancelling)\n");
    return 0;
  }

  Framebuffer fb;

  // ---- every holiday theme, by day (top) and at night (bottom)
  // Moments chosen so the occasional visitors (bunny, turkey, sleigh, plane) are on screen.
  auto themeMs = [](Season se) -> uint32_t {
    switch (se) {
      case Season::Easter: return 3000;
      case Season::Thanksgiving: return 4500;
      case Season::Christmas: return 18000;
      case Season::BackToSchool: return 9000;
      default: return 3300;
    }
  };
  if (seasonsSheet || !seasonTour.empty()) {
    const int n = (int)Season::Count - 1;
    if (seasonsSheet) {
      const int cols = 6, rows = (n + cols - 1) / cols, tile = 64 * 5, gap = 12;
      kCell = 5;
      int Wd = cols * tile + (cols + 1) * gap, Hd = 2 * rows * (tile + gap) + gap + 20;
      std::vector<uint8_t> img((size_t)Wd * Hd * 3, 28);
      for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < n; i++) {
          Season se = (Season)(i + 1);
          st.seasonOverride = (int)se;
          setTime(st, pass ? "21:30" : "10:15");
          st.millis = themeMs(se);
          ClockState keep = st;
          if (se == Season::Hanukkah) { st.year = 2026; st.month = 12; st.day = 8; }  // 4th/5th night
          if (se == Season::Birthday && !st.birthYear) st.birthYear = st.year - 42;  // show an age
          renderScreen(fb, st, sch);
          st = keep;
          int x = gap + (i % cols) * (tile + gap), y = gap + (pass * rows + i / cols) * (tile + gap) + pass * 20;
          paintLeds(img, Wd, x, y, fb, 1.0f);
        }
      if (out == "frame.png") out = "seasons.png";
      writePng(out.c_str(), Wd, Hd, img);
      printf("wrote %s (%d themes; top: daytime, bottom: night)\n", out.c_str(), n);
    }
    if (!seasonTour.empty()) {
      kCell = 5;
      int Wd = 64 * kCell, Hd = 64 * kCell;
      GifWriter gif;
      gif.begin(seasonTour.c_str(), Wd, Hd, 100 / gifFps);
      std::vector<uint8_t> img((size_t)Wd * Hd * 3);
      int per = (int)(3 * gifFps);
      for (int i = 0; i < n; i++) {
        Season se = (Season)(i + 1);
        st.seasonOverride = (int)se;
        setTime(st, (i % 2) ? "21:30" : "10:15");
        ClockState keep = st;
        if (se == Season::Hanukkah) { st.year = 2026; st.month = 12; st.day = 8; }
        for (int f = 0; f < per; f++) {
          st.millis = themeMs(se) - 1000 + f * 1000 / gifFps;
          renderScreen(fb, st, sch);
          paintLeds(img, Wd, 0, 0, fb, 1.0f);
          gif.frame(img);
        }
        st = keep;
      }
      gif.end();
      printf("wrote %s (%d themes x 3 s)\n", seasonTour.c_str(), n);
    }
    return 0;
  }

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
