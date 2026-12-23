#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_SSD1306.h>
#include <math.h>
#include <string.h>

// ============================================================================
// CP-MD-11: SMART KNEE SLEEVE FOR ACL POST-SURGICAL REHABILITATION TRACKING
// V4 Firmware: Dual-IMU + 1D Kalman + Valgus + Hold + RGB + Two-Way UART RX
// DSCE Dept. of Medical Electronics Engineering | Guide: Dr. Nanditha Krishna
// Team: Saanvi K (048), V. Vijaya Rajeshwari (059), Rashmi (044), Navyasuma (038)
//
// LIVE SERIAL COMMANDS (Type in Wokwi Serial Monitor or send via Web Serial):
//   RX:<target>,<maxSafe>,<reset>,<holdSec>   e.g. RX:60,75,15,2  or  RX:120,135,15,3
//   CAL                                       Remote 0-deg baseline calibration
//   RST                                       Reset repetition counter to 0
// ============================================================================

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define BUZZER_PIN 25
#define CAL_BTN_PIN 4
#define LED_R_PIN 14
#define LED_G_PIN 27
#define LED_B_PIN 26

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
Adafruit_MPU6050 mpuThigh;   // I2C 0x68 (AD0 = GND)  - Distal Femur
Adafruit_MPU6050 mpuShank;   // I2C 0x69 (AD0 = 3.3V) - Proximal Tibia

struct Kalman1D {
  float angle = 0.0f;
  float bias = 0.0f;
  float P[2][2] = { {0.0f, 0.0f}, {0.0f, 0.0f} };
  float Q_angle = 0.002f;
  float Q_bias = 0.003f;
  float R_measure = 0.03f;

  float update(float newAngle, float newRate, float dt) {
    float rate = newRate - bias;
    angle += dt * rate;

    P[0][0] += dt * (dt * P[1][1] - P[0][1] - P[1][0] + Q_angle);
    P[0][1] -= dt * P[1][1];
    P[1][0] -= dt * P[1][1];
    P[1][1] += Q_bias * dt;

    float S = P[0][0] + R_measure;
    float K0 = P[0][0] / S;
    float K1 = P[1][0] / S;

    float y = newAngle - angle;
    angle += K0 * y;
    bias += K1 * y;

    float P00_temp = P[0][0];
    float P01_temp = P[0][1];
    P[0][0] -= K0 * P00_temp;
    P[0][1] -= K0 * P01_temp;
    P[1][0] -= K1 * P00_temp;
    P[1][1] -= K1 * P01_temp;
    return angle;
  }
};

Kalman1D kfThigh, kfShank;

// Use 0.15f for snappy Wokwi manual slider response (0.96f on physical dynamic IMU)
const float COMP_ALPHA = 0.15f;
float pitchThigh = 0.0f, pitchShank = 0.0f;
float rollThigh = 0.0f, rollShank = 0.0f;
float zeroOffset = 0.0f;
float lastRawRelativeKnee = 0.0f;
float prevKneeAngle = 0.0f;
float smoothedVel = 0.0f;

// Mutable Clinical Rehabilitation Thresholds (Updated Live via UART RX: commands)
float targetFlexionDeg   = 90.0f;
float maxSafeFlexionDeg  = 105.0f;
float extensionResetDeg  = 15.0f;
unsigned long holdDurationMs = 3000;

const float VALGUS_LIMIT_DEG   = 10.0f;
const float VELOCITY_LIMIT_DPS = 65.0f;

enum RehabState { WAITING_FOR_FLEXION, HOLDING_TARGET, TARGET_HELD };
RehabState currentState = WAITING_FOR_FLEXION;
unsigned long holdStartMs = 0;
int repCount = 0;

unsigned long lastSampleMs = 0;
unsigned long lastOledMs = 0;
unsigned long lastSerialMs = 0;
unsigned long calBlinkUntil = 0;
unsigned long rxBlinkUntil = 0;
unsigned long lastCalBtnMs = 0;

String serialCmdBuf = "";

void setRgbLed(bool r, bool g, bool b) {
  digitalWrite(LED_R_PIN, r ? HIGH : LOW);
  digitalWrite(LED_G_PIN, g ? HIGH : LOW);
  digitalWrite(LED_B_PIN, b ? HIGH : LOW);
}

void processSerialCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd.startsWith("RX:") || cmd.startsWith("rx:")) {
    String payload = cmd.substring(3);
    int c1 = payload.indexOf(',');
    int c2 = payload.indexOf(',', c1 + 1);
    int c3 = payload.indexOf(',', c2 + 1);

    if (c1 > 0 && c2 > c1 && c3 > c2) {
      float tDeg = payload.substring(0, c1).toFloat();
      float mDeg = payload.substring(c1 + 1, c2).toFloat();
      float rDeg = payload.substring(c2 + 1, c3).toFloat();
      float hSec = payload.substring(c3 + 1).toFloat();

      if (tDeg >= 30.0f && tDeg <= 135.0f) targetFlexionDeg = tDeg;
      if (mDeg >= targetFlexionDeg + 5.0f && mDeg <= 145.0f) maxSafeFlexionDeg = mDeg;
      if (rDeg >= 5.0f && rDeg <= 30.0f) extensionResetDeg = rDeg;
      if (hSec >= 0.0f && hSec <= 10.0f) holdDurationMs = (unsigned long)(hSec * 1000.0f);

      currentState = WAITING_FOR_FLEXION;
      rxBlinkUntil = millis() + 800;
      tone(BUZZER_PIN, 1400, 140);

      Serial.print("{\"ack\":\"RX_UPDATED\",\"tgt\":"); Serial.print(targetFlexionDeg, 0);
      Serial.print(",\"max\":"); Serial.print(maxSafeFlexionDeg, 0);
      Serial.print(",\"rst\":"); Serial.print(extensionResetDeg, 0);
      Serial.print(",\"hold\":"); Serial.print(holdDurationMs / 1000.0f, 1);
      Serial.println("}");
    }
  } else if (cmd.equalsIgnoreCase("CAL")) {
    zeroOffset = lastRawRelativeKnee;
    calBlinkUntil = millis() + 700;
    tone(BUZZER_PIN, 1500, 150);
    Serial.print("{\"ack\":\"CAL_DONE\",\"offset\":"); Serial.print(zeroOffset, 1);
    Serial.println("}");
  } else if (cmd.equalsIgnoreCase("RST")) {
    repCount = 0;
    currentState = WAITING_FOR_FLEXION;
    tone(BUZZER_PIN, 1200, 100);
    Serial.println("{\"ack\":\"REPS_RESET\",\"reps\":0}");
  }
}

void pollSerialCommands() {
  while (Serial.available() > 0) {
    char ch = (char)Serial.read();
    if (ch == '\n' || ch == '\r') {
      if (serialCmdBuf.length() > 0) {
        processSerialCommand(serialCmdBuf);
        serialCmdBuf = "";
      }
    } else if (serialCmdBuf.length() < 64) {
      serialCmdBuf += ch;
    }
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);

  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(CAL_BTN_PIN, INPUT_PULLUP);
  pinMode(LED_R_PIN, OUTPUT);
  pinMode(LED_G_PIN, OUTPUT);
  pinMode(LED_B_PIN, OUTPUT);
  setRgbLed(false, false, true);

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("{\"error\":\"SSD1306_INIT_FAILED\"}");
  } else {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(0, 8);
    display.println("ORTHOSENSE ACL V4");
    display.println("CP-MD-11 DSCE");
    display.println("UART RX Ready...");
    display.display();
  }

  if (!mpuThigh.begin(0x68)) {
    Serial.println("{\"error\":\"MPU_THIGH_0x68_FAILED\"}");
  }
  if (!mpuShank.begin(0x69)) {
    Serial.println("{\"error\":\"MPU_SHANK_0x69_FAILED\"}");
  }

  mpuThigh.setAccelerometerRange(MPU6050_RANGE_4_G);
  mpuThigh.setGyroRange(MPU6050_RANGE_500_DEG);
  mpuShank.setAccelerometerRange(MPU6050_RANGE_4_G);
  mpuShank.setGyroRange(MPU6050_RANGE_500_DEG);

  lastSampleMs = millis();
  delay(200);
}

void loop() {
  pollSerialCommands();

  unsigned long now = millis();
  if (now - lastSampleMs < 20) return; // 50 Hz core sensor fusion loop
  float dt = (now - lastSampleMs) / 1000.0f;
  lastSampleMs = now;

  sensors_event_t aT, gT, tempT;
  sensors_event_t aS, gS, tempS;
  mpuThigh.getEvent(&aT, &gT, &tempT);
  mpuShank.getEvent(&aS, &gS, &tempS);

  // Sagittal Pitch (Flexion-Extension) & Coronal Roll (Dynamic Knee Valgus)
  float accPitchT = atan2(aT.acceleration.y, sqrt(aT.acceleration.x * aT.acceleration.x + aT.acceleration.z * aT.acceleration.z)) * 180.0f / PI;
  float accPitchS = atan2(aS.acceleration.y, sqrt(aS.acceleration.x * aS.acceleration.x + aS.acceleration.z * aS.acceleration.z)) * 180.0f / PI;

  float accRollT = atan2(aT.acceleration.x, sqrt(aT.acceleration.y * aT.acceleration.y + aT.acceleration.z * aT.acceleration.z)) * 180.0f / PI;
  float accRollS = atan2(aS.acceleration.x, sqrt(aS.acceleration.y * aS.acceleration.y + aS.acceleration.z * aS.acceleration.z)) * 180.0f / PI;

  float gyroRateT = gT.gyro.x * 180.0f / PI;
  float gyroRateS = gS.gyro.x * 180.0f / PI;

  // 1. Discrete Complementary Filter Fusion
  pitchThigh = COMP_ALPHA * (pitchThigh + gyroRateT * dt) + (1.0f - COMP_ALPHA) * accPitchT;
  pitchShank = COMP_ALPHA * (pitchShank + gyroRateS * dt) + (1.0f - COMP_ALPHA) * accPitchS;

  // 2. 1D Kalman Filter Fusion
  float kalmanThigh = kfThigh.update(accPitchT, gyroRateT, dt);
  float kalmanShank = kfShank.update(accPitchS, gyroRateS, dt);

  // Low-pass coronal roll for Dynamic Knee Valgus
  rollThigh = 0.35f * rollThigh + 0.65f * accRollT;
  rollShank = 0.35f * rollShank + 0.65f * accRollS;

  float rawRelativeKnee = fabs(pitchShank - pitchThigh);
  lastRawRelativeKnee = rawRelativeKnee;
  float kalmanKnee = max(0.0f, fabs(kalmanShank - kalmanThigh) - zeroOffset);

  // Objective 1: Debounced 0-deg Static Baseline Calibration (GPIO 4)
  if (digitalRead(CAL_BTN_PIN) == LOW && (now - lastCalBtnMs > 400)) {
    lastCalBtnMs = now;
    zeroOffset = rawRelativeKnee;
    calBlinkUntil = now + 700;
    tone(BUZZER_PIN, 1500, 150);
  }

  float kneeAngle = max(0.0f, rawRelativeKnee - zeroOffset);
  float valgusAngle = fabs(rollShank - rollThigh);

  // Angular Velocity (deg/s)
  float instVel = (kneeAngle - prevKneeAngle) / dt;
  smoothedVel = 0.72f * smoothedVel + 0.28f * instVel;
  prevKneeAngle = kneeAngle;

  // Safety Guards (Dynamic Max Flexion Cap, Valgus Alignment, Tempo)
  const char* alertStr = "NONE";
  if (kneeAngle > maxSafeFlexionDeg) {
    alertStr = "OVERFLEX";
    tone(BUZZER_PIN, 2800, 80);
  } else if (valgusAngle > VALGUS_LIMIT_DEG) {
    alertStr = "VALGUS";
    tone(BUZZER_PIN, 2400, 50);
  } else if (fabs(smoothedVel) > VELOCITY_LIMIT_DPS) {
    alertStr = "FAST";
  }

  // Objective 2 & 3: Hysteresis State Machine + Dynamic Isometric Hold
  float holdRemaining = 0.0f;
  const char* stateStr = "WAIT";

  if (currentState == WAITING_FOR_FLEXION) {
    stateStr = "WAIT";
    if (kneeAngle >= targetFlexionDeg) {
      if (holdDurationMs == 0) {
        currentState = TARGET_HELD;
        tone(BUZZER_PIN, 2000, 240);
      } else {
        currentState = HOLDING_TARGET;
        holdStartMs = now;
        tone(BUZZER_PIN, 1800, 100);
      }
    }
  } else if (currentState == HOLDING_TARGET) {
    stateStr = "HOLD";
    if (kneeAngle < targetFlexionDeg - 5.0f) {
      currentState = WAITING_FOR_FLEXION;
    } else {
      unsigned long elapsed = now - holdStartMs;
      if (elapsed >= holdDurationMs) {
        currentState = TARGET_HELD;
        tone(BUZZER_PIN, 2000, 260);
      } else {
        holdRemaining = (holdDurationMs - elapsed) / 1000.0f;
      }
    }
  } else if (currentState == TARGET_HELD) {
    stateStr = "EXTEND";
    if (kneeAngle <= extensionResetDeg) {
      repCount++;
      currentState = WAITING_FOR_FLEXION;
      tone(BUZZER_PIN, 1050, 160);
    }
  }

  // RGB Status LED Output
  if (now < calBlinkUntil) {
    setRgbLed(true, true, false);                   // Yellow: Calibrating
  } else if (now < rxBlinkUntil) {
    setRgbLed(false, true, true);                   // Cyan: New Clinician RX Received
  } else if (strcmp(alertStr, "OVERFLEX") == 0 || strcmp(alertStr, "VALGUS") == 0) {
    setRgbLed((now / 150) % 2 == 0, false, false);  // Flashing Red: Safety Alarm
  } else if (strcmp(alertStr, "FAST") == 0) {
    setRgbLed(true, false, true);                   // Magenta: Tempo Too Fast
  } else if (currentState == HOLDING_TARGET || currentState == TARGET_HELD) {
    setRgbLed(false, true, false);                  // Green: Target Reached / Hold
  } else if (kneeAngle > extensionResetDeg) {
    setRgbLed(false, false, true);                  // Blue: Active Flexion
  } else {
    setRgbLed(false, false, false);                 // Off: Extended Rest
  }

  // Stream Extended JSON Telemetry with Active Threshold Echo (25 Hz)
  if (now - lastSerialMs >= 40) {
    lastSerialMs = now;
    Serial.print("{\"thigh\":"); Serial.print(pitchThigh, 1);
    Serial.print(",\"shank\":"); Serial.print(pitchShank, 1);
    Serial.print(",\"knee\":"); Serial.print(kneeAngle, 1);
    Serial.print(",\"kalman\":"); Serial.print(kalmanKnee, 1);
    Serial.print(",\"valgus\":"); Serial.print(valgusAngle, 1);
    Serial.print(",\"vel\":"); Serial.print(smoothedVel, 1);
    Serial.print(",\"offset\":"); Serial.print(zeroOffset, 1);
    Serial.print(",\"reps\":"); Serial.print(repCount);
    Serial.print(",\"tgt\":"); Serial.print(targetFlexionDeg, 0);
    Serial.print(",\"max\":"); Serial.print(maxSafeFlexionDeg, 0);
    Serial.print(",\"rst\":"); Serial.print(extensionResetDeg, 0);
    Serial.print(",\"hold\":"); Serial.print(holdDurationMs / 1000.0f, 1);
    Serial.print(",\"state\":\""); Serial.print(stateStr);
    Serial.print("\",\"alert\":\""); Serial.print(alertStr);
    Serial.println("\"}");
  }

  // Update 0.96" SSD1306 OLED Display (10 Hz)
  if (now - lastOledMs >= 100) {
    lastOledMs = now;
    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.print("T:");
    display.print(targetFlexionDeg, 0);
    display.print("d   REPS: ");
    display.println(repCount);

    display.setTextSize(2);
    display.setCursor(0, 14);
    display.print(kneeAngle, 1);
    display.print(" deg");

    display.setTextSize(1);
    display.setCursor(0, 36);
    display.print("VALG:");
    display.print(valgusAngle, 1);
    display.print("  ST:");
    display.println(stateStr);

    display.setCursor(0, 48);
    if (now < rxBlinkUntil) {
      display.println("RX UPDATED LIVE!");
    } else if (strcmp(alertStr, "NONE") != 0) {
      display.print("ALERT: ");
      display.println(alertStr);
    } else if (currentState == HOLDING_TARGET) {
      display.print("HOLD STEADY: ");
      display.print(holdRemaining, 1);
      display.println("s");
    } else {
      display.print("OFF:");
      display.print(zeroOffset, 1);
      display.print(" VEL:");
      display.print(fabs(smoothedVel), 0);
      display.println("d/s");
    }

    int barW = constrain((int)((kneeAngle / max(1.0f, targetFlexionDeg)) * 124.0f), 0, 124);
    display.drawRect(0, 58, 128, 6, SSD1306_WHITE);
    display.fillRect(2, 60, barW, 2, SSD1306_WHITE);
    display.display();
  }
}
