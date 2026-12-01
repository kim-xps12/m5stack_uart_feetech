// Board setup and servo bus settings shared by src/main.cpp (sweep) and
// src/probe/probe.cpp (probe).
#pragma once

#include <Arduino.h>
#include <M5Unified.h>
#include <SCServo.h>

// ---------------------------------------------------------------- servo UART pins
// PORT.A of each board, set per board in platformio.ini:
//   Core2: RX = G32, TX = G33 / AtomS3 Lite: RX = G2, TX = G1
#if !defined(SERVO_RX_PIN) || !defined(SERVO_TX_PIN)
#error "Set SERVO_RX_PIN and SERVO_TX_PIN in platformio.ini"
#endif
constexpr int servo_rx_pin = SERVO_RX_PIN;
constexpr int servo_tx_pin = SERVO_TX_PIN;

// ---------------------------------------------------------------- position units
// STS3215 and HD-1910-C001: 4096 counts per turn (0.088 deg), neutral 2048
constexpr int counts_per_turn = 4096;
constexpr int neutral_count = 2048;
constexpr int max_count = counts_per_turn - 1;

// -180 deg -> 0, 0 deg -> 2048, +180 deg -> 4095 (4096 is clamped)
inline int deg_to_count(double deg) {
  long count = lround(neutral_count + deg * counts_per_turn / 360.0);
  return (int)constrain(count, 0L, (long)max_count);
}

inline double count_to_deg(int count) {
  return (count - neutral_count) * 360.0 / counts_per_turn;
}

// ---------------------------------------------------------------- command layout
// The position command (registers 41-47) differs between the servo families:
//   STS/SMS (SMS_STS class): register 44 = goal time (written as 0), speed in steps/s
//   HLS (HLSCL class):       register 44 = goal current (6.5 mA), speed in 50 steps/s
// Acceleration is in 100 steps/s^2 for both. Build with -DSERVO_SERIES_HLS for
// the HLS layout. The probe (src/probe/probe.cpp) shows which one a servo needs.
constexpr int hls_speed_unit = 50;         // steps/s per unit (FEETECH HLS memory table: 0.732 rpm)
constexpr unsigned short hls_goal_current = 500;  // 500 * 6.5 mA; HD-1910-C001 power-on value of register 44

#if defined(SERVO_SERIES_HLS)
using ServoBus = HLSCL;
constexpr const char *servo_series_name = "HLS";
#else
using ServoBus = SMS_STS;
constexpr const char *servo_series_name = "STS";
#endif

// Registers a position command; it runs on RegWriteAction().
// Returns 1 when the servo acknowledged it, 0 otherwise (see getLastError()).
inline int reg_write_position(ServoBus &bus, uint8_t id, int count, int speed_steps_per_s,
                              uint8_t acc) {
#if defined(SERVO_SERIES_HLS)
  return bus.RegWritePosEx(id, count, speed_steps_per_s / hls_speed_unit, acc, hls_goal_current);
#else
  return bus.RegWritePosEx(id, count, speed_steps_per_s, acc);
#endif
}

// ---------------------------------------------------------------- board setup

// Starts M5Unified, the display (if any) and Serial.
inline void board_begin() {
  auto cfg = M5.config();
  cfg.external_display_value = 0;  // do not look for displays on PORT.A (servo UART)
  M5.begin(cfg);
  M5.Display.fillScreen(TFT_BLACK);
  M5.Display.setTextColor(TFT_GREEN, TFT_BLACK);
  M5.Display.setTextSize(2);

  Serial.begin(115200);
  // USB serial (AtomS3 Lite): wait up to 3 s for the USB connection.
  // On a UART (Core2), Serial is always true and this does not wait.
  unsigned long t_wait = millis();
  while (!Serial && millis() - t_wait < 3000) {
    delay(10);
  }
}

// Starts the servo UART on PORT.A.
inline void servo_serial_begin(uint32_t baud) {
  Serial2.begin(baud, SERIAL_8N1, servo_rx_pin, servo_tx_pin);
}
