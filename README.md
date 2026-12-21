# MatrixAlarmClock

A bedroom alarm and weather clock on a 64×64 RGB LED panel, driven by a
Seengreat **RGB Matrix HUB75 S3** board (ESP32-S3).

[![Narrated demo video](docs/demo-thumbnail.jpg)](docs/demo.mp4)

*Click the picture for a 40-second narrated tour ([docs/demo.mp4](docs/demo.mp4)).
The video shows an earlier version of the layout; the pictures below are current.*

## What it shows

![The clock face through the day, rendered by the simulator](docs/clock-faces.png)

- **Rounded-square ring = 24 hours**, right at the edge of the panel. Noon
  is at the top, midnight at the bottom, and time moves clockwise.
  - Periwinkle: sleep (11 pm to 7 am)
  - Amber: wake-up (7 am until sunrise)
  - Sky blue: daylight (sunrise to sunset)
  - Pink: evening (sunset to 11 pm)

  The four colours are about equally bright, and each one blends into the
  next over half an hour centred on the change (sunrise, sunset, wake-up and
  bedtime). The colours never change at night; the whole panel just dims.
- **The current hour's number** (1-12) just inside the ring where that
  hour falls, tinted with the colour of the part of the day you're in. It
  is left out while the alarm icon, the menorah or the birthday cake would
  cover it.
- **Weather for San Antonio,** across the top:
  - an icon for today: sun or moon, partly cloudy, cloudy, fog, rain, storm
    or snow. Rain shows when the chance of rain is 30 % or more or real rain
    is forecast; drizzle alone shows as cloudy.
  - today's high (warm up-arrow) over the low (cool down-arrow) beside it,
    coloured from purple (cold) to red (hot); icon and numbers are centred
    together
- **Analog hands** from the centre, drawn with antialiasing:
  - a short **24-hour hand** that points at now on the ring (noon up,
    midnight down), tinted with the colour of the part of the day you're in
  - a long white **minute hand**, which works like an ordinary minute hand
  - the day and date sit in the lower part of the face; when the alarm icon
    (or the menorah, or the birthday age) takes the bottom, the weather and
    date move up to make room for it
  The hands are drawn on top of the weather, date and hour number, with a
  dark outline that cuts them cleanly out of anything they cross.
- **A thin black outline** around the weather, date and hour number keeps
  them readable over the animations without hiding them.
- **The themes' garlands** sag across the top: Christmas lights, papel
  picado and Mardi Gras bead swags.
- **7-day forecast:** for 15 seconds every minute (from :30 to :45), the clock
  scrolls smoothly up and the week's forecast rises from the bottom, with
  the current temperature, shown large, passing by in the gap between the
  two; at :45 it scrolls back down the same way. Each row shows
  the day, a weather icon, the low, a bar placing that day's range within the
  week's, and the high. Today is the top row, its day underlined. Temperatures from 100 to 199
  use a narrow "1" so they fit the same columns, and a (rare) triple-digit
  low shifts the bar over rather than running into the icon. The forecast shows only
  between 7 am and 11 pm, never at night or while the alarm is ringing.
- **Background animation, behind everything:** twinkling stars and an
  occasional meteor after sunset; small flocks of birds now and then while the
  sun is up. The sun's rays turn slowly, rain falls, fog drifts.

## Holiday themes

On holidays, through the main US retail seasons and on your birthday, a
themed animation replaces the everyday birds behind the clock face, the
alarm plays music for the theme, and a themed icon shakes at the bottom of
the screen while it rings. The night stars stay underneath most themes.

![Every holiday theme, by day (top) and at night (bottom)](docs/holiday-themes.png)

| Theme | When | Animation | Alarm icon | Alarm music |
|---|---|---|---|---|
| New Year | Dec 31 - Jan 1 + | fireworks and gold confetti | starburst | Auld Lang Syne |
| Valentine's Day | Feb 7 - 14 | hearts floating up | heart | Greensleeves, Für Elise |
| Mardi Gras | the week up to Fat Tuesday | swinging beads, purple/green/gold confetti | mask | When the Saints Go Marching In |
| St. Patrick's Day | Mar 10 - 17 | falling shamrocks, twinkling gold coins | shamrock | The Irish Washerwoman |
| Easter | the week up to Easter Sunday | pastel eggs, a bunny hopping across | egg | Hot Cross Buns, Spring Morning* |
| Fiesta San Antonio | the 11 days ending on the last Sunday of April | papel picado banners, cascarón confetti | flower | La Cucaracha, Jarabe Tapatío |
| Cinco de Mayo | May 1 - 5 | papel picado in green, white and red | papel picado | La Cucaracha, Jarabe Tapatío |
| Mother's Day | the week up to the 2nd Sunday of May | flowers floating up | tulips | Brahms' Lullaby, Morning Mood |
| Memorial Day | the weekend through Memorial Day | red poppies drifting down | flag | America the Beautiful, My Country 'Tis of Thee |
| Father's Day | the week up to the 3rd Sunday of June | neckties drifting down | necktie | For He's a Jolly Good Fellow, Take Me Out to the Ball Game |
| Independence Day | Jul 1 - 4 + | red, white and blue fireworks | flag | Yankee Doodle, America the Beautiful, My Country 'Tis of Thee |
| Back to school | Aug 1 - 20 | falling pencils and apples, a paper airplane | apple | Twinkle Twinkle, Frère Jacques, Row Row Row Your Boat, This Old Man |
| Halloween | Oct 24 - 31 | bats, flickering jack-o'-lanterns, ghosts at night | jack-o'-lantern | Hall of the Mountain King, Bach's Toccata, Dies Irae |
| Día de los Muertos | Nov 1 - 2 | marigold petals and candles | marigold | Marigold Waltz*, Vals de las Velas* |
| Veterans Day | Nov 11 + | red, white and blue stars rising slowly | flag | America the Beautiful, My Country 'Tis of Thee |
| Thanksgiving | the week before Thanksgiving through the Sunday after | falling leaves, a strolling turkey | turkey | Old Hundredth, Harvest Home* |
| Hanukkah | the eight nights (dates table through 2030) | a menorah with tonight's candles lit, sparkles | menorah | Candle Dance*, Dreidel Spin* |
| Christmas | Dec 1 - 25 + | snow, twinkling string lights, Santa's sleigh | Christmas tree | Jingle Bells, Deck the Halls, We Wish You a Merry Christmas, Silent Night, Good King Wenceslas |
| Your birthday | the day (set in `secrets.h`) | balloons, confetti and your age in rainbow digits | birthday cake | Happy Birthday to You |

**+ Long weekends:** when New Year's Day, July 4, Veterans Day or Christmas
falls on or next to a weekend, the day off (a Friday or Monday) and that
weekend are themed too, so a three-day weekend never sneaks past unthemed.
For example, Christmas 2026 is a Friday, so the theme runs through Sunday the
27th; July 4, 2027 is a Sunday, so Saturday through Monday the 5th are themed.
Memorial Day's theme already covers its weekend, and Thanksgiving's runs
through the Sunday after.

**The music** is all public domain: traditional tunes, or music published
before 1929. Tunes marked * are original melodies written for this clock in
the theme's style. Each melody is stored as notes; harmony, bass line and
percussion are added automatically when it plays, with instruments chosen for
the theme (sleigh bells and glockenspiel at Christmas, fiddle and bodhrán for
St. Patrick's Day, trumpet, guitar and clave for Fiesta, organ and low toms
for Halloween, a clarinet and accordion for Hanukkah...). A different song
plays each morning of a multi-day season, and once every song has had a turn
the arrangement changes: another lead instrument, key, tempo or rhythm. Slow
songs like Silent Night and the lullaby play without drums.
Everything is EQ'd for the clock's little speaker, from its speaker test
(serial `v`, below), which measured, for pure tones, the loudest level that
stays under 3 % distortion and how loud the microphones hear it:

| Hz | 150 | 200 | 250 | 315 | 400 | 500 | 630 | 800 | 1000 | 1250 | 1600 | 2000 | 2500 | 3150 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| loudest clean level (dBFS) | none | none | -6 | -6 | -9 | -9 | -6 | -6 | -12* | -15* | -9* | -6* | -3 | -3 |
| heard at the mics (dB) | | | -28 | -24 | -20 | -13 | -7 | -3 | +9 | +9 | +7 | +3 | -4 | -3 |

(* the microphones clip first.) Below 250 Hz the speaker only distorts
(13-33 % even at -36 dBFS), it is 20-30 dB less efficient at 250-400 Hz
than at 800 Hz, it has a strong resonance around 1-1.6 kHz, and above about
-6 dBFS the amplifier clips at every frequency. So the songs leave out the
bass below 350 Hz and dip 10 dB around 1.15 kHz, and nothing leaves the
music above 0.56 of full scale. That ceiling is only a safety net (bending
the waveform would itself distort): the ambient music's own smooth limiter
keeps it below 0.48, and the music dips slightly while the bell rings so
the two together stay there too.

**Your birthday** wins over every other theme. Put the date in
`include/secrets.h`, which stays out of git:

```c
#define BIRTH_MONTH 6
#define BIRTH_DAY   10
#define BIRTH_YEAR  1984   // optional: shows your age; 0 hides it
```

A February 29 birthday is celebrated on February 28 in other years.

When two overlap, the more specific one wins: your birthday beats everything,
Valentine's Day itself beats
Mardi Gras, Christmas Eve and Day beat Hanukkah, and Hanukkah beats the rest
of the Christmas season. Moving dates (Easter, Thanksgiving, Mother's Day and
so on) are calculated for any year. Hanukkah follows the Hebrew calendar, so
its start dates are a table in `lib/ClockCore/src/Seasons.cpp`; add years
there as they're published.

## Behaviour

- **Brightness** is full from 7 am to 11 pm and dim overnight. Pressing the
  scroll wheel at night lights the screen for 30 seconds.
- **7:00 alarm, every day,** with one of two kinds of music:
  - **Theme days** play the theme's song (see the table above). It plays
    once, pauses 5 s to listen, then plays again a little louder. On days
    with rain in the forecast, each play opens with rolling thunder and the
    screen flashes like lightning. The theme's icon (a Christmas tree, a
    birthday cake, a jack-o'-lantern...) shakes at the bottom of the screen.
  - **Every other day** is warm ambient music: soft pads holding a
    well-loved four-chord progression in a major key (I-V-vi-IV,
    I-IV-vi-V, vi-IV-I-V, I-vi-IV-V, IV-I-V-vi, I-iii-vi-IV, a dreamy
    lydian I-II, or a folky I-bVII-IV), each chord voiced with its root,
    fifth, the third an octave up and an added ninth (a seventh on the minor
    chords), changing every two bars. Over it a soft harp plays the chord as
    an arpeggio on eighth notes, at 66-82 bpm, for a gentle pulse, all in a
    soft reverb. The date picks the key, the progression, the arpeggio
    pattern and the tempo, so each morning is different. The chords sit
    between A4 and A5 (440-880 Hz) with only a soft root below, where the
    speaker test found this speaker loud and clean, and nothing goes above
    1 kHz so the voice band stays clear for listening. It fades
    in over about 4 seconds and then plays continuously at a steady volume,
    kept well below the level where the speaker distorts. On rainy days it adds muffled rain on the roof and
    distant thunder, with the lightning flash. A rising sun glows at the
    bottom of the screen.
- **A little bell** rings softly over the music in step with the alarm
  icon: a light tap each time the icon swings to the right, in the same
  bursts as its shaking. It's a gentle chime (G5 with a shimmering twin and a
  soft C5 under it), kept below 1 kHz so it stays out of the band the clock
  listens to, and it gets louder with the song. Its loudness is
  `kBellLevel` in `src/AlarmAudio.cpp`.
- **Turning the alarm off:** talk for a second or so ("okay, I'm up");
  the microphones detect voice, not specific words. Or press the scroll
  wheel. It gives up after 30 minutes.
  - It listens the whole time: over the ambient music, over a theme song
    and in the 5-second pauses between plays (listening over songs can be
    switched off with `kListenOverSongs` in `src/AlarmAudio.cpp`).
  - The speaker sits a few centimetres from the microphones, so they mostly
    hear the music. Four things let them hear you anyway:
    1. **Echo cancellation.** The music sent to the speaker and the
       microphone signal are both brought down to 8 kHz. Once a second the
       clock measures how long its own sound takes to come back into the
       microphones (through the audio buffers, the codecs, the speaker and
       the air) by cross-correlating the two (GCC-PHAT, averaged over a few
       seconds). Slow ambient chords are too regular to time precisely, so the
       ambient alarm opens with a soft rising "bloom" that gives a sharp
       match within the first seconds. An adaptive filter (NLMS) then
       learns the speaker-to-microphone response and subtracts its
       prediction of the music. It works on the speech band only (above
       1.2 kHz, where the voice detectors listen) with 256 taps (32 ms; the
       clock's measured echo is about 98 ms late and lasts about 10 ms), so all of its effort
       goes where it matters instead of on the much louder bass of the
       music. The filter is integer math: a 16-bit dot
       product on the ESP32-S3's MAC16 multiply-accumulate unit (Espressif's
       esp-dsp library), with the weights updated in 32-bit integers so small
       corrections aren't rounded away.
    2. **Separate frequency bands.** The ambient music and the bell are
       kept below 1 kHz, and the voice detectors listen only between 1.4 and
       3.5 kHz, where speech is clear. The songs fill the speech band, but
       their speaker EQ (above) keeps the speaker from distorting, which is
       what used to make leftover music look like a voice.
    3. **Comparisons, not loudness.** Leftover music rises and falls with the
       music, so the detector compares the cleaned signal with the raw
       microphone signal and with the music being played, and only a sound
       that stands out from both counts as a voice.
    4. **Waiting for the canceller to settle.** Whenever the filter starts
       over (a new alarm, a newly measured delay, or its divergence guard),
       the "cleaned" signal is briefly the raw microphone, music and all.
       Listening over music starts only once the delay is known, the filter
       has run for 1.5 s since its last restart and is removing at least
       10 dB; it then stays on until the filter restarts, so your voice
       denting that figure doesn't switch it off. The detectors also learn
       the room's and the music's usual levels during their first moments
       instead of guessing them from a single frame. (Both were behind a
       false stop early in Auld Lang Syne.) When the alarm stops on a voice
       over music, the log line after it shows the echo removed and how far
       the sound stood out from the usual leftover music.

    In the simulator's test (an echo about 25 dB louder than the speech and
    a room reverb longer than the filter), the canceller found the delay
    exactly and removed 20-38 dB of the music. How well a voice is heard
    over the ambient music depends mostly on how much the speaker distorts,
    because distortion puts music into the speech band that no linear
    canceller can remove. With a clean speaker it caught normal speech every
    time, with no false alarms over 16 runs. With moderate distortion it
    still had no false alarms but missed about 1 in 3. With heavy
    distortion it gave false alarms. Over the themed songs (sleigh bells,
    cymbals and trumpets fill the speech band) it heard normal speech about
    half the time with no false alarms, so the pauses between plays are
    still the surest time to talk. On the clock itself the echo canceller
    usually removes 30-44 dB once settled, and since the speaker EQ the flute songs (Auld Lang
    Syne, Für Elise, Morning Mood) no longer stop themselves.
    Every 15 seconds while ringing the serial monitor reports the audio CPU
    load, how many samples a second the audio loop made (16000 when it
    keeps up) and any moment the speaker ran dry, the measured delay, how
    many dB of echo are being removed, the voice meter and the mics' peak
    level, so it can be tuned (`src/AlarmAudio.cpp`,
    `lib/ClockCore/src/VoiceDetector.h`). If the CPU can't keep up, the echo
    canceller switches itself off rather than letting the sound stutter.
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
| `t` | Theme test on/off: every theme (birthday included) for 4 s by day, then 4 s by night (about 2.5 minutes), at full brightness, with draw times and free memory logged for each |
| `a` | Ring the alarm now with today's music (talk, or press the wheel, to stop it) |
| `g` | Ring with the ambient music, whatever the date |
| `j` | Ring with a theme's song; each press moves on to the next theme |
| `k` | Audio clock check: plays an A (440 Hz) for 5 s while timing how fast the audio hardware takes samples, and prints the real sample rate (should be 16000) and how far off the pitch is, in cents |
| `v` | Speaker test (about a minute): plays tones from 150 Hz to 3.2 kHz, each rising 3 dB at a time from quiet, and measures with the mics how much distortion (harmonics) comes back. For each frequency it prints the loudest level that stays under 3 % distortion without clipping the mics or compressing, and how loud the mics hear it; the last line (`SPEAKERCURVE ...`) sums it up |
| `r` | Audio recording test: plays 42 s (silence, a sweep, 30 s of a theme's song, silence) and records what's played and what both mics hear. Run `python3 tools/capture_audio.py /dev/cu.usbmodem101 newyear` (any theme name; Christmas if none) instead of the serial monitor to save it as a WAV, and replay it through the clock's own listening code with `./clocksim --aec-file capture.wav` |
| `s` | Stop the alarm |
| `m` | Print memory now |
| `h` | List the commands |

Holding the scroll wheel for 2 seconds also starts or stops the theme test.

## Previewing on a Mac

The drawing, music, echo-cancelling and voice-detection code is plain C++ in
`lib/ClockCore`, shared by the firmware and a desktop simulator. The
simulator renders the exact picture the panel shows as a PNG or animated GIF,
and any morning's alarm music as a WAV:

```sh
cd sim && make
./clocksim --time 7:35 --sky rain && open frame.png
./clocksim --forecast && open frame.png          # the 7-day screen
./clocksim --hot --time 15:30 --forecast         # a San Antonio heat wave (triple digits)
./clocksim --season halloween --time 21:00 && open frame.png
./clocksim --season-tour tour.gif                # every holiday theme, 3 s each
./clocksim --time 12:30:27 --gif slide.gif --seconds 21   # clock -> temperature -> forecast and back
./clocksim --time 12:30:31 --msec 300            # one moment mid-scroll
./clocksim --time 21:30 --sky clear --ms 1000 --gif night.gif --seconds 25
./clocksim --music 2026-12-21 && open alarm-2026-12-21.wav       # that morning's alarm
./clocksim --music 2026-06-10 --birthday 1984-06-10              # the birthday song
./clocksim --music 2027-01-12 --rainy --seconds 300              # 5 minutes of rainy ambient
./clocksim --music 2026-12-20 --season none --seconds 60         # that day's ambient music, even on a theme day
./clocksim --aec-test speech.wav    # echo cancelling + voice detection test (16 kHz mono WAV of you talking)
./clocksim --aec-file capture.wav   # replay a recording made by the clock ('r') through its listening code
```

[`sim/README.md`](sim/README.md) lists all the options.

## Changing things

| To change | Edit |
|---|---|
| Wake and bed times, alarm days, ring colours, brightness | `lib/ClockCore/src/Schedule.h` |
| Your birthday | `include/secrets.h` (`BIRTH_MONTH`, `BIRTH_DAY`, `BIRTH_YEAR`) |
| Holiday themes, their dates, animations and alarm icons | `lib/ClockCore/src/Seasons.cpp` |
| Songs for each theme (add your own in the note format described at the top) | `lib/ClockCore/src/Songs.cpp` |
| Instruments, arrangements, speaker EQ, the ambient music, the bell, thunder and rain | `lib/ClockCore/src/Music.cpp` |
| Echo canceller | `lib/ClockCore/src/EchoCanceller.cpp` |
| Screen layout, icons, stars, meteors, birds, forecast screen and its scroll | `lib/ClockCore/src/ClockFace.cpp` (`renderForecast`, `stripPos`) |
| Digits and letters | `lib/ClockCore/src/Font3x5.h` |
| How much talking turns the alarm off | `lib/ClockCore/src/VoiceDetector.h`, and its settings for each kind of music in `src/AlarmAudio.cpp` |
| Listening pause, volume steps, ambient loudness (`kDroneLevel`), bell loudness, 30-minute limit | `src/AlarmAudio.cpp` |
| Weather location | `src/Weather.cpp` (latitude/longitude in the URL) |
| Panel refresh target, animation frame rate | `src/main.cpp` (`kMinRefreshHz`, `kFrameMs`) |
| Pins and chip addresses | `include/board_pins.h` |

## Files

```
include/board_pins.h       pin map from the Seengreat manual and schematic
include/secrets.h          Wi-Fi and birthday (not committed; see secrets.example.h)
lib/ClockCore/             drawing, holiday themes, schedule, songs and music,
                           echo canceller, voice detection
                           (plain C++, shared with the simulator)
src/main.cpp               main loop: time, weather, wheel, alarm, display
src/Board.*                I2C, PCA9557 expander, audio power, ES8311 + ES7210
src/AlarmAudio.*           alarm music and listening, on its own core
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
- The scroll wheel's reading only counts once it has held for 60 ms, and
  each read is checked against a pin the expander drives itself, so a
  glitch can't stop the alarm. Any ignored blips or corrupt reads are logged
  as `[Keys] ...`, and a wheel stop logs which contact was pressed.
- The alarm's voice detection checks for speech-like sound; it doesn't
  recognise words. Espressif's offline ESP-SR engine could add fixed command
  phrases later.
- The echo canceller's big buffers, the reverb and the song's note list live
  in the board's 8 MB PSRAM, so the alarm adds little to the main memory.
- The narration in the demo video was made with the open-source Kokoro
  text-to-speech model.

## License

Copyright 2026 David Donley

Licensed under the Apache License, Version 2.0 (see [LICENSE](LICENSE)). You
may use, change and share this code, including commercially, as long as you
keep the license and copyright notice and note any changes you make. It comes
with no warranty.

The holiday songs are traditional, public-domain melodies (and a few original
pieces) arranged for this project. Libraries such as the HUB75 DMA driver,
esp-dsp and the Arduino core are downloaded by PlatformIO under their own
licenses.
