// Schedule.h -- your daily routine, ring colours and brightness rules.
// Edit the values in defaultSchedule() to change the routine.
//
// The ring has four parts:
//   sleep    bedtime -> wake time            indigo
//   morning  wake time -> sunrise            orange  (gone when the sun is up before you)
//   day      sunrise -> sunset               sky blue
//   evening  sunset  -> bedtime              pink
// Sunrise and sunset come from the daily forecast and are marked on the ring
// with a small gold half-sun.
#pragma once
#include "Framebuffer.h"

namespace cc {

struct Segment {
  int startMin;   // minutes after midnight
  int endMin;     // may be smaller than startMin (wraps past midnight)
  RGB color;
};

enum SegmentId { SEG_SLEEP = 0, SEG_MORNING = 1, SEG_DAY = 2, SEG_EVENING = 3, SEG_COUNT = 4 };

struct Schedule {
  int wakeMin;          // alarm time
  int bedMin;           // bedtime
  bool alarmOnDay[7];   // Sun..Sat
  uint8_t dayBrightness;
  uint8_t nightBrightness;
  int fallbackSunriseMin;  // used until the first forecast arrives
  int fallbackSunsetMin;
  RGB colors[SEG_COUNT];

  // Ring segments for a day with the given sunrise and sunset.
  int numSegments = SEG_COUNT;
  Segment segments[SEG_COUNT];
  int sunriseMin = 0, sunsetMin = 0;

  void applySun(int sunrise, int sunset) {
    if (sunrise <= 0) sunrise = fallbackSunriseMin;
    if (sunset <= 0) sunset = fallbackSunsetMin;
    if (sunset > bedMin - 30) sunset = bedMin - 30;  // keep evening visible
    sunriseMin = sunrise;
    sunsetMin = sunset;
    int dayStart = sunrise > wakeMin ? sunrise : wakeMin;
    segments[SEG_SLEEP] = {bedMin, wakeMin, colors[SEG_SLEEP]};
    segments[SEG_MORNING] = {wakeMin, dayStart, colors[SEG_MORNING]};  // empty if sun rose first
    segments[SEG_DAY] = {dayStart, sunset, colors[SEG_DAY]};
    segments[SEG_EVENING] = {sunset, bedMin, colors[SEG_EVENING]};
  }

  Schedule withSun(int sunrise, int sunset) const {
    Schedule c = *this;
    c.applySun(sunrise, sunset);
    return c;
  }

  bool inRange(int m, int a, int b) const {
    if (a == b) return false;
    return a < b ? (m >= a && m < b) : (m >= a || m < b);
  }

  // Night = bedtime until wake time: panel dims.
  bool isNight(int minuteOfDay) const { return inRange(minuteOfDay, bedMin, wakeMin); }

  uint8_t brightness(int minuteOfDay) const { return isNight(minuteOfDay) ? nightBrightness : dayBrightness; }

  int segmentAt(int minuteOfDay) const {
    for (int i = 0; i < numSegments; i++)
      if (inRange(minuteOfDay, segments[i].startMin, segments[i].endMin)) return i;
    return -1;
  }
};

inline Schedule defaultSchedule() {
  Schedule s{};
  s.wakeMin = 7 * 60;      // 7:00 am  alarm
  s.bedMin = 23 * 60;      // 11:00 pm bed
  for (int d = 0; d < 7; d++) s.alarmOnDay[d] = true;  // every day; set false to skip
  s.dayBrightness = 255;
  s.nightBrightness = 12;  // raise if too dark to read at night
  s.fallbackSunriseMin = 7 * 60 + 20;
  s.fallbackSunsetMin = 18 * 60;
  // similar perceived brightness so every part of the ring reads equally well;
  // the colours never change at night, the whole panel just dims
  s.colors[SEG_SLEEP] = RGB(125, 100, 255);   // periwinkle
  s.colors[SEG_MORNING] = RGB(245, 145, 25);  // amber
  s.colors[SEG_DAY] = RGB(35, 175, 255);      // sky blue
  s.colors[SEG_EVENING] = RGB(255, 85, 175);  // pink
  s.numSegments = SEG_COUNT;
  s.applySun(0, 0);
  return s;
}

}  // namespace cc
