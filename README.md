# MatrixAlarmClock

A bedroom alarm and weather clock on a 64×64 RGB LED panel, driven by a
Seengreat **RGB Matrix HUB75 S3** board (ESP32-S3).

[![Narrated demo video](docs/demo-thumbnail.jpg)](docs/demo.mp4)

*Click the picture for a 40-second narrated tour ([docs/demo.mp4](docs/demo.mp4)).*

## What it shows

![The clock face through the day, rendered by the simulator](docs/clock-faces.png)

- **Rounded-square ring = 24 hours.** Noon at the top, midnight at the
  bottom, time moving clockwise, inside a 1-pixel black frame.
  - Indigo: sleep (11 pm to 7 am)
  - Orange: wake-up (7 am until sunrise)
  - Blue: daylight (sunrise to sunset)
  - Pink: evening (sunset to 11 pm)

  The part of the day you're in is bright, the rest dim. Small gold
  half-suns mark today's sunrise and sunset. A bright white pointer cuts
  across the frame and ring at the current time.
- **Hour labels** at wake-up (7), bedtime (11) and noon (12). Sunset is
  labelled on the whole-hour tick just before it (sunset at 5:39 shows a "5").
  A label that would land on other text, like a summer sunset's "8" on the
  date line, slides along the ring to the nearest clear spot.
- **Weather for San Antonio:**
  - an icon for today: sun or moon, partly cloudy, cloudy, fog, rain, storm
    or snow. Rain shows when the chance of rain is 30 % or more or real rain
    is forecast; drizzle alone shows as cloudy.
  - the current temperature, coloured from purple (cold) to red (hot)
  - a bar from today's low to high, with a pointer at the current temperature

  Triple-digit summer temperatures fit on both screens.
- **Bottom line:** day, date and time, e.g. `SUN 12/20 12:23`.
- **7-day forecast:** for 15 seconds every minute (from :30 to :45), the clock
  slides off to the left and the week's forecast slides in. Each row shows
  the day, a weather icon, the low, a bar placing that day's range within the
  week's, and the high, with today highlighted. Temperatures from 100 to 109
  use a narrow "1" so they fit the same columns. The forecast shows only
  between 7 am and 11 pm, never at night or while the alarm is ringing.
- **Background animation, behind everything:** twinkling stars and an
  occasional meteor after sunset; small flocks of birds now and then while the
  sun is up. The sun's rays turn slowly, rain falls, fog drifts.

## Holiday themes

On holidays and through the main US retail seasons, a themed animation
replaces the everyday birds behind the clock face. The night stars stay
underneath most themes.

![Every holiday theme, by day (top) and at night (bottom)](docs/holiday-themes.png)

| Theme | When | Animation |
|---|---|---|
| New Year | Dec 31 - Jan 1 | fireworks and gold confetti |
| Valentine's Day | Feb 7 - 14 | hearts floating up |
| Mardi Gras | the week up to Fat Tuesday | swinging beads, purple/green/gold confetti |
| St. Patrick's Day | Mar 10 - 17 | falling shamrocks, twinkling gold coins |
| Easter | the week up to Easter Sunday | pastel eggs, a bunny hopping across |
| Fiesta San Antonio | the 11 days ending on the last Sunday of April | papel picado banners, cascarón confetti |
| Cinco de Mayo | May 1 - 5 | papel picado in green, white and red |
| Mother's Day | the week up to the 2nd Sunday of May | flowers floating up |
| Memorial Day | the weekend through Memorial Day | red poppies drifting down |
| Father's Day | the week up to the 3rd Sunday of June | neckties drifting down |
| Independence Day | Jul 1 - 4 | red, white and blue fireworks |
| Back to school | Aug 1 - 20 | falling pencils and apples, a paper airplane |
| Halloween | Oct 24 - 31 | bats, flickering jack-o'-lanterns, ghosts at night |
| Día de los Muertos | Nov 1 - 2 | marigold petals and candles |
| Veterans Day | Nov 11 | red, white and blue stars rising slowly |
| Thanksgiving | the week up to the 4th Thursday of November | falling leaves, a strolling turkey |
| Hanukkah | the eight nights (dates table through 2030) | a menorah with tonight's candles lit, sparkles |
| Christmas | Dec 1 - 25 | snow, twinkling string lights, Santa's sleigh |

When two overlap, the more specific one wins: Valentine's Day itself beats
Mardi Gras, Christmas Eve and Day beat Hanukkah, and Hanukkah beats the rest
of the Christmas season. Moving dates (Easter, Thanksgiving, Mother's Day and
so on) are calculated for any year. Hanukkah follows the Hebrew calendar, so
its start dates are a table in `lib/ClockCore/src/Seasons.cpp`; add years
there as they're published.

## Behaviour

- **Brightness** is full from 7 am to 11 pm and dim overnight. Pressing the
  scroll wheel at night lights the screen for 30 seconds.
- **7:00 alarm, every day.** The melody is different every day: the date
  picks the key, scale, tempo, chords, rhythm and instrument. On days with
  rain in the forecast, each phrase opens with rolling thunder and the screen
  flashes like lightning. It plays a phrase, pauses 3.5 s to listen, then
  plays again a little louder.
- **Turning the alarm off:** talk for about a second during a pause ("okay,
  I'm up"); the microphones detect voice, not specific words. Or press the
  scroll wheel. It gives up after 30 minutes.
- **Time** comes from the internet (NTP) and is stored in the PCF85063 clock
  chip in UTC, with daylight saving applied automatically. With a backup
  battery it keeps time through power cuts and internet outages.
- **Weather** comes from [Open-Meteo](https://open-meteo.com) (free, no API
  key). It refreshes every 15 minutes in the background, so the display never
  pauses for it.
- **Display:** the panel refreshes at about 145 Hz, and the picture animates
  at 30 frames per second.

## Hardware

- Seengreat RGB Matrix HUB75 S3: ESP32-S3-WROOM-1-N16R8, ES8311 speaker
  codec, ES7210 microphone ADC with two microphones, NS4150 amplifier,
  PCF85063 RTC, PCA9557 I/O expander for the scroll wheel
- 64×64 HUB75 panel (1/32 scan) and a small speaker
- A 5 V supply on the panel's power connector, and an RTC backup battery

All pins and I2C addresses are in [`include/board_pins.h`](include/board_pins.h),
taken from Seengreat's manual and schematic and confirmed by the board's I2C
scan.

## Setup

1. Copy `include/secrets.example.h` to `include/secrets.h` and put your Wi-Fi
   name and password in it. `secrets.h` is in `.gitignore` and never
   committed.
2. Build and upload with [PlatformIO](https://platformio.org) (`pio run -t upload`).
3. Open the serial monitor at 115200 baud. At boot it prints an I2C scan
   (ES8311 0x18, PCA9557 0x19, ES7210 0x40, PCF85063 0x51) and the panel's
   refresh rate. Every 30 seconds it prints how long frames take to draw and
   a `[Mem]` line: free heap, its lowest point since boot, the largest free
   block, free PSRAM, and the spare stack of the main, weather and audio tasks.
   Free heap that keeps falling over hours would mean a leak.

### Testing

Type these in the serial monitor (no Enter needed):

| Key | Does |
|---|---|
| `t` | Theme test on/off: every holiday theme for 4 s by day, then 4 s by night (about 2.5 minutes), at full brightness, with draw times and free memory logged for each |
| `a` | Ring the alarm now with today's tune (say something in a pause, or press the wheel, to stop it) |
| `s` | Stop the alarm |
| `m` | Print memory now |
| `h` | List the commands |

Holding the scroll wheel for 2 seconds also starts or stops the theme test.

## Previewing on a Mac

The drawing, melody and voice-detection code is plain C++ in
`lib/ClockCore`, shared by the firmware and a desktop simulator. The
simulator renders the exact picture the panel shows as a PNG or animated GIF,
and any day's alarm tune as a WAV:

```sh
cd sim && make
./clocksim --time 7:35 --sky rain && open frame.png
./clocksim --forecast && open frame.png          # the 7-day screen
./clocksim --hot --time 15:30 --forecast         # a San Antonio heat wave (triple digits)
./clocksim --season halloween --time 21:00 && open frame.png
./clocksim --season-tour tour.gif                # every holiday theme, 3 s each
./clocksim --time 12:30:27 --gif slide.gif --seconds 21   # clock -> forecast -> clock
./clocksim --time 21:30 --sky clear --ms 1000 --gif night.gif --seconds 25
./clocksim --melody 2026-12-21 --rainy && open alarm-2026-12-21-rainy.wav
```

[`sim/README.md`](sim/README.md) lists all the options.

## Changing things

| To change | Edit |
|---|---|
| Wake and bed times, alarm days, ring colours, brightness | `lib/ClockCore/src/Schedule.h` |
| Holiday themes, their dates and animations | `lib/ClockCore/src/Seasons.cpp` |
| Screen layout, icons, stars, meteors, birds, forecast screen and its timing | `lib/ClockCore/src/ClockFace.cpp` (`renderForecast`, `forecastSlide`) |
| Digits and letters | `lib/ClockCore/src/Font3x5.h` |
| Melody and thunder | `lib/ClockCore/src/Melody.cpp` |
| How much talking turns the alarm off | `lib/ClockCore/src/VoiceDetector.h` |
| Listening pause, volume steps, 30-minute limit | `src/AlarmAudio.cpp` |
| Weather location | `src/Weather.cpp` (latitude/longitude in the URL) |
| Panel refresh target, animation frame rate | `src/main.cpp` (`kMinRefreshHz`, `kFrameMs`) |
| Pins and chip addresses | `include/board_pins.h` |

## Files

```
include/board_pins.h       pin map from the Seengreat manual and schematic
include/secrets.h          Wi-Fi (not committed; see secrets.example.h)
lib/ClockCore/             drawing, holiday themes, schedule, melody, voice detection
                           (plain C++, shared with the simulator)
src/main.cpp               main loop: time, weather, wheel, alarm, display
src/Board.*                I2C, PCA9557 expander, audio power, ES8311 + ES7210
src/AlarmAudio.*           melody playback and listening, on its own core
src/Rtc.*                  PCF85063 clock chip
src/Weather.*              Open-Meteo forecast
sim/                       Mac/Linux simulator: PNG, GIF and WAV output
docs/                      demo video and pictures for this README
```

## Notes

- The panel refresh target trades a little precision in the dimmest colours
  for less flicker. Raising it above 120 makes faint night-time detail (like
  dim stars) disappear at night brightness. The refresh rate can't be switched
  between day and night, because this version of the display library doesn't
  free its DMA channel when the display is restarted.
- The alarm's voice detection checks for speech-like sound in the pauses
  between phrases. It doesn't recognise words. Espressif's offline ESP-SR
  engine could add fixed command phrases later.
- The narration in the demo video was made with the open-source Kokoro
  text-to-speech model.
