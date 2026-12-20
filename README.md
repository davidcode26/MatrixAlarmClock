# MatrixAlarmClock

Bedroom alarm and weather clock on a Seengreat **RGB Matrix HUB75 S3** board
with a 64x64 HUB75 panel.

## What it shows

- **Rounded-square ring = 24 hours.** Noon at the top, midnight at the bottom,
  time moving clockwise, inside a 1 px black frame. Colours: sleep (indigo,
  11 pm-7 am), morning (orange, 7 am until sunrise), day (blue, sunrise to
  sunset), evening (pink, sunset to 11 pm). Sunrise and sunset come from the
  forecast and are marked with a small gold half-sun. The current part of the
  day is bright, the rest dim. A bright white pointer marks now. Labels: 7
  (wake), the hour before sunset, 11 (bed) and 12.
- **Weather (San Antonio)**: icon for today (sun or moon, partly cloudy,
  cloudy, fog, rain, storm, snow). A 40 %+ chance of rain shows the rain icon.
  Current temperature, coloured from purple (cold) to red (hot). Bar from
  today's low to high with a pointer at the current temperature.
- Small digital time at the bottom.
- **Background:** twinkling stars and an occasional meteor after sunset;
  little birds flying across now and then while the sun is up. They pass
  behind everything else.

## Behaviour

- Brightness 255 from 7:00 am to 11:00 pm, dim (12) overnight. Any wheel press
  at night lights the screen fully for 30 s.
- **7:00 alarm, every day.** A different melody each day: the date picks the
  key, scale, tempo, chords, rhythm and instrument. On rainy days each phrase
  opens with rolling thunder and the screen flashes like lightning.
  It plays a phrase, pauses 3.5 s to listen, then plays again a little louder.
  **To turn it off:** talk for about a second during a pause ("okay, I'm up"),
  or press the scroll wheel. It gives up after 30 minutes.
- Time comes from the internet and is stored in the PCF85063 clock chip (in
  UTC, daylight saving handled automatically). With a backup battery it keeps
  time through power and internet outages.

## Setup

1. Put your Wi-Fi name and password in `include/secrets.h`.
2. Build and upload with PlatformIO.
3. Open the serial monitor (115200). At boot it prints an I2C scan; you should
   see the ES8311, PCA9557, ES7210 and PCF85063.

## Changing things

| To change | Edit |
|---|---|
| Wake / bed times, alarm days, colours, brightness | `lib/ClockCore/src/Schedule.h` |
| Screen design | `lib/ClockCore/src/ClockFace.cpp` (preview with `sim/`) |
| Melody and thunder | `lib/ClockCore/src/Melody.cpp` |
| How much talking stops the alarm | `lib/ClockCore/src/VoiceDetector.h` |
| Listening pause, volume steps, 30-min limit | `src/AlarmAudio.cpp` |
| Pins and chip addresses | `include/board_pins.h` |

## Files

```
include/board_pins.h     pin map from the Seengreat manual + schematic
include/secrets.h        Wi-Fi (not committed to git)
lib/ClockCore/           drawing, schedule, melody, voice detection (plain C++,
                         shared with the Mac simulator)
src/main.cpp             loop: time, weather, wheel, alarm trigger, display
src/Board.*              I2C, PCA9557 expander, audio power, ES8311 + ES7210
src/AlarmAudio.*         melody playback + listening, on its own core
src/Rtc.*                PCF85063 clock chip
src/Weather.*            Open-Meteo forecast (no API key)
sim/                     Mac simulator: PNG frames and WAV melodies
```

## Not yet tested on the hardware

The code has not run on the board yet. Things to check on first boot:

- The I2C scan finds the PCA9557 expander (its address isn't documented).
- Audio power: the expander's IO5 is driven HIGH to enable the audio section.
  If there is no sound, this polarity is the first thing to flip
  (`board::begin()` in `src/Board.cpp`).
- The mic level meter moves when you talk during a listening pause. If the
  alarm stops too easily or not at all, adjust `snrRatio` or
  `voiceMsToTrigger` in `VoiceDetector.h`.
- Wheel keys are assumed to read low when pressed.
