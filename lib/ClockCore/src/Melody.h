// Melody.h -- a different, gentle wake-up tune every day.
//
// The date seeds every choice: key, scale, tempo, chord progression, rhythm,
// instrument and accompaniment style. The same date always gives the same
// tune, so you can preview tomorrow's on the Mac with
//   ./clocksim --melody 2026-12-21
#pragma once
#include <stdint.h>

namespace cc {

class Melody {
 public:
  // rainy = true adds a rolling thunder intro to every phrase.
  void begin(int year, int month, int day, int sampleRate, bool rainy = false);
  void restart(float volume);           // play from the top at volume 0..1
  void render(int16_t *out, int n);     // mono 16-bit samples
  bool finished() const { return pos_ >= length_; }
  float durationSeconds() const { return length_ / (float)sr_; }
  const char *description() const { return desc_; }
  // 0..1 brightness of the most recent thunder crack, for a lightning flash.
  float flash() const { return flash_; }

 private:
  struct Note { uint32_t start, dur; uint8_t midi; float vel; uint8_t inst; };
  struct Voice {
    bool on; uint32_t age, dur; float phC, incC, phM, incM, vel; uint8_t inst;
  };
  struct Inst { float ratio, index, indexTau, ampTau, attack, gain; };

  static const int kMaxNotes = 160;
  static const int kVoices = 14;

  void addNote(uint32_t start, uint32_t dur, int midi, float vel, uint8_t inst);

  int sr_ = 16000;
  float volume_ = 0.5f;
  uint32_t pos_ = 0, length_ = 0;
  Note notes_[kMaxNotes];
  int numNotes_ = 0, nextNote_ = 0;
  Voice voices_[kVoices];
  Inst inst_[2];   // 0 = lead, 1 = accompaniment
  float lp_ = 0;   // gentle output smoothing

  // thunder
  bool thunder_ = false;
  uint32_t offset_ = 0;        // melody starts after the thunder intro
  uint32_t thunderLen_ = 0;
  uint32_t crackAt_[3] = {0, 0, 0};
  float crackAmp_[3] = {0, 0, 0};
  uint32_t noise_ = 1;
  float tb1_ = 0, tb2_ = 0, tc_ = 0, rumbleMod_ = 0, rumbleTarget_ = 0;
  float flash_ = 0;
  float thunderSample();
  char desc_[96];
};

}  // namespace cc
