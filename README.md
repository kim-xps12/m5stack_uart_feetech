## Overview

Drives FEETECH serial bus servos from an M5Stack Core2 or M5Stack AtomS3 Lite through a half-duplex interface board on PORT.A.

- `src/main.cpp`: sweep demo. Moves every servo from -180 to +180 deg in 90 deg steps and reports the position read back.
- `src/probe/probe.cpp`: probe. Finds servos on the bus, dumps their registers, and tests which command layout moves them.
- `src/servo_board.h`: settings shared by both (pins, M5Unified setup, position units, STS/HLS command layout).

Tested on AtomS3 Lite (results in Japanese, raw logs in `docs/logs/`):

| Servo | Supply | Command layout | Notes |
|---|---|---|---|
| STS3215 | about 6.2 V | STS | Communication drops after moves of 180 deg or more (cause not identified). [docs/hd1910-c001-experiment.md](docs/hd1910-c001-experiment.md) |
| HD-1910-C001 | about 6.2 V | STS | Reads mode 4 (undocumented). [docs/hd1910-c001-experiment.md](docs/hd1910-c001-experiment.md) |
| HL-2915 | 12 V | HLS | The STS layout overshoots the target. [docs/hl2915-12v-experiment.md](docs/hl2915-12v-experiment.md) |

## Installation

PlatformIO installs the libraries automatically from `lib_deps` in `platformio.ini`:

- [M5Unified](https://github.com/m5stack/M5Unified) (`m5stack/M5Unified`), for both boards.
- [FTServo](https://github.com/ftservo/FTServo_Arduino) (`ftservo/FTServo`), the official FEETECH Arduino library (MIT). It provides `SCServo.h` with the `SCSCL`, `SMS_STS` and `HLSCL` classes.

No manual download is needed.

The former procedure (downloading `SCServo.zip` from Akizuki Denshi into `lib/SCServo`) is no longer available: the download URL returns 404. If an old copy is still in `lib/SCServo`, delete it so that only one `SCServo.h` is used.

## RX/TX Pins

The servo UART uses PORT.A of each board. The pins are set per board in `platformio.ini`:

| Board | RX | TX | Section |
|---|---|---|---|
| M5Stack Core2 | G32 | G33 | `[core2]` |
| M5Stack AtomS3 Lite | G2 | G1 | `[atoms3lite]` |

Both use the same Grove pin positions (RX = SDA position, TX = SCL position).

## Build Environments

| Environment | Board | Program |
|---|---|---|
| `m5stack-core2` (default) | Core2 | Sweep, STS/SMS command layout (`SMS_STS` class) |
| `m5stack-core2-hls` | Core2 | Sweep, HLS command layout (`HLSCL` class) |
| `m5stack-core2-probe` | Core2 | Probe |
| `atoms3lite` | AtomS3 Lite | Sweep, STS/SMS |
| `atoms3lite-hls` | AtomS3 Lite | Sweep, HLS |
| `atoms3lite-probe` | AtomS3 Lite | Probe |

The STS and HLS layouts differ in register 44-45 (STS: goal time, HLS: goal current) and in the speed unit (STS: 1 step/s, HLS: 50 steps/s).
Run the probe first when the layout of a servo is not documented.

Probe commands (serial monitor; button A = `m`, button B = `s`):

| Key | Test |
|---|---|
| `s` | Rescan the bus and dump registers 0-70 |
| `m` | Move 100 counts and back, STS layout first, then HLS layout if the target was not reached |
| `n` | Same, HLS layout only |
| `h` | Send the present position as the goal (STS, then HLS) and check that the servo stays still |

The probe disables torque when a servo moves more than 300 counts from the start of a test step.

AtomS3 Lite has no display: all results go to the USB serial port.

## Build & Upload

```sh
pio run -t upload                          # default environment (m5stack-core2)
pio run -e atoms3lite-probe -t upload      # probe on AtomS3 Lite
pio device monitor                         # serial output (115200 bps)
```

The sweep uses servo IDs 41, 42 and 43 by default. Set other IDs at build time:

```sh
PLATFORMIO_BUILD_FLAGS="-DSERVO_IDS=1" pio run -e atoms3lite -t upload
```
