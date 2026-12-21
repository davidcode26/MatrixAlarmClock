// Songs.h -- the themed alarm's song book.
//
// Every tune is public domain: traditional, or published before 1929 (a few
// are original tunes written for this clock, marked "original"). Melodies are
// written in C major / A minor and transposed when played; the harmony,
// bass line and percussion are added automatically.
//
// Notation, one token per note, separated by spaces ("|" bar lines are just
// for reading):
//   C D E F G A B   = the octave starting at middle C (C = MIDI 60)
//   c d e f g a b   = the octave above
//   ,  after a note = one octave down (G, = the G below middle C)
//   '  after a note = one octave up  (c' = two octaves above middle C)
//   ^ sharp, _ flat, written before the note each time it is needed
//   z               = rest
//   number          = length in sixteenth notes (default 4, a quarter note)
#pragma once
#include <stdint.h>
#include "Seasons.h"

namespace cc {

struct Song {
  const char *name;
  bool minor;        // harmonise in A minor instead of C major
  uint8_t bar;       // sixteenths per bar: 16 = 4/4, 12 = 3/4 or 6/8, 6 = 3/8
  bool compound;     // 6/8-style beats of three eighths
  uint8_t pickup;    // sixteenths before the first full bar
  uint8_t bpm;       // beats per minute (dotted quarters when compound)
  const char *notes;
};

// Songs for a theme; returns how many (0 for Season::None).
int songsFor(Season s, const Song *const **list);

}  // namespace cc
