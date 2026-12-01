// Sweep demo: moves every servo from -180 to +180 deg in 90 deg steps and
// shows the position read back after each step on the display and the serial port.
#include "servo_board.h"

// Servo IDs. Override at build time without editing this file, e.g.
//   PLATFORMIO_BUILD_FLAGS="-DSERVO_IDS=1" pio run -e atoms3lite -t upload
#ifndef SERVO_IDS
#define SERVO_IDS 41, 42, 43
#endif
static const int ids[] = {SERVO_IDS};
static const int n_servo = sizeof(ids) / sizeof(ids[0]);

const uint32_t servo_baud = 1000000;
const int speed = 3400;                // steps/s
const uint8_t acc = 50;                // 50 * 100 steps/s^2
const int step_deg = 90;
const unsigned long settle_ms = 2000;  // wait after each command before reading
const unsigned long pause_ms = 500;

ServoBus bus;

void setup() {
  board_begin();
  servo_serial_begin(servo_baud);
  bus.pSerial = &Serial2;
  Serial.printf("sweep: %s command layout, %d servo(s)\n", servo_series_name, n_servo);
}

void loop() {
  for (int deg = -180; deg <= 180; deg += step_deg) {
    M5.Display.setCursor(0, 0);

    // Send the position to all servos, then start them together
    for (int i = 0; i < n_servo; i++) {
      if (!reg_write_position(bus, ids[i], deg_to_count(deg), speed, acc)) {
        // Error codes: 1 no reply, 2 checksum, 3 wrong ID, 4 wrong length (FTServo INST.h)
        Serial.printf("[%lu ms] cmd %d deg -> id%d: write error %d\n", millis(), deg, ids[i],
                      bus.getLastError());
      }
    }
    bus.RegWriteAction();
    delay(settle_ms);

    // Read back the positions
    for (int i = 0; i < n_servo; i++) {
      int count = bus.ReadPos(ids[i]);
      // ReadPos returns 32769 (not a negative value) when the servo does not reply
      int read_error = bus.getLastError();
      if (read_error) {
        M5.Display.printf("id%d: read error\n", ids[i]);
        Serial.printf("[%lu ms] cmd %d deg -> id%d: read error %d\n", millis(), deg, ids[i],
                      read_error);
        continue;
      }
      int status = bus.getState();  // status byte of the reply (error flags of the servo)
      double read_deg = count_to_deg(count);
      M5.Display.printf("id%d: %7.2f\n", ids[i], read_deg);
      int volt = bus.ReadVoltage(ids[i]);
      int temp = bus.ReadTemper(ids[i]);
      Serial.printf("[%lu ms] cmd %d deg -> id%d: %.2f deg (status 0x%02X, voltage raw %d, "
                    "temperature raw %d)\n",
                    millis(), deg, ids[i], read_deg, status, volt, temp);
    }
    M5.update();
    delay(pause_ms);
  }
}
