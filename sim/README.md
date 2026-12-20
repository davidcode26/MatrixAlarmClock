# Clock simulator (runs on your Mac)

Renders the exact same 64x64 picture the panel shows, as a PNG that looks like
the LED matrix, and renders the alarm melody as a WAV you can listen to.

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
./clocksim --alarm ring --time 7:00          # alarm screen (bell)
./clocksim --alarm listen --time 7:00        # listening pause (mic + level)
./clocksim --alarm ring --flash 0.8          # lightning flash on a thunder day
./clocksim --forecast                        # the 7-day forecast screen (sample week)
./clocksim --sheet && open day.png           # 12 times of day side by side

# Animated GIFs (open in Safari or Preview). --ms picks the moment the
# animation clock starts; meteors and birds happen at set times:
./clocksim --time 21:30 --sky clear --ms 1000 --gif night.gif --seconds 25
./clocksim --time 10:15 --ms 38500 --gif day.gif --seconds 25
./clocksim --time 12:30:27 --gif slide.gif --seconds 21   # forecast slides in at :30, out at :45

./clocksim --melody 2026-12-21 && open alarm-2026-12-21.wav
./clocksim --melody 2026-12-21 --rainy       # same tune with thunder intro
```

Sky values: `clear partly cloudy fog rain storm snow`. `--rain 60` sets the
chance of rain (30 % or more switches the icon to rain). `--ms 500` moves the
animation clock (sun rays, rain drops, bell swing, stars, meteors, birds).

## Iterating on the design

| To change | Edit |
|---|---|
| Layout, icons, colours of temperatures, stars/meteors/birds | `lib/ClockCore/src/ClockFace.cpp` |
| Wake/leave/bed times, ring colours, brightness | `lib/ClockCore/src/Schedule.h` |
| Digits | `lib/ClockCore/src/Font3x5.h` |
| Melody style, instruments, thunder | `lib/ClockCore/src/Melody.cpp` |

Run `make` again after each edit. The firmware uses the same files, so what
you see here is what the panel shows (the panel's colours will look a little
more saturated).
