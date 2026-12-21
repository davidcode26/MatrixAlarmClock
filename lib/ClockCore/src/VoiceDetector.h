// VoiceDetector.h -- "did someone talk?" for turning off the alarm.
//
// Two ways to use it:
//  * themed songs: listens during the quiet gaps between plays;
//  * ambient music: listens continuously to the echo-cancelled mic signal,
//    with setBand(1200, 3500) so it only hears the speech band, above the
//    low-passed music.
// Listens during the quiet gaps between melody phrases. It triggers after
// about 0.7 s of voice-like sound (loud compared with the room, in the speech
// pitch range, not hiss) within one listening window. It does not recognise
// words: any short sentence works, e.g. "okay, I'm up".
#pragma once
#include <stdint.h>

namespace cc {

class VoiceDetector {
 public:
  void begin(int sampleRate);
  void startWindow();                       // call at the start of each quiet gap
  bool feed(const int16_t *mono, int n);    // returns true once voice heard
  // Echo-cancelled mode: `clean` is the mic after the echo canceller, `mic`
  // the raw mic. Music that leaks through the canceller rises and falls in
  // both together, but a voice in the room makes `clean` jump relative to
  // `mic`, so the ratio of the two (in the speech band) is what's watched.
  bool feed(const int16_t *clean, const int16_t *mic, int n);
  // ...and with the music sent to the speaker (same rate), which also
  // screens out the speaker's own distortion
  bool feed(const int16_t *clean, const int16_t *mic, const int16_t *ref, int n);
  float refK = 3.0f;              // voice must be this much above the music's usual leak into the band
  float ratioK = 1.8f;            // echo mode: clean/mic must rise this much above normal
  bool triggered() const { return triggered_; }
  bool voicedNow() const { return voicedNow_; }  // the last 20 ms frame sounded like voice
  // Listen only between these frequencies (8th-order high-pass, 2nd-order
  // low-pass). 0, 0 = the original wide band.
  void setBand(float lowHz, float highHz);
  float level() const { return level_; }    // 0..1, for the on-screen meter (1 = loud enough to count)
  // Over music, for the log: how far the last frame's clean/mic ratio and
  // leak (clean against the music) were above their usual values, in times.
  float lastRatioX() const { return lastRatioX_; }
  float lastLeakX() const { return lastLeakX_; }

  // Tunables
  float voiceMsToTrigger = 700;   // how much talking (within the last second) is needed
  float ignoreMs = 250;           // skip the speaker's echo at the gap start
  float snrRatio = 4.0f;          // ~12 dB above the room's noise floor
  float minRms = 250;             // absolute floor (16-bit units)
  float minZcr = 0.01f, maxZcr = 0.30f;  // zero-crossing range that counts as voice

 private:
  int sr_ = 16000;
  int frameLen_ = 320, frameFill_ = 0;
  float sumSq_ = 0;   // float, not double: the ESP32 has no double-precision hardware
  int zc_ = 0;
  float prev_ = 0, hp_ = 0, lpState_ = 0, lastY_ = 0;
  float floor_ = 0;
  float voicedMs_ = 0, elapsedMs_ = 0;
  uint64_t hist_ = 0;  // voiced flags of the last 64 frames (20 ms each)
  float level_ = 0;
  bool triggered_ = false, voicedNow_ = false;
  float lastRatioX_ = 0, lastLeakX_ = 0;
  // echo mode: the same band filter for the raw mic, and the normal clean/mic ratio
  struct Bq2 { float b0, b1, b2, a1, a2, z1, z2; } mq_[5];
  float micSq_ = 0;
  float ratioBase_ = -1, micFloor_ = 0, leakBase_ = -1, refRms_ = -1, refSq_ = 0, refEnv_ = 0;
  int ratioFrames_ = 0;
  bool frameDone(float rms, float micRms, bool echoMode);
  bool band_ = false;
  struct Bq { float b0, b1, b2, a1, a2, z1, z2; } bq_[5];
};

}  // namespace cc
