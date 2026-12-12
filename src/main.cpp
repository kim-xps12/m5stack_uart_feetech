// Sweep demo: moves every servo back and forth between -180 and +180 deg in 90 deg
// steps (0, 90, 180, 90, 0, -90, -180, -90, 0, ...), so that every move is 90 deg,
// and shows the position read back after each step on the display and the serial port.
// The first move starts from the power-on position and goes to 0 deg (at most 180 deg).
// The command layout (STS or HLS) of each servo is chosen from its MODEL
// (known_models in servo_board.h). Servos whose model is not listed are not moved.
//
// Button A (the main button of AtomS3 Lite, touch button A of Core2) starts and stops it.
// It starts stopped.
//   running: the green LED blinks (AtomS3 Lite)
//   stopped: the green LED is on. No new command is sent; a move in progress is
//            finished, and its position is read and reported.
// MODEL is read again at each start, so a servo can be exchanged while stopped.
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
const int min_deg = -180;
const int max_deg = 180;
const int step_deg = 90;
const unsigned long settle_ms = 2000;  // wait after each command before reading
const unsigned long pause_ms = 500;    // wait after reading before the next command
const unsigned long blink_ms = 500;    // LED on and off time while running
const unsigned long loop_ms = 10;      // period of the button and LED check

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

// Sends deg to all known servos and starts them together.
void send_position(int deg) {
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
}

// Reads the positions of all known servos and reports them.
void report_positions(int deg) {
  M5.Display.setCursor(0, 0);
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
}

// ---------------------------------------------------------------- start / stop

bool running = false;
unsigned long start_ms = 0;         // when the last start was pressed (LED blink phase)
bool read_pending = false;          // a command was sent and its positions are not read yet
unsigned long command_ms = 0;       // when the last command was sent
unsigned long next_command_ms = 0;  // earliest time for the next command
int goal_deg = 0;                   // first goal
int step_sign = 1;                  // +1: toward max_deg, -1: toward min_deg
int led_state = -1;                 // 0 off, 1 green; -1 not set yet
bool reidentify = false;            // read MODEL again before the first command after a start

// Moves to the next goal, reversing at either end so that every move is step_deg.
void advance_goal() {
  int next_deg = goal_deg + step_sign * step_deg;
  if (next_deg > max_deg || next_deg < min_deg) {
    step_sign = -step_sign;
    next_deg = goal_deg + step_sign * step_deg;
  }
  goal_deg = next_deg;
}

// Green LED: on while stopped, blinking while running (off for the first blink_ms after start).
// M5.Led does nothing on boards without an RGB LED (Core2).
void update_led(unsigned long now) {
  int state = running ? (int)(((now - start_ms) / blink_ms) % 2) : 1;
  if (state != led_state) {
    M5.Led.setAllColor(0, state ? 255 : 0, 0);
    led_state = state;
  }
}

void setup() {
  board_begin();
  servo_serial_begin(servo_baud, sts, hls);
  Serial.printf("sweep: %d servo(s), command layout chosen by MODEL. "
                "Press button A to start or stop.\n",
                n_servo);
  update_led(millis());
}

void loop() {
  M5.update();
  unsigned long now = millis();

  if (M5.BtnA.wasPressed()) {
    running = !running;
    if (running) {
      start_ms = now;
      reidentify = true;  // the servo may have been exchanged while stopped
    }
    Serial.printf("[%lu ms] button A: %s\n", now, running ? "start" : "stop");
  }

  // Read and report settle_ms after each command, also after a stop
  if (read_pending && now - command_ms >= settle_ms) {
    report_positions(goal_deg);
    read_pending = false;
    advance_goal();
    next_command_ms = millis() + pause_ms;
  }

  if (running && !read_pending && (long)(now - next_command_ms) >= 0) {
    if (reidentify) {
      for (int i = 0; i < n_servo; i++) {
        id_state[i] = IdState::not_read;
      }
      reidentify = false;
    }
    send_position(goal_deg);
    command_ms = millis();
    read_pending = true;
  }

  update_led(now);
  delay(loop_ms);
}
