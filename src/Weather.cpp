#include "Weather.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

static const char *kUrl =
    "https://api.open-meteo.com/v1/forecast?latitude=29.4241&longitude=-98.4936"
    "&current=temperature_2m,weather_code"
    "&daily=temperature_2m_max,temperature_2m_min,weather_code,precipitation_probability_max,sunrise,sunset"
    "&temperature_unit=fahrenheit&timezone=America%2FChicago&forecast_days=1";

// "2026-12-20T07:22" -> 442
static int isoToMinutes(const char *s) {
  if (!s) return 0;
  const char *t = strchr(s, 'T');
  if (!t) return 0;
  return atoi(t + 1) * 60 + atoi(t + 4);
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
  out.valid = true;
  Serial.printf("[Weather] now %.0fF  low %.0f high %.0f  code %d  rain %d%%\n", out.tempNow, out.tempLow,
                out.tempHigh, out.wmoToday, out.precipChance);
  return true;
}
