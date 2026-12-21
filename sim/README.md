# Clock simulator (runs on your Mac)

Renders the exact same 64x64 picture the panel shows, as a PNG that looks like
the LED matrix, and renders the alarm music as a WAV you can listen to.

## Build

Needs Apple's command line tools (`xcode-select --install` once).

```sh
cd sim
make
```

## Try it

```sh
./clocksim                                   # now, sample weather -> frame.png
open frame.png

./clocksim --time 7:35 --temp 58 --low 52 --high 66 --sky rain
./clocksim --time 23:30 --night              # how dim the night screen is
./clocksim --alarm ring --time 7:00          # alarm screen (rising sun, or the theme's shaking icon)
./clocksim --alarm listen --time 7:00        # listening (mic level bar under the icon)
./clocksim --birthday 1984-12-20 --date 2026-12-20   # birthday theme, age 42
./clocksim --alarm ring --flash 0.8          # lightning flash on a thunder day
./clocksim --forecast                        # the 7-day forecast screen (sample week)
./clocksim --hot --time 15:30 --forecast     # a heat wave: checks triple digits fit (put --forecast last)
./clocksim --season christmas                # a holiday theme (names below)
./clocksim --date 2026-10-31 --time 21:00    # or just pick a date: its theme shows automatically
./clocksim --seasons && open seasons.png     # every theme, day and night
./clocksim --season-tour tour.gif            # every theme, 3 s each
./clocksim --sheet && open day.png           # 12 times of day side by side

# Animated GIFs (open in Safari or Preview). --ms picks the moment the
# animation clock starts; meteors and birds happen at set times:
./clocksim --time 21:30 --sky clear --ms 1000 --gif night.gif --seconds 25
./clocksim --time 10:15 --ms 38500 --gif day.gif --seconds 25
./clocksim --time 12:30:27 --gif slide.gif --seconds 21   # forecast scrolls up at :30, back down at :45
./clocksim --time 12:30:31 --msec 300        # one still, 300 ms into that second (mid-scroll)

./clocksim --music 2026-12-21 && open alarm-2026-12-21.wav   # what the alarm plays that morning
./clocksim --music 2026-12-21 --rainy        # thunder intro (songs) or rain (ambient)
./clocksim --music 2026-06-10 --birthday 1984-06-10   # the birthday song
./clocksim --music 2026-12-28 --seconds 300  # 5 minutes of the ambient music (default 150 s)
./clocksim --music 2026-12-28 --season halloween      # any theme's music on any date
./clocksim --music 2026-12-20 --season none  # that day's ambient music, even on a theme day
./clocksim --music 2026-06-02 --level 0.5    # ambient loudness (the clock's kDroneLevel, default 0.7)
# (music files include the little bell that rings with the shaking icon)

# Echo cancelling + voice detection test: plays 75 s of the ambient music
# through a simulated speaker and room into the microphones, adds your voice
# at 50 s and (quieter) at 64 s, and reports what was heard. Give it a
# 16 kHz mono 16-bit WAV of you saying something like "okay, I'm up".
./clocksim --aec-test speech.wav [--date 2026-12-28] [--aec-delay 608] [--rainy]
#   [--season christmas]   test over that theme's song instead of the ambient music
#   [--aec-drive 0.7]      how hard the simulated speaker distorts (0 = clean, default 1.4)
#   [--aec-rate 16000 --aec-taps 256]   echo cancel at 16 kHz instead of the clock's 8 kHz
#   [--vad-k 1.8 --vad-ref 3 --vad-ms 300]   voice detector thresholds
# writes aec-mic.wav (what the mics hear) and aec-clean.wav (after cancelling)

# Replay a recording the clock made of itself (serial 'r' + tools/capture_audio.py)
# through its own echo cancelling and listening code, second by second:
./clocksim --aec-file capture-20261220-193739.wav   # writes aec-file-clean.wav
```

Sky values: `clear partly cloudy fog rain storm snow`. Season names:
`newyear valentine mardigras stpatrick easter fiesta cinco mothersday memorial
fathersday july4 school halloween muertos veterans thanksgiving hanukkah christmas
birthday`. `--rain 60` sets the
chance of rain (30 % or more switches the icon to rain). `--ms 500` moves the
animation clock (sun rays, rain drops, the shaking alarm icon, stars, meteors, birds).

## Iterating on the design

| To change | Edit |
|---|---|
| Layout, icons, colours of temperatures, stars/meteors/birds | `lib/ClockCore/src/ClockFace.cpp` |
| Holiday themes and their dates | `lib/ClockCore/src/Seasons.cpp` |
| Wake/leave/bed times, ring colours, brightness | `lib/ClockCore/src/Schedule.h` |
| Digits | `lib/ClockCore/src/Font3x5.h` |
| Songs for each theme | `lib/ClockCore/src/Songs.cpp` |
| Instruments, arrangements, speaker EQ, ambient music, the bell, thunder, rain | `lib/ClockCore/src/Music.cpp` |
| Echo canceller, voice detector | `lib/ClockCore/src/EchoCanceller.cpp`, `VoiceDetector.cpp` |

Run `make` again after each edit. The firmware uses the same files, so what
you see here is what the panel shows (the panel's colours will look a little
more saturated).
