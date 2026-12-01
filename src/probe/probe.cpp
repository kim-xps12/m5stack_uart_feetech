// Probe for FEETECH bus servos whose command layout (STS or HLS) is not documented.
// Used for HD-1910-C001 and HL-2915 (docs/).
//
// 1. Scans the bus at each baud rate and pings IDs 0-253.
// 2. Dumps registers 0-70 of every servo found and shows whether its MODEL is in
//    known_models (src/servo_board.h), the table the sweep uses.
// 3. On button A (or 'm' on the serial monitor), moves each servo by
//    test_step counts towards the centre and back, first with an STS-style
//    command (register 44 = 0, SMS_STS class) and, if that does not reach the
//    target, with an HLS-style command (register 44 = goal current, HLSCL class).
//    For a model that is not in known_models, it prints the line to add there.
//
// The probe writes only registers 40-47 (torque enable and the position
// command). It never unlocks or writes the EEPROM (ID, baud rate, limits).
// Run it with nothing attached to the servo horn.

#include "../servo_board.h"

// 38400 bps to 1 Mbps: the range of HD-1910-C001 (FEETECH wiki)
const uint32_t bauds[] = {1000000, 500000, 250000, 128000, 115200, 76800, 57600, 38400};
const int n_bauds = sizeof(bauds) / sizeof(bauds[0]);

const int max_id = 253;         // the broadcast ID 254 (0xFE) is not scanned
const int echo_threshold = 32;  // more replies than this at one baud rate: TX is echoed to RX

// Motion test
const int test_step = 100;                 // counts (100 * 360/4096 = 8.8 deg)
const int reach_tolerance = 10;            // counts (0.9 deg)
const unsigned long trace_timeout = 2000;  // ms
const unsigned long trace_settle = 200;    // ms recorded after reaching the target
const unsigned long trace_period = 10;     // ms
// Safety stop: torque is disabled at once when the servo moves this far from the
// start of a step (the test moves test_step counts), or when the position cannot
// be read this many times in a row.
const int runaway_limit = 300;             // counts (26 deg)
const int max_read_errors = 5;
const unsigned char test_acc = 50;         // 50 * 100 steps/s^2
const unsigned short sts_speed = 400;      // steps/s
const unsigned short hls_speed = sts_speed / hls_speed_unit;  // same 400 steps/s in HLS units

const int dump_len = 71;  // registers 0-70
const int read_chunk = 8;

struct BusServo {
  uint32_t baud;
  uint8_t id;
  int model;  // MODEL (registers 3-4), -1 until read
  char result[16];
};

const int max_found = 10;  // fits the LCD above the button hint
BusServo found[max_found];
int n_found = 0;
bool echo_detected = false;

// Both classes share the servo UART and differ only in how they fill
// registers 41-47 in WritePosEx (servo_board.h).
SMS_STS sts;
HLSCL hls;

uint32_t current_baud = 0;

void set_baud(uint32_t baud) {
  if (baud == current_baud) {
    return;
  }
  if (current_baud != 0) {
    Serial2.end();
  }
  servo_serial_begin(baud, sts, hls);
  current_baud = baud;
  delay(20);
}

void draw_screen(const char *status) {
  M5.Display.fillScreen(TFT_BLACK);
  M5.Display.setCursor(0, 0);
  M5.Display.println("FEETECH probe");
  M5.Display.println(status);
  for (int i = 0; i < n_found; i++) {
    M5.Display.printf("id%d %lu %s\n", found[i].id, (unsigned long)found[i].baud, found[i].result);
  }
  M5.Display.setCursor(0, 208);
  M5.Display.println("A:motion test B:rescan");
}

// ---------------------------------------------------------------- scan

void scan_bus() {
  n_found = 0;
  echo_detected = false;
  Serial.println();
  Serial.println("== scan: ping IDs 0-253 at each baud rate ==");
  for (int b = 0; b < n_bauds; b++) {
    char status[32];
    snprintf(status, sizeof(status), "scan %lu bps", (unsigned long)bauds[b]);
    draw_screen(status);
    set_baud(bauds[b]);
    int n_reply = 0;
    for (int id = 0; id <= max_id; id++) {
      if (sts.Ping(id) != id) {
        continue;
      }
      n_reply++;
      if (n_reply > echo_threshold) {
        echo_detected = true;
        break;
      }
      Serial.printf("reply: baud=%lu id=%d\n", (unsigned long)bauds[b], id);
      if (n_found < max_found) {
        found[n_found].baud = bauds[b];
        found[n_found].id = id;
        found[n_found].model = -1;
        strcpy(found[n_found].result, "-");
        n_found++;
      }
    }
    if (echo_detected) {
      Serial.printf("WARNING: more than %d IDs replied at %lu bps.\n", echo_threshold,
                    (unsigned long)bauds[b]);
      Serial.println("The transmitted packet is probably echoed back to RX.");
      Serial.println("Check the half-duplex adapter. Results are discarded.");
      n_found = 0;
      draw_screen("ECHO on bus: check adapter");
      return;
    }
  }
  Serial.printf("scan done: %d servo(s) found\n", n_found);
}

// ---------------------------------------------------------------- dump

int u16_at(const uint8_t *m, int a) { return m[a] | (m[a + 1] << 8); }

// Position, speed, load and current use bit 15 as the sign (as in SMS_STS/HLSCL)
int sm16_at(const uint8_t *m, int a) {
  int v = u16_at(m, a);
  return (v & 0x8000) ? -(v & 0x7FFF) : v;
}

void print_field(const bool *ok, int addr, int len, const char *name, int value) {
  bool all_ok = true;
  for (int i = 0; i < len; i++) {
    all_ok = all_ok && ok[addr + i];
  }
  if (all_ok) {
    Serial.printf("  %-44s %d\n", name, value);
  } else {
    Serial.printf("  %-44s (read error)\n", name);
  }
}

void dump_registers(BusServo &s) {
  uint8_t mem[dump_len] = {0};
  bool ok[dump_len] = {false};
  set_baud(s.baud);
  for (int addr = 0; addr < dump_len; addr += read_chunk) {
    int n = (dump_len - addr < read_chunk) ? dump_len - addr : read_chunk;
    bool chunk_ok = (sts.Read(s.id, addr, mem + addr, n) == n);
    for (int i = 0; i < n; i++) {
      ok[addr + i] = chunk_ok;
    }
  }

  Serial.println();
  Serial.printf("== registers: id %d at %lu bps ==\n", s.id, (unsigned long)s.baud);
  Serial.println("addr: +0 +1 +2 +3 +4 +5 +6 +7 +8 +9");
  for (int row = 0; row < dump_len; row += 10) {
    Serial.printf("%4d:", row);
    for (int i = row; i < row + 10 && i < dump_len; i++) {
      if (ok[i]) {
        Serial.printf(" %02X", mem[i]);
      } else {
        Serial.print(" --");
      }
    }
    Serial.println();
  }

  Serial.println("decoded (names from FTServo SMS_STS.h / HLSCL.h):");
  print_field(ok, 3, 2, "MODEL (3-4)", u16_at(mem, 3));
  if (ok[3] && ok[4]) {
    s.model = u16_at(mem, 3);
    const ServoModel *m = find_model(s.model);
    if (!m) {
      Serial.println("    -> not in known_models (src/servo_board.h): the sweep does not move it");
    } else if (m->layout == Layout::HLS) {
      Serial.printf("    -> known_models: %s, HLS layout. 'm' sends the STS layout first and may "
                    "overshoot; 'n' skips it\n", m->name);
    } else {
      Serial.printf("    -> known_models: %s, %s layout\n", m->name, layout_name(m->layout));
    }
  }
  print_field(ok, 5, 1, "ID (5)", mem[5]);
  print_field(ok, 6, 1, "BAUD_RATE (6)", mem[6]);
  print_field(ok, 7, 1, "addr 7 (HLS: SECOND_ID)", mem[7]);
  print_field(ok, 9, 2, "MIN_ANGLE_LIMIT (9-10)", u16_at(mem, 9));
  print_field(ok, 11, 2, "MAX_ANGLE_LIMIT (11-12)", u16_at(mem, 11));
  print_field(ok, 26, 1, "CW_DEAD (26)", mem[26]);
  print_field(ok, 27, 1, "CCW_DEAD (27)", mem[27]);
  print_field(ok, 31, 2, "OFS (31-32), raw", u16_at(mem, 31));
  print_field(ok, 33, 1, "MODE (33)", mem[33]);
  print_field(ok, 40, 1, "TORQUE_ENABLE (40)", mem[40]);
  print_field(ok, 41, 1, "ACC (41)", mem[41]);
  print_field(ok, 42, 2, "GOAL_POSITION (42-43)", sm16_at(mem, 42));
  print_field(ok, 44, 2, "addr 44-45 (STS: GOAL_TIME, HLS: GOAL_TORQUE)", u16_at(mem, 44));
  print_field(ok, 46, 2, "GOAL_SPEED (46-47)", sm16_at(mem, 46));
  print_field(ok, 48, 2, "TORQUE_LIMIT (48-49)", u16_at(mem, 48));
  print_field(ok, 55, 1, "LOCK (55)", mem[55]);
  print_field(ok, 56, 2, "PRESENT_POSITION (56-57)", sm16_at(mem, 56));
  print_field(ok, 58, 2, "PRESENT_SPEED (58-59)", sm16_at(mem, 58));
  print_field(ok, 60, 2, "PRESENT_LOAD (60-61)", sm16_at(mem, 60));
  print_field(ok, 62, 1, "PRESENT_VOLTAGE (62), raw", mem[62]);
  print_field(ok, 63, 1, "PRESENT_TEMPERATURE (63), raw", mem[63]);
  print_field(ok, 66, 1, "MOVING (66)", mem[66]);
  print_field(ok, 69, 2, "PRESENT_CURRENT (69-70), raw", sm16_at(mem, 69));
}

// ---------------------------------------------------------------- motion test

struct TraceResult {
  bool reached;
  unsigned long t_reach;  // ms from the command
  int final_pos;
  int max_move;           // largest distance from the start position, counts
  int max_abs_current;    // raw
  bool read_error;
  bool aborted;           // safety stop: torque was disabled
};

// Records position and current until the target is reached (plus trace_settle,
// and at least min_ms) or until trace_timeout. Prints one CSV line per sample:
// trace,label,t_ms,pos,current
TraceResult trace(uint8_t id, int start, int target, const char *label,
                  unsigned long min_ms = 0) {
  TraceResult r = {false, 0, -1, 0, 0, false, false};
  int read_errors_in_row = 0;
  unsigned long t0 = millis();
  while (true) {
    unsigned long t = millis() - t0;
    int pos = sts.ReadPos(id);
    bool pos_ok = !sts.getLastError();
    int cur = sts.ReadCurrent(id);
    bool cur_ok = !sts.getLastError();
    if (pos_ok) {
      read_errors_in_row = 0;
      r.final_pos = pos;
      int move = abs(pos - start);
      if (move > r.max_move) {
        r.max_move = move;
      }
      if (!r.reached && abs(pos - target) <= reach_tolerance) {
        r.reached = true;
        r.t_reach = t;
      }
    } else {
      r.read_error = true;
      read_errors_in_row++;
    }
    if (cur_ok && abs(cur) > r.max_abs_current) {
      r.max_abs_current = abs(cur);
    }
    Serial.printf("trace,%s,%lu,%d,%d\n", label, t, pos_ok ? pos : -1, cur_ok ? cur : -1);
    if (r.max_move > runaway_limit || read_errors_in_row >= max_read_errors) {
      sts.EnableTorque(id, 0);
      r.aborted = true;
      Serial.printf("SAFETY STOP [%s]: %s -> torque disabled\n", label,
                    r.max_move > runaway_limit ? "moved more than runaway_limit"
                                               : "position could not be read");
      break;
    }
    if (r.reached && t >= r.t_reach + trace_settle && t >= min_ms) {
      break;
    }
    if (t >= trace_timeout) {
      break;
    }
    delay(trace_period);
  }
  return r;
}

void print_trace_result(const char *label, int start, int target, const TraceResult &r) {
  Serial.printf("[%s] start=%d target=%d final=%d reached=%s", label, start, target, r.final_pos,
                r.reached ? "yes" : "no");
  if (r.reached) {
    Serial.printf(" t_reach=%lu ms (%d counts in %lu ms, including acceleration)", r.t_reach,
                  abs(target - start), r.t_reach);
  }
  Serial.printf(" max_move=%d max|current|=%d%s\n", r.max_move, r.max_abs_current,
                r.read_error ? " (some reads failed)" : "");
}

void print_command_registers(uint8_t id, const char *label) {
  uint8_t m[10];
  if (sts.Read(id, 40, m, 10) != 10) {
    Serial.printf("[%s] registers 40-49: read error\n", label);
    return;
  }
  Serial.printf("[%s] registers 40-49: torque_enable=%d acc=%d goal_pos=%d addr44=%d goal_speed=%d torque_limit=%d\n",
                label, m[0], m[1], sm16_at(m, 2), u16_at(m, 4), sm16_at(m, 6), u16_at(m, 8));
}

// Returns true when the servo is in a mode where position commands are tested.
bool check_test_mode(BusServo &s) {
  int mode = sts.readByte(s.id, SMS_STS_MODE);
  if (sts.getLastError()) {
    Serial.println("abort: cannot read MODE (33)");
    strcpy(s.result, "read err");
    return false;
  }
  // Mode 0 is the position mode. Mode 4 is not described for any model, but the
  // FEETECH STS/HLS memory tables say register 25 (integral limit) is "effective
  // in position mode 0 and mode 4 (custom build, special models only)", and
  // HD-1910-C001 reads 4. In other modes the speed register may make the servo
  // rotate continuously, so the test is skipped.
  if (mode != 0 && mode != 4) {
    Serial.printf("skip: MODE=%d, the test runs only in modes 0 and 4\n", mode);
    snprintf(s.result, sizeof(s.result), "skip mode=%d", mode);
    return false;
  }
  if (mode == 4) {
    Serial.println("note: MODE=4 (undocumented custom position mode); safety stop is active");
  }
  return true;
}

// Hold test: sends the present position as the goal (STS-style, then HLS-style
// if the servo stayed still) and records for hold_observe ms. A servo that takes
// the goal as an absolute single-turn position does not move. Movement shows
// that it reads the goal differently (multi-turn offset, relative move, ...).
const unsigned long hold_observe = 1500;  // ms

void hold_test(BusServo &s) {
  Serial.println();
  Serial.printf("== hold test (goal = present position): id %d at %lu bps ==\n", s.id,
                (unsigned long)s.baud);
  set_baud(s.baud);
  if (!check_test_mode(s)) {
    return;
  }
  int p0 = sts.ReadPos(s.id);
  if (sts.getLastError()) {
    Serial.println("abort: cannot read PRESENT_POSITION (56-57)");
    strcpy(s.result, "read err");
    return;
  }
  int torque_before = sts.readByte(s.id, SMS_STS_TORQUE_ENABLE);
  bool torque_read_ok = !sts.getLastError();

  sts.EnableTorque(s.id, 1);
  delay(10);

  sts.WritePosEx(s.id, p0, sts_speed, test_acc);
  print_command_registers(s.id, "sts-hold");
  TraceResult r1 = trace(s.id, p0, p0, "sts-hold", hold_observe);
  print_trace_result("sts-hold", p0, p0, r1);

  TraceResult r2 = {false, 0, -1, 0, 0, false, false};
  bool ran_hls = false;
  if (!r1.aborted && r1.max_move <= reach_tolerance) {
    ran_hls = true;
    int p1 = sts.ReadPos(s.id);
    if (!sts.getLastError()) {
      hls.WritePosEx(s.id, p1, hls_speed, test_acc, hls_goal_current);
      print_command_registers(s.id, "hls-hold");
      r2 = trace(s.id, p1, p1, "hls-hold", hold_observe);
      print_trace_result("hls-hold", p1, p1, r2);
    }
  }

  bool aborted = r1.aborted || r2.aborted;
  if (!aborted && torque_read_ok && (torque_before == 0 || torque_before == 1)) {
    sts.EnableTorque(s.id, torque_before);
  }

  Serial.print("verdict (hold): ");
  if (aborted) {
    Serial.println("SAFETY STOP: the servo moved away from its present position -> the goal is not read as the present single-turn position");
    strcpy(s.result, "hold: STOP");
  } else if (r1.max_move > reach_tolerance || r2.max_move > reach_tolerance) {
    Serial.println("the servo moved but less than runaway_limit -> check the trace lines");
    strcpy(s.result, "hold: moved");
  } else {
    Serial.printf("no motion with the STS-style%s command\n", ran_hls ? " and HLS-style" : "");
    strcpy(s.result, "hold: still");
  }
}

// Compares the layout that reached the target with known_models (src/servo_board.h).
// sts_tested is false when Test 1 was skipped ('n').
void print_known_model_hint(const BusServo &s, Layout found, bool sts_tested) {
  if (s.model < 0) {
    Serial.println("  MODEL was not read: rescan ('s') before using the sweep");
    return;
  }
  const ServoModel *m = find_model(s.model);
  if (!m) {
    Serial.println("  to use the sweep, add this line to known_models in src/servo_board.h:");
    Serial.printf("    {%d, \"<model name>\", Layout::%s},\n", s.model, layout_name(found));
  } else if (m->layout == found) {
    Serial.printf("  known_models: %s, %s layout (matches)\n", m->name, layout_name(m->layout));
  } else if (!sts_tested) {
    Serial.printf("  known_models: %s, %s layout (the STS layout was not tested here)\n", m->name,
                  layout_name(m->layout));
  } else {
    Serial.printf("  WARNING: known_models lists %s with the %s layout -> check src/servo_board.h\n",
                  m->name, layout_name(m->layout));
  }
}

// hls_only: skip Test 1 (STS-style) and run only the HLS-style command. Used for
// servos where the STS-style command overshoots (HL-2915).
void motion_test(BusServo &s, bool hls_only = false) {
  Serial.println();
  Serial.printf("== motion test%s: id %d at %lu bps ==\n", hls_only ? " (HLS-style only)" : "",
                s.id, (unsigned long)s.baud);
  set_baud(s.baud);
  if (!check_test_mode(s)) {
    return;
  }
  int p0 = sts.ReadPos(s.id);
  if (sts.getLastError()) {
    Serial.println("abort: cannot read PRESENT_POSITION (56-57)");
    strcpy(s.result, "read err");
    return;
  }
  int torque_before = sts.readByte(s.id, SMS_STS_TORQUE_ENABLE);
  bool torque_read_ok = !sts.getLastError();
  int target = (p0 < neutral_count) ? p0 + test_step : p0 - test_step;

  sts.EnableTorque(s.id, 1);
  delay(10);

  // Test 1: STS-style command (SMS_STS::WritePosEx writes 0 to register 44-45)
  TraceResult r1 = {false, 0, -1, 0, 0, false, false};
  if (!hls_only) {
    sts.WritePosEx(s.id, target, sts_speed, test_acc);
    print_command_registers(s.id, "sts");
    r1 = trace(s.id, p0, target, "sts");
    print_trace_result("sts", p0, target, r1);
  }

  TraceResult r2 = {false, 0, -1, 0, 0, false, false};
  TraceResult back = {false, 0, -1, 0, 0, false, false};
  bool ran_hls = false;
  if (r1.aborted) {
    // stop here: torque is already disabled
  } else if (r1.reached) {
    sts.WritePosEx(s.id, p0, sts_speed, test_acc);
    back = trace(s.id, target, p0, "sts-return");
    print_trace_result("sts-return", target, p0, back);
  } else {
    // Test 2: HLS-style command (HLSCL::WritePosEx writes the goal current to register 44-45)
    ran_hls = true;
    hls.WritePosEx(s.id, target, hls_speed, test_acc, hls_goal_current);
    print_command_registers(s.id, "hls");
    r2 = trace(s.id, p0, target, "hls");
    print_trace_result("hls", p0, target, r2);
    if (!r2.aborted) {
      hls.WritePosEx(s.id, p0, hls_speed, test_acc, hls_goal_current);
      back = trace(s.id, target, p0, "hls-return");
      print_trace_result("hls-return", target, p0, back);
    }
  }

  bool aborted = r1.aborted || r2.aborted || back.aborted;
  // Restore the torque state, except after a safety stop (torque stays off).
  // Only 0 and 1 are written back: on STS servos, writing 128 to register 40
  // sets the current position as the centre.
  if (!aborted && torque_read_ok && (torque_before == 0 || torque_before == 1)) {
    sts.EnableTorque(s.id, torque_before);
  }

  Serial.print("verdict: ");
  if (aborted) {
    Serial.println("SAFETY STOP, torque disabled -> check the trace lines before testing again");
    strcpy(s.result, "SAFETY STOP");
  } else if (r1.reached) {
    Serial.println("the STS-style command reached the target -> STS layout");
    print_known_model_hint(s, Layout::STS, true);
    strcpy(s.result, "STS ok");
  } else if (hls_only && r2.reached) {
    Serial.println("the HLS-style command reached the target (STS-style not tested) -> HLS layout");
    print_known_model_hint(s, Layout::HLS, false);
    strcpy(s.result, "HLS ok");
  } else if (ran_hls && r2.reached) {
    Serial.println("only the HLS-style command reached the target -> HLS layout");
    print_known_model_hint(s, Layout::HLS, true);
    strcpy(s.result, "HLS ok");
  } else if (r1.max_move > reach_tolerance || r2.max_move > reach_tolerance) {
    Serial.println("the servo moved but did not reach the target -> check the trace lines");
    strcpy(s.result, "partial");
  } else {
    Serial.println("no motion -> check power, wiring, MODE and TORQUE_LIMIT");
    strcpy(s.result, "no motion");
  }
}

// ---------------------------------------------------------------- main

void scan_and_dump() {
  scan_bus();
  if (echo_detected) {
    return;
  }
  for (int i = 0; i < n_found; i++) {
    dump_registers(found[i]);
  }
  char status[32];
  snprintf(status, sizeof(status), "found: %d", n_found);
  draw_screen(status);
}

void run_motion_tests(bool hls_only = false) {
  if (n_found == 0) {
    Serial.println("no servo to test (scan first)");
    return;
  }
  draw_screen("motion test...");
  for (int i = 0; i < n_found; i++) {
    motion_test(found[i], hls_only);
  }
  draw_screen("motion test done");
}

void run_hold_tests() {
  if (n_found == 0) {
    Serial.println("no servo to test (scan first)");
    return;
  }
  draw_screen("hold test...");
  for (int i = 0; i < n_found; i++) {
    hold_test(found[i]);
  }
  draw_screen("hold test done");
}

void setup() {
  board_begin();

  Serial.println();
  Serial.printf("FEETECH servo probe. Servo UART: RX=G%d TX=G%d\n", servo_rx_pin, servo_tx_pin);
  Serial.println("Commands: button A or 'm' = motion test, button B or 's' = rescan,");
  Serial.println("          'h' = hold test (goal = present position),");
  Serial.println("          'n' = motion test with the HLS-style command only");
  scan_and_dump();
}

void loop() {
  M5.update();
  int key = Serial.available() ? Serial.read() : -1;
  if (M5.BtnA.wasPressed() || key == 'm') {
    run_motion_tests();
  } else if (M5.BtnB.wasPressed() || key == 's') {
    scan_and_dump();
  } else if (key == 'h') {
    run_hold_tests();
  } else if (key == 'n') {
    run_motion_tests(true);
  }
  delay(10);
}
