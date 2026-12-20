// Seasons.h -- holiday and retail-season background themes.
//
// Each theme has a date window (see seasonFor) and an animated background
// drawn behind the clock face in place of the everyday birds. Stars still
// come out at night under most themes.
#pragma once
#include "Framebuffer.h"

namespace cc {

enum class Season : uint8_t {
  None,
  NewYear,        // Dec 31 - Jan 1          fireworks + gold confetti
  Valentine,      // Feb 7 - 14              rising hearts
  MardiGras,      // 6 days to Fat Tuesday   swinging beads + confetti
  StPatrick,      // Mar 10 - 17             falling shamrocks + gold coins
  Easter,         // week to Easter Sunday   pastel eggs + hopping bunny
  Fiesta,         // Fiesta San Antonio      papel picado + cascarone confetti
  CincoDeMayo,    // May 1 - 5               papel picado in green, white, red
  MothersDay,     // week to 2nd Sun of May  floating flowers
  MemorialDay,    // Sat - Memorial Day      drifting red poppies
  FathersDay,     // week to 3rd Sun of June drifting neckties
  July4,          // Jul 1 - 4               red, white and blue fireworks
  BackToSchool,   // Aug 1 - 20              falling pencils + paper airplane
  Halloween,      // Oct 24 - 31             bats, jack-o'-lanterns, ghosts at night
  DiaDeMuertos,   // Nov 1 - 2               marigold petals + candles
  VeteransDay,    // Nov 11                  slowly rising stars
  Thanksgiving,   // week to Thanksgiving    falling leaves + walking turkey
  Hanukkah,       // 8 nights (table)        menorah lit for tonight + sparkles
  Christmas,      // Dec 1 - 25              snow, string lights, flying sleigh
  Count
};

const char *seasonName(Season s);
Season seasonFromName(const char *name);  // for the simulator; None if unknown

// Which theme applies on this date (local).
Season seasonFor(int year, int month, int day);

// Hanukkah night number (1-8) for the menorah, 0 if not Hanukkah.
int hanukkahNight(int year, int month, int day, bool afterSunset);

struct SeasonContext {
  uint32_t ms;       // animation clock
  bool dark;         // after sunset / before sunrise
  int year, month, day;
  int minuteOfDay;
};

// Draws the theme's background. Returns true if it drew something (so the
// everyday birds are skipped).
bool drawSeason(Framebuffer &fb, Season s, const SeasonContext &c);

}  // namespace cc
