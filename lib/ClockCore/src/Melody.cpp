// Melody.cpp -- date-seeded composer + small FM synthesiser.
#include "Melody.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace cc {

namespace {

struct Rng {
  uint32_t s;
  explicit Rng(uint32_t seed) : s(seed ? seed : 0x9E3779B9u) { for (int i = 0; i < 8; i++) next(); }
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  int range(int n) { return (int)(next() % (uint32_t)n); }
  float unit() { return (next() & 0xFFFFFF) / 16777216.0f; }
};

const float kTwoPi = 6.2831853f;

// Sine lookup with linear interpolation (phase in 0..1).
float fastSin(float ph) {
  static float lut[1025];
  static bool ready = false;
  if (!ready) {
    for (int i = 0; i <= 1024; i++) lut[i] = sinf(kTwoPi * i / 1024.0f);
    ready = true;
  }
  ph -= floorf(ph);
  float f = ph * 1024.0f;
  int i = (int)f;
  return lut[i] + (lut[i + 1] - lut[i]) * (f - i);
}

float midiHz(float m) { return 440.0f * powf(2.0f, (m - 69.0f) / 12.0f); }

const char *kNoteNames[] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

struct ScaleDef { const char *name; int n; int steps[7]; };
const ScaleDef kScales[] = {
  {"major pentatonic", 5, {0, 2, 4, 7, 9}},
  {"major", 7, {0, 2, 4, 5, 7, 9, 11}},
  {"lydian", 7, {0, 2, 4, 6, 7, 9, 11}},
  {"mixolydian", 7, {0, 2, 4, 5, 7, 9, 10}},
};
const int kScaleWeights[] = {4, 3, 2, 2};

// Chord progressions as major-scale degrees (0 = I).
struct Prog { const char *name; int deg[4]; };
const Prog kProgs[] = {
  {"I-V-vi-IV", {0, 4, 5, 3}}, {"I-IV-V-I", {0, 3, 4, 0}}, {"I-vi-IV-V", {0, 5, 3, 4}},
  {"vi-IV-I-V", {5, 3, 0, 4}}, {"I-iii-IV-V", {0, 2, 3, 4}}, {"IV-I-V-I", {3, 0, 4, 0}},
};
const int kMajor[7] = {0, 2, 4, 5, 7, 9, 11};

// Rhythms for one 4/4 bar, in eighth notes (sum = 8). 0 terminates.
const uint8_t kRhythms[][7] = {
  {2, 2, 2, 2, 0}, {1, 1, 2, 2, 2, 0}, {3, 1, 2, 2, 0}, {2, 1, 1, 4, 0},
  {2, 2, 4, 0},    {1, 1, 1, 1, 2, 2, 0}, {3, 3, 2, 0}, {2, 1, 1, 2, 2, 0},
};

struct InstDef { const char *name; float ratio, index, indexTau, ampTau, attack, gain; };
const InstDef kLeads[] = {
  {"bell", 3.5f, 2.2f, 0.35f, 1.30f, 0.004f, 0.55f},
  {"music box", 5.0f, 1.2f, 0.10f, 0.80f, 0.002f, 0.60f},
  {"marimba", 4.0f, 2.5f, 0.05f, 0.35f, 0.002f, 0.75f},
  {"soft piano", 1.0f, 1.6f, 0.30f, 0.90f, 0.006f, 0.55f},
  {"glass", 7.0f, 0.9f, 0.60f, 1.60f, 0.010f, 0.45f},
};
const InstDef kAccomp[] = {
  {"warm pad", 1.0f, 0.6f, 1.50f, 1.80f, 0.120f, 0.22f},
  {"pluck", 2.0f, 1.0f, 0.10f, 0.45f, 0.003f, 0.25f},
};

}  // namespace

void Melody::addNote(uint32_t start, uint32_t dur, int midi, float vel, uint8_t inst) {
  if (numNotes_ >= kMaxNotes) return;
  start += offset_;  // melody waits for the thunder intro
  // keep sorted by start time (insertion sort; lists are short)
  int i = numNotes_++;
  while (i > 0 && notes_[i - 1].start > start) { notes_[i] = notes_[i - 1]; i--; }
  notes_[i] = {start, dur, (uint8_t)midi, vel, inst};
}

void Melody::begin(int year, int month, int day, int sampleRate, bool rainy) {
  sr_ = sampleRate;
  numNotes_ = 0;
  thunder_ = rainy;
  uint32_t seed = (uint32_t)(year * 10000 + month * 100 + day);
  seed = seed * 2654435761u ^ 0xA5A5F00Du;
  Rng rng(seed);

  // ---- thunder intro: 2-3 cracks spread over ~2.5 s, then a long roll.
  if (thunder_) {
    Rng trng(seed ^ 0x7E57ABCDu);  // own generator: rain never changes the tune
    Rng &rng = trng;
    thunderLen_ = (uint32_t)(sr_ * (5.5f + rng.unit() * 1.5f));
    offset_ = (uint32_t)(sr_ * (2.2f + rng.unit() * 0.8f));
    for (int k = 0; k < 3; k++) {
      crackAt_[k] = (uint32_t)(sr_ * (0.05f + k * (0.5f + rng.unit() * 0.6f)));
      crackAmp_[k] = (k == 0 ? 1.0f : 0.45f + rng.unit() * 0.4f);
    }
  } else {
    thunderLen_ = 0;
    offset_ = 0;
  }

  // ---- choices for today
  int root = 60 + rng.range(8);  // C4..G4
  int wsum = 0;
  for (int w : kScaleWeights) wsum += w;
  int pick = rng.range(wsum), sc = 0;
  while (pick >= kScaleWeights[sc]) pick -= kScaleWeights[sc++];
  const ScaleDef &scale = kScales[sc];
  const Prog &prog = kProgs[rng.range(sizeof(kProgs) / sizeof(kProgs[0]))];
  int bpm = 88 + rng.range(33);
  const InstDef &lead = kLeads[rng.range(sizeof(kLeads) / sizeof(kLeads[0]))];
  int accStyle = rng.range(3);  // 0 arpeggio, 1 pad chords, 2 bass + pluck
  const InstDef &acc = kAccomp[accStyle == 1 ? 0 : 1];
  inst_[0] = {lead.ratio, lead.index, lead.indexTau, lead.ampTau, lead.attack, lead.gain};
  inst_[1] = {acc.ratio, acc.index, acc.indexTau, acc.ampTau, acc.attack, acc.gain};

  const uint32_t eighth = (uint32_t)(sr_ * 30.0f / bpm);
  const uint32_t bar = eighth * 8;

  // Melody pitches live on a scale ladder spanning two octaves above root.
  int ladder[20], nL = 0;
  for (int oct = 0; oct < 3 && nL < 20; oct++)
    for (int k = 0; k < scale.n && nL < 20; k++) ladder[nL++] = root + 12 * oct + scale.steps[k];

  auto chordTones = [&](int barIdx, int out[3]) {
    int d = prog.deg[barIdx];
    for (int k = 0; k < 3; k++) {
      int idx = d + 2 * k;
      out[k] = root + kMajor[idx % 7] + 12 * (idx / 7);
    }
  };
  auto snapToChord = [&](int li, int barIdx) {
    int ct[3];
    chordTones(barIdx, ct);
    int best = li, bestD = 99;
    for (int j = 0; j < nL; j++)
      for (int k = 0; k < 3; k++)
        if ((ladder[j] - ct[k]) % 12 == 0) {
          int dd = j > li ? j - li : li - j;
          if (dd < bestD) { bestD = dd; best = j; }
        }
    return best;
  };

  // ---- melody: A (bar 1) B (bar 2) A' (bar 3, same rhythm, new pitches) cadence (bar 4)
  int rA = rng.range(sizeof(kRhythms) / sizeof(kRhythms[0]));
  int rB = rng.range(sizeof(kRhythms) / sizeof(kRhythms[0]));
  int li = scale.n + rng.range(scale.n);  // start in the middle octave
  static const int steps[] = {-2, -1, -1, 0, 1, 1, 1, 2, 3, -3};
  for (int b = 0; b < 4; b++) {
    const uint8_t *rh = (b == 1) ? kRhythms[rB] : kRhythms[rA];
    if (b == 3) {  // cadence: short pickup notes, then a long tonic
      static const uint8_t cad[] = {1, 1, 2, 4, 0};
      rh = cad;
    }
    uint32_t t = b * bar;
    int slot = 0;
    for (int k = 0; rh[k]; k++) {
      int len = rh[k];
      li += steps[rng.range(sizeof(steps) / sizeof(steps[0]))];
      if (li < 2) li = 2 + rng.range(2);
      if (li > nL - 3) li = nL - 3 - rng.range(2);
      if (slot == 0 || slot == 4) li = snapToChord(li, b);
      if (b == 3 && rh[k + 1] == 0) {  // final note: tonic near current pitch
        int bestJ = li, bestD = 99;
        for (int j = 0; j < nL; j++)
          if ((ladder[j] - root) % 12 == 0 && (j > li ? j - li : li - j) < bestD) { bestD = j > li ? j - li : li - j; bestJ = j; }
        li = bestJ;
      }
      float vel = (slot == 0) ? 1.0f : (slot == 4 ? 0.85f : 0.7f);
      addNote(t, eighth * len, ladder[li], vel, 0);
      t += eighth * len;
      slot += len;
    }
  }

  // ---- accompaniment, an octave below
  for (int b = 0; b < 4; b++) {
    int ct[3];
    chordTones(b, ct);
    uint32_t t0 = b * bar;
    if (accStyle == 0) {          // rolling arpeggio of eighth notes
      static const int pat[8] = {0, 1, 2, 1, 0, 1, 2, 1};
      for (int k = 0; k < 8; k++) addNote(t0 + k * eighth, eighth * 2, ct[pat[k]] - 12, k % 4 == 0 ? 0.9f : 0.6f, 1);
    } else if (accStyle == 1) {   // soft held chords
      for (int k = 0; k < 3; k++) addNote(t0, bar, ct[k] - 12, 0.7f, 1);
    } else {                      // bass on 1 and 3, chord plucks on 2 and 4
      addNote(t0, eighth * 4, ct[0] - 24, 1.0f, 1);
      addNote(t0 + eighth * 4, eighth * 4, ct[0] - 24, 0.8f, 1);
      for (int k = 1; k < 3; k++) {
        addNote(t0 + eighth * 2, eighth * 2, ct[k] - 12, 0.5f, 1);
        addNote(t0 + eighth * 6, eighth * 2, ct[k] - 12, 0.5f, 1);
      }
    }
  }

  length_ = offset_ + 4 * bar + (uint32_t)(sr_ * 1.2f);  // let the last notes ring
  if (length_ < thunderLen_) length_ = thunderLen_;
  static const char *accNames[] = {"arpeggio", "pad chords", "bass + plucks"};
  snprintf(desc_, sizeof(desc_), "%s %s, %d bpm, %s, %s, %s%s", kNoteNames[root % 12], scale.name, bpm,
           lead.name, accNames[accStyle], prog.name, thunder_ ? ", thunder intro" : "");
  restart(0.5f);
}

void Melody::restart(float volume) {
  volume_ = volume < 0 ? 0 : (volume > 1 ? 1 : volume);
  pos_ = 0;
  nextNote_ = 0;
  lp_ = 0;
  memset(voices_, 0, sizeof(voices_));
  tb1_ = tb2_ = tc_ = rumbleMod_ = rumbleTarget_ = flash_ = 0;
  noise_ = 0x1234567u;
}

// Thunder = a bright noise crack, then low "brown" rumble with a slow,
// lumpy amplitude so it rolls instead of hissing.
float Melody::thunderSample() {
  if (!thunder_ || pos_ >= thunderLen_) { flash_ *= 0.999f; return 0; }
  noise_ ^= noise_ << 13; noise_ ^= noise_ >> 17; noise_ ^= noise_ << 5;
  float white = (int32_t)noise_ / 2147483648.0f;

  float t = pos_ / (float)sr_;
  float crack = 0;
  for (int k = 0; k < 3; k++) {
    if (pos_ < crackAt_[k]) continue;
    float dt = (pos_ - crackAt_[k]) / (float)sr_;
    float e = crackAmp_[k] * expf(-dt / 0.09f);
    crack += e;
    if (dt < 0.25f && e > flash_) flash_ = e;
  }
  flash_ *= 0.9995f;

  // rumble: two low-pass stages give a deep rolling sound
  tb1_ += 0.02f * (white - tb1_);
  tb2_ += 0.02f * (tb1_ - tb2_);
  if ((pos_ & 1023) == 0) rumbleTarget_ = 0.4f + 0.6f * ((noise_ >> 8) & 0xFF) / 255.0f;
  rumbleMod_ += 0.0008f * (rumbleTarget_ - rumbleMod_);
  float swell = fminf(1.0f, t / 0.4f) * expf(-t / 2.4f);
  float rumble = tb2_ * 9.0f * rumbleMod_ * swell;

  // crack: brighter noise, band-limited
  tc_ += 0.35f * (white - tc_);
  float tail = (pos_ > thunderLen_ - sr_) ? (thunderLen_ - pos_) / (float)sr_ : 1.0f;  // fade out
  return (rumble + tc_ * crack * 0.9f) * tail;
}

void Melody::render(int16_t *out, int n) {
  const float dt = 1.0f / sr_;
  for (int i = 0; i < n; i++) {
    // start any notes due now
    while (nextNote_ < numNotes_ && notes_[nextNote_].start <= pos_) {
      const Note &nt = notes_[nextNote_++];
      int slot = 0;
      uint32_t oldest = 0;
      for (int v = 0; v < kVoices; v++) {
        if (!voices_[v].on) { slot = v; break; }
        if (voices_[v].age > oldest) { oldest = voices_[v].age; slot = v; }
      }
      Voice &vo = voices_[slot];
      float hz = midiHz(nt.midi);
      vo = {true, 0, nt.dur, 0, hz * dt, 0, hz * inst_[nt.inst].ratio * dt, nt.vel, nt.inst};
    }

    float mixv = 0;
    for (int v = 0; v < kVoices; v++) {
      Voice &vo = voices_[v];
      if (!vo.on) continue;
      const Inst &in = inst_[vo.inst];
      float t = vo.age * dt;
      float env = t < in.attack ? t / in.attack : expf(-(t - in.attack) / in.ampTau);
      if (vo.age > vo.dur) env *= expf(-(float)(vo.age - vo.dur) * dt / 0.12f);  // release
      if (env < 0.0008f && t > in.attack) { vo.on = false; continue; }
      float idx = in.index * expf(-t / in.indexTau);
      float s = fastSin(vo.phC + idx * fastSin(vo.phM) / kTwoPi);
      mixv += s * env * vo.vel * in.gain;
      vo.phC += vo.incC; if (vo.phC >= 1) vo.phC -= 1;
      vo.phM += vo.incM; if (vo.phM >= 1) vo.phM -= 1;
      vo.age++;
    }
    mixv += thunderSample() * 1.6f;
    lp_ += 0.6f * (mixv - lp_);  // soften harsh highs a little
    float y = lp_ * 1.1f * volume_;
    y = y / (1.0f + fabsf(y));    // soft clip, never harsh distortion
    out[i] = (int16_t)(y * 32000.0f);
    pos_++;
  }
}

}  // namespace cc
