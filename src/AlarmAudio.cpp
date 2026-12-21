#include "AlarmAudio.h"
#include "esp_timer.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include "Board.h"
#include "EchoCanceller.h"
#include "Music.h"
#include "VoiceDetector.h"

namespace alarm_audio {

namespace {
const uint32_t kRate = 16000;
const uint32_t kListenMs = 5000;              // quiet gap after each song
const uint32_t kGiveUpMs = 30UL * 60000;      // stop after 30 minutes
const uint32_t kFadeOutMs = 2500;             // ambient fades out when you speak
const float kStartVolume = 0.30f, kVolumeStep = 0.12f;
const int kFrames = 256;
const float kDroneLevel = 0.7f;  // ambient music loudness 0..1 (the output ceiling in Music.cpp keeps it under the amp's clipping point)
// Listen for a voice while a themed song plays (not just in its pauses)?
// The ambient music is always listened over.
const bool kListenOverSongs = true;

i2s_chan_handle_t tx = nullptr, rx = nullptr;
cc::ThemeSong song;
cc::Ambient ambient;
cc::AlarmBell bell;   // the little bell that rings with the shaking icon
const uint32_t kOutLatencyMs = 70;  // a block is heard ~96 ms after it's written; the panel shows a frame ~25 ms late
const float kBellLevel = 1.0f;      // 0..1 (soft by design; scaled with the song's volume)
cc::EchoCanceller aec;
cc::VoiceDetector voice;      // song mode: listens in the gaps (8 kHz, speech band)
cc::VoiceDetector voiceAmb;   // ambient mode: listens all the time, speech band only
cc::VoiceDetector voiceSong;  // over a themed song: the same, with stricter thresholds
bool aecOk = false;
bool aecOn = false;           // switched off if the CPU can't keep up
float load = 0;               // smoothed share of each block's time spent computing
float pauseLoudest = 0;       // loudest voice-meter reading in this pause
uint32_t lateBlocks = 0;      // gaps long enough to empty the I2S buffers
uint32_t maxGapUs = 0;        // longest time between blocks since the last log line
uint32_t lastUs = 0;          // when the last block went out (0 = a new alarm)
uint32_t blocksDone = 0, rateFromMs = 0, starvedFrom = 0, droppedFrom = 0;  // for the samples/s check in the log

volatile bool startReq = false, stopReq = false, captureReq = false, speakerTestReq = false, rateTestReq = false;
volatile int reqY = 2026, reqM = 1, reqD = 1;
volatile bool reqRainy = false;
volatile int reqSeason = 0;
volatile cc::AlarmPhase curPhase = cc::AlarmPhase::Off;
volatile float level = 0, flashNow = 0;
const char *desc = "";
TaskHandle_t taskHandle = nullptr;

int16_t mono[kFrames], micMono[kFrames];
int16_t stereo[kFrames * 2], micStereo[kFrames * 2];

// Big buffers to PSRAM; small, busy ones (the echo filter) stay in fast RAM.
void *psram(size_t n) {
  if (n <= 4096) {
    void *p = heap_caps_malloc(n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (p) return p;
  }
  void *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return p ? p : malloc(n);
}

void writeBlock(const int16_t *m) {
  for (int i = 0; i < kFrames; i++) stereo[2 * i] = stereo[2 * i + 1] = m[i];
  size_t w;
  i2s_channel_write(tx, stereo, sizeof(stereo), &w, portMAX_DELAY);
}

void writeSilence() {
  memset(stereo, 0, sizeof(stereo));
  size_t w;
  i2s_channel_write(tx, stereo, sizeof(stereo), &w, pdMS_TO_TICKS(100));
}

void drainMic() {
  size_t r;
  while (i2s_channel_read(rx, micStereo, sizeof(micStereo), &r, 0) == ESP_OK && r > 0) {}
}

// Read exactly one block from the mics (both mics mixed). False on timeout.
int micPeak = 0;                 // loudest mic sample since the last log line
uint32_t micClipped = 0, micSamples = 0;

bool readMicBlock() {
  size_t got = 0;
  uint8_t *dst = (uint8_t *)micStereo;
  while (got < sizeof(micStereo)) {
    size_t r = 0;
    if (i2s_channel_read(rx, dst + got, sizeof(micStereo) - got, &r, pdMS_TO_TICKS(100)) != ESP_OK || r == 0) return false;
    got += r;
  }
  for (int i = 0; i < kFrames; i++) {
    int l = micStereo[2 * i], r = micStereo[2 * i + 1];
    micMono[i] = (int16_t)((l + r) / 2);
    int al = l < 0 ? -l : l, ar = r < 0 ? -r : r;
    int m = al > ar ? al : ar;
    if (m > micPeak) micPeak = m;
    if (m >= 32000) micClipped++;
  }
  micSamples += kFrames;
  return true;
}

// ---- listening (both kinds of alarm, music or pause)
// Every 16 ms block, for the whole time the alarm rings: one block of sound
// out (music, or silence in a pause) and the one block that came into the
// mics meanwhile. The speaker amp, the I2S stream and the echo canceller run
// without a break from start to finish, so the measured delay stays exact
// and the filter never sees a jump. (Stopping and restarting them between
// rounds made the filter predict echo that wasn't there.)
//
// The echo canceller runs at 8 kHz on the speech band (above 1.2 kHz), where
// the voice detectors listen; the full-band signals time the delay.
cc::HalfRate refHalf, micHalf;
cc::HighPass4 refBandHp(8000, 1200), micBandHp(8000, 1200);
int16_t ref8[kFrames / 2], mic8[kFrames / 2], refB[kFrames / 2], micB[kFrames / 2], clean8[kFrames / 2];

void startListening() {
  voiceAmb.ignoreMs = 4000;  // give the echo canceller a moment to settle
  drainMic();  // in step from the first block
  lastUs = 0;  // the gap since the last alarm isn't an underrun
  blocksDone = 0;
  rateFromMs = millis();
  starvedFrom = board::txStarved;
  droppedFrom = board::rxDropped;
  if (aecOk) aec.reset();
  aecOn = aecOk;
  load = 0;
  voiceAmb.startWindow();
  voiceSong.startWindow();
  voice.startWindow();
}

// Runs the echo canceller on this block (mono = what was played).
void cancelEcho(uint32_t &busy) {
  uint32_t c1 = micros();
  refHalf.process(mono, ref8, kFrames);
  micHalf.process(micMono, mic8, kFrames);
  refBandHp.process(ref8, refB, kFrames / 2);
  micBandHp.process(mic8, micB, kFrames / 2);
  if (aecOn) aec.process(ref8, mic8, refB, micB, clean8, kFrames / 2);
  else memcpy(clean8, micB, sizeof(clean8));
  busy += micros() - c1;
}

// Listen over music only once the echo canceller has locked on and settled:
// for a moment after any clear of its filter (start, a new delay, the
// divergence guard) the "cleaned" signal is the raw mic, music and all, and
// that looked like a voice (the false stop in Auld Lang Syne).
bool echoReady() { return aecOn && aec.ready(); }

// CPU safety: one block lasts 16 ms. If the work gets close to that, give
// the idle task a tick (keeps the watchdog happy); if it stays too high,
// drop the echo canceller rather than stutter.
void checkLoad(uint32_t busy, uint32_t sinceStart) {
  const float blockUs = 1e6f * kFrames / kRate;
  load = 0.95f * load + 0.05f * (busy / blockUs);
  if (busy > blockUs * 0.8f) vTaskDelay(1);
  if (aecOn && load > 0.85f && sinceStart > 5000) {
    aecOn = false;
    Serial.printf("[Alarm] CPU %.0f%% busy - echo canceller off, listening to the raw mics\n", load * 100);
  }
}

void logListening(uint32_t sinceStart) {
  Serial.printf("[Alarm] %lus: audio CPU %.0f%%", (unsigned long)(sinceStart / 1000), load * 100);
  {  // is the loop keeping up with the speaker? (it should make exactly 16000 samples a second)
    uint32_t nowMs = millis();
    if (rateFromMs && nowMs > rateFromMs)
      Serial.printf(", made %.0f samples/s", blocksDone * (float)kFrames * 1000.0f / (nowMs - rateFromMs));
    uint32_t st = board::txStarved - starvedFrom, dr = board::rxDropped - droppedFrom;
    if (st || dr) Serial.printf(" (speaker ran dry %lu times, mic dropped %lu)", (unsigned long)st, (unsigned long)dr);
    blocksDone = 0;
    rateFromMs = nowMs;
    starvedFrom = board::txStarved;
    droppedFrom = board::rxDropped;
  }
  if (aecOn) {
    if (aec.delaySamples() >= 0)
      Serial.printf(", echo delay %.0f ms (peak %.2f)", aec.delaySamples() / 8.0f, aec.correlation());
    else
      Serial.printf(", echo delay not found yet (best guess %.0f ms, peak %.2f)", aec.bestLagSamples() / 8.0f, aec.correlation());
    Serial.printf(", echo removed %.0f dB (speech band)", aec.erleDb());
  }
  Serial.printf(", voice meter %.2f, mic peak %d%%", level, micPeak * 100 / 32768);
  if (lateBlocks) Serial.printf(", %lu buffer underruns (longest gap %lu ms)", (unsigned long)lateBlocks, (unsigned long)(maxGapUs / 1000));
  lateBlocks = 0;
  maxGapUs = 0;
  if (micClipped) Serial.printf(" (clipped %.2f%% of samples)", 100.0f * micClipped / (micSamples ? micSamples : 1));
  Serial.println();
  micPeak = 0;
  micClipped = micSamples = 0;
}

// ---- audio capture test (serial 'r'): records exactly what the clock plays
// and what both mics hear, block by block in the same lockstep the echo
// canceller uses, then prints it as base64 lines for tools/capture_audio.py.
//   0-2 s   silence (room noise)
//   2-5 s   a slow sweep 100 Hz - 7 kHz (speaker/room response, delay)
//   5-35 s  a theme's song at full alarm volume, repeated if short
//   35-42 s silence (talk here)
const int kCapSeconds = 42;
volatile int capSeason = (int)cc::Season::Christmas, capY = 2026, capM = 12, capD = 25;
const int kCapBlocks = kCapSeconds * kRate / kFrames;
int16_t *capBuf = nullptr;  // per sample: played, mic left, mic right

void b64line(int seq, const uint8_t *p, int n) {
  static const char *T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  char line[700];
  int k = snprintf(line, sizeof(line), "@%d:", seq);
  uint32_t sum = 0;
  for (int i = 0; i < n; i += 3) {
    uint32_t v = (uint32_t)p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
    line[k++] = T[(v >> 18) & 63];
    line[k++] = T[(v >> 12) & 63];
    line[k++] = i + 1 < n ? T[(v >> 6) & 63] : '=';
    line[k++] = i + 2 < n ? T[v & 63] : '=';
  }
  for (int i = 0; i < n; i++) sum += p[i];
  k += snprintf(line + k, sizeof(line) - k, "*%08lx\n", (unsigned long)sum);
  Serial.write((const uint8_t *)line, k);
}

// ---- sample-rate check (serial 'k')
// Plays an A (440 Hz) for 5 s while timing how fast the I2S hardware takes
// the samples, against the CPU's own microsecond clock. If the audio clock
// runs slow, everything sounds lower and slower than the simulator's files.
void runRateTest() {
  Serial.println("[Rate] playing A 440 Hz for 5 s and timing the audio clock...");
  drainMic();
  board::amp(true);
  float ph = 0;
  int64_t t0 = 0, t1 = 0;
  const int kWarm = 30, kCount = 300;  // let the DMA queue fill, then time 300 blocks (4.8 s at 16 kHz)
  for (int b = 0; b < kWarm + kCount; b++) {
    for (int i = 0; i < kFrames; i++) {
      ph += 440.0f / kRate;
      if (ph >= 1) ph -= 1;
      float g = b < 2 ? (b * kFrames + i) / (2.0f * kFrames) : 1.0f;
      mono[i] = (int16_t)(sinf(6.2831853f * ph) * 0.2f * 32767 * g);
    }
    writeBlock(mono);
    if (b == kWarm) t0 = esp_timer_get_time();
  }
  t1 = esp_timer_get_time();
  memset(mono, 0, sizeof(mono));
  writeBlock(mono);
  board::amp(false);
  double rate = (double)kCount * kFrames * 1e6 / (double)(t1 - t0);
  Serial.printf("[Rate] audio clock runs at %.1f samples/s (should be %lu): %+.2f %%, so pitch is off by %+.0f cents\n",
                rate, (unsigned long)kRate, (rate / kRate - 1) * 100, 1200.0 * log2(rate / kRate));
}

// ---- speaker test (serial 'v')
// How loud can this speaker play each frequency before it distorts? For a
// row of test frequencies it plays a pure tone, starting quiet and rising
// 3 dB at a time, and measures with the mics how much of what comes back is
// the tone and how much is its harmonics (2f, 3f, ...), which the speaker
// adds when it is overdriven. The loudest level that stays under 3 %
// distortion (THD, -30 dB), doesn't clip the mics and doesn't compress
// (each step still adds ~3 dB at the mics) is that frequency's limit.
// It also gives the speaker's response at each frequency, as heard by the
// mics, so the music can be EQ'd to it.
namespace {
const float kTestHz[] = {150, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150};
const int kNTest = sizeof(kTestHz) / sizeof(kTestHz[0]);
const int kToneBlocks = 19;              // 304 ms per step
const int kMeasFrom = 10, kMeasTo = 18;  // measure blocks 10-17: after the 98 ms echo delay has settled
const int kMeasN = (kMeasTo - kMeasFrom) * kFrames;
float measBuf[kMeasN];

// amplitude of frequency f in the buffer (Hann window, generalized Goertzel)
float toneAmp(const float *x, int n, float f) {
  float w = 6.2831853f * f / kRate, c = 2 * cosf(w), s1 = 0, s2 = 0, wsum = 0;
  for (int i = 0; i < n; i++) {
    float h = 0.5f - 0.5f * cosf(6.2831853f * i / (n - 1));
    float s0 = x[i] * h + c * s1 - s2;
    s2 = s1;
    s1 = s0;
    wsum += h;
  }
  float re = s1 - s2 * cosf(w), im = s2 * sinf(w);
  return 2 * sqrtf(re * re + im * im) / wsum;
}

// Plays one tone step (dBFS) and measures it. Returns false if the audio stream failed.
bool toneStep(float hz, float dbfs, float &fund, float &thd, int &peak) {
  static float ph = 0;
  float amp = 32767.0f * powf(10.0f, dbfs / 20.0f);
  int m = 0;
  peak = 0;
  for (int b = 0; b < kToneBlocks; b++) {
    for (int i = 0; i < kFrames; i++) {
      float g = 1;
      if (b == 0) g = (float)i / kFrames;                    // 16 ms fade in
      if (b == kToneBlocks - 1) g = 1.0f - (float)i / kFrames;  // and out
      ph += hz / kRate;
      if (ph >= 1) ph -= 1;
      mono[i] = (int16_t)(sinf(6.2831853f * ph) * amp * g);
    }
    writeBlock(mono);
    if (!readMicBlock()) return false;
    if (b >= kMeasFrom && b < kMeasTo) {
      for (int i = 0; i < kFrames; i++) {
        measBuf[m++] = micMono[i];
        int l = abs(micStereo[2 * i]), r = abs(micStereo[2 * i + 1]);
        if (l > peak) peak = l;
        if (r > peak) peak = r;
      }
    }
  }
  fund = toneAmp(measBuf, kMeasN, hz);
  float h2 = 0;
  for (int k = 2; k <= 5 && hz * k < 7000; k++) {
    float a = toneAmp(measBuf, kMeasN, hz * k);
    h2 += a * a;
  }
  thd = fund > 1 ? sqrtf(h2) / fund : 0;
  return true;
}
}  // namespace

void runSpeakerTest() {
  Serial.println("[Speaker] test: tones from 150 Hz to 3.2 kHz, each rising from quiet until it distorts (about a minute).");
  Serial.println("[Speaker] keep the room quiet.");
  drainMic();
  board::amp(true);
  curPhase = cc::AlarmPhase::Ringing;
  // room noise at each test frequency's harmonics would read as distortion: measure it first
  float maxDb[kNTest], respDb[kNTest], thdAt[kNTest];
  for (int f = 0; f < kNTest; f++) {
    float hz = kTestHz[f];
    float noiseFund, noiseThd;
    int pk;
    if (!toneStep(hz, -120, noiseFund, noiseThd, pk)) break;
    float best = -99, bestResp = 0, bestThd = 0, lastFund = 0;
    Serial.printf("[Speaker] %4.0f Hz:", hz);
    for (float db = -36; db <= 0.01f; db += 3) {
      float fund, thd;
      if (!toneStep(hz, db, fund, thd, pk)) break;
      float grow = lastFund > 0 ? 20 * log10f(fund / lastFund) : 3;
      bool clip = pk >= 32000;
      bool ok = thd < 0.03f && !clip && grow > 2.0f && fund > 8 * noiseFund;
      Serial.printf(" %+.0f:%s%.1f%%", db, clip ? "CLIP " : "", thd * 100);
      if (ok) { best = db; bestResp = 20 * log10f(fund / 32767.0f) - db; bestThd = thd; }
      lastFund = fund;
      if (thd > 0.10f || clip) break;  // well past the limit: spare the speaker
    }
    maxDb[f] = best;
    respDb[f] = bestResp;
    thdAt[f] = bestThd;
    Serial.printf("\n[Speaker]        -> loudest clean level %+.0f dBFS (THD %.1f%%), mic hears it at %+.1f dB\n",
                  best, bestThd * 100, bestResp);
  }
  board::amp(false);
  curPhase = cc::AlarmPhase::Off;
  Serial.println("[Speaker] summary (frequency: loudest clean level dBFS / response dB at the mics):");
  Serial.print("SPEAKERCURVE");
  for (int f = 0; f < kNTest; f++) Serial.printf(" %.0f:%.0f/%.1f", kTestHz[f], maxDb[f], respDb[f]);
  Serial.println();
  (void)thdAt;
}

void runCapture() {
  if (!capBuf) capBuf = (int16_t *)heap_caps_malloc(sizeof(int16_t) * 3 * kCapBlocks * kFrames, MALLOC_CAP_SPIRAM);
  if (!capBuf) { Serial.println("[Capture] not enough PSRAM"); return; }
  static cc::ThemeSong cap;  // static: too big for the task stack
  if (!cap.begin((cc::Season)capSeason, capY, capM, capD, kRate, false))
    cap.begin(cc::Season::Christmas, 2026, 12, 25, kRate, false);
  Serial.printf("[Capture] recording %d s with %s\n", kCapSeconds, cap.description());
  Serial.println("[Capture] stay quiet until the song stops (5-35 s), then say \"okay, I'm up\" once.");
  cap.restart(0.7f);
  drainMic();
  board::amp(true);
  curPhase = cc::AlarmPhase::Ringing;
  float ph = 0;
  for (int b = 0; b < kCapBlocks; b++) {
    float t0 = (float)b * kFrames / kRate;
    if (t0 >= 2 && t0 < 5) {  // log sweep
      for (int i = 0; i < kFrames; i++) {
        float t = t0 - 2 + (float)i / kRate, u = t / 3.0f;
        float f = 100.0f * powf(70.0f, u);
        ph += f / kRate;
        if (ph >= 1) ph -= 1;
        float env = fminf(1.0f, fminf(t, 3.0f - t) / 0.05f);
        mono[i] = (int16_t)(sinf(6.2831853f * ph) * 0.15f * env * 32767);  // (0.3 clipped the mics)
      }
    } else if (t0 >= 5 && t0 < 35) {
      if (cap.finished()) cap.restart(0.7f);
      cap.render(mono, kFrames);
    } else {
      memset(mono, 0, sizeof(mono));
    }
    writeBlock(mono);
    if (!readMicBlock()) memset(micStereo, 0, sizeof(micStereo));
    int16_t *d = capBuf + (size_t)b * kFrames * 3;
    for (int i = 0; i < kFrames; i++) {
      d[3 * i] = mono[i];
      d[3 * i + 1] = micStereo[2 * i];
      d[3 * i + 2] = micStereo[2 * i + 1];
    }
    level = 0;
  }
  board::amp(false);
  curPhase = cc::AlarmPhase::Off;
  // dump
  const int bytes = sizeof(int16_t) * 3 * kCapBlocks * kFrames;
  Serial.printf("AUDIOCAP BEGIN %d %lu 3\n", bytes, (unsigned long)kRate);
  const uint8_t *p = (const uint8_t *)capBuf;
  int seq = 0;
  for (int off = 0; off < bytes; off += 384, seq++) {
    b64line(seq, p + off, bytes - off < 384 ? bytes - off : 384);
    if ((seq & 63) == 0) vTaskDelay(1);
  }
  Serial.printf("AUDIOCAP END %d\n", seq);
  Serial.println("[Capture] done - if you used tools/capture_audio.py, the WAV file is saved");
}

void task(void *) {
  float volume = kStartVolume;
  uint32_t ringStart = 0, listenStart = 0, fadeStart = 0, lastLog = 0;
  enum State { Idle, Play, Listen, Ambient, FadeOut } st = Idle;

  for (;;) {
    if (stopReq) {
      stopReq = false;
      st = Idle;
      board::amp(false);
      curPhase = cc::AlarmPhase::Off;
      level = 0;
    }
    if (rateTestReq) {
      rateTestReq = false;
      if (st != Idle) { board::amp(false); st = Idle; }
      runRateTest();
      continue;
    }
    if (speakerTestReq) {
      speakerTestReq = false;
      if (st != Idle) { board::amp(false); st = Idle; }
      runSpeakerTest();
      continue;
    }
    if (captureReq) {
      captureReq = false;
      if (st != Idle) { board::amp(false); st = Idle; }
      runCapture();
      continue;
    }
    if (startReq) {
      startReq = false;
      cc::Season season = (cc::Season)reqSeason;
      ringStart = lastLog = millis();
      level = 0;
      if (song.begin(season, reqY, reqM, reqD, kRate, reqRainy)) {
        desc = song.description();
        Serial.printf("[Alarm] ringing (%s): %s\n", cc::seasonName(season), desc);
        volume = kStartVolume;
        song.restart(volume);
        st = Play;
      } else {
        ambient.begin(reqY, reqM, reqD, kRate, reqRainy);
        ambient.setLevel(kDroneLevel);  // steady volume, after a few seconds' fade-in
        desc = ambient.description();
        Serial.printf("[Alarm] ringing: %s\n", desc);
        st = Ambient;
      }
      bell.begin(kRate);
      if (!aecOk) Serial.println("[Alarm] (no echo canceller: out of memory)");
      startListening();
      board::amp(true);  // stays on, pauses included, until the alarm stops
      curPhase = cc::AlarmPhase::Ringing;
    }

    if (st == Idle) {
      writeSilence();  // keeps MCLK running for the codecs
      drainMic();
      flashNow = 0;
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }

    // ---- one block out, one block in, echo cancelled
    uint32_t now = millis();
    {  // The I2S buffers hold 6 blocks (96 ms), so a slow block now and then
       // (the delay search's FFTs) is absorbed. Only a gap longer than the
       // buffers would let the speaker run dry and slip the echo timing.
      uint32_t us = micros();
      if (lastUs) {
        uint32_t gap = us - lastUs;
        if (gap > maxGapUs) maxGapUs = gap;
        if (gap > 80000) lateBlocks++;
      }
      lastUs = us;
    }
    uint32_t c0 = micros();
    if (st == Play) {
      song.render(mono, kFrames);
      flashNow = song.flash();
    } else if (st == Listen) {
      memset(mono, 0, sizeof(mono));
      flashNow = 0;
    } else {
      ambient.render(mono, kFrames);
      flashNow = ambient.flash();
    }
    // the bell, in step with the icon's shakes: over the music and in the
    // listening pauses too (it stays below 1 kHz, under the voice band)
    if (st == Play || st == Listen) bell.add(mono, kFrames, now + kOutLatencyMs, kBellLevel * volume / 0.7f);
    else if (st == Ambient) bell.add(mono, kFrames, now + kOutLatencyMs, kBellLevel * 0.8f);
    uint32_t busy = micros() - c0;
    writeBlock(mono);
    blocksDone++;
    if (!readMicBlock()) continue;
    cancelEcho(busy);

    bool heard = false;
    const char *how = "";
    switch (st) {
      case Play:  // over the song: only once the echo canceller has locked on
        if (kListenOverSongs && echoReady()) {
          heard = voiceSong.feed(clean8, micB, refB, kFrames / 2);
          level = voiceSong.level();
          how = "over the music";
        } else {
          voiceSong.startWindow();
          level = 0;
        }
        if (!heard && song.finished()) {
          voice.startWindow();
          pauseLoudest = 0;
          listenStart = now;
          level = 0;
          st = Listen;
          curPhase = cc::AlarmPhase::Listening;
        }
        break;
      case Listen:  // the pause: the echo canceller removes the room's ringing
        heard = voice.feed(clean8, kFrames / 2);
        level = voice.level();
        if (level > pauseLoudest) pauseLoudest = level;
        how = "in the pause";
        if (!heard && now - listenStart > kListenMs) {
          Serial.printf("[Alarm] pause over: loudest sound %.0f%% of what counts as a voice\n",
                        fminf(100.0f, pauseLoudest * 200.0f));
          volume = fminf(0.7f, volume + kVolumeStep);  // louder each time, but not into distortion
          song.restart(volume);
          voiceSong.startWindow();
          st = Play;
          curPhase = cc::AlarmPhase::Ringing;
        }
        break;
      case Ambient:
        if (aecOn && aec.msSinceClear() < aec.settleMs) voiceAmb.startWindow();  // filter just cleared: don't listen yet
        else if (aecOn) heard = voiceAmb.feed(clean8, micB, refB, kFrames / 2);
        else heard = voiceAmb.feed(micB, kFrames / 2);
        level = voiceAmb.level();
        how = "over the ambient music";
        break;
      default:
        break;
    }

    if (heard) {
      Serial.printf("[Alarm] voice heard %s - alarm off\n", how);
      if (st == Play || st == Ambient)
        Serial.printf("[Alarm]   (echo removed %.0f dB, clean/mic %.1fx usual, vs music %.1fx usual)\n", aec.erleDb(),
                      st == Play ? voiceSong.lastRatioX() : voiceAmb.lastRatioX(), st == Play ? voiceSong.lastLeakX() : voiceAmb.lastLeakX());
      if (st == Ambient) {
        ambient.setLevel(0);
        fadeStart = now;
        st = FadeOut;
        curPhase = cc::AlarmPhase::Listening;
      } else {
        board::amp(false);
        st = Idle;
        curPhase = cc::AlarmPhase::Off;
        level = 0;
        continue;
      }
    }
    checkLoad(busy, now - ringStart);
    if (st != FadeOut && now - lastLog > 15000) { lastLog = now; logListening(now - ringStart); }

    if (st == FadeOut && now - fadeStart > kFadeOutMs) {
      board::amp(false);
      st = Idle;
      curPhase = cc::AlarmPhase::Off;
      level = 0;
    } else if (st != FadeOut && now - ringStart > kGiveUpMs) {
      Serial.println("[Alarm] gave up after 30 min");
      if (st == Ambient) {
        ambient.setLevel(0);
        fadeStart = now;
        st = FadeOut;
      } else {
        board::amp(false);
        st = Idle;
        curPhase = cc::AlarmPhase::Off;
        level = 0;
      }
    }
  }
}
}  // namespace

bool begin() {
  bool ok = board::audioBegin(kRate, &tx, &rx);
  cc::musicAlloc = psram;
  aecOk = aec.begin(kRate / 2, psram, 256, 400);  // 8 kHz, 32 ms of echo (the clock's measured echo is ~10 ms long), up to 400 ms away
  // in the song's pauses: the speech band at 8 kHz, more sensitive than over music
  voice.begin(kRate / 2);
  voice.setBand(1400, 3500);
  voice.minZcr = 0.16f;
  voice.maxZcr = 0.9f;
  voice.minRms = 20;
  voice.snrRatio = 2.2f;          // ~7 dB above the room
  voice.voiceMsToTrigger = 240;
  voice.ignoreMs = 300;
  voiceAmb.begin(kRate / 2);
  voiceAmb.setBand(1400, 3500);  // the ambient music stays below ~900 Hz
  voiceAmb.minZcr = 0.16f;       // zero crossings per sample, at 8 kHz
  voiceAmb.maxZcr = 0.9f;
  voiceAmb.minRms = 30;
  voiceAmb.voiceMsToTrigger = 240;  // voiced frames within the last second
  voiceAmb.ignoreMs = 4000;      // give the echo canceller a moment to settle
  voiceSong.begin(kRate / 2);
  voiceSong.setBand(1400, 3500);
  voiceSong.minZcr = 0.16f;
  voiceSong.maxZcr = 0.9f;
  voiceSong.minRms = 30;
  voiceSong.voiceMsToTrigger = 240;
  voiceSong.ratioK = 2.5f;           // stricter than over the ambient music: songs are busier
  voiceSong.refK = 4.0f;             // (tuned on a recording from this clock)
  xTaskCreatePinnedToCore(task, "alarmAudio", 8192, nullptr, 3, &taskHandle, 0);
  return ok;
}

void start(int y, int m, int d, bool rainy, cc::Season season) {
  reqY = y; reqM = m; reqD = d; reqRainy = rainy;
  reqSeason = (int)season;
  startReq = true;
}

void stop() { stopReq = true; }
void startSpeakerTest() { speakerTestReq = true; }
void startRateTest() { rateTestReq = true; }

void startCapture(cc::Season s, int y, int m, int d) {
  capSeason = (int)(s == cc::Season::None ? cc::Season::Christmas : s);
  capY = y; capM = m; capD = d;
  captureReq = true;
}
bool active() { return curPhase != cc::AlarmPhase::Off || startReq; }
cc::AlarmPhase phase() { return curPhase; }
float micLevel() { return level; }
float flash() { return curPhase != cc::AlarmPhase::Off ? flashNow : 0.0f; }
const char *tuneName() { return desc; }
unsigned stackSpare() { return taskHandle ? uxTaskGetStackHighWaterMark(taskHandle) : 0; }

}  // namespace alarm_audio
