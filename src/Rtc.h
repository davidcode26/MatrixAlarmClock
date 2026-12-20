// Rtc.h -- PCF85063 real-time clock. Stores UTC so daylight saving is
// handled by the ESP32's time zone rules, not the chip.
#pragma once
#include <Arduino.h>
#include <time.h>

namespace rtc {

// Reads the chip. Returns false if it was never set or its oscillator stopped
// (no battery while unpowered).
bool read(time_t &utc);

// Writes UTC to the chip and clears the "oscillator stopped" flag.
bool write(time_t utc);

}  // namespace rtc
