#include "Weather.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

static const char *kUrl =
    "https://api.open-meteo.com/v1/forecast?latitude=29.4241&longitude=-98.4936"
    "&current=temperature_2m,weather_code"
    "&daily=temperature_2m_max,temperature_2m_min,weather_code,precipitation_probability_max,sunrise,sunset"
    "&temperature_unit=fahrenheit&timezone=America%2FChicago&forecast_days=7";

// "2026-12-20T07:22" -> 442
static int isoToMinutes(const char *s) {
  if (!s) return 0;
  const char *t = strchr(s, 'T');
  if (!t) return 0;
  return atoi(t + 1) * 60 + atoi(t + 4);
}

// "2026-12-20" -> 0 (Sunday) .. 6, Sakamoto's method
static int weekdayOf(const char *iso) {
  int y = 0, m = 0, d = 0;
  if (!iso || sscanf(iso, "%d-%d-%d", &y, &m, &d) != 3) return 0;
  static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (m < 3) y -= 1;
  return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

bool fetchWeather(WeatherData &out) {
  WiFiClientSecure client;
  client.setInsecure();  // public weather data; no secrets are sent
  HTTPClient http;
  http.setTimeout(8000);
  if (!http.begin(client, kUrl)) return false;
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    Serial.printf("[Weather] HTTP %d\n", code);
    http.end();
    return false;
  }
  // getString() decodes chunked transfer encoding; the raw stream would not.
  String body = http.getString();
  http.end();
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, body);
  if (err) {
    Serial.printf("[Weather] JSON %s (%u bytes): %.80s\n", err.c_str(), (unsigned)body.length(), body.c_str());
    return false;
  }
  JsonObject cur = doc["current"], day = doc["daily"];
  if (cur.isNull() || day.isNull()) return false;

  out.tempNow = cur["temperature_2m"] | 0.0f;
  out.tempHigh = day["temperature_2m_max"][0] | out.tempNow;
  out.tempLow = day["temperature_2m_min"][0] | out.tempNow;
  out.wmoToday = day["weather_code"][0] | (cur["weather_code"] | 0);
  out.precipChance = day["precipitation_probability_max"][0] | 0;
  out.sunriseMin = isoToMinutes(day["sunrise"][0] | "");
  out.sunsetMin = isoToMinutes(day["sunset"][0] | "");
  out.days = 0;
  JsonArray dates = day["time"];
  for (int i = 0; i < 7 && i < (int)dates.size(); i++) {
    WeatherData::Day &d = out.day[i];
    d.weekday = weekdayOf(dates[i] | "");
    d.high = day["temperature_2m_max"][i] | 0.0f;
    d.low = day["temperature_2m_min"][i] | 0.0f;
    d.wmo = day["weather_code"][i] | 0;
    d.precipChance = day["precipitation_probability_max"][i] | 0;
    out.days = i + 1;
  }
  out.valid = true;
  Serial.printf("[Weather] now %.0fF  low %.0f high %.0f  code %d  rain %d%%\n", out.tempNow, out.tempLow,
                out.tempHigh, out.wmoToday, out.precipChance);
  for (int i = 0; i < out.days; i++)
    Serial.printf("[Weather]   day %d: %.0f..%.0fF code %d rain %d%%\n", i, out.day[i].low, out.day[i].high,
                  out.day[i].wmo, out.day[i].precipChance);
  return true;
}
