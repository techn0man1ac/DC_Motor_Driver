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

const unsigned long DEAD_TIME_MS     = 20;  // pause between opposite directions, tune with a scope
const int           RAMP_STEP        = 16;  // max speed change per RAMP_INTERVAL_MS
const unsigned long RAMP_INTERVAL_MS = 10;
const unsigned long CMD_TIMEOUT_MS   = 0;   // e.g. 500 for a robot whose host resends commands

struct Motor {
  uint8_t en, fw, rev;
  int target;                // requested speed, -255..255
  int current;               // speed after the ramp, -255..255
  int8_t dir;                // energised direction: +1 = REV pin, -1 = FW pin, 0 = off
  unsigned long holdUntil;   // earliest time the new direction may be energised
};

Motor motors[2] = {
  {9,  8, 7, 0, 0, 0, 0},    // "r": EN0, FW0, REV0
  {10, 6, 5, 0, 0, 0, 0},    // "l": EN1, FW1, REV1
};

unsigned long lastCmd  = 0;
unsigned long lastRamp = 0;

// EN is active LOW: HIGH disables the low-side switches. Releasing FW/REV then switches
// the high side off. Only one of FW/REV is ever HIGH, so (0,0) is reached without passing
// through (1,1) = brake.
void outputsOff(Motor &m) {
  analogWrite(m.en, 255);
  digitalWrite(m.fw, LOW);
  digitalWrite(m.rev, LOW);
}

void motorUpdate(Motor &m, unsigned long now) {
  int8_t want = (m.current > 0) - (m.current < 0);

  if (m.dir != 0 && want != m.dir) {            // stop or reverse: switch everything off first
    outputsOff(m);
    m.dir = 0;
    m.holdUntil = now + DEAD_TIME_MS;
  }

  if (m.dir == 0 && want != 0 && (long)(now - m.holdUntil) >= 0) {
    digitalWrite(want > 0 ? m.rev : m.fw, HIGH);  // high side on, low side still off (EN HIGH)
    m.dir = want;
  }

  if (m.dir != 0) analogWrite(m.en, 255 - abs(m.current));  // inverted PWM, 255 -> constant LOW
}

int stepToward(int cur, int tgt) {
  if (tgt > cur) return min(cur + RAMP_STEP, tgt);
  if (tgt < cur) return max(cur - RAMP_STEP, tgt);
  return cur;
}

void setSpeeds(int r, int l) {
  motors[0].target = constrain(r, -255, 255);
  motors[1].target = constrain(l, -255, 255);
}

void service() {
  unsigned long now = millis();
  if (now - lastRamp >= RAMP_INTERVAL_MS) {
    lastRamp = now;
    for (Motor &m : motors) m.current = stepToward(m.current, m.target);
  }
  for (Motor &m : motors) motorUpdate(m, now);
}

void runFor(unsigned long ms) {
  unsigned long t0 = millis();
  while (millis() - t0 < ms) service();
}

void setup() {
  for (Motor &m : motors) {
    pinMode(m.en, OUTPUT);
    pinMode(m.fw, OUTPUT);
    pinMode(m.rev, OUTPUT);
    outputsOff(m);
  }

  Serial.begin(115200);
  Serial.setTimeout(5);

  setSpeeds(64, -64);  runFor(500);   // self-test, now with a proper reversal
  setSpeeds(-64, 64);  runFor(500);
  setSpeeds(0, 0);     runFor(200);

  lastCmd = millis();
  Serial.println(" Start ");
}

void loop() {
  while (Serial.available() > 0) {
    char c = Serial.read();
    if (c == 'r' || c == 'l') {
      long v = Serial.parseInt();          // not inside constrain(): it is a macro
      v = constrain(v, -255L, 255L);
      motors[c == 'r' ? 0 : 1].target = (int)v;
      lastCmd = millis();
    }
  }

  if (CMD_TIMEOUT_MS && millis() - lastCmd > CMD_TIMEOUT_MS) setSpeeds(0, 0);

  service();
}
