// AlarmAudio.h -- plays the daily melody and listens for your voice in the
// pauses between phrases. Runs as its own task on core 0.
#pragma once
#include "ClockFace.h"

namespace alarm_audio {

bool begin();                        // power up codecs, start the task
void start(int year, int month, int day, bool rainy);  // ring now with that day's tune
void stop();                         // silence (wheel press)
bool active();
cc::AlarmPhase phase();
float micLevel();                    // 0..1 while listening
float flash();                       // 0..1 lightning flash (thunder days)
const char *tuneName();
unsigned stackSpare();               // bytes of the audio task's stack never used

}  // namespace alarm_audio
