// Stage 1: read the accelerometer 200 times a second and send text lines over
// serial. Data line: seq,time_ms,x_mg,y_mg,z_mg   Comment lines start with '#'.
//
// Bandwidth check: a line is about 30 bytes, so 200 lines/s is about 6 kB/s.
// 115200 baud carries about 11.5 kB/s (10 bits per byte), so it fits.
#include <Arduino.h>
#include <Wire.h>

#include "mpu6050.h"
#include "simulated_vibration.h"

static const uint32_t SAMPLE_PERIOD_US = 5000;  // 1 s / 200 = 5000 us

static uint32_t nextSampleUs;  // when the next sample is due
static uint32_t seq = 0;       // number of the current 5 ms sample slot
static uint32_t lastModeMs = 0;
static bool faulty = false;    // only the simulator can change this

static void printMode() {
#if SIMULATE_VIBRATION
  Serial.println(faulty ? "# mode: faulty" : "# mode: healthy");
#else
  Serial.println("# mode: sensor");
#endif
  lastModeMs = millis();
}

#if SIMULATE_VIBRATION
static const uint8_t BUTTON_PIN = D2;
static const uint32_t DEBOUNCE_MS = 30;

// Toggles the mode once per press. A button's contacts bounce for a few
// milliseconds, so a new level only counts after it has held still. Nothing
// here waits, so sampling carries on.
static void checkButton() {
  static bool lastRaw = HIGH;
  static bool stable = HIGH;
  static uint32_t changedMs = 0;

  bool raw = digitalRead(BUTTON_PIN);
  if (raw != lastRaw) {
    lastRaw = raw;
    changedMs = millis();
  } else if (raw != stable && millis() - changedMs >= DEBOUNCE_MS) {
    stable = raw;
    if (stable == LOW) {  // LOW = pressed, because of the pull-up
      faulty = !faulty;
      digitalWrite(LED_BUILTIN, faulty ? HIGH : LOW);
      printMode();
    }
  }
}
#endif

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
#if SIMULATE_VIBRATION
  pinMode(BUTTON_PIN, INPUT_PULLUP);  // no external resistor needed
#endif

  Wire.begin();           // SDA = PB9 (D14), SCL = PB8 (D15)
  Wire.setClock(400000);  // fast mode: one reading takes about 0.2 ms

  while (!mpu6050Begin()) {
    Serial.println("# error: MPU6050 not found, check wiring");
    delay(1000);
  }

  Serial.println("# vibration-monitor v1, 200 Hz, units mg");
  printMode();
  nextSampleUs = micros();
}

void loop() {
#if SIMULATE_VIBRATION
  checkButton();
#endif

  // Subtracting and then reading the result as signed stays correct when
  // micros() wraps back to zero (about every 71 minutes).
  uint32_t now = micros();
  if ((int32_t)(now - nextSampleUs) < 0) return;  // not due yet

  // If we are one or more whole periods late, skip those slots instead of
  // sending a burst. seq still counts them, so the laptop sees a gap.
  uint32_t missed = (now - nextSampleUs) / SAMPLE_PERIOD_US;
  seq += missed;
  // Add to the schedule, not to "now", so small delays do not build up.
  nextSampleUs += (missed + 1) * SAMPLE_PERIOD_US;

  // Repeat the mode each second, so a logger that connects late learns it.
  if (millis() - lastModeMs >= 1000) printMode();

  AccelMg accel;
  if (mpu6050Read(accel)) {  // on failure, send nothing: that leaves a gap too
#if SIMULATE_VIBRATION
    addSimulatedVibration(seq, faulty, accel);
#endif
    // print() of integers only: printing floats would cost a lot of flash.
    Serial.print(seq);
    Serial.print(',');
    Serial.print(millis());
    Serial.print(',');
    Serial.print(accel.x);
    Serial.print(',');
    Serial.print(accel.y);
    Serial.print(',');
    Serial.println(accel.z);
  }
  seq++;
}
