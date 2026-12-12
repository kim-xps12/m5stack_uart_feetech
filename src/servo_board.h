// Board setup and servo bus settings shared by src/main.cpp (sweep) and
// src/probe/probe.cpp (probe).
#pragma once

#include <Arduino.h>
#include <M5Unified.h>
#include <SCServo.h>

// ---------------------------------------------------------------- servo UART pins
// PORT.A of each board, set per board in platformio.ini:
//   Core2: RX = G33, TX = G32 / AtomS3 Lite: RX = G1, TX = G2
// TX is the yellow wire next to 5V (SDA position), as the Feetech TTL Board expects.
#if !defined(SERVO_RX_PIN) || !defined(SERVO_TX_PIN)
#error "Set SERVO_RX_PIN and SERVO_TX_PIN in platformio.ini"
#endif
constexpr int servo_rx_pin = SERVO_RX_PIN;
constexpr int servo_tx_pin = SERVO_TX_PIN;

// ---------------------------------------------------------------- position units
// STS3215, HD-1910-C001 and HL-2915: 4096 counts per turn (0.088 deg), neutral 2048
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
//   STS (SMS_STS class): register 44 = goal time (written as 0), speed in steps/s
//   HLS (HLSCL class):   register 44 = goal current (6.5 mA), speed in 50 steps/s
// Acceleration is in 100 steps/s^2 for both. Reads, Ping, torque enable and
// RegWriteAction are the same for both, so SMS_STS is used for them.
enum class Layout { STS, HLS };

inline const char *layout_name(Layout layout) { return layout == Layout::HLS ? "HLS" : "STS"; }

constexpr int hls_speed_unit = 50;  // steps/s per unit (FEETECH HLS memory table: 0.732 rpm)
// 500 * 6.5 mA = 3.25 A (calculated). Power-on value of register 44:
// HD-1910-C001 500, HL-2915 450.
constexpr unsigned short hls_goal_current = 500;

// ---------------------------------------------------------------- servo models
// Models tested with this repository (results in docs/). The sweep reads MODEL
// (registers 3-4) of each servo and sends the command in the layout listed here.
// It does not move a servo whose model is not listed: a wrong layout can make the
// servo overshoot the target without stopping (HL-2915 with the STS layout).
// To add a model, run the probe and copy the line it prints after the motion test.
struct ServoModel {
  uint16_t model;
  const char *name;
  Layout layout;
};

constexpr ServoModel known_models[] = {
    {777, "STS3215", Layout::STS},
    {7946, "HD-1910-C001", Layout::HLS},  // reads MODE 4; speed in 50 steps/s (STS layout also reaches the target)
    {6922, "HL-2915", Layout::HLS},       // the STS layout overshoots the target
};

// Returns nullptr when the model is not in known_models.
inline const ServoModel *find_model(int model) {
  for (const ServoModel &m : known_models) {
    if (m.model == model) {
      return &m;
    }
  }
  return nullptr;
}

// Reads MODEL (registers 3-4). Returns -1 when the servo does not reply.
inline int read_model(SMS_STS &sts, uint8_t id) {
  int model = sts.readWord(id, SMS_STS_MODEL_L);
  return sts.getLastError() ? -1 : model;
}

// Registers a position command in the given layout; it runs on RegWriteAction().
// Returns 0 when the servo acknowledged it, otherwise the FTServo error code
// (1 no reply, 2 checksum, 3 wrong ID, 4 wrong length; INST.h).
inline int reg_write_position(SMS_STS &sts, HLSCL &hls, Layout layout, uint8_t id, int count,
                              int speed_steps_per_s, uint8_t acc) {
  if (layout == Layout::HLS) {
    hls.RegWritePosEx(id, count, speed_steps_per_s / hls_speed_unit, acc, hls_goal_current);
    return hls.getLastError();
  }
  sts.RegWritePosEx(id, count, speed_steps_per_s, acc);
  return sts.getLastError();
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

// Starts the servo UART on PORT.A and attaches both command classes to it.
inline void servo_serial_begin(uint32_t baud, SMS_STS &sts, HLSCL &hls) {
  Serial2.begin(baud, SERIAL_8N1, servo_rx_pin, servo_tx_pin);
  sts.pSerial = &Serial2;
  hls.pSerial = &Serial2;
}
