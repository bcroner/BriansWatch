# BriansWatch specification, version 0.2

All numbers come from `hardware/watch.json`. Run `python3 tools/board.py` for the current figures. Power figures are estimates until a prototype is measured.

## The watch

| | |
|---|---|
| Case | 37.7 × 44.5 × 11.3 mm, 22 mm strap |
| Display | 396 × 484 touch OLED at 326 pixels per inch (the size WatchOS draws) |
| Battery | 330 mAh, 3.85 V, 1.27 Wh |
| Runtime | About 31 hours with 1.5 hours of screen use (estimate) |
| Controls | Turning, pressing crown; one side button |

## Main parts

| Part | Requirement | Connection |
|---|---|---|
| Application processor | ARM64, Cortex-A53 class, because WatchOS is built for it; 128 MB RAM or more | |
| Sensor controller | Cortex-M class, stays on while the processor sleeps; runs `src/` | SPI and wake line to the processor |
| Motion sensor | 3-axis, ±16 g, 50 Hz, with a sample buffer | I2C or SPI to the sensor controller |
| Optical sensor | Green light, 50 Hz, ambient light rejection | I2C or SPI to the sensor controller |
| Crown | Two-contact rotary encoder and push switch | 3 inputs |
| Power chip | Charger with battery temperature input, fuel gauge, real-time clock supply | I2C and interrupt |
| Radio | Bluetooth LE; Wi-Fi optional | |

No part numbers are chosen yet.

### Why not a BriansBonerCores package

The phone version of [BriansBonerCores](https://github.com/bcroner/BriansBonerCores) is specified at about 6 W sustained. This battery holds 1.27 Wh, which would last about 13 minutes, and a wrist can't take that heat. The watch uses a small processor and leaves heavy work to the phone.

## Power states

| State | When | Estimated draw |
|---|---|---|
| Active | 15 s after a touch or key | 322 mW |
| Ambient | On the wrist, dimmed: time and date only | 18 mW |
| Sleep | Wearer asleep, or battery at 15% or less; screen off | 6.7 mW |
| Off wrist | No skin seen | 3.2 mW |
| Shutdown | 2% left | Clock only |

The screen stays off while the case is at 41 °C or above. Charging is allowed only from 0 to 41 °C. **These limits in software are not enough to protect a lithium battery.** The battery pack needs its own protection circuit, and the charger chip must enforce temperature limits by itself.

## How the readings work

- **Heart rate.** Takes the last 8 seconds of the optical signal, removes slow drift, subtracts whatever follows the motion sensor, and finds the delay at which the signal best matches itself. It is shown only after three readings in a row agree. When the heart and the arm move at the same rate the two can't be told apart, so nothing new is shown. A reading disappears after 15 seconds without a fresh one, so while the heart rate is changing the number can trail by up to about 20 seconds.
- **Steps.** Counts regular pushes, and only after eight in a row.
- **Move.** Walking costs 0.5 kcal per kg per km, running twice that (American College of Sports Medicine equations), with stride taken as 0.414 × height. Other exercise is not counted yet.
- **Exercise.** Minutes with 100 or more steps. Finishing a workout adds its other minutes, without counting any twice.
- **Stand.** Hours that include a minute with 40 or more steps.

## What the WatchOS patch changes

BriansSoftwareWatchOS 1.2.0 has no sensor or battery driver, and shows only the health data that a phone sends. `port/watchos.patch` changes one file, `ui/watch_shell.c`, at commit `acd63c2`:

1. Heart rate, activity and steps come from the watch. Readings sent by the phone (`@HR`, `@ACT`) no longer replace them.
2. The heart rate screen draws the real optical signal, and says why when there is no reading.
3. The face shows the battery. The word SIMULATED appears while the sensors are made up.
4. The screen dims after 15 seconds without use. Keys, messages, the timer and being found by the headset light it.
5. The watch turns itself off when the battery is empty.

The clock, time zone, messages, workouts, TV Remote and Vision are WatchOS's own. The Vision headset link gets the watch's readings too, because WatchOS passes on whatever it shows.

To move to a newer WatchOS, change `OS_REV` in `tools/build_watch.sh`. If the patch no longer applies, the build stops and says so.

## Open decisions

1. **Message security.** WatchOS accepts phone messages from anyone on the network at UDP port 5555, unencrypted. Once a Vision headset is paired, WatchOS also sends it the heart rate and activity. Check that link's security, and encrypt both, before real use.
2. **Processor and sensor part numbers.** These set the real battery life.
3. **Water.** The case has no seals. The crown and button need gaskets before it goes near water.
4. **Wearer profile.** Weight and height are an example (70 kg, 175 cm) in `port/bw_port.c`. WatchOS needs settings for them and for sleep hours.
5. **Skin contact.** Choose case and back materials that are safe for long wear, and avoid nickel.

## Before anyone wears one

1. Record optical and motion signals from many people next to a chest strap, and run them through `src/bw_heart.c`.
2. Measure current in each power state, and update `watch.json`.
3. Have the battery and charging design reviewed by a battery engineer, and tested.
