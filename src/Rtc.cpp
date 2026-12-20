#include "Rtc.h"
#include "Board.h"

namespace rtc {

namespace {
const uint8_t REG_CTRL1 = 0x00;
const uint8_t REG_SECONDS = 0x04;  // seconds .. years: 0x04-0x0A
uint8_t bcd2dec(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
uint8_t dec2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }
}  // namespace

bool read(time_t &utc) {
  uint8_t r[7];
  if (!board::i2cRead(BOARD_ADDR_PCF85063, REG_SECONDS, r, 7)) return false;
  if (r[0] & 0x80) return false;  // OS flag: clock integrity not guaranteed
  struct tm t = {};
  t.tm_sec = bcd2dec(r[0] & 0x7F);
  t.tm_min = bcd2dec(r[1] & 0x7F);
  t.tm_hour = bcd2dec(r[2] & 0x3F);
  t.tm_mday = bcd2dec(r[3] & 0x3F);
  t.tm_mon = bcd2dec(r[5] & 0x1F) - 1;
  t.tm_year = bcd2dec(r[6]) + 100;  // 2000-2099
  if (t.tm_year < 125) return false;  // before 2025: never set
  // timegm() is not in newlib; mktime with TZ=UTC0 does the same.
  char *old = getenv("TZ");
  String saved = old ? old : "";
  setenv("TZ", "UTC0", 1);
  tzset();
  utc = mktime(&t);
  if (saved.length()) setenv("TZ", saved.c_str(), 1); else unsetenv("TZ");
  tzset();
  return true;
}

bool write(time_t utc) {
  struct tm t;
  gmtime_r(&utc, &t);
  uint8_t r[7] = {
    dec2bcd(t.tm_sec),  // writing seconds clears the OS flag
    dec2bcd(t.tm_min),
    dec2bcd(t.tm_hour),
    dec2bcd(t.tm_mday),
    (uint8_t)t.tm_wday,
    dec2bcd(t.tm_mon + 1),
    dec2bcd(t.tm_year % 100),
  };
  board::i2cWrite(BOARD_ADDR_PCF85063, REG_CTRL1, 0x00);  // run, 24-hour mode
  return board::i2cWriteBuf(BOARD_ADDR_PCF85063, REG_SECONDS, r, 7);
}

}  // namespace rtc
