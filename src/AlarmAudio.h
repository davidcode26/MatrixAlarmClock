// AlarmAudio.h -- the alarm's music and the "I'm awake" voice detector.
// Runs as its own task on core 0.
//
//  * Theme days: a song for the holiday (or your birthday). After each play
//    it pauses 5 s to listen, then plays again a little louder.
//  * Other days: warm ambient music (pads and a harp arpeggio) that plays
//    continuously. The mics listen the whole time: an echo canceller
//    subtracts the music, and the voice detector watches the speech band
//    above the (low-passed) music.
// A little bell rings with the shaking icon throughout.
// Either way, talk for a second or so ("okay, I'm up") or press the wheel.
#pragma once
#include "ClockFace.h"
#include "Seasons.h"

namespace alarm_audio {

bool begin();                        // power up codecs, start the task
// Ring now. season: the day's theme (Season::None = ambient music).
void start(int year, int month, int day, bool rainy, cc::Season season);
void stop();                         // silence (wheel press)
// audio test: record a theme's song as played and heard, print it (serial 'r', or 'r newyear')
void startCapture(cc::Season s, int y, int m, int d);
void startRateTest();                  // audio clock check: plays A 440 and measures the real sample rate (serial 'k')
void startSpeakerTest();               // speaker test: loudest clean level per frequency (serial 'v')
bool active();
cc::AlarmPhase phase();
float micLevel();                    // 0..1, for the on-screen meter
float flash();                       // 0..1 lightning flash (thunder)
const char *tuneName();
unsigned stackSpare();               // bytes of the audio task's stack never used

}  // namespace alarm_audio
