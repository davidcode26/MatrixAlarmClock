// Music.h -- the alarm's music.
//
//  * ThemeSong: on holiday/birthday mornings, a public-domain song for the
//    theme (or an original tune in the theme's style), arranged with
//    instruments and light percussion. A different song or arrangement each
//    morning of a multi-day season. Plays once per call to restart().
//  * Ambient: on ordinary mornings, warm pads holding a four-chord
//    progression in a major key, with a soft harp arpeggio. The date picks
//    the key, progression, pattern and tempo. Plays continuously, fading in
//    over about 4 seconds.
//
// Both render 16-bit mono at any sample rate and need no files.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "Seasons.h"

namespace cc {

// Large buffers (reverb, note lists) come from here. The firmware points it
// at PSRAM so the main RAM stays free; the simulator uses malloc.
extern void *(*musicAlloc)(size_t bytes);

class ThemeSong {
 public:
  bool begin(Season s, int year, int month, int day, int sampleRate, bool rainy);  // false: no theme music
  void restart(float volume);       // play from the top at volume 0..1
  void render(int16_t *out, int n);
  bool finished() const { return pos_ >= length_; }
  float flash() const { return flash_; }       // lightning (rainy days)
  const char *description() const { return desc_; }

  struct Event { uint32_t start, dur; uint8_t kind, midi, inst; uint8_t vel; };
  // envelopes decay by multiplying each sample (no exp() per sample)
  struct Voice { bool on; uint32_t age, dur; float phC, incC, phM, incM, vel, vib; uint8_t inst, kind; uint32_t noise; float lp, hp;
                 float d, kD, idxD, kIdx, rel, kRel, p2, kP2; uint32_t pc, pm, ic, im; };

 private:
  void add(uint32_t start, uint32_t dur, uint8_t kind, int midi, uint8_t inst, float vel);
  void startEvent(const Event &e);
  void renderVoices(float *acc, int len);
  int sr_ = 16000;
  float volume_ = 0.5f;
  uint32_t pos_ = 0, length_ = 0, offset_ = 0;
  Event *ev_ = nullptr;
  int nEv_ = 0, next_ = 0;
  static const int kMaxEvents = 2400;
  static const int kVoices = 20;
  Voice v_[kVoices];
  float lp_ = 0;
  struct Bq { float b0, b1, b2, a1, a2, z1, z2; } lp4_[4];  // output low-pass
  Bq eq_[3];  // speaker EQ: 4th-order high-pass at 350 Hz + a dip at the speaker's 1 kHz peak
  // thunder intro on rainy days
  bool thunder_ = false;
  uint32_t thunderLen_ = 0, noise_ = 1;
  float tb1_ = 0, tb2_ = 0, tc_ = 0, rumble_ = 0, rumbleT_ = 0, flash_ = 0;
  uint32_t crackAt_[3] = {0, 0, 0};
  float crackAmp_[3] = {0, 0, 0};
  float thunderSample();
  char desc_[160];
};

// A small, soft bell that rings with the alarm icon's shaking: a light tap
// each time the icon swings to one side, in bursts with the shakes. Mixed on
// top of the music (any music) with add(). Its tones are kept below 1 kHz,
// out of the band the alarm listens to for your voice.
class AlarmBell {
 public:
  void begin(int sampleRate) { sr_ = sampleRate; env_ = 0; att_ = 0; duck_ = 1; last_ = -1; }
  // Adds the bell to n samples whose first one will be heard at msNow (the
  // clock's millis(), on the same clock as the icon), at loudness 0..1.
  void add(int16_t *buf, int n, uint32_t msNow, float level);
 private:
  int sr_ = 16000;
  float env_ = 0, att_ = 0, duck_ = 1, ph_[3] = {0, 0, 0}, accent_ = 1;
  int64_t last_ = -1;  // the last tap (index since the start), so each is struck once
};

class Ambient {
 public:
  void begin(int year, int month, int day, int sampleRate, bool rainy);
  void render(int16_t *out, int n);   // never finishes; fades in by itself
  void setLevel(float level) { level_ = level; }  // overall loudness 0..1 (ramps smoothly)
  void setFadeSeconds(float s) { fadeSec_ = s > 1 ? s : 1; }  // fade-in from silence (default 4 s)
  float flash() const { return flash_; }
  const char *description() const { return desc_; }

 private:
  struct Tone { bool on; float ph, inc, amp, att, rel, age, life; };
  int sr_ = 16000;
  uint32_t pos_ = 0, rng_ = 1;
  static constexpr float kBloomSec = 1.2f;
  float bloomPh_ = 0;
  float level_ = 0.8f, gain_ = 0, fadeSec_ = 4, limEnv_ = 0, limGain_ = 1;
  int root_ = 50, chordLen_ = 0, nChords_ = 0, chord_ = 0;
  int chords_[6][5];
  float incs_[6][5];   // phase step per sample for each chord note
  float phase_[2][5][2];      // two chord slots x 5 notes x 2 detuned oscillators
  float lfo_[5];
  int slot_ = 0;
  uint32_t chordStart_ = 0, nextTone_ = 0;
  int scale_[7], scaleLen_ = 5;
  Tone tones_[6];
  // arpeggio: soft plucked notes from the current chord, on eighth notes
  struct Pluck { bool on; float ph, ph2, inc, amp, env, decay; };
  Pluck pl_[6];
  int plNext_ = 0;
  int arp_[6][4];            // per chord: four arpeggio notes (midi)
  int pattern_[8];           // which of the four, for each eighth of a bar
  uint32_t eighth_ = 0;      // samples per eighth note
  uint32_t nextPluck_ = 0;
  int step_ = 0;
  float lp1_ = 0, lp2_ = 0, hp_ = 0, prevIn_ = 0;
  // reverb (in musicAlloc memory)
  float *comb_[4] = {nullptr, nullptr, nullptr, nullptr};
  int combLen_[4], combPos_[4];
  float combLp_[4];
  float *ap_[2] = {nullptr, nullptr};
  int apLen_[2], apPos_[2];
  // rain + distant thunder on rainy mornings
  bool rainy_ = false;
  float rain1_ = 0, rain2_ = 0, rain3_ = 0, gust_ = 0.5f, gustT_ = 0.5f, rumble_ = 0, rumbleEnv_ = 0, flash_ = 0;
  uint32_t nextRumble_ = 0;
  float b1_ = 0, b2_ = 0;
  char desc_[96];
  float nextRand();
};

}  // namespace cc
