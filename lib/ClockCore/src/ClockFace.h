// ClockFace.h -- draws the whole 64x64 picture from a ClockState.
#pragma once
#include "Framebuffer.h"
#include "Schedule.h"
#include "Seasons.h"

namespace cc {

enum class Sky : uint8_t { Clear, PartlyCloudy, Cloudy, Fog, Rain, Storm, Snow };

enum class AlarmPhase : uint8_t { Off, Ringing, Listening };

struct ForecastDay {
  int weekday;      // 0 = Sunday
  float low, high;  // deg F
  Sky sky;
};

struct ClockState {
  // Time (local)
  bool timeValid = false;
  int hour = 0, minute = 0, second = 0;
  int msOfSecond = 0;           // 0-999, for smooth screen transitions
  int weekday = 0;              // 0 = Sunday
  int year = 2026, month = 1, day = 1;
  int seasonOverride = -1;      // -1 = from the date; else a Season value (simulator, test mode)
  int skyOverride = -1;         // -1 = from sunrise/sunset; 0 = force day, 1 = force night

  // Birthday (from secrets.h). 0 = not set; birthYear 0 = don't show the age.
  int birthMonth = 0, birthDay = 0, birthYear = 0;
  uint32_t millis = 0;          // free-running ms, drives animations

  // Weather (San Antonio, deg F)
  bool weatherValid = false;
  float tempNow = 0, tempLow = 0, tempHigh = 0;
  Sky sky = Sky::Clear;
  int precipChance = 0;         // 0-100 %, max for today
  int sunriseMin = 7 * 60 + 15; // minutes after midnight
  int sunsetMin = 17 * 60 + 40;
  bool sunKnown = false;        // true once the forecast has given today's sunrise/sunset

  // 7-day forecast (index 0 = today)
  int forecastDays = 0;
  ForecastDay forecast[7];

  // Alarm
  AlarmPhase alarm = AlarmPhase::Off;
  float micLevel = 0;           // 0..1 while listening
  float flash = 0;              // 0..1 lightning flash during a thunder alarm
};

// Turns an Open-Meteo / WMO weather code + rain chance into an icon.
Sky skyFromWmo(int wmoCode, int precipChance);

// Draws the clock face. Brightness is applied by the panel, not here.
void renderClock(Framebuffer &fb, const ClockState &st, const Schedule &sch);

// Draws the 7-day forecast screen.
void renderForecast(Framebuffer &fb, const ClockState &st);

// How far the forecast screen has slid in: 0 = clock only, 1 = forecast only.
// It shows from :30 to :45 of every minute while awake (not at night, not
// during the alarm, and only once a forecast has arrived).
float forecastSlide(const ClockState &st, const Schedule &sch);

// Draws whatever is on screen now: the clock, the forecast, or the slide
// between them. The firmware and the simulator both call this.
void renderScreen(Framebuffer &fb, const ClockState &st, const Schedule &sch);

}  // namespace cc
