/*
  DC_Motor_Driver - firmware with safe direction switching
  Board: https://github.com/techn0man1ac/DC_Motor_Driver  (EN is active LOW)
  Based on the original sketch by Techn0man1ac Labs, 2022.

  UART 115200, commands:
    r<-255..255>   right motor (EN0/FW0/REV0 = pins 9/8/7)
    l<-255..255>   left motor  (EN1/FW1/REV1 = pins 10/6/5)
  Examples: r128   l-200   r0
  Positive speed drives the REV pin, negative speed the FW pin
  (same mapping as the original sketch).

  Differences from the original:
   1. Speed is clamped to -255..255 (the original wrapped around above 255).
   2. Dead time on every direction change. On this board each LED sits between two
      control lines, so a static shoot-through is impossible and FW=REV=1 (with EN
      active) is the BRAKE mode (both low-side switches on). The remaining risk is
      dynamic: when the direction flips, the old switch of a leg turns off slowly
      (10k gate resistor + PC817) while the new one turns on fast. So the channel is
      first switched off (FW = REV = LOW, EN inactive) and kept off for DEAD_TIME_MS.
      This sketch never uses the brake mode (FW=REV=1).
   3. Optional soft ramp (RAMP_STEP) limits the current spike when a running motor is
      reversed. RAMP_STEP = 255 disables it.
   4. Optional watchdog (CMD_TIMEOUT_MS): no command for that long -> motors stop.
      0 = off, which is the original behaviour (the last command stays active).
*/

/*
  Board signals (one set of three lines per motor channel):

    FWD  REV  EN   result
     1    0   0    forward  (PWM on EN sets the speed)
     0    1   0    reverse  (PWM on EN sets the speed)
     1    1   0    brake    (both low-side switches on; NOT used by this sketch)
     0    0   x    coast    (all switches off)

  EN is active LOW, so the PWM is inverted: duty 255 on the pin means "motor off",
  duty 0 on the pin means "motor fully on". That is why the code writes 255 - speed.

  The pin names FW/REV in this sketch are the board's FWD/REV inputs. Which way the
  shaft actually turns depends on how the motor is wired to the DC Motor terminal.

  PWM frequency is set by the Arduino core, not by this sketch. On ATmega328P boards
  (Uno, Nano) pins 9 and 10 run at about 490 Hz and pins 5 and 6 at about 980 Hz.
  Both are within the 1 kHz limit the README gives for the PC817 optocouplers.
*/

// ---------------------------------------------------------------------------
// Tunable settings
// ---------------------------------------------------------------------------

// Pause with all switches off between two opposite directions. It must be longer than
// the slowest gate turn-off on the board (tens of microseconds). 20 ms is a very safe
// value and also gives the motor current time to decay. Tune it with a scope.
const unsigned long DEAD_TIME_MS     = 20;

// Maximum change of the applied speed per RAMP_INTERVAL_MS. With 16 per 10 ms a full
// reversal (255 -> -255) takes about 320 ms. Set to 255 to disable the ramp.
const int           RAMP_STEP        = 16;
const unsigned long RAMP_INTERVAL_MS = 10;   // how often the ramp advances, in milliseconds

// Watchdog: if no r/l command arrives for this long, both motors are stopped.
// 0 disables it, so the last command stays active forever.
const unsigned long CMD_TIMEOUT_MS   = 0;   // e.g. 500 for a robot whose host resends commands

// ---------------------------------------------------------------------------
// Data
// ---------------------------------------------------------------------------

// State of one motor channel.
struct Motor {
  uint8_t en, fw, rev;       // Arduino pins wired to the EN, FWD and REV inputs of the board
  int target;                // requested speed, -255..255
  int current;               // speed after the ramp, -255..255
  int8_t dir;                // energised direction: +1 = REV pin, -1 = FW pin, 0 = off
  unsigned long holdUntil;   // earliest time the new direction may be energised
};

// Field order: en, fw, rev, target, current, dir, holdUntil. Everything starts stopped.
Motor motors[2] = {
  {9,  8, 7, 0, 0, 0, 0},    // "r": EN0, FW0, REV0
  {10, 6, 5, 0, 0, 0, 0},    // "l": EN1, FW1, REV1
};

unsigned long lastCmd  = 0;  // time of the last valid r/l command (used by the watchdog)
unsigned long lastRamp = 0;  // time of the last ramp step

// ---------------------------------------------------------------------------
// Motor control
// ---------------------------------------------------------------------------

// EN is active LOW: HIGH disables the low-side switches. Releasing FW/REV then switches
// the high side off. Only one of FW/REV is ever HIGH, so (0,0) is reached without passing
// through (1,1) = brake.
// On AVR, analogWrite(pin, 255) is a constant HIGH, so this really disables EN.
void outputsOff(Motor &m) {
  analogWrite(m.en, 255);    // low-side switches off (EN inactive)
  digitalWrite(m.fw, LOW);   // high-side switch of the FW leg off
  digitalWrite(m.rev, LOW);  // high-side switch of the REV leg off
}

// Called continuously from service(). Turns the ramped speed (m.current) into pin
// states, in this order: (1) de-energise on stop or reversal, (2) energise a new
// direction once the dead time is over, (3) refresh the PWM duty.
void motorUpdate(Motor &m, unsigned long now) {
  // Direction wanted right now: +1, -1 or 0 (sign of the ramped speed).
  int8_t want = (m.current > 0) - (m.current < 0);

  // Step 1: the motor is running but must stop or reverse. Switch everything off
  // first and start the dead-time countdown.
  if (m.dir != 0 && want != m.dir) {            // stop or reverse: switch everything off first
    outputsOff(m);
    m.dir = 0;
    m.holdUntil = now + DEAD_TIME_MS;
  }

  // Step 2: the channel is off, a direction is wanted and the dead time has passed.
  // Raise only the direction pin here. The low side stays off because EN is still HIGH.
  // The signed subtraction is the usual millis() rollover-safe form, but it is only
  // valid while holdUntil is younger than about 24.8 days. A motor that stays stopped
  // for longer will not restart until millis() wraps (about 49.7 days).
  if (m.dir == 0 && want != 0 && (long)(now - m.holdUntil) >= 0) {
    digitalWrite(want > 0 ? m.rev : m.fw, HIGH);  // high side on, low side still off (EN HIGH)
    m.dir = want;
  }

  // Step 3: while a direction is energised, apply the PWM on EN. The duty is inverted
  // because EN is active LOW: speed 255 -> pin duty 0 -> constant LOW (fully on).
  // Very small speeds give pulses shorter than the gate turn-on/turn-off time of the
  // MOSFETs, so they behave as a dead zone with extra heating in the switches.
  if (m.dir != 0) analogWrite(m.en, 255 - abs(m.current));  // inverted PWM, 255 -> constant LOW
}

// Moves cur one ramp step toward tgt without overshooting it.
int stepToward(int cur, int tgt) {
  if (tgt > cur) return min(cur + RAMP_STEP, tgt);
  if (tgt < cur) return max(cur - RAMP_STEP, tgt);
  return cur;
}

// Sets the requested speeds of both motors (r = right, l = left), clamped to -255..255.
// The motors reach them gradually through the ramp in service().
void setSpeeds(int r, int l) {
  motors[0].target = constrain(r, -255, 255);
  motors[1].target = constrain(l, -255, 255);
}

// Must be called as often as possible. It advances the ramp every RAMP_INTERVAL_MS
// and then updates the pins of both motors. Never block in loop() for long, or the
// dead time and the ramp are delayed.
void service() {
  unsigned long now = millis();
  if (now - lastRamp >= RAMP_INTERVAL_MS) {     // unsigned subtraction, rollover-safe
    lastRamp = now;
    for (Motor &m : motors) m.current = stepToward(m.current, m.target);
  }
  for (Motor &m : motors) motorUpdate(m, now);
}

// Keeps calling service() for the given time. It is used instead of delay() in setup(),
// so the ramp and the dead time keep working during the self-test.
void runFor(unsigned long ms) {
  unsigned long t0 = millis();
  while (millis() - t0 < ms) service();
}

// ---------------------------------------------------------------------------
// Arduino entry points
// ---------------------------------------------------------------------------

void setup() {
  // Configure all pins and start with every switch off (coast).
  for (Motor &m : motors) {
    pinMode(m.en, OUTPUT);
    pinMode(m.fw, OUTPUT);
    pinMode(m.rev, OUTPUT);
    outputsOff(m);
  }

  Serial.begin(115200);
  Serial.setTimeout(5);      // parseInt() waits at most 5 ms for digits

  // Short self-test: the motors turn at about 25% speed in opposite directions, then
  // swap, then stop. The swap goes through the normal dead time and ramp.
  setSpeeds(64, -64);  runFor(500);   // self-test, now with a proper reversal
  setSpeeds(-64, 64);  runFor(500);
  setSpeeds(0, 0);     runFor(200);

  lastCmd = millis();        // start the watchdog timer after the self-test
  Serial.println(" Start ");
}

void loop() {
  // Parse text commands: a letter ('r' or 'l') followed by an integer, e.g. "r128".
  // Any other character (spaces, newlines) is ignored.
  while (Serial.available() > 0) {
    char c = Serial.read();
    if (c == 'r' || c == 'l') {
      // parseInt() skips non-digit characters and waits up to the timeout (5 ms) for
      // digits. If none arrive it returns 0, so a lone 'r' or 'l' stops that motor.
      long v = Serial.parseInt();          // not inside constrain(): it is a macro
      v = constrain(v, -255L, 255L);
      motors[c == 'r' ? 0 : 1].target = (int)v;
      lastCmd = millis();
    }
  }

  // Watchdog: stop both motors when the host has been silent for too long.
  if (CMD_TIMEOUT_MS && millis() - lastCmd > CMD_TIMEOUT_MS) setSpeeds(0, 0);

  service();
}
