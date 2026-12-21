// Music.cpp -- themed songs (arranged on the fly), the ambient music and the alarm bell.
#include "Music.h"
#include "Seasons.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "Songs.h"

#ifndef SONG_LP
#define SONG_LP 0  // Hz; 0 = off (a low-pass here would let the mics hear you over songs, but muffles them)
#endif

namespace cc {

static void *defaultAlloc(size_t n) { return malloc(n); }
void *(*musicAlloc)(size_t bytes) = defaultAlloc;

namespace {

const float kTwoPi = 6.2831853f;

struct Rng {
  uint32_t s;
  explicit Rng(uint32_t seed) : s(seed ? seed : 0x9E3779B9u) { for (int i = 0; i < 8; i++) next(); }
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  int range(int n) { return (int)(next() % (uint32_t)n); }
  float unit() { return (next() & 0xFFFFFF) / 16777216.0f; }
};

// sine of a phase in cycles, by table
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

// The speaker test found the amplifier clips hard between -6 and -3 dBFS
// (distortion jumping from ~3 % to 60-100 % at every frequency). So nothing
// leaves the music above 0.56 of full scale: below 0.48 it passes untouched,
// above that it bends smoothly toward the ceiling. This is a safety net only:
// bending the waveform is itself distortion, so the music's own limiters keep
// it under the knee (the ambient's at LIMX, the bell by ducking the music).
float outputCeiling(float y) {
  const float knee = 0.48f, ceil = 0.56f, span = ceil - knee;
  float a = fabsf(y);
  if (a <= knee) return y;
  float over = (a - knee) / span;
  float v = knee + span * over / (1.0f + over);  // approaches ceil, never reaches it
  return y < 0 ? -v : v;
}

long dayNum(int y, int m, int d) {
  y -= m <= 2;
  long era = (y >= 0 ? y : y - 399) / 400;
  long yoe = y - era * 400;
  long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

const char *kNoteNames[] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

// ---------------------------------------------------------------- instruments
// Two-operator FM. Plucked/struck sounds decay; sustained ones hold at
// `sustain` while the note lasts, then release.
struct Inst { const char *name; float ratio, index, indexTau, ampTau, attack, gain, sustain, vibrato, release; };
enum {
  I_BELLS, I_MUSICBOX, I_MARIMBA, I_PIANO, I_CELESTA, I_BRASS, I_CLARINET, I_FLUTE,
  I_FIDDLE, I_STRINGS, I_ORGAN, I_GUITAR, I_TRUMPET, I_ACCORDION, I_BASS, I_TUBA
};
const Inst kInst[] = {
  {"glockenspiel", 3.5f, 2.0f, 0.30f, 1.20f, 0.003f, 0.50f, 0.00f, 0.000f, 0.25f},
  {"music box", 5.0f, 1.2f, 0.10f, 0.80f, 0.002f, 0.60f, 0.00f, 0.000f, 0.25f},
  {"marimba", 4.0f, 2.2f, 0.05f, 0.35f, 0.002f, 0.75f, 0.00f, 0.000f, 0.10f},
  {"piano", 1.0f, 1.6f, 0.30f, 0.90f, 0.005f, 0.55f, 0.00f, 0.000f, 0.15f},
  {"celesta", 7.0f, 0.9f, 0.60f, 1.60f, 0.010f, 0.45f, 0.00f, 0.000f, 0.30f},
  {"brass", 1.0f, 2.6f, 2.00f, 0.50f, 0.040f, 0.40f, 0.75f, 0.004f, 0.10f},
  {"clarinet", 2.0f, 1.4f, 3.00f, 0.60f, 0.030f, 0.42f, 0.80f, 0.003f, 0.08f},
  {"flute", 1.0f, 0.5f, 3.00f, 0.60f, 0.040f, 0.50f, 0.80f, 0.006f, 0.08f},
  {"fiddle", 1.0f, 2.0f, 3.00f, 0.60f, 0.050f, 0.40f, 0.80f, 0.008f, 0.10f},
  {"strings", 1.0f, 0.9f, 3.00f, 2.00f, 0.150f, 0.30f, 0.85f, 0.004f, 0.30f},
  {"organ", 2.0f, 1.0f, 9.00f, 9.00f, 0.010f, 0.32f, 0.95f, 0.000f, 0.06f},
  {"guitar", 1.0f, 2.2f, 0.06f, 0.50f, 0.002f, 0.55f, 0.00f, 0.000f, 0.10f},
  {"trumpet", 1.0f, 3.2f, 2.00f, 0.60f, 0.030f, 0.36f, 0.80f, 0.006f, 0.08f},
  {"accordion", 1.003f, 1.6f, 9.00f, 9.00f, 0.030f, 0.35f, 0.90f, 0.000f, 0.06f},
  {"bass", 1.0f, 1.2f, 0.10f, 0.60f, 0.003f, 0.90f, 0.00f, 0.000f, 0.08f},
  {"tuba", 1.0f, 1.5f, 1.00f, 0.30f, 0.020f, 0.80f, 0.60f, 0.000f, 0.08f},
};

// percussion kinds (Event::kind)
enum { K_NOTE, K_KICK, K_SNARE, K_HAT, K_SLEIGH, K_SHAKER, K_BLOCK, K_TOM, K_TAMB, K_CLAVE };
enum { P_NONE, P_GENTLE, P_SLEIGH, P_MARCH, P_SECONDLINE, P_JIG, P_LATIN, P_SPOOKY, P_SWING, P_BLOCK, P_FREYLEKHS, P_WALTZ };
enum { A_BLOCK, A_OOMPAH, A_ARP, A_PAD };
const char *kPercNames[] = {"no drums", "shaker", "sleigh bells", "march", "second line", "bodhran", "clave + shaker",
                            "spooky toms", "swing", "woodblock", "freylekhs", "waltz"};
const char *kAccNames[] = {"chords", "oom-pah", "arpeggios", "pads"};

struct Style {
  Season s;
  uint8_t leads[3], accs[2], percs[2], accStyles[2], bass;
};
const Style kStyles[] = {
  {Season::Christmas, {I_BELLS, I_CELESTA, I_BRASS}, {I_PIANO, I_STRINGS}, {P_SLEIGH, P_SLEIGH}, {A_OOMPAH, A_ARP}, I_BASS},
  {Season::NewYear, {I_PIANO, I_CLARINET, I_FLUTE}, {I_STRINGS, I_PIANO}, {P_GENTLE, P_NONE}, {A_PAD, A_ARP}, I_BASS},
  {Season::Valentine, {I_PIANO, I_MUSICBOX, I_FLUTE}, {I_STRINGS, I_PIANO}, {P_NONE, P_NONE}, {A_ARP, A_PAD}, I_BASS},
  {Season::MardiGras, {I_TRUMPET, I_CLARINET, I_BRASS}, {I_PIANO, I_GUITAR}, {P_SECONDLINE, P_SECONDLINE}, {A_OOMPAH, A_OOMPAH}, I_TUBA},
  {Season::StPatrick, {I_FIDDLE, I_FLUTE, I_ACCORDION}, {I_GUITAR, I_ACCORDION}, {P_JIG, P_JIG}, {A_OOMPAH, A_BLOCK}, I_BASS},
  {Season::Easter, {I_FLUTE, I_MARIMBA, I_MUSICBOX}, {I_GUITAR, I_PIANO}, {P_GENTLE, P_BLOCK}, {A_ARP, A_ARP}, I_BASS},
  {Season::Fiesta, {I_TRUMPET, I_MARIMBA, I_ACCORDION}, {I_GUITAR, I_GUITAR}, {P_LATIN, P_LATIN}, {A_OOMPAH, A_OOMPAH}, I_TUBA},
  {Season::CincoDeMayo, {I_TRUMPET, I_MARIMBA, I_ACCORDION}, {I_GUITAR, I_GUITAR}, {P_LATIN, P_LATIN}, {A_OOMPAH, A_OOMPAH}, I_TUBA},
  {Season::MothersDay, {I_PIANO, I_MUSICBOX, I_FLUTE}, {I_STRINGS, I_PIANO}, {P_NONE, P_NONE}, {A_ARP, A_PAD}, I_BASS},
  {Season::MemorialDay, {I_BRASS, I_TRUMPET, I_FLUTE}, {I_STRINGS, I_ORGAN}, {P_MARCH, P_NONE}, {A_PAD, A_BLOCK}, I_TUBA},
  {Season::VeteransDay, {I_BRASS, I_TRUMPET, I_FLUTE}, {I_STRINGS, I_ORGAN}, {P_MARCH, P_NONE}, {A_PAD, A_BLOCK}, I_TUBA},
  {Season::FathersDay, {I_ORGAN, I_PIANO, I_BRASS}, {I_PIANO, I_ORGAN}, {P_SWING, P_WALTZ}, {A_OOMPAH, A_OOMPAH}, I_BASS},
  {Season::July4, {I_FLUTE, I_BRASS, I_TRUMPET}, {I_PIANO, I_BRASS}, {P_MARCH, P_MARCH}, {A_OOMPAH, A_OOMPAH}, I_TUBA},
  {Season::BackToSchool, {I_MARIMBA, I_MUSICBOX, I_BELLS}, {I_PIANO, I_GUITAR}, {P_BLOCK, P_BLOCK}, {A_OOMPAH, A_ARP}, I_BASS},
  {Season::Halloween, {I_ORGAN, I_CELESTA, I_CLARINET}, {I_ORGAN, I_STRINGS}, {P_SPOOKY, P_SPOOKY}, {A_PAD, A_ARP}, I_TUBA},
  {Season::DiaDeMuertos, {I_GUITAR, I_TRUMPET, I_ACCORDION}, {I_GUITAR, I_GUITAR}, {P_WALTZ, P_WALTZ}, {A_OOMPAH, A_OOMPAH}, I_TUBA},
  {Season::Thanksgiving, {I_FIDDLE, I_ORGAN, I_FLUTE}, {I_STRINGS, I_GUITAR}, {P_GENTLE, P_NONE}, {A_PAD, A_ARP}, I_BASS},
  {Season::Hanukkah, {I_CLARINET, I_FIDDLE, I_ACCORDION}, {I_ACCORDION, I_GUITAR}, {P_FREYLEKHS, P_FREYLEKHS}, {A_OOMPAH, A_OOMPAH}, I_BASS},
  {Season::Birthday, {I_MUSICBOX, I_PIANO, I_BRASS}, {I_PIANO, I_GUITAR}, {P_GENTLE, P_WALTZ}, {A_OOMPAH, A_OOMPAH}, I_BASS},
};

// ---------------------------------------------------------------- melody parsing
struct MNote { int16_t start, dur; int8_t midi; };  // midi < 0 = rest; times in sixteenths

int parseSong(const char *p, MNote *out, int maxN) {
  int n = 0, t = 0;
  while (*p && n < maxN) {
    while (*p == ' ' || *p == '|') p++;
    if (!*p) break;
    int acc = 0;
    if (*p == '^') { acc = 1; p++; } else if (*p == '_') { acc = -1; p++; } else if (*p == '=') { p++; }
    char c = *p++;
    int midi = -1;
    if (c != 'z') {
      static const int pcs[7] = {9, 11, 0, 2, 4, 5, 7};  // a b c d e f g
      bool low = c >= 'A' && c <= 'G';
      int letter = (low ? c - 'A' : c - 'a');
      int pc = pcs[letter];
      int oct = low ? 60 : 72;
      midi = oct + pc + acc;
      while (*p == ',' || *p == '\'') { midi += (*p == ',') ? -12 : 12; p++; }
    }
    int dur = 0;
    while (*p >= '0' && *p <= '9') dur = dur * 10 + (*p++ - '0');
    if (dur == 0) dur = 4;
    out[n++] = {(int16_t)t, (int16_t)dur, (int8_t)midi};
    t += dur;
  }
  return n;
}

// chord candidates as pitch classes (C major / A minor)
struct Chord { const char *name; int8_t pc[3]; };
const Chord kMajorChords[] = {{"I", {0, 4, 7}}, {"ii", {2, 5, 9}}, {"IV", {5, 9, 0}}, {"V", {7, 11, 2}},
                              {"vi", {9, 0, 4}}, {"V/V", {2, 6, 9}}, {"V/vi", {4, 8, 11}}};
const float kMajorBias[] = {0.30f, 0.0f, 0.15f, 0.20f, 0.05f, -0.15f, -0.20f};
const Chord kMinorChords[] = {{"i", {9, 0, 4}}, {"iv", {2, 5, 9}}, {"V", {4, 8, 11}}, {"VI", {5, 9, 0}},
                              {"III", {0, 4, 7}}, {"VII", {7, 11, 2}}};
const float kMinorBias[] = {0.30f, 0.12f, 0.20f, 0.05f, 0.0f, 0.0f};

}  // namespace

// ================================================================== ThemeSong
void ThemeSong::add(uint32_t start, uint32_t dur, uint8_t kind, int midi, uint8_t inst, float vel) {
  if (!ev_ || nEv_ >= kMaxEvents) return;
  start += offset_;
  int i = nEv_++;
  while (i > 0 && ev_[i - 1].start > start) { ev_[i] = ev_[i - 1]; i--; }
  ev_[i] = {start, dur, kind, (uint8_t)(midi < 0 ? 0 : (midi > 127 ? 127 : midi)), inst, (uint8_t)(vel * 255)};
}

bool ThemeSong::begin(Season season, int year, int month, int day, int sampleRate, bool rainy) {
  sr_ = sampleRate;
  const Song *const *list;
  int nSongs = songsFor(season, &list);
  const Style *style = nullptr;
  for (const Style &s : kStyles) if (s.s == season) style = &s;
  if (nSongs == 0 || !style) return false;
  if (!ev_) ev_ = (Event *)musicAlloc(sizeof(Event) * kMaxEvents);
  if (!ev_) return false;
  nEv_ = 0;

  // A different song every day; once every song has had a turn, the
  // arrangement (instrument, key, tempo, groove) moves on.
  long dn = dayNum(year, month, day);
  const Song &song = *list[dn % nSongs];
  int arr = (int)((dn / nSongs) % 6);
  static const int kKeys[6] = {0, 2, -3, 5, -2, 3};
  static const float kTempo[6] = {1.0f, 0.95f, 1.05f, 0.97f, 1.03f, 1.0f};

  // ---- thunder intro on rainy days (its own random numbers)
  thunder_ = rainy;
  Rng trng((uint32_t)dn * 2654435761u ^ 0x7E57ABCDu);
  if (rainy) {
    thunderLen_ = (uint32_t)(sr_ * (5.5f + trng.unit() * 1.5f));
    offset_ = (uint32_t)(sr_ * (2.2f + trng.unit() * 0.8f));
    for (int k = 0; k < 3; k++) {
      crackAt_[k] = (uint32_t)(sr_ * (0.05f + k * (0.5f + trng.unit() * 0.6f)));
      crackAmp_[k] = k == 0 ? 1.0f : 0.45f + trng.unit() * 0.4f;
    }
  } else {
    thunderLen_ = 0;
    offset_ = 0;
  }

  // ---- melody
  static MNote mel[200];
  int nm = parseSong(song.notes, mel, 200);
  int total = 0, lo = 127, hi = 0;
  float sum = 0, wsum = 0;
  for (int i = 0; i < nm; i++) {
    total = mel[i].start + mel[i].dur;
    if (mel[i].midi < 0) continue;
    lo = mel[i].midi < lo ? mel[i].midi : lo;
    hi = mel[i].midi > hi ? mel[i].midi : hi;
    sum += mel[i].midi * mel[i].dur;
    wsum += mel[i].dur;
  }
  // key: today's offset, then octaves to sit the tune where a small speaker sings
  int T = kKeys[arr];
  float centre = wsum > 0 ? sum / wsum : 66;
  while (centre + T < 67) T += 12;
  while (centre + T > 79) T -= 12;

  float bpm = song.bpm * kTempo[arr];
  float sixteenth = song.compound ? 60.0f / (bpm * 6) : 60.0f / (bpm * 4);
  uint32_t s16 = (uint32_t)(sr_ * sixteenth);

  // ---- harmony: one chord per half bar (4/4) or per bar
  const int win = song.bar == 16 ? 8 : song.bar;
  const int shift = song.pickup ? song.bar - song.pickup : 0;  // grid offset so bar 1 starts on a downbeat
  int nWin = (total + shift + win - 1) / win;
  if (nWin > 64) nWin = 64;
  int chordOf[64];
  const Chord *chords = song.minor ? kMinorChords : kMajorChords;
  const float *bias = song.minor ? kMinorBias : kMajorBias;
  int nCh = song.minor ? 6 : 7;
  int prev = 0;
  for (int w = 0; w < nWin; w++) {
    int w0 = w * win - shift, w1 = w0 + win;
    float best = -1e9f;
    int bestC = prev;
    bool any = false;
    for (int c = 0; c < nCh; c++) {
      float sc = bias[c] * win;
      for (int i = 0; i < nm; i++) {
        if (mel[i].midi < 0) continue;
        int a = mel[i].start > w0 ? mel[i].start : w0;
        int b = mel[i].start + mel[i].dur < w1 ? mel[i].start + mel[i].dur : w1;
        if (b <= a) continue;
        any = true;
        float wgt = (float)(b - a);
        int g = mel[i].start + shift;
        if (mel[i].start >= w0 && g % win == 0) wgt *= 2.0f;              // first note of the window
        else if (mel[i].start >= w0 && g % (song.compound ? 6 : 4) == 0) wgt *= 1.4f;  // on a beat
        int pc = ((mel[i].midi % 12) + 12) % 12;
        bool in = pc == chords[c].pc[0] || pc == chords[c].pc[1] || pc == chords[c].pc[2];
        sc += in ? wgt : -0.7f * wgt;
      }
      if (c == prev) sc += 0.15f * win;
      if (w == nWin - 1 && c == 0) sc += 2.0f * win;   // end at home
      if (w == nWin - 2 && ((song.minor && c == 2) || (!song.minor && c == 3))) sc += 0.4f * win;  // V before the end
      if (sc > best) { best = sc; bestC = c; }
    }
    if (!any) bestC = (w == 0) ? 0 : prev;
    chordOf[w] = bestC;
    prev = bestC;
  }

  // ---- how many times through: at least ~22 s of music per round
  float songSec = total * sixteenth;
  int reps = (int)ceilf(22.0f / songSec);
  reps = reps < 1 ? 1 : (reps > 3 ? 3 : reps);
  // slow, tender songs (Silent Night, the lullaby...) get no drums and a gentle arpeggio
  const bool slow = (song.compound ? song.bpm * 1.5f : (float)song.bpm) < 80;
  const int perc = slow ? (int)P_NONE : (int)style->percs[arr % 2];
  int accStyle = style->accStyles[(arr / 2) % 2];
  if (slow && accStyle == A_OOMPAH) accStyle = A_ARP;
  const int accInst = style->accs[(arr / 3) % 2];
  const int beat = song.compound ? 6 : 4;

  for (int r = 0; r < reps; r++) {
    const uint32_t base = (uint32_t)(r * total) * s16;
    const int lead = style->leads[(arr + r) % 3];
    for (int i = 0; i < nm; i++) {
      if (mel[i].midi < 0) continue;
      int g = mel[i].start + shift;
      float vel = g % win == 0 ? 1.0f : (g % beat == 0 ? 0.88f : 0.75f);
      add(base + mel[i].start * s16, mel[i].dur * s16, K_NOTE, mel[i].midi + T, lead, vel);
    }
    // accompaniment and bass, window by window
    for (int w = 0; w < nWin; w++) {
      int w0 = w * win - shift;
      int a0 = w0 < 0 ? 0 : w0;
      int w1 = w0 + win > total ? total : w0 + win;
      if (w1 <= a0) continue;
      const Chord &ch = chords[chordOf[w]];
      int tones[3];
      for (int k = 0; k < 3; k++) {  // close voicing from G3 up
        int m = 55 + ((ch.pc[k] - 55 % 12 + 24) % 12);
        tones[k] = m;
      }
      int root = 40 + ((ch.pc[0] - 40 % 12 + 24) % 12) + T;  // E2..Eb3, then the key
      while (root > 52) root -= 12;
      while (root < 38) root += 12;
      int fifth = root + 7 > 52 ? root - 5 : root + 7;
      auto chordAt = [&](int t, int len, float v) {
        for (int k = 0; k < 3; k++) add(base + t * s16, len * s16, K_NOTE, tones[k] + T, accInst, v);
      };
      if (accStyle == A_PAD) {
        chordAt(a0, w1 - a0, 0.35f);
        add(base + a0 * s16, (w1 - a0) * s16, K_NOTE, root, style->bass, 0.65f);
      } else if (accStyle == A_ARP) {
        static const int pat[8] = {0, 1, 2, 1, 0, 1, 2, 1};
        int k = 0;
        for (int t = a0; t < w1; t += 2, k++) add(base + t * s16, 4 * s16, K_NOTE, tones[pat[k % 8]] + T, accInst, k % 4 == 0 ? 0.5f : 0.36f);
        add(base + a0 * s16, (w1 - a0) * s16, K_NOTE, root, style->bass, 0.6f);
      } else {
        for (int t = a0; t < w1; t++) {
          int g = t + shift;
          if (g % beat) continue;
          int bi = (g % song.bar) / beat;  // beat in bar
          if (accStyle == A_BLOCK) {
            chordAt(t, beat - 1, 0.32f);
            if (bi == 0) add(base + t * s16, beat * s16, K_NOTE, root, style->bass, 0.65f);
          } else {  // oom-pah: bass on the strong beats, chords between
            bool strong = song.bar == 12 && !song.compound ? bi == 0 : (bi % 2 == 0);
            if (song.compound) strong = true;
            if (strong) {
              add(base + t * s16, (beat - 1) * s16, K_NOTE, (bi % 4 >= 2) ? fifth : root, style->bass, 0.7f);
              if (song.compound) {  // the other two eighths of the beat get the chord
                chordAt(t + 2, 2, 0.28f);
                chordAt(t + 4, 2, 0.28f);
              }
            } else {
              chordAt(t, beat - 1, 0.3f);
            }
          }
        }
      }
    }
    // percussion, bar by bar
    for (int b0 = -shift; b0 < total; b0 += song.bar) {
      for (int s = 0; s < song.bar; s++) {
        int t = b0 + s;
        if (t < 0 || t >= total) continue;
        bool lastBar = t >= total - song.bar + shift % song.bar && r == reps - 1;
        uint32_t at = base + t * s16;
        auto hit = [&](int kind, float v) { add(at, s16 * 2, kind, 60, 0, v); };
        bool onBeat = s % beat == 0;
        int bi = s / beat;
        if (lastBar && s > 0) continue;  // the final bar just gets its downbeat
        switch (perc) {
          case P_GENTLE:
            if (onBeat) hit(K_SHAKER, 0.28f);
            else if (s % 2 == 0) hit(K_SHAKER, 0.14f);
            if (s == 0) hit(K_KICK, 0.3f);
            break;
          case P_SLEIGH:
            if (s % 2 == 0) hit(K_SLEIGH, onBeat ? 0.5f : 0.3f);
            if (s == 0 || (song.bar == 16 && s == 8)) hit(K_KICK, 0.45f);
            break;
          case P_MARCH:
            if (s == 0 || (song.bar == 16 && s == 8)) hit(K_KICK, 0.55f);
            if (onBeat && bi % 2 == 1) hit(K_SNARE, 0.42f);
            if (s % 2 == 0 && !onBeat) hit(K_HAT, 0.14f);
            if (song.bar - s <= beat && (b0 / song.bar) % 4 == 3) hit(K_SNARE, 0.16f);  // little roll into the next phrase
            break;
          case P_SECONDLINE:
            if (s == 0 || s == 6 || s == 12) hit(K_KICK, 0.55f);
            if (onBeat && bi % 2 == 1) hit(K_SNARE, 0.45f);
            else if (s % 2 == 1) hit(K_SNARE, 0.10f);
            if (s % 2 == 0) hit(K_TAMB, 0.18f);
            break;
          case P_JIG:
            if (onBeat) hit(K_TOM, 0.55f);
            else if (s % 2 == 0) hit(K_TOM, 0.22f);
            break;
          case P_LATIN: {
            static const uint8_t clave16[] = {1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 1, 0, 1, 0, 0, 0};
            if (song.bar == 16 ? clave16[s] : onBeat) hit(K_CLAVE, 0.35f);
            hit(K_SHAKER, s % 2 ? 0.08f : 0.16f);
            if (s == 0 || (song.bar == 16 && s == 8)) hit(K_KICK, 0.45f);
            break;
          }
          case P_SPOOKY:
            if (s == 0) hit(K_TOM, 0.6f);
            if (song.bar >= 12 && s == song.bar / 2 && (b0 / song.bar) % 2) hit(K_BLOCK, 0.25f);
            break;
          case P_SWING:
            if (onBeat) hit(K_HAT, 0.2f);
            if (onBeat && s + 3 < song.bar) add(at + 3 * s16 - s16 / 3, s16, K_HAT, 60, 0, 0.12f);
            if (s == 0 || (song.bar == 16 && s == 8)) hit(K_KICK, 0.4f);
            if (song.bar == 16 && (s == 4 || s == 12)) hit(K_SNARE, 0.28f);
            break;
          case P_BLOCK:
            if (onBeat) hit(K_BLOCK, bi % 2 ? 0.28f : 0.4f);
            if (s == 0) hit(K_KICK, 0.35f);
            break;
          case P_FREYLEKHS:
            if (s == 0 || s == 6 || s == 12) hit(K_TOM, 0.5f);
            if (s % 2 == 0 && s != 0 && s != 6 && s != 12) hit(K_HAT, 0.16f);
            if (s == 4 || s == 10) hit(K_SNARE, 0.25f);
            break;
          case P_WALTZ:
            if (s == 0) hit(K_KICK, 0.45f);
            else if (onBeat) hit(K_SHAKER, 0.25f);
            break;
          default: break;
        }
      }
    }
  }

  length_ = offset_ + (uint32_t)(reps * total) * s16 + (uint32_t)(sr_ * 1.5f);
  if (length_ < thunderLen_) length_ = thunderLen_;
  int key = ((60 + T) % 12 + 12) % 12;
  snprintf(desc_, sizeof(desc_), "%s - %s, %s %s, %s, key of %s%s, %d bpm%s", song.name, kInst[style->leads[arr % 3]].name,
           kInst[accInst].name, kAccNames[accStyle], kPercNames[perc], kNoteNames[(key + (song.minor ? 9 : 0)) % 12],
           song.minor ? " minor" : "", (int)lroundf(bpm), rainy ? ", thunder intro" : "");
  restart(0.5f);
  return true;
}

void ThemeSong::restart(float volume) {
  static const float Q[4] = {0.5098f, 0.6013f, 0.8999f, 2.5629f};
  for (int k = 0; SONG_LP > 0 && k < 4; k++) {
    float w = kTwoPi * SONG_LP / sr_, c = cosf(w), al = sinf(w) / (2 * Q[k]), a0 = 1 + al;
    lp4_[k] = {(1 - c) / 2 / a0, (1 - c) / a0, (1 - c) / 2 / a0, -2 * c / a0, (1 - al) / a0, 0, 0};
  }
  // Speaker EQ, from a recording of this clock playing Auld Lang Syne: the
  // little speaker gives almost nothing below ~400 Hz (-25 to -37 dB), but
  // bass sent to it still drives the cone hard and muddies everything above
  // it with distortion; and it has a strong peak around 1 kHz (+11 dB at the
  // mics), where loud flute notes clipped the microphones. Neither can be
  // cancelled as echo, and both looked like a voice to the alarm's listener.
  // So: drop what it can't play, and flatten the peak.
  {
    static const float Qh[2] = {0.5412f, 1.3066f};
    for (int k = 0; k < 2; k++) {
      float w = kTwoPi * 350.0f / sr_, c = cosf(w), al = sinf(w) / (2 * Qh[k]), a0 = 1 + al;
      eq_[k] = {(1 + c) / 2 / a0, -(1 + c) / a0, (1 + c) / 2 / a0, -2 * c / a0, (1 - al) / a0, 0, 0};
    }
    // peaking EQ (RBJ): -10 dB at 1.15 kHz, Q 0.8 (the speaker test measured
    // +8.7 dB at 1 kHz, +8.5 at 1.25k, +6.5 at 1.6k against 800 Hz)
    float A = powf(10.0f, -10.0f / 40.0f), w = kTwoPi * 1150.0f / sr_, c = cosf(w), al = sinf(w) / (2 * 0.8f);
    float a0 = 1 + al / A;
    eq_[2] = {(1 + al * A) / a0, -2 * c / a0, (1 - al * A) / a0, -2 * c / a0, (1 - al / A) / a0, 0, 0};
  }
  volume_ = volume < 0 ? 0 : (volume > 1 ? 1 : volume);
  pos_ = 0;
  next_ = 0;
  lp_ = 0;
  memset(v_, 0, sizeof(v_));
  tb1_ = tb2_ = tc_ = rumble_ = rumbleT_ = flash_ = 0;
  noise_ = 0x1234567u;
}

float ThemeSong::thunderSample() {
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
  tb1_ += 0.02f * (white - tb1_);
  tb2_ += 0.02f * (tb1_ - tb2_);
  if ((pos_ & 1023) == 0) rumbleT_ = 0.4f + 0.6f * ((noise_ >> 8) & 0xFF) / 255.0f;
  rumble_ += 0.0008f * (rumbleT_ - rumble_);
  float swell = fminf(1.0f, t / 0.4f) * expf(-t / 2.4f);
  tc_ += 0.35f * (white - tc_);
  float tail = (pos_ > thunderLen_ - sr_) ? (thunderLen_ - pos_) / (float)sr_ : 1.0f;
  return (tb2_ * 9.0f * rumble_ * swell + tc_ * crack * 0.9f) * tail;
}

// 2048-entry sine table for integer phase accumulators (phase >> 21)
static const float *sinTable() {
  static float *t = nullptr;  // 8 KB, from musicAlloc (PSRAM on the clock)
  if (!t) {
    t = (float *)musicAlloc(sizeof(float) * 2048);
    for (int i = 0; i < 2048; i++) t[i] = sinf(kTwoPi * i / 2048.0f);
  }
  return t;
}

void ThemeSong::startEvent(const Event &e) {
  const float dt = 1.0f / sr_;
  int slot = 0;
  uint32_t oldest = 0;
  for (int k = 0; k < kVoices; k++) {
    if (!v_[k].on) { slot = k; break; }
    if (v_[k].age > oldest) { oldest = v_[k].age; slot = k; }
  }
  Voice &vo = v_[slot];
  memset(&vo, 0, sizeof(vo));
  vo.on = true;
  vo.dur = e.dur;
  vo.vel = e.vel / 255.0f;
  vo.kind = e.kind;
  vo.inst = e.inst;
  vo.noise = 0x9E3779B9u ^ (pos_ * 2654435761u) ^ e.kind;
  vo.d = vo.idxD = vo.rel = vo.p2 = 1;
  if (e.kind == K_NOTE) {
    const Inst &in = kInst[e.inst];
    float hz = midiHz(e.midi);
    vo.ic = (uint32_t)(hz * dt * 4294967296.0);
    vo.im = (uint32_t)(hz * in.ratio * dt * 4294967296.0);
    vo.kD = expf(-dt / in.ampTau);
    vo.kIdx = expf(-dt / (in.sustain > 0 ? 0.15f : in.indexTau));
    vo.kRel = expf(-dt / in.release);
  } else {
    static const float kTau[] = {0.05f, 0.13f, 0.09f, 0.025f, 0.16f, 0.045f, 0.035f, 0.22f, 0.09f, 0.022f};
    vo.kD = expf(-dt / kTau[e.kind < 10 ? e.kind : 0]);
    vo.kP2 = expf(-dt / (e.kind == K_KICK ? 0.03f : (e.kind == K_SNARE ? 0.04f : 0.05f)));
  }
}

// Adds len samples of every sounding voice into acc. Voice by voice (not
// sample by sample) so each voice's settings stay in registers; notes use
// 32-bit integer phases that wrap by themselves. Cheap enough for the ESP32
// to run alongside the echo canceller.
void ThemeSong::renderVoices(float *acc, int len) {
  const float dt = 1.0f / sr_;
  const float *tab = sinTable();
  for (int k = 0; k < kVoices; k++) {
    Voice &vo = v_[k];
    if (!vo.on) continue;
    if (vo.kind == K_NOTE) {
      const Inst &in = kInst[vo.inst];
      const uint32_t attackN = (uint32_t)(in.attack * sr_);
      float t0 = vo.age * dt;
      float vib = in.vibrato > 0 && t0 > 0.25f ? 1.0f + in.vibrato * fastSin(t0 * 5.5f) : 1.0f;
      uint32_t ic = (uint32_t)(vo.ic * vib), im = (uint32_t)(vo.im * vib);
      const float g = in.gain * vo.vel, sus = in.sustain, base = in.index;
      for (int i = 0; i < len; i++) {
        float env;
        if (vo.age < attackN) env = (float)vo.age / attackN;
        else { env = sus + (1 - sus) * vo.d; vo.d *= vo.kD; }
        if (vo.age > vo.dur) { env *= vo.rel; vo.rel *= vo.kRel; }
        if (env < 0.0008f && vo.age >= attackN) { vo.on = false; break; }
        float idx = sus > 0 ? base * (0.65f + 0.35f * vo.idxD) : base * vo.idxD;
        if (idx > 3.1f) idx = 3.1f;
        vo.idxD *= vo.kIdx;
        float m = tab[vo.pm >> 21];
        uint32_t ph = vo.pc + (uint32_t)(int32_t)(idx * m * 683565275.6f);  // idx radians -> phase units
        acc[i] += tab[ph >> 21] * env * g;
        vo.pc += ic;
        vo.pm += im;
        vo.age++;
      }
    } else {
      for (int i = 0; i < len; i++) {
        float t = vo.age * dt;
        vo.noise ^= vo.noise << 13; vo.noise ^= vo.noise >> 17; vo.noise ^= vo.noise << 5;
        float w = (int32_t)vo.noise / 2147483648.0f;
        vo.lp += 0.5f * (w - vo.lp);
        float hp = w - vo.lp;  // brighter noise
        float s;
        switch (vo.kind) {
          case K_KICK: vo.phC += (50 + 110 * vo.p2) * dt; s = fastSin(vo.phC) * 1.2f; break;
          case K_SNARE: vo.phC += 185 * dt; s = hp * 0.8f + fastSin(vo.phC) * 0.35f * vo.p2; break;
          case K_HAT: s = hp * 0.5f; break;
          case K_SLEIGH: s = hp * 0.55f * (0.55f + 0.45f * fastSin(t * 38.0f)); break;  // a cluster of tiny jingles
          case K_SHAKER: s = hp * 0.45f * fminf(1.0f, t / 0.012f); break;
          case K_BLOCK: vo.phC += 880 * dt; s = fastSin(vo.phC + 0.25f * fastSin(vo.phC * 1.5f)) * 0.8f; break;
          case K_TOM: vo.phC += (95 + 40 * vo.p2) * dt; s = fastSin(vo.phC) + w * 0.08f; break;
          case K_TAMB: s = hp * 0.45f * (0.6f + 0.4f * fastSin(t * 45.0f)); break;
          case K_CLAVE: vo.phC += 2400 * dt; s = fastSin(vo.phC) * 0.55f; break;
          default: s = 0; break;
        }
        if (vo.phC > 1000) vo.phC -= 1000;  // keep the float phase precise
        float env = vo.d;
        vo.d *= vo.kD;
        vo.p2 *= vo.kP2;
        if (env < 0.001f) { vo.on = false; break; }
        acc[i] += s * env * vo.vel;
        vo.age++;
      }
    }
  }
}

void ThemeSong::render(int16_t *out, int n) {
  float acc[256];
  int done = 0;
  while (done < n) {
    int len = n - done > 256 ? 256 : n - done;
    // cut the block where the next note starts
    if (next_ < nEv_ && ev_[next_].start < pos_ + len) {
      int upto = (int)(ev_[next_].start - pos_);
      len = upto < 0 ? 0 : upto;
    }
    if (len > 0) {
      for (int i = 0; i < len; i++) acc[i] = 0;
      renderVoices(acc, len);
      for (int i = 0; i < len; i++) {
        float mix = acc[i] + thunderSample() * 1.6f;
        // steep low-pass at SONG_LP Hz: keeps the song out of the band the
        // voice detector listens to, so you can talk over it
        for (int k = 0; SONG_LP > 0 && k < 4; k++) {
          Bq &q = lp4_[k];
          float o = q.b0 * mix + q.z1;
          q.z1 = q.b1 * mix - q.a1 * o + q.z2;
          q.z2 = q.b2 * mix - q.a2 * o;
          mix = o;
        }
        for (int k = 0; k < 3; k++) {  // speaker EQ (see restart)
          Bq &q = eq_[k];
          float o = q.b0 * mix + q.z1;
          q.z1 = q.b1 * mix - q.a1 * o + q.z2;
          q.z2 = q.b2 * mix - q.a2 * o;
          mix = o;
        }
        lp_ += 0.6f * (mix - lp_);  // gentle smoothing of the harshest highs
        float y = lp_ * volume_;
        y = y / (1.0f + fabsf(y));
        out[done + i] = (int16_t)(outputCeiling(y) * 32767.0f);
        pos_++;
      }
      done += len;
    }
    while (next_ < nEv_ && ev_[next_].start <= pos_) startEvent(ev_[next_++]);
  }
}

// ================================================================== Ambient
float Ambient::nextRand() {
  rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
  return (rng_ & 0xFFFFFF) / 16777216.0f;
}

namespace {
struct ModeDef { const char *name; int steps[7]; };
const ModeDef kModes[] = {
  {"lydian", {0, 2, 4, 6, 7, 9, 11}}, {"major", {0, 2, 4, 5, 7, 9, 11}}, {"mixolydian", {0, 2, 4, 5, 7, 9, 10}},
  {"dorian", {0, 2, 3, 5, 7, 9, 10}}, {"aeolian", {0, 2, 3, 5, 7, 8, 10}},
};
// biquad low-pass (RBJ), coefficients shared by the two stages
struct Biquad { float b0, b1, b2, a1, a2, z1, z2; };
Biquad gLp[4];
void lowpass(Biquad &q, float fs, float f0, float Q) {
  float w = kTwoPi * f0 / fs, c = cosf(w), al = sinf(w) / (2 * Q), a0 = 1 + al;
  q.b0 = (1 - c) / 2 / a0; q.b1 = (1 - c) / a0; q.b2 = q.b0; q.a1 = -2 * c / a0; q.a2 = (1 - al) / a0; q.z1 = q.z2 = 0;
}
inline float run(Biquad &q, float x) {
  float y = q.b0 * x + q.z1;
  q.z1 = q.b1 * x - q.a1 * y + q.z2;
  q.z2 = q.b2 * x - q.a2 * y;
  return y;
}
}  // namespace

void AlarmBell::add(int16_t *buf, int n, uint32_t msNow, float level) {
  // a gentle chime: G5 with a slightly detuned twin (a slow shimmer) and a
  // softer C5 under it; everything under 1 kHz
  static const float kHz[3] = {784.0f, 789.0f, 523.25f}, kAmp[3] = {1.0f, 0.55f, 0.35f};  // sum 1.9
  const float peak = 0.11f / 1.9f;  // the bell's own peak stays under 0.11
  const float halfSwing = 3.14159265f / kWiggleRadPerMs;  // ms between swings to one side and the other
  const float decay = expf(-1.0f / (sr_ * 0.2f));        // ~200 ms ring (more sound for the same peak)
  for (int i = 0; i < n; i++) {
    float t = msNow + i * 1000.0f / sr_;
    uint64_t burst = (uint64_t)(t / kShakePeriodMs);
    float inBurst = t - burst * (float)kShakePeriodMs;
    // a tap at each swing to the right (the sine's peaks), while it shakes
    if (inBurst < kShakeMs) {
      int k = (int)((inBurst + halfSwing / 2) / (2 * halfSwing));  // peaks at halfSwing/2 + k * 2 halfSwing
      float at = halfSwing / 2 + k * 2 * halfSwing;
      int64_t idx = (int64_t)burst * 16 + k;
      if (inBurst >= at && idx != last_ && at < kShakeMs) {
        last_ = idx;
        env_ = k == 0 ? 1.0f : 0.75f;  // first tap of a burst a little stronger (the sound follows env_ smoothly, below)
      }
    }
    // make room: the music dips a little (smoothly) while the bell rings, so
    // music + bell stays under the output ceiling's knee instead of being
    // squashed by it (which sounded like clipping)
    duck_ += 0.004f * ((1.0f - 0.25f * env_ * level) - duck_);
    if (env_ < 0.0005f && att_ < 0.0005f && duck_ > 0.999f) continue;
    float v = 0;
    if (env_ >= 0.0005f || att_ >= 0.0005f) {
      for (int j = 0; j < 3; j++) {
        ph_[j] += kHz[j] / sr_;
        if (ph_[j] >= 1) ph_[j] -= 1;
        v += fastSin(ph_[j]) * kAmp[j];
      }
    }
    // The sound's loudness glides toward env_ (~3 ms), so a new tap swells up
    // from wherever the last one has decayed to. (Restarting it from zero
    // cut the previous ring off mid-wave: a pop on every tap.)
    att_ += 0.02f * (env_ - att_);
    float y = buf[i] / 32767.0f * duck_ + v * att_ * peak * level;
    env_ *= decay;
    buf[i] = (int16_t)(outputCeiling(y) * 32767.0f);
  }
}

void Ambient::begin(int year, int month, int day, int sampleRate, bool rainy) {
  sr_ = sampleRate;
  pos_ = 0;
  gain_ = 0;
  bloomPh_ = 0;
  limEnv_ = 0;
  limGain_ = 1;
  rainy_ = rainy;
  long dn = dayNum(year, month, day);
  rng_ = (uint32_t)dn * 2246822519u ^ 0xC0FFEE11u;
  for (int i = 0; i < 8; i++) nextRand();

  // Harmony: a well-loved four-chord progression in a major key (mostly
  // major chords, the minor ones where they colour it), one picked per day.
  // Pads hold the chord (root, fifth, the third an octave up, and an added
  // ninth - or a seventh on minor chords - for warmth); a soft harp plays it
  // as an arpeggio on eighth notes for a gentle pulse.
  struct Ch { int semi; bool minor; };
  struct Prog { const char *name; Ch c[4]; };
  static const Prog kProgs[] = {
    {"I-V-vi-IV", {{0, false}, {7, false}, {9, true}, {5, false}}},
    {"I-IV-vi-V", {{0, false}, {5, false}, {9, true}, {7, false}}},
    {"vi-IV-I-V", {{9, true}, {5, false}, {0, false}, {7, false}}},
    {"I-vi-IV-V", {{0, false}, {9, true}, {5, false}, {7, false}}},
    {"IV-I-V-vi", {{5, false}, {0, false}, {7, false}, {9, true}}},
    {"I-iii-vi-IV", {{0, false}, {4, true}, {9, true}, {5, false}}},
    {"I-II-I-II (lydian)", {{0, false}, {2, false}, {0, false}, {2, false}}},
    {"I-bVII-IV-I", {{0, false}, {10, false}, {5, false}, {0, false}}},
  };
  const int nProg = sizeof(kProgs) / sizeof(kProgs[0]);
  const Prog &pg = kProgs[(int)(nextRand() * nProg) % nProg];
  int mode = 1;  // major (for the description)
  for (int i = 0; i < 7; i++) scale_[i] = kModes[mode].steps[i];
  root_ = 57 + (int)(nextRand() * 8);  // key A3..E4: this speaker is weak below ~400 Hz (measured)
  nChords_ = 4;
  for (int c = 0; c < 4; c++) {
    int r = root_ + pg.c[c].semi;
    while (r > 64) r -= 12;  // chord roots G3..E4, so the voicing stays under the 1 kHz low-pass
    while (r < 55) r += 12;
    int third = pg.c[c].minor ? 3 : 4;
    // Voiced where this speaker works best. Its speaker test (serial 'v')
    // found it 20-28 dB less efficient at 250-400 Hz than at 800 Hz, and it
    // distorts more down there too; 630-880 Hz is loud and clean, and above
    // ~950 Hz its resonance (+11 dB) clips the microphones. So the chord sits
    // between A4 and A5 (440-880 Hz), with just a soft root an octave or two
    // below for warmth.
    auto place = [](int n, int lo, int hi) { while (n < lo) n += 12; while (n > hi) n -= 12; return n; };
    int color = pg.c[c].minor ? r + 10 : r + 14;  // minor 7th / added 9th
    chords_[c][0] = r;                             // soft low root
    chords_[c][1] = place(r, 69, 80);
    chords_[c][2] = place(r + third, 69, 80);
    chords_[c][3] = place(r + 7, 69, 80);
    chords_[c][4] = place(color, 70, 81);
    // the harp: root, third, fifth from G4 up, and an octave above the lowest on top
    int t[3] = {place(r, 67, 78), place(r + third, 67, 78), place(r + 7, 67, 78)};
    for (int x = 0; x < 2; x++)
      for (int y = 0; y < 2 - x; y++)
        if (t[y] > t[y + 1]) { int tmp = t[y]; t[y] = t[y + 1]; t[y + 1] = tmp; }
    int top = t[0] + 12 <= 83 ? t[0] + 12 : (t[1] + 12 <= 83 ? t[1] + 12 : t[2]);
    arp_[c][0] = t[0]; arp_[c][1] = t[1]; arp_[c][2] = t[2]; arp_[c][3] = top;
  }
  static const int kPat[4][8] = {
    {0, 1, 2, 3, 2, 1, 2, 3},  // up and back
    {0, 2, 1, 2, 3, 2, 1, 2},  // rolling
    {0, 1, 2, 3, 0, 1, 2, 3},  // rising
    {0, 2, 3, 2, 1, 2, 3, 2},  // broken
  };
  int pat = (int)(nextRand() * 4) % 4;
  for (int k = 0; k < 8; k++) pattern_[k] = kPat[pat][k];
  float bpm = 66 + nextRand() * 16;
  eighth_ = (uint32_t)(sr_ * 30.0f / bpm);
  nextPluck_ = (uint32_t)(sr_ * 3.0f);  // the harp joins once the pads have faded in
  step_ = 0;
  memset(pl_, 0, sizeof(pl_));
  plNext_ = 0;
  for (int c = 0; c < nChords_; c++)
    for (int k = 0; k < 5; k++) incs_[c][k] = midiHz((float)chords_[c][k]) / sr_;
  chord_ = 0;
  slot_ = 0;
  chordStart_ = 0;
  chordLen_ = (int)(eighth_ * 16);  // two bars per chord
  memset(phase_, 0, sizeof(phase_));
  for (int k = 0; k < 5; k++) lfo_[k] = nextRand();
  memset(tones_, 0, sizeof(tones_));
  nextTone_ = (uint32_t)(sr_ * (6 + nextRand() * 6));

  // reverb memory (PSRAM on the clock)
  static const int kComb[4] = {1687, 1931, 2213, 2459}, kAp[2] = {556, 179};
  for (int k = 0; k < 4; k++) {
    combLen_[k] = kComb[k] * sr_ / 16000;
    if (!comb_[k]) comb_[k] = (float *)musicAlloc(sizeof(float) * combLen_[k]);
    if (comb_[k]) memset(comb_[k], 0, sizeof(float) * combLen_[k]);
    combPos_[k] = 0;
    combLp_[k] = 0;
  }
  for (int k = 0; k < 2; k++) {
    apLen_[k] = kAp[k] * sr_ / 16000;
    if (!ap_[k]) ap_[k] = (float *)musicAlloc(sizeof(float) * apLen_[k]);
    if (ap_[k]) memset(ap_[k], 0, sizeof(float) * apLen_[k]);
    apPos_[k] = 0;
  }
  // steep low-pass (4th-order Butterworth, ~1 kHz): keeps the music out of
  // the speech band the voice detector listens to
  // 8th-order Butterworth at 900 Hz: about 40 dB down by 1.4 kHz
  lowpass(gLp[0], (float)sr_, 1000, 0.5098f);
  lowpass(gLp[1], (float)sr_, 1000, 0.6013f);
  lowpass(gLp[2], (float)sr_, 1000, 0.8999f);
  lowpass(gLp[3], (float)sr_, 1000, 2.5629f);
  hp_ = prevIn_ = 0;
  rain1_ = rain2_ = rain3_ = 0;
  gust_ = gustT_ = 0.5f;
  rumbleEnv_ = flash_ = 0;
  nextRumble_ = (uint32_t)(sr_ * (12 + nextRand() * 20));

  static const char *kRoots[] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
  snprintf(desc_, sizeof(desc_), "ambient pads in %s major, %s, harp arpeggio, %d bpm%s", kRoots[root_ % 12], pg.name,
           (int)lroundf(bpm), rainy ? ", rain + distant thunder" : "");
}

// "Warm" sine: sin(2pi(ph + 0.09 sin 2pi ph)), a sine with a touch of 2nd
// harmonic, as one table so each oscillator costs one lookup.
#ifndef GAINX
#define GAINX 1.6f
#endif
#ifndef LIMX
#define LIMX 0.40f  // pre-low-pass peak limit; with the low-pass overshoot and the bell the output stays under 0.48
#endif
#ifndef WARM
#define WARM 0.0f
#endif
static float warmSin(float ph) {
  static float lut[1025];
  static bool ready = false;
  if (!ready) {
    for (int i = 0; i <= 1024; i++) {
      float p = i / 1024.0f;
      lut[i] = sinf(kTwoPi * (p + WARM * sinf(kTwoPi * p)));
    }
    ready = true;
  }
  float f = ph * 1024.0f;
  int i = (int)f;
  return lut[i] + (lut[i + 1] - lut[i]) * (f - i);
}

void Ambient::render(int16_t *out, int n) {
  // Slow things (crossfade, swells, glass-tone envelopes) are worked out once
  // per block and ramped across it, so the per-sample work stays small
  // enough for the ESP32 alongside the echo canceller.
  const float fadeSamples = sr_ * 1.2f;   // chord crossfade
  if (pos_ - chordStart_ >= (uint32_t)chordLen_) {
    chordStart_ = pos_;
    slot_ ^= 1;
    chord_ = (chord_ + 1) % nChords_;
    chordLen_ = (int)(eighth_ * 16);
    for (int k = 0; k < 5; k++) phase_[slot_][k][0] = phase_[slot_][k][1] = nextRand();
  }
  auto gains = [&](uint32_t at, float &gn, float &go) {
    float x = (at - chordStart_) / fadeSamples;
    gn = x >= 1 ? 1 : sinf(x * 1.5707963f);
    go = x >= 1 ? 0 : cosf(x * 1.5707963f);
    if (chordStart_ == 0) { gn = 1; go = 0; }
  };
  float gN0, gO0, gN1, gO1;
  gains(pos_, gN0, gO0);
  gains(pos_ + n, gN1, gO1);
  static const float kW[5] = {0.3f, 0.8f, 0.75f, 0.7f, 0.55f};  // low root soft: the speaker can't carry it
  float amp0[2][5], amp1[2][5];  // per note, start and end of the block
  for (int k = 0; k < 5; k++) {
    float sw0 = 0.55f + 0.45f * fastSin(lfo_[k]);
    lfo_[k] += (0.025f + 0.012f * k) * n / sr_;
    if (lfo_[k] >= 1) lfo_[k] -= 1;
    float sw1 = 0.55f + 0.45f * fastSin(lfo_[k]);
    for (int s = 0; s < 2; s++) {
      float g0 = s == slot_ ? gN0 : gO0, g1 = s == slot_ ? gN1 : gO1;
      amp0[s][k] = kW[k] * sw0 * g0 * 0.16f;
      amp1[s][k] = kW[k] * sw1 * g1 * 0.16f;
    }
  }
  const bool oldOn = gO0 > 0.001f || gO1 > 0.001f;
  const int cNew = chord_, cOld = (chord_ + nChords_ - 1) % nChords_;

  // ---- harp arpeggio: a new pluck on each eighth note (timed to the
  // sample, started within this block)
  int pluckAt = -1;
  if (pos_ + n > nextPluck_) {
    pluckAt = (int)(nextPluck_ > pos_ ? nextPluck_ - pos_ : 0);
    int note = arp_[chord_][pattern_[step_ & 7]];
    float acc = (step_ & 7) == 0 ? 1.0f : ((step_ & 1) ? 0.62f : 0.78f);  // a lilt: downbeat, then off-beats softer
    Pluck &p = pl_[plNext_];
    plNext_ = (plNext_ + 1) % 6;
    p = {true, 0, 0, midiHz((float)note) / sr_, 0.13f * acc * (0.9f + 0.2f * nextRand()), 1.0f,
         expf(-1.0f / (sr_ * 0.75f))};  // ~0.75 s ring
    step_++;
    nextPluck_ += eighth_;
  }

  const float invN = 1.0f / n;
  for (int i = 0; i < n; i++) {
    const float u = i * invN;
    float pad = 0;
    for (int k = 0; k < 5; k++) {
      float inc = incs_[cNew][k];
      float *ph = phase_[slot_][k];
      ph[0] += inc * 0.9982f; if (ph[0] >= 1) ph[0] -= 1;
      ph[1] += inc * 1.0018f; if (ph[1] >= 1) ph[1] -= 1;
      pad += (warmSin(ph[0]) + warmSin(ph[1])) * (amp0[slot_][k] + (amp1[slot_][k] - amp0[slot_][k]) * u);
    }
    if (oldOn) {
      int so = slot_ ^ 1;
      for (int k = 0; k < 5; k++) {
        float inc = incs_[cOld][k];
        float *ph = phase_[so][k];
        ph[0] += inc * 0.9982f; if (ph[0] >= 1) ph[0] -= 1;
        ph[1] += inc * 1.0018f; if (ph[1] >= 1) ph[1] -= 1;
        pad += (warmSin(ph[0]) + warmSin(ph[1])) * (amp0[so][k] + (amp1[so][k] - amp0[so][k]) * u);
      }
    }

    float glass = 0;  // the harp
    for (int k = 0; k < 6; k++) {
      Pluck &p = pl_[k];
      if (!p.on) continue;
      if (k == (plNext_ + 5) % 6 && pluckAt > i) continue;  // the newest pluck starts at its exact sample
      p.ph += p.inc; if (p.ph >= 1) p.ph -= 1;
      p.ph2 += 2 * p.inc; if (p.ph2 >= 1) p.ph2 -= 1;
      float atk = p.env > 0.985f ? (1.0f - p.env) * 66.0f : 1.0f;  // ~4 ms soft attack
      glass += (fastSin(p.ph) + 0.22f * fastSin(p.ph2) * p.env) * p.env * atk * p.amp;
      p.env *= p.decay;
      if (p.env < 0.002f) p.on = false;
    }

    // ---- reverb (Schroeder: 4 damped combs, 2 all-passes)
    float in = pad * 0.35f + glass * 0.9f;
    float wet = 0;
    if (comb_[0]) {
      for (int k = 0; k < 4; k++) {
        float y = comb_[k][combPos_[k]];
        combLp_[k] += 0.35f * (y - combLp_[k]);
        comb_[k][combPos_[k]] = in + combLp_[k] * 0.87f;
        if (++combPos_[k] >= combLen_[k]) combPos_[k] = 0;
        wet += y;
      }
      wet *= 0.25f;
      for (int k = 0; k < 2; k++) {
        float b = ap_[k][apPos_[k]];
        float y = -0.6f * wet + b;
        ap_[k][apPos_[k]] = wet + 0.6f * y;
        if (++apPos_[k] >= apLen_[k]) apPos_[k] = 0;
        wet = y;
      }
    }
    float mix = pad * 0.75f + glass * 0.35f + wet * 0.7f;

    // ---- rain on the roof and far-off thunder (rainy mornings)
    if (rainy_) {
      float w = nextRand() * 2 - 1;
      // muffled, like rain on the roof heard from bed: kept low so it stays
      // out of the speech band too
      rain1_ += 0.12f * (w - rain1_);
      rain2_ += 0.12f * (rain1_ - rain2_);
      rain3_ += 0.12f * (rain2_ - rain3_);
      if ((pos_ & 4095) == 0) gustT_ = 0.35f + 0.65f * nextRand();
      gust_ += 0.00005f * (gustT_ - gust_);
      mix += rain3_ * 0.5f * gust_;
      if (pos_ >= nextRumble_) {
        nextRumble_ = pos_ + (uint32_t)(sr_ * (35 + nextRand() * 45));
        rumbleEnv_ = 1;
        if (nextRand() < 0.7f) flash_ = 0.6f + 0.4f * nextRand();
      }
      b1_ += 0.015f * (w - b1_);
      b2_ += 0.015f * (b1_ - b2_);
      if (rumbleEnv_ > 0.0005f) {
        rumbleEnv_ *= 0.99993f;  // ~5 s decay
        float swell = rumbleEnv_ * (1 - rumbleEnv_) * 4;
        mix += b2_ * 6.0f * swell;
      }
    }
    flash_ *= 0.9997f;

    // ---- level: fade in, then a smooth limiter, all BEFORE the low-pass so
    // any gain wobble is filtered out of the speech band the voice detector
    // listens to
    float t = pos_ / (float)sr_;
    float fade = t >= fadeSec_ ? 1.0f : (t / fadeSec_) * (t / fadeSec_) * (3 - 2 * t / fadeSec_);
    gain_ += 0.0005f * (level_ * fade - gain_);  // follows the fade closely
    float y = mix * gain_ * GAINX;
    // a soft rising "bloom" in the first moment: a smooth sweep the echo
    // canceller can time precisely (slow ambient chords are too regular for it)
    if (pos_ < (uint32_t)(sr_ * kBloomSec)) {
      float bt = pos_ / (float)sr_, u = bt / kBloomSec;
      float f = 180.0f + (700.0f - 180.0f) * u;   // Hz, rising
      bloomPh_ += f / sr_;
      if (bloomPh_ >= 1) bloomPh_ -= 1;
      float env = sinf(3.14159265f * u);          // swell in and out
      y += fastSin(bloomPh_) * env * env * 0.25f;
    }
    float ay = fabsf(y);
    limEnv_ = ay > limEnv_ ? ay : limEnv_ * 0.99995f;            // peak hold, ~1.2 s release
    float gT = limEnv_ > LIMX ? LIMX / limEnv_ : 1.0f;
    limGain_ += (gT < limGain_ ? 0.02f : 0.0005f) * (gT - limGain_);  // ~3 ms down, slow back up
    y *= limGain_;
    // ---- shape: steep low-pass, remove DC/rumble below ~40 Hz
    y = run(gLp[3], run(gLp[2], run(gLp[1], run(gLp[0], y))));
    hp_ = 0.985f * (hp_ + y - prevIn_);
    prevIn_ = y;
    y = hp_;
    out[i] = (int16_t)(outputCeiling(y) * 32767.0f);
    pos_++;
  }
}

}  // namespace cc
