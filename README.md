# BriansWatch

An open smartwatch: the board, the case, and the code that turns raw sensor signals into the time, heart rate, steps, activity and battery level. It runs [BriansSoftwareWatchOS](https://github.com/bcroner/BriansSoftwareWatchOS), which draws the screens. Free and open source, GNU AGPL v3.0 or later.

![Watch face, heart rate, empty activity rings, the dimmed screen, a message from the phone, and activity after a walk](docs/screens.png)

> **Status: version 0.2, on BriansSoftwareWatchOS 1.2.0. No watch has been built.** The code runs and is tested in an emulator with made-up sensor signals. It has never seen a real wrist. The hardware numbers are estimates. This is not a medical device.

## What is here

| Folder | What it does |
|---|---|
| `src/`, `include/` | The device layer, in plain C with no floating point, no libraries and no memory allocation |
| `port/` | Connects it to BriansSoftwareWatchOS, with a patch to one file |
| `hardware/` | `watch.json`, the one place for every hardware number, and a printable case |
| `tools/` | Battery and size calculator, and the watch image builder |
| `docs/SPEC.md` | The hardware design, and the decisions still open |

## Test the device layer

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

## Run the watch in an emulator

Needs QEMU and an ARM64 compiler. On a Mac: `brew install qemu aarch64-elf-gcc`.

```bash
./tools/build_watch.sh
build/watchos/scripts/run_qemu.sh
```

Click the window so that it gets your keys: `space` is the side button, `w` and `s` turn the crown, `enter` presses it, `q` quits. The [WatchOS README](https://github.com/bcroner/BriansSoftwareWatchOS) covers every app. From another terminal, set the clock and send a message:

```bash
python3 build/watchos/tools/companion_send.py time
python3 build/watchos/tools/companion_send.py notify "MESSAGES" "Dinner at 7?"
```

The simulated wearer sits for 40 seconds, then walks for five minutes. Every ten seconds the terminal prints what the watch reads next to the true heart rate. `python3 tests/test_emulator.py shots` tries all of this by itself in about four minutes and saves screenshots.

## Battery and case

```bash
python3 tools/board.py            # battery life, size, and anything that doesn't fit
python3 tools/board.py --write    # after changing hardware/watch.json
openscad -D 'part="body"' -o body.stl hardware/case.scad
openscad -D 'part="back"' -o back.stl hardware/case.scad
```

## How well it works, on made-up signals

| Test | Result |
|---|---|
| Heart rate at rest, every rate from 40 to 200 | Exact |
| Heart rate while walking or running, 600 cases | Shown in 336, none off by more than 5 |
| Heart rate with rising noise, 630 cases | Shown in 197, none off by more than 5 |
| Steps, 60 to 190 a minute | Within 2% |
| Ten minutes of random jolts | 0 steps |

When the watch isn't sure of a heart rate it shows dashes, not a guess. Real skin, sweat, tattoos, cold hands and loose straps are harder than these signals, so expect worse until it is tuned on recordings from people.
