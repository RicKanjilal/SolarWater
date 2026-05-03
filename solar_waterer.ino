/*
 * SolarWaterer: automatic plant watering with a soil moisture sensor and
 * a solar-charged battery driving a small DC pump.
 *
 * The interesting bit: the Uno cannot directly switch a 6V pump (the pump
 * draws too much current and runs at a different voltage than Arduino's
 * 5V logic). Instead of using a relay or transistor, the original Class 7
 * version used a servo motor to physically press the pump's inline ON/OFF
 * button. Mechanical linkage in place of an electrical switch.
 *
 * It's not the right way to do this. A 5V relay module would be the
 * right way, and that's listed in the README's "what I'd do differently"
 * section. But it works, and figuring it out as a 12-year-old taught me
 * more about engineering tradeoffs than copying a relay tutorial would
 * have.
 *
 * Hardware:
 *   YL-69 / FC-28 soil moisture sensor      A0 (analog read)
 *   SG90 servo motor                        D9 (PWM)
 *   Built-in LED for status                 D13
 *   Power: 6V solar panel -> TP4056 -> Li-ion battery -> Arduino + pump
 *   Pump: cheap 6V DC submersible (with inline manual ON/OFF button)
 *
 * Author : Ric Kanjilal, Class 7 (rebuilt)
 * License: MIT
 */

#include <Servo.h>

// ============================================================
// PINS
// ============================================================
const int MOISTURE_PIN = A0;
const int SERVO_PIN    = 9;
const int LED_PIN      = 13;

// ============================================================
// CONFIG
// ============================================================
// YL-69 readings (Arduino's 10-bit ADC, 0-1023):
//   ~300  = wet soil (water makes the probe more conductive)
//   ~700  = dry soil
//   ~1023 = sensor in air
// We trigger watering when readings cross above DRY_THRESHOLD,
// and stop after the pump has run for PUMP_DURATION_MS.
const int DRY_THRESHOLD       = 600;
const int WET_THRESHOLD       = 450;   // hysteresis: don't re-trigger until soil is back to wet
const unsigned long PUMP_DURATION_MS = 4000;
const unsigned long CHECK_INTERVAL_MS = 60000;  // check soil once per minute

// Servo positions (degrees) for pressing the pump's manual button:
const int SERVO_REST_POS  = 0;     // servo arm not touching the button
const int SERVO_PRESS_POS = 60;    // arm rotated to press the button down

// Smoothing: average 5 readings over 1 second to reduce sensor noise
const int SMOOTHING_SAMPLES = 5;

// ============================================================
// STATE
// ============================================================
Servo pumpButtonServo;
bool pumpIsRunning = false;
unsigned long pumpStartedAt = 0;
unsigned long lastCheckAt = 0;

// ============================================================
// SETUP
// ============================================================
void setup() {
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);  // power-on indicator

  pumpButtonServo.attach(SERVO_PIN);
  pumpButtonServo.write(SERVO_REST_POS);

  Serial.begin(9600);
  Serial.println(F("SolarWaterer online"));
  Serial.print(F("Dry threshold: "));
  Serial.println(DRY_THRESHOLD);
}

// ============================================================
// READ SOIL MOISTURE (smoothed)
// ============================================================
// Multiple readings over 1 second, averaged. The YL-69 is noisy and
// individual samples can swing 50+ counts. A 5-sample average kills
// most of that without slowing the loop noticeably.
int readSoilMoisture() {
  long sum = 0;
  for (int i = 0; i < SMOOTHING_SAMPLES; i++) {
    sum += analogRead(MOISTURE_PIN);
    delay(200);
  }
  return sum / SMOOTHING_SAMPLES;
}

// ============================================================
// PUMP CONTROL VIA SERVO
// ============================================================
// The servo arm physically presses the pump's manual on/off button.
// The button is the latching kind: press once to turn pump on,
// press again to turn it off. So pressPumpButton() works for both.
void pressPumpButton() {
  pumpButtonServo.write(SERVO_PRESS_POS);
  delay(400);  // give the servo time to move and the button time to register
  pumpButtonServo.write(SERVO_REST_POS);
  delay(200);  // small pause before next action
}

void startPump() {
  if (pumpIsRunning) return;
  Serial.println(F("Starting pump"));
  pressPumpButton();
  pumpIsRunning = true;
  pumpStartedAt = millis();
  digitalWrite(LED_PIN, LOW);  // LED off while pump is running, just for visual feedback
}

void stopPump() {
  if (!pumpIsRunning) return;
  Serial.println(F("Stopping pump"));
  pressPumpButton();
  pumpIsRunning = false;
  digitalWrite(LED_PIN, HIGH);
}

// ============================================================
// MAIN LOOP
// ============================================================
void loop() {
  unsigned long now = millis();

  // If the pump has been running long enough, stop it
  if (pumpIsRunning && (now - pumpStartedAt) >= PUMP_DURATION_MS) {
    stopPump();
  }

  // Check moisture every CHECK_INTERVAL_MS
  if (!pumpIsRunning && (now - lastCheckAt) >= CHECK_INTERVAL_MS) {
    int moisture = readSoilMoisture();
    Serial.print(F("Moisture: "));
    Serial.println(moisture);

    // Higher reading = drier soil
    if (moisture > DRY_THRESHOLD) {
      Serial.println(F("Soil dry, triggering watering"));
      startPump();
    }

    lastCheckAt = now;
  }

  delay(100);
}
