// Sweep demo: moves every servo from -180 to +180 deg in 90 deg steps and
// shows the position read back after each step on the display and the serial port.
// The command layout (STS or HLS) of each servo is chosen from its MODEL
// (known_models in servo_board.h). Servos whose model is not listed are not moved.
#include "servo_board.h"

// Servo IDs. Override at build time without editing this file, e.g.
//   PLATFORMIO_BUILD_FLAGS="-DSERVO_IDS=1" pio run -e atoms3lite -t upload
#ifndef SERVO_IDS
#define SERVO_IDS 41, 42, 43
#endif
static const int ids[] = {SERVO_IDS};
static const int n_servo = sizeof(ids) / sizeof(ids[0]);

const uint32_t servo_baud = 1000000;
const int speed = 3400;                // steps/s (sent as 68 in the HLS layout)
const uint8_t acc = 50;                // 50 * 100 steps/s^2
const int step_deg = 90;
const unsigned long settle_ms = 2000;  // wait after each command before reading
const unsigned long pause_ms = 500;

SMS_STS sts;  // STS layout, and reads for both layouts
HLSCL hls;    // HLS layout

// Identification of each servo by its MODEL register
enum class IdState { not_read, known, unknown };
IdState id_state[n_servo];              // zero-initialised: not_read
const ServoModel *id_model[n_servo];    // set when known

// Reads MODEL of servo i once. A servo that did not reply is read again at the next step.
void identify(int i) {
  if (id_state[i] != IdState::not_read) {
    return;
  }
  int model = read_model(sts, ids[i]);
  if (model < 0) {
    return;  // no reply: reported with the other servos below
  }
  id_model[i] = find_model(model);
  if (id_model[i]) {
    id_state[i] = IdState::known;
    Serial.printf("id%d: MODEL %d = %s, %s layout\n", ids[i], model, id_model[i]->name,
                  layout_name(id_model[i]->layout));
  } else {
    id_state[i] = IdState::unknown;
    Serial.printf("id%d: MODEL %d is not in known_models (src/servo_board.h). Not moved. "
                  "Run the probe (env *-probe) to find its command layout.\n",
                  ids[i], model);
  }
}

void setup() {
  board_begin();
  servo_serial_begin(servo_baud, sts, hls);
  Serial.printf("sweep: %d servo(s), command layout chosen by MODEL\n", n_servo);
}

void loop() {
  for (int deg = -180; deg <= 180; deg += step_deg) {
    M5.Display.setCursor(0, 0);

    // Send the position to all known servos, then start them together
    for (int i = 0; i < n_servo; i++) {
      identify(i);
      if (id_state[i] == IdState::not_read) {
        Serial.printf("[%lu ms] cmd %d deg -> id%d: no reply to the MODEL read, not moved\n",
                      millis(), deg, ids[i]);
        continue;
      }
      if (id_state[i] == IdState::unknown) {
        continue;
      }
      int err = reg_write_position(sts, hls, id_model[i]->layout, ids[i], deg_to_count(deg),
                                   speed, acc);
      if (err) {
        Serial.printf("[%lu ms] cmd %d deg -> id%d: write error %d\n", millis(), deg, ids[i], err);
      }
    }
    sts.RegWriteAction();
    delay(settle_ms);

    // Read back the positions
    for (int i = 0; i < n_servo; i++) {
      if (id_state[i] != IdState::known) {
        M5.Display.printf("id%d: %s\n", ids[i],
                          id_state[i] == IdState::unknown ? "unknown model" : "no reply");
        continue;
      }
      int count = sts.ReadPos(ids[i]);
      // ReadPos returns 32769 (not a negative value) when the servo does not reply
      int read_error = sts.getLastError();
      if (read_error) {
        M5.Display.printf("id%d: read error\n", ids[i]);
        Serial.printf("[%lu ms] cmd %d deg -> id%d: read error %d\n", millis(), deg, ids[i],
                      read_error);
        continue;
      }
      int status = sts.getState();  // status byte of the reply (error flags of the servo)
      double read_deg = count_to_deg(count);
      M5.Display.printf("id%d: %7.2f\n", ids[i], read_deg);
      int volt = sts.ReadVoltage(ids[i]);
      int temp = sts.ReadTemper(ids[i]);
      Serial.printf("[%lu ms] cmd %d deg -> id%d: %.2f deg (status 0x%02X, voltage raw %d, "
                    "temperature raw %d)\n",
                    millis(), deg, ids[i], read_deg, status, volt, temp);
    }
    M5.update();
    delay(pause_ms);
  }
}
