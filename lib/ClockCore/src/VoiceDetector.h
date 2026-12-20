// VoiceDetector.h -- "did someone talk?" for turning off the alarm.
//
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
  bool triggered() const { return triggered_; }
  float level() const { return level_; }    // 0..1, for the on-screen meter

  // Tunables
  float voiceMsToTrigger = 700;   // how much talking is needed
  float ignoreMs = 250;           // skip the speaker's echo at the gap start
  float snrRatio = 4.0f;          // ~12 dB above the room's noise floor
  float minRms = 250;             // absolute floor (16-bit units)

 private:
  int sr_ = 16000;
  int frameLen_ = 320, frameFill_ = 0;
  double sumSq_ = 0;
  int zc_ = 0;
  float prev_ = 0, hp_ = 0, lpState_ = 0, lastY_ = 0;
  float floor_ = 0;
  float voicedMs_ = 0, elapsedMs_ = 0;
  float level_ = 0;
  bool triggered_ = false;
};

}  // namespace cc
