// MatrixAlarmClock -- bedroom alarm & weather clock on the Seengreat
// RGB Matrix HUB75 S3 with a 64x64 panel.
//
//  * 24-hour ring shows your day (sleep / get up / day / evening from sunset)
//    with soft colour blends and a breathing "now" line
//  * San Antonio temperature, today's high and low, and a weather icon
//  * Full brightness 7:00-23:00, dim at night (wheel press = bright for 30 s)
//  * 7:00 alarm: on holidays (and your birthday) a themed song with a shaking
//    themed icon; other days warm ambient music that plays continuously
//    while an echo canceller lets the mics hear you over it. Say "okay, I'm
//    up", or press the wheel, to turn it off.
//  * Time from the internet (NTP), kept in the PCF85063 RTC for outages.
//  * Holiday themes (Christmas snow, Halloween bats, fireworks...) behind the face.
//  * 7-day forecast slides in for 15 s every minute while awake (7 am-11 pm).
//
// Routine and colours: lib/ClockCore/src/Schedule.h
// Drawing:             lib/ClockCore/src/ClockFace.cpp (preview with sim/)
// Wi-Fi:               include/secrets.h
#include <Arduino.h>
#include <WiFi.h>
#include <esp_sntp.h>
#include <time.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

#include "board_pins.h"
#include "secrets.h"
// Birthday for the birthday theme, set in secrets.h (kept out of git).
// 0 = not set. BIRTH_YEAR 0 = don't show the age.
#ifndef BIRTH_MONTH
#define BIRTH_MONTH 0
#endif
#ifndef BIRTH_DAY
#define BIRTH_DAY 0
#endif
#ifndef BIRTH_YEAR
#define BIRTH_YEAR 0
#endif
#include "Board.h"
#include "Rtc.h"
#include "Weather.h"
#include "AlarmAudio.h"
#include "ClockFace.h"
#include "Seasons.h"
#include "Schedule.h"

static const char *kTimeZone = "CST6CDT,M3.2.0,M11.1.0";  // US Central, automatic DST
static const uint32_t kWeatherEveryMs = 15UL * 60000;
static const uint32_t kWeatherRetryMs = 60UL * 1000;
static const uint32_t kFrameMs = 33;            // ~30 fps animation
static const uint16_t kMinRefreshHz = 120;      // ~145 Hz; higher loses faint detail at night brightness
static const uint32_t kNightPeekMs = 30000;     // wheel press brightens the night screen

static MatrixPanel_I2S_DMA *panel = nullptr;
static cc::Framebuffer frame, shown;
static cc::Schedule schedule = cc::defaultSchedule();
static WeatherData weather;
static volatile bool ntpSynced = false;
static bool timeKnown = false;
static int lastAlarmDay = -1;                   // tm_yday the alarm last fired
static uint32_t peekUntilMs = 0;
static uint8_t lastKeys = 0, lastBrightness = 0;
const uint32_t kKeySettleMs = 60;  // a wheel reading must hold this long to count
static TaskHandle_t weatherTaskHandle = nullptr;

// ---- theme test mode: every holiday theme for 4 s by day, then 4 s by night
static const uint32_t kTestStepMs = 4000;
static const uint32_t kLongPressMs = 2000;
static bool testMode = false;
static uint32_t testStart = 0;
static int testStep = -1;
static uint32_t tFrames = 0, tDraw = 0, tMax = 0;

static void logMemory() {
  Serial.printf("[Mem] heap free %u KB (lowest %u KB, largest block %u KB), PSRAM free %u KB | "
                "stack spare: loop %u B, weather %u B, audio %u B\n",
                (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getMinFreeHeap() / 1024),
                (unsigned)(ESP.getMaxAllocHeap() / 1024), (unsigned)(ESP.getFreePsram() / 1024),
                (unsigned)uxTaskGetStackHighWaterMark(nullptr),
                weatherTaskHandle ? (unsigned)uxTaskGetStackHighWaterMark(weatherTaskHandle) : 0u,
                alarm_audio::stackSpare());
}

static void setTestMode(bool on) {
  testMode = on;
  testStart = millis();
  testStep = -1;
  tFrames = tDraw = tMax = 0;
  Serial.printf("[Test] theme test %s\n", on ? "started: 18 themes x (4 s day + 4 s night), about 2.5 min"
                                              : "stopped");
  logMemory();
}

static void printHelp() {
  Serial.println("[Help] serial commands: t = theme test on/off, a = ring alarm now (today's music),");
  Serial.println("[Help]   g = ring with the ambient music, j = ring with the next theme's song,");
  Serial.println("[Help]   s = stop alarm, m = memory now, r = record an audio test (use tools/capture_audio.py),");
  Serial.println("[Help]   v = speaker test (loudest clean level per frequency), k = audio clock check (plays an A 440),");
  Serial.println("[Help]   h = this help.");
  Serial.println("[Help]   Hold the wheel 2 s = theme test.");
}

// Ring with the music for that date: its theme's song, or the ambient music.
static void startAlarm(int y, int m, int d, bool rainy) {
  alarm_audio::start(y, m, d, rainy, cc::seasonFor(y, m, d, BIRTH_MONTH, BIRTH_DAY));
}

static void onNtpSync(struct timeval *) { ntpSynced = true; }

// Weather downloads run on core 0 so the display never pauses for them.
static QueueHandle_t weatherQueue;

static void weatherTask(void *) {
  uint32_t nextTry = 0;  // millis() of the next download; 0 = as soon as Wi-Fi is up
  for (;;) {
    if (WiFi.status() == WL_CONNECTED && (int32_t)(millis() - nextTry) >= 0) {
      WeatherData w;
      bool ok = fetchWeather(w);
      if (ok) xQueueOverwrite(weatherQueue, &w);
      nextTry = millis() + (ok ? kWeatherEveryMs : kWeatherRetryMs);
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

static bool localNow(struct tm &t) {
  time_t now = time(nullptr);
  if (now < 1735689600) return false;  // before 2025: clock not set yet
  localtime_r(&now, &t);
  return true;
}

static void setupPanel() {
  HUB75_I2S_CFG::i2s_pins pins = {
    BOARD_HUB75_R1, BOARD_HUB75_G1, BOARD_HUB75_B1, BOARD_HUB75_R2, BOARD_HUB75_G2, BOARD_HUB75_B2,
    BOARD_HUB75_A,  BOARD_HUB75_B,  BOARD_HUB75_C,  BOARD_HUB75_D,  BOARD_HUB75_E,
    BOARD_HUB75_LAT, BOARD_HUB75_OE, BOARD_HUB75_CLK,
  };
  HUB75_I2S_CFG cfg(64, 64, 1, pins);
  cfg.clkphase = false;
  cfg.i2sspeed = HUB75_I2S_CFG::HZ_10M;
  cfg.min_refresh_rate = kMinRefreshHz;  // trades a little dim-colour precision for less flicker
  panel = new MatrixPanel_I2S_DMA(cfg);
  panel->begin();
  Serial.printf("[Panel] refresh rate %d Hz\n", panel->calculated_refresh_rate);
  panel->setBrightness8(schedule.dayBrightness);
  panel->clearScreen();
}

// Send only the pixels that changed since the last frame (no flicker).
static void pushFrame() {
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      cc::RGB c = frame.get(x, y);
      if (c != shown.get(x, y)) {
        panel->drawPixelRGB888(x, y, c.r, c.g, c.b);
        shown.set(x, y, c);
      }
    }
}

static bool rainyToday() {
  if (!weather.valid) return false;
  cc::Sky s = cc::skyFromWmo(weather.wmoToday, weather.precipChance);
  return s == cc::Sky::Rain || s == cc::Sky::Storm;
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n== MatrixAlarmClock ==");

  setenv("TZ", kTimeZone, 1);
  tzset();

  board::begin();  // I2C scan, expander, audio power

  // Time from the battery-backed RTC first, so the clock works offline.
  time_t utc;
  if (rtc::read(utc)) {
    struct timeval tv = {utc, 0};
    settimeofday(&tv, nullptr);
    timeKnown = true;
    Serial.println("[Time] loaded from RTC");
  } else {
    Serial.println("[Time] RTC not set yet - waiting for the internet");
  }

  setupPanel();
  if (!alarm_audio::begin()) Serial.println("[Audio] codec problem - alarm will be silent");

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);  // non-blocking; the clock runs meanwhile

  weatherQueue = xQueueCreate(1, sizeof(WeatherData));
  xTaskCreatePinnedToCore(weatherTask, "weather", 12288, nullptr, 1, &weatherTaskHandle, 0);

  sntp_set_time_sync_notification_cb(onNtpSync);
  configTzTime(kTimeZone, "pool.ntp.org", "time.nist.gov");
  logMemory();
  printHelp();
}

void loop() {
  static uint32_t lastFrame = 0;
  uint32_t ms = millis();

  // ---- internet time -> RTC
  if (ntpSynced) {
    ntpSynced = false;
    timeKnown = true;
    rtc::write(time(nullptr));
    Serial.println("[Time] synced from internet, RTC updated");
  }

  // ---- newest weather from the background task
  xQueueReceive(weatherQueue, &weather, 0);

  struct tm t;
  bool haveTime = timeKnown && localNow(t);
  int nowMin = haveTime ? t.tm_hour * 60 + t.tm_min : 12 * 60;

  // ---- serial commands
  while (Serial.available()) {
    int c = Serial.read();
    if (c == 't' || c == 'T') setTestMode(!testMode);
    else if (c == 'a' || c == 'A') {
      Serial.println("[Alarm] test ring (say something in a pause, or press the wheel, to stop it)");
      if (haveTime) startAlarm(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, rainyToday());
      else startAlarm(2026, 1, 1, false);
    }
    else if (c == 'g' || c == 'G') {
      Serial.println("[Alarm] test ring with the ambient music (talk over it to stop it)");
      alarm_audio::start(haveTime ? t.tm_year + 1900 : 2026, haveTime ? t.tm_mon + 1 : 1, haveTime ? t.tm_mday : 2,
                         haveTime && rainyToday(), cc::Season::None);
    }
    else if (c == 'j' || c == 'J') {
      static int nextTheme = 0;
      cc::Season se = (cc::Season)(nextTheme % ((int)cc::Season::Count - 1) + 1);
      nextTheme++;
      Serial.printf("[Alarm] test ring with the %s song\n", cc::seasonName(se));
      alarm_audio::start(haveTime ? t.tm_year + 1900 : 2026, haveTime ? t.tm_mon + 1 : 1, haveTime ? t.tm_mday : 2,
                         false, se);
    }
    else if (c == 's' || c == 'S') { alarm_audio::stop(); Serial.println("[Alarm] stopped (serial)"); }
    else if (c == 'r' || c == 'R') {
      // optional theme name after the r, e.g. "r newyear" (default: Christmas)
      char name[24] = {0};
      int n = 0;
      uint32_t t0 = millis();
      while (millis() - t0 < 50 && n < 23) {
        if (!Serial.available()) continue;
        int ch = Serial.read();
        if (ch == '\n' || ch == '\r') break;
        if (ch != ' ') name[n++] = (char)ch;
      }
      cc::Season se = n ? cc::seasonFromName(name) : cc::Season::Christmas;
      if (n && se == cc::Season::None) Serial.printf("[Capture] unknown theme '%s', using christmas\n", name);
      alarm_audio::startCapture(se, haveTime ? t.tm_year + 1900 : 2026, haveTime ? t.tm_mon + 1 : 12, haveTime ? t.tm_mday : 25);
    }
    else if (c == 'v' || c == 'V') alarm_audio::startSpeakerTest();
    else if (c == 'k' || c == 'K') alarm_audio::startRateTest();
    else if (c == 'm' || c == 'M') logMemory();
    else if (c == 'h' || c == 'H' || c == '?') printHelp();
  }

  // ---- wheel: a press turns the alarm off, or lights up the night screen;
  //      holding it 2 s starts/stops the theme test
  static uint32_t keyDownMs = 0;
  static bool longDone = false;
  // Debounce: a reading only counts once it has stayed the same for
  // kKeySettleMs. A blip (contact bounce, the wheel jostled by the speaker,
  // a bad I2C read) turned the alarm off once with nobody touching it.
  static uint8_t rawKeys = 0, blipKeys = 0;
  static uint32_t rawSinceMs = 0, blips = 0, lastBlipLog = 0;
  uint8_t raw = board::readKeys();
  if (raw != rawKeys) {
    if (rawKeys && ms - rawSinceMs < kKeySettleMs) { blips++; blipKeys |= rawKeys; }
    rawKeys = raw;
    rawSinceMs = ms;
  }
  static uint32_t reportedBad = 0;
  if ((blips || board::badKeyReads != reportedBad) && ms - lastBlipLog > 10000) {
    Serial.printf("[Keys] ignored %lu short blip(s) on the wheel (keys 0x%x), %lu corrupt read(s)\n",
                  (unsigned long)blips, blipKeys, (unsigned long)(board::badKeyReads - reportedBad));
    reportedBad = board::badKeyReads;
    blips = 0;
    blipKeys = 0;
    lastBlipLog = ms;
  }
  uint8_t keys = (ms - rawSinceMs >= kKeySettleMs) ? rawKeys : lastKeys;
  if (keys && !lastKeys) {
    keyDownMs = ms;
    longDone = false;
    if (alarm_audio::active()) {
      alarm_audio::stop();
      Serial.printf("[Alarm] off (wheel, keys 0x%x)\n", keys);
    } else {
      peekUntilMs = ms + kNightPeekMs;
    }
  }
  if (keys && !longDone && ms - keyDownMs >= kLongPressMs) {
    longDone = true;
    setTestMode(!testMode);
  }
  lastKeys = keys;

  // ---- alarm at wake time
  if (haveTime && schedule.alarmOnDay[t.tm_wday] && nowMin == schedule.wakeMin && lastAlarmDay != t.tm_yday) {
    lastAlarmDay = t.tm_yday;
    startAlarm(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, rainyToday());
  }

  // ---- draw
  if (ms - lastFrame >= kFrameMs) {
    lastFrame = ms;
    cc::ClockState st;
    st.timeValid = haveTime;
    if (haveTime) {
      st.hour = t.tm_hour; st.minute = t.tm_min; st.second = t.tm_sec;
      st.weekday = t.tm_wday; st.year = t.tm_year + 1900; st.month = t.tm_mon + 1; st.day = t.tm_mday;
      struct timeval tv;
      gettimeofday(&tv, nullptr);
      st.msOfSecond = tv.tv_usec / 1000;
    }
    st.millis = ms;
    st.weatherValid = weather.valid;
    if (weather.valid) {
      st.tempNow = weather.tempNow;
      st.tempLow = weather.tempLow;
      st.tempHigh = weather.tempHigh;
      st.precipChance = weather.precipChance;
      st.sky = cc::skyFromWmo(weather.wmoToday, weather.precipChance);
      if (weather.sunriseMin && weather.sunsetMin) {
        st.sunriseMin = weather.sunriseMin;
        st.sunsetMin = weather.sunsetMin;
        st.sunKnown = true;
      }
      st.forecastDays = weather.days;
      for (int i = 0; i < weather.days; i++) {
        const WeatherData::Day &d = weather.day[i];
        st.forecast[i] = {d.weekday, d.low, d.high, cc::skyFromWmo(d.wmo, d.precipChance)};
      }
    }
    st.birthMonth = BIRTH_MONTH; st.birthDay = BIRTH_DAY; st.birthYear = BIRTH_YEAR;
    st.alarm = alarm_audio::phase();
    st.micLevel = alarm_audio::micLevel();
    st.flash = alarm_audio::flash();

    // ---- theme test: step through every theme, day then night
    int stepNow = -1;
    if (testMode) {
      stepNow = (int)((ms - testStart) / kTestStepMs);
      const int themes = (int)cc::Season::Count - 1;
      if (stepNow >= themes * 2) {
        if (tFrames) Serial.printf("[Test] last step: draw %.1f ms avg, worst %.1f ms\n", tDraw / 1000.0f / tFrames, tMax / 1000.0f);
        Serial.println("[Test] done: all themes shown");
        setTestMode(false);
        stepNow = -1;
      } else {
        cc::Season se = (cc::Season)(stepNow / 2 + 1);
        st.seasonOverride = (int)se;
        st.skyOverride = stepNow % 2;     // 0 day, 1 night
        st.forecastDays = 0;              // keep the forecast screen out of the way
        if (se == cc::Season::Hanukkah) { st.year = 2026; st.month = 12; st.day = 8; st.hour = 20; }  // 5th night
        if (se == cc::Season::Birthday && !st.birthYear) st.birthYear = st.year - 30;  // show an age in the test
        if (stepNow != testStep) {
          if (testStep >= 0 && tFrames)
            Serial.printf("[Test]   draw %.1f ms avg, worst %.1f ms over %lu frames\n", tDraw / 1000.0f / tFrames,
                          tMax / 1000.0f, (unsigned long)tFrames);
          tFrames = tDraw = tMax = 0;
          testStep = stepNow;
          Serial.printf("[Test] %2d/%d %-12s %s  heap free %u KB\n", stepNow / 2 + 1, themes, cc::seasonName(se),
                        stepNow % 2 ? "night" : "day  ", (unsigned)(ESP.getFreeHeap() / 1024));
        }
      }
    }

    uint32_t t0 = micros();
    cc::renderScreen(frame, st, schedule);  // clock, 7-day forecast, or the slide between
    uint32_t t1 = micros();
    pushFrame();
    uint32_t t2 = micros();
    if (testMode && stepNow >= 0) {
      tFrames++; tDraw += t1 - t0;
      if (t2 - t0 > tMax) tMax = t2 - t0;
    }

    // every 30 s: how long a frame takes (budget is kFrameMs)
    static uint32_t statFrames = 0, statDraw = 0, statPush = 0, statMax = 0, statStart = 0;
    statFrames++; statDraw += t1 - t0; statPush += t2 - t1;
    if (t2 - t0 > statMax) statMax = t2 - t0;
    if (ms - statStart > 30000) {
      Serial.printf("[Panel] %lu frames: draw %.1f ms, push %.1f ms avg, worst %.1f ms\n", (unsigned long)statFrames,
                    statDraw / 1000.0f / statFrames, statPush / 1000.0f / statFrames, statMax / 1000.0f);
      logMemory();
      statFrames = statDraw = statPush = statMax = 0;
      statStart = ms;
    }

    uint8_t b = schedule.brightness(nowMin);
    if (st.alarm != cc::AlarmPhase::Off || (int32_t)(peekUntilMs - ms) > 0 || testMode) b = schedule.dayBrightness;
    if (b != lastBrightness) {
      panel->setBrightness8(b);
      lastBrightness = b;
    }
  }
  delay(1);
}
