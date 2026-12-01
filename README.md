## Installation

PlatformIO installs the FEETECH servo library automatically from `lib_deps` in `platformio.ini`:

- [FTServo](https://github.com/ftservo/FTServo_Arduino) (`ftservo/FTServo`), the official FEETECH Arduino library (MIT). It provides `SCServo.h` with the `SCSCL`, `SMS_STS` and `HLSCL` classes.

No manual download is needed.

The former procedure (downloading `SCServo.zip` from Akizuki Denshi into `lib/SCServo`) is no longer available: the download URL returns 404. If an old copy is still in `lib/SCServo`, delete it so that only one `SCServo.h` is used.

## RX/TX Pins

The servo UART uses PORT.A of each board:

| Board | RX | TX | Set in |
|---|---|---|---|
| M5Stack Core2 | G32 | G33 | default in `src/main.cpp` and `src/probe/probe.cpp` |
| M5Stack AtomS3 Lite | G2 | G1 | `SERVO_RX_PIN` / `SERVO_TX_PIN` in `platformio.ini` (`[atoms3lite]`) |

Both use the same Grove pin positions (RX = SDA position, TX = SCL position).

## Build Environments

| Environment | Board | Source | Purpose |
|---|---|---|---|
| `m5stack-core2` (default) | Core2 | `src/main.cpp` | Sweep demo for STS/SMS-series servos (`SMS_STS` class) |
| `m5stack-core2-hls` | Core2 | `src/main.cpp` | Same sweep demo for servos that need the HLS command layout (`HLSCL` class) |
| `probe` | Core2 | `src/probe/probe.cpp` | Finds servos on the bus, dumps their registers, and tests which command layout moves them |
| `atoms3lite` | AtomS3 Lite | `src/main.cpp` | Sweep demo, STS/SMS |
| `atoms3lite-hls` | AtomS3 Lite | `src/main.cpp` | Sweep demo, HLS |
| `atoms3lite-probe` | AtomS3 Lite | `src/probe/probe.cpp` | Probe |

Core2 environments use the M5Core2 library. AtomS3 Lite environments use M5Unified and print all results to the USB serial port (the board has no display).

The STS and HLS layouts differ in register 44-45 (STS: goal time, HLS: goal torque) and in the speed unit.
Run `probe` first when the layout of a servo is not documented.
The test procedure for HD-1910-C001 is in [docs/hd1910-c001-experiment.md](docs/hd1910-c001-experiment.md) (Japanese).

## Build & Upload

```sh
pio run -t upload                 # default environment (m5stack-core2)
pio run -e probe -t upload        # probe (Core2)
pio run -e atoms3lite-probe -t upload   # probe (AtomS3 Lite)
pio device monitor                # serial output (115200 bps)
```
