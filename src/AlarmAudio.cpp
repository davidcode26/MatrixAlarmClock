#include "AlarmAudio.h"
#include <Arduino.h>
#include "Board.h"
#include "Melody.h"
#include "VoiceDetector.h"

namespace alarm_audio {

namespace {
const uint32_t kRate = 16000;
const uint32_t kListenMs = 3500;          // quiet gap after each phrase
const uint32_t kGiveUpMs = 30UL * 60000;  // stop ringing after 30 minutes
const float kStartVolume = 0.30f, kVolumeStep = 0.12f;
const int kFrames = 256;

i2s_chan_handle_t tx = nullptr, rx = nullptr;
cc::Melody melody;
cc::VoiceDetector voice;

volatile bool startReq = false, stopReq = false;
volatile int reqY = 2026, reqM = 1, reqD = 1;
volatile bool reqRainy = false;
volatile cc::AlarmPhase curPhase = cc::AlarmPhase::Off;
volatile float level = 0;
TaskHandle_t taskHandle = nullptr;

int16_t mono[kFrames];
int16_t stereo[kFrames * 2];

void writeSilence() {
  memset(stereo, 0, sizeof(stereo));
  size_t w;
  i2s_channel_write(tx, stereo, sizeof(stereo), &w, pdMS_TO_TICKS(100));
}

void drainMic() {
  size_t r;
  while (i2s_channel_read(rx, stereo, sizeof(stereo), &r, 0) == ESP_OK && r > 0) {}
}

void task(void *) {
  float volume = kStartVolume;
  uint32_t ringStart = 0, listenStart = 0;
  enum { Idle, Play, Listen } st = Idle;

  for (;;) {
    if (stopReq) {
      stopReq = false;
      st = Idle;
      board::amp(false);
      curPhase = cc::AlarmPhase::Off;
    }
    if (startReq) {
      startReq = false;
      melody.begin(reqY, reqM, reqD, kRate, reqRainy);
      Serial.printf("[Alarm] ringing: %s\n", melody.description());
      volume = kStartVolume;
      melody.restart(volume);
      board::amp(true);
      ringStart = millis();
      st = Play;
      curPhase = cc::AlarmPhase::Ringing;
    }

    switch (st) {
      case Idle:
        writeSilence();  // keeps MCLK running for the codecs
        drainMic();
        vTaskDelay(pdMS_TO_TICKS(10));
        break;

      case Play: {
        melody.render(mono, kFrames);
        for (int i = 0; i < kFrames; i++) stereo[2 * i] = stereo[2 * i + 1] = mono[i];
        size_t w;
        i2s_channel_write(tx, stereo, sizeof(stereo), &w, portMAX_DELAY);
        if (melody.finished()) {
          board::amp(false);
          for (int i = 0; i < 4; i++) writeSilence();
          drainMic();
          voice.startWindow();
          listenStart = millis();
          level = 0;
          st = Listen;
          curPhase = cc::AlarmPhase::Listening;
        }
        break;
      }

      case Listen: {
        writeSilence();
        size_t r = 0;
        if (i2s_channel_read(rx, stereo, sizeof(stereo), &r, pdMS_TO_TICKS(50)) == ESP_OK && r) {
          int n = r / 4;  // stereo 16-bit frames
          for (int i = 0; i < n; i++) mono[i] = (int16_t)(((int)stereo[2 * i] + stereo[2 * i + 1]) / 2);
          if (voice.feed(mono, n)) {
            Serial.println("[Alarm] voice heard - alarm off");
            st = Idle;
            curPhase = cc::AlarmPhase::Off;
            break;
          }
          level = voice.level();
        }
        if (millis() - ringStart > kGiveUpMs) {
          Serial.println("[Alarm] gave up after 30 min");
          st = Idle;
          curPhase = cc::AlarmPhase::Off;
        } else if (millis() - listenStart > kListenMs) {
          volume = fminf(1.0f, volume + kVolumeStep);
          melody.restart(volume);
          board::amp(true);
          st = Play;
          curPhase = cc::AlarmPhase::Ringing;
        }
        break;
      }
    }
  }
}
}  // namespace

bool begin() {
  bool ok = board::audioBegin(kRate, &tx, &rx);
  voice.begin(kRate);
  xTaskCreatePinnedToCore(task, "alarmAudio", 6144, nullptr, 3, &taskHandle, 0);
  return ok;
}

void start(int y, int m, int d, bool rainy) {
  reqY = y; reqM = m; reqD = d; reqRainy = rainy;
  startReq = true;
}

void stop() { stopReq = true; }
bool active() { return curPhase != cc::AlarmPhase::Off || startReq; }
cc::AlarmPhase phase() { return curPhase; }
float micLevel() { return level; }
float flash() { return curPhase == cc::AlarmPhase::Ringing ? melody.flash() : 0.0f; }
const char *tuneName() { return melody.description(); }
unsigned stackSpare() { return taskHandle ? uxTaskGetStackHighWaterMark(taskHandle) : 0; }

}  // namespace alarm_audio
