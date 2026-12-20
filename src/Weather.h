// Weather.h -- San Antonio conditions and today's forecast from Open-Meteo
// (free, no API key).
#pragma once
#include <Arduino.h>

struct WeatherData {
  bool valid = false;
  float tempNow = 0, tempLow = 0, tempHigh = 0;
  int wmoToday = 0;       // daily weather code
  int precipChance = 0;   // % max today
  int sunriseMin = 0, sunsetMin = 0;  // local minutes after midnight

  // 7-day forecast, index 0 = today
  int days = 0;
  struct Day { int weekday; float low, high; int wmo, precipChance; } day[7];
};

// Blocking HTTPS fetch (~1 s). Returns true and fills `out` on success.
bool fetchWeather(WeatherData &out);
