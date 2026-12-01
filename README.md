## Installation

PlatformIO installs the FEETECH servo library automatically from `lib_deps` in `platformio.ini`:

- [FTServo](https://github.com/ftservo/FTServo_Arduino) (`ftservo/FTServo`), the official FEETECH Arduino library (MIT). It provides `SCServo.h` with the `SCSCL`, `SMS_STS` and `HLSCL` classes.

No manual download is needed.

The former procedure (downloading `SCServo.zip` from Akizuki Denshi into `lib/SCServo`) is no longer available: the download URL returns 404. If an old copy is still in `lib/SCServo`, delete it so that only one `SCServo.h` is used.

## Change RX/TX Pin (Optional)

By default, PortA pins (32, 33) of Core2 are set. Please change as necessary.
The pins are set in `src/main.cpp` and `src/probe/probe.cpp`.

## Build Environments

| Environment | Source | Purpose |
|---|---|---|
| `m5stack-core2` (default) | `src/main.cpp` | Sweep demo for STS/SMS-series servos (`SMS_STS` class) |
| `m5stack-core2-hls` | `src/main.cpp` | Same sweep demo for servos that need the HLS command layout (`HLSCL` class) |
| `probe` | `src/probe/probe.cpp` | Finds servos on the bus, dumps their registers, and tests which command layout moves them |

The STS and HLS layouts differ in register 44-45 (STS: goal time, HLS: goal torque) and in the speed unit.
Run `probe` first when the layout of a servo is not documented.
The test procedure for HD-1910-C001 is in [docs/hd1910-c001-experiment.md](docs/hd1910-c001-experiment.md) (Japanese).

## Build & Upload

```sh
pio run -t upload                 # default environment (m5stack-core2)
pio run -e probe -t upload        # probe
pio device monitor                # serial output (115200 bps)
```
