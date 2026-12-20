// ClockFace.h -- draws the whole 64x64 picture from a ClockState.
#pragma once
#include "Framebuffer.h"
#include "Schedule.h"

namespace cc {

enum class Sky : uint8_t { Clear, PartlyCloudy, Cloudy, Fog, Rain, Storm, Snow };

enum class AlarmPhase : uint8_t { Off, Ringing, Listening };

struct ClockState {
  // Time (local)
  bool timeValid = false;
  int hour = 0, minute = 0, second = 0;
  int weekday = 0;              // 0 = Sunday
  int month = 1, day = 1;
  uint32_t millis = 0;          // free-running ms, drives animations

  // Weather (San Antonio, deg F)
  bool weatherValid = false;
  float tempNow = 0, tempLow = 0, tempHigh = 0;
  Sky sky = Sky::Clear;
  int precipChance = 0;         // 0-100 %, max for today
  int sunriseMin = 7 * 60 + 15; // minutes after midnight
  int sunsetMin = 17 * 60 + 40;
  bool sunKnown = false;        // true once the forecast has given today's sunrise/sunset

  // Alarm
  AlarmPhase alarm = AlarmPhase::Off;
  float micLevel = 0;           // 0..1 while listening
  float flash = 0;              // 0..1 lightning flash during a thunder alarm
};

// Turns an Open-Meteo / WMO weather code + rain chance into an icon.
Sky skyFromWmo(int wmoCode, int precipChance);

// Draws the full frame. Brightness is applied by the panel, not here.
void renderClock(Framebuffer &fb, const ClockState &st, const Schedule &sch);

}  // namespace cc
