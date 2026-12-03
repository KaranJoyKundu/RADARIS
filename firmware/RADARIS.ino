/*
  RADAR STATION V4
  Arduino Uno + U8g2 SSD1306 128x64 + HC-SR04 + SG90/servo + MPU6050-compatible IMU
  Buttons: UP D2, DOWN D3, SELECT D4, BACK D5 (buttons connect pin to GND)
  Buzzer D6, Servo D7, HC-SR04 ECHO D8 / TRIG D9
  Active-low LEDs: GREEN A0, ORANGE A1, RED A2
  OLED + MPU share I2C: SDA A4, SCL A5

  Laptop dashboard protocol: newline-delimited JSON at 115200 baud.
  Install U8g2 and Servo libraries.
*/

#include <Wire.h>
#include <Servo.h>
#include <U8g2lib.h>

U8G2_SSD1306_128X64_NONAME_1_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
Servo radarServo;

// ---------- Pins ----------
const byte BTN_UP = 2, BTN_DOWN = 3, BTN_SELECT = 4, BTN_BACK = 5;
const byte BUZZER_PIN = 6, SERVO_PIN = 7, ECHO_PIN = 8, TRIG_PIN = 9;
const byte LED_GREEN = A0, LED_ORANGE = A1, LED_RED = A2;

// ---------- Settings ----------
int redThreshold = 10;
int orangeThreshold = 30;
bool fastMode = true;
int angleNow = 180;
int sweepDirection = -1;
int scanStepDelay = 22;

// ---------- Sensor state ----------
float distanceCM = 0;
bool mpuOK = false;
bool oledOK = false;
bool ultrasonicHasEcho = false;
bool shakeActive = false;
float ax = 0, ay = 0, az = 0;
float gx = 0, gy = 0, gz = 0;
float accelMagnitude = 0;
float previousAccelMagnitude = 0;
unsigned long lastMPURead = 0;
unsigned long lastShake = 0;
unsigned long shakeUntil = 0;
unsigned long lastUltrasonic = 0;
unsigned long lastDisplay = 0;
unsigned long lastSerial = 0;
unsigned long lastBuzzerUpdate = 0;
unsigned long lastButtonPoll = 0;
unsigned long lastServoStep = 0;
int currentTone = 0;
bool buzzerState = false;

// ---------- UI ----------
enum Screen { MENU, RADAR, SETTINGS, MOTION, DIAGNOSTICS, PONG };
Screen currentScreen = MENU;
const char* menuItems[] = {
  "RADAR SCAN", "ALERT SETTINGS", "MOTION MONITOR",
  "SELF DIAGNOSTICS", "PONG GAME", "DISPLAY MODE"
};
const byte MENU_COUNT = 6;
int menuSelection = 0;
int settingSelection = 0;

// ---------- Buttons ----------
const byte buttonPins[4] = {BTN_UP, BTN_DOWN, BTN_SELECT, BTN_BACK};
bool buttonStable[4] = {HIGH, HIGH, HIGH, HIGH};
bool buttonLastRead[4] = {HIGH, HIGH, HIGH, HIGH};
unsigned long buttonChangedAt[4] = {0,0,0,0};
bool buttonPressed[4] = {false,false,false,false};
const unsigned long debounceMs = 28;

// ---------- Pong ----------
int paddleY = 28;
int ballX = 64, ballY = 32, ballVX = 2, ballVY = 1;
int pongScore = 0;
unsigned long lastPong = 0;

// ---------- Helpers ----------
void ledOff(byte pin) { pinMode(pin, INPUT); digitalWrite(pin, LOW); }
void ledOn(byte pin) { pinMode(pin, OUTPUT); digitalWrite(pin, LOW); }
void allLedsOff() { ledOff(LED_GREEN); ledOff(LED_ORANGE); ledOff(LED_RED); }

void beep(int frequency, int duration) {
  if (frequency <= 0) { noTone(BUZZER_PIN); return; }
  tone(BUZZER_PIN, frequency, duration);
}

bool mpuWrite(byte reg, byte value) {
  Wire.beginTransmission(0x68);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool mpuReadBytes(byte reg, byte count, byte *buffer) {
  Wire.beginTransmission(0x68);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  byte received = Wire.requestFrom((uint8_t)0x68, count, (uint8_t)true);
  if (received != count) return false;
  for (byte i = 0; i < count; i++) buffer[i] = Wire.read();
  return true;
}

bool initMPU() {
  Wire.beginTransmission(0x68);
  if (Wire.endTransmission() != 0) return false;
  byte who = 0;
  if (!mpuReadBytes(0x75, 1, &who)) return false;
  if (who != 0x68 && who != 0x70) return false;
  mpuWrite(0x6B, 0x00); // wake
  mpuWrite(0x1C, 0x00); // +/-2g
  mpuWrite(0x1B, 0x00); // +/-250 deg/s
  delay(30);
  byte test[6];
  return mpuReadBytes(0x3B, 6, test);
}

bool readMPU() {
  byte b[14];
  if (!mpuReadBytes(0x3B, 14, b)) {
    mpuOK = false;
    return false;
  }
  int16_t rawAX = (int16_t)((b[0] << 8) | b[1]);
  int16_t rawAY = (int16_t)((b[2] << 8) | b[3]);
  int16_t rawAZ = (int16_t)((b[4] << 8) | b[5]);
  int16_t rawGX = (int16_t)((b[8] << 8) | b[9]);
  int16_t rawGY = (int16_t)((b[10] << 8) | b[11]);
  int16_t rawGZ = (int16_t)((b[12] << 8) | b[13]);
  ax = rawAX / 16384.0f; ay = rawAY / 16384.0f; az = rawAZ / 16384.0f;
  gx = rawGX / 131.0f; gy = rawGY / 131.0f; gz = rawGZ / 131.0f;
  accelMagnitude = sqrt(ax*ax + ay*ay + az*az);
  mpuOK = true;
  return true;
}

float readOneDistance() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(3);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  unsigned long duration = pulseIn(ECHO_PIN, HIGH, 12000UL);
  if (duration == 0) return 0;
  float cm = duration * 0.0343f / 2.0f;
  if (cm < 2.0f || cm > 200.0f) return 0;
  return cm;
}

float readDistanceFiltered() {
  float values[3];
  byte n = 0;
  for (byte i = 0; i < 3; i++) {
    float d = readOneDistance();
    if (d > 0) values[n++] = d;
    if (i < 2) delay(4);
  }
  if (n < 2) return 0;
  if (n == 2) return (values[0] + values[1]) * 0.5f;
  // median of 3
  if (values[0] > values[1]) { float t=values[0]; values[0]=values[1]; values[1]=t; }
  if (values[1] > values[2]) { float t=values[1]; values[1]=values[2]; values[2]=t; }
  if (values[0] > values[1]) { float t=values[0]; values[0]=values[1]; values[1]=t; }
  return values[1];
}

void updateDistance() {
  if (millis() - lastUltrasonic < 48) return;
  lastUltrasonic = millis();
  distanceCM = readDistanceFiltered();
  ultrasonicHasEcho = distanceCM > 0;
}

void updateMotion() {
  if (millis() - lastMPURead < 35) return;
  lastMPURead = millis();
  if (!readMPU()) return;
  float delta = fabs(accelMagnitude - previousAccelMagnitude);
  float rotation = sqrt(gx*gx + gy*gy + gz*gz);
  if (previousAccelMagnitude > 0.1f && (delta > 0.32f || rotation > 160.0f)) {
    if (millis() - lastShake > 650) {
      lastShake = millis();
      shakeUntil = millis() + 1500;
      Serial.println("{\"type\":\"motion\",\"event\":\"SHAKE\"}");
    }
  }
  previousAccelMagnitude = accelMagnitude;
  shakeActive = millis() < shakeUntil;
}

void updateWarnings() {
  if (!ultrasonicHasEcho) { allLedsOff(); return; }
  if (distanceCM <= redThreshold) {
    ledOn(LED_RED); ledOff(LED_ORANGE); ledOff(LED_GREEN);
  } else if (distanceCM <= orangeThreshold) {
    ledOff(LED_RED); ledOn(LED_ORANGE); ledOff(LED_GREEN);
  } else {
    ledOff(LED_RED); ledOff(LED_ORANGE); ledOn(LED_GREEN);
  }
}

void updateBuzzer() {
  unsigned long now = millis();
  int desired = 0;
  if (shakeActive) {
    unsigned long phase = now % 900;
    if (phase < 110 || (phase >= 210 && phase < 320) || (phase >= 420 && phase < 530)) desired = 2400;
  } else if (ultrasonicHasEcho && distanceCM <= redThreshold) {
    unsigned long phase = now % 520;
    if (phase < 120 || phase >= 220 && phase < 340) desired = 1900;
  } else if (ultrasonicHasEcho && distanceCM <= orangeThreshold) {
    if (now % 850 < 150) desired = 650;
  }
  if (desired != currentTone) {
    currentTone = desired;
    if (desired == 0) noTone(BUZZER_PIN);
    else tone(BUZZER_PIN, desired);
  }
}

void updateButtons() {
  if (millis() - lastButtonPoll < 4) return;
  lastButtonPoll = millis();
  for (byte i = 0; i < 4; i++) {
    bool reading = digitalRead(buttonPins[i]);
    buttonPressed[i] = false;
    if (reading != buttonLastRead[i]) {
      buttonLastRead[i] = reading;
      buttonChangedAt[i] = millis();
    }
    if (millis() - buttonChangedAt[i] > debounceMs && reading != buttonStable[i]) {
      buttonStable[i] = reading;
      if (buttonStable[i] == LOW) buttonPressed[i] = true;
    }
  }
}

void drawFrameStart() { oled.firstPage(); }
bool drawFrameNext() { return oled.nextPage(); }

void drawStartup() {
  for (byte p = 0; p <= 100; p += 5) {
    oled.firstPage();
    do {
      oled.setFont(u8g2_font_6x12_tf);
      oled.drawStr(10, 18, "RADAR STATION");
      oled.setFont(u8g2_font_5x8_tf);
      oled.drawStr(33, 31, "SYSTEM START");
      oled.drawFrame(12, 42, 104, 9);
      oled.drawBox(14, 44, (p * 100) / 100, 5);
      oled.setCursor(54, 61); oled.print(p); oled.print("%");
    } while (oled.nextPage());
    delay(22);
  }
}

void drawMenu() {
  oled.firstPage();
  do {
    oled.setFont(u8g2_font_6x12_tf);
    oled.drawStr(0, 11, "RADAR STATION V4");
    oled.drawHLine(0, 14, 128);
    oled.setFont(u8g2_font_5x8_tf);
    for (byte i = 0; i < MENU_COUNT; i++) {
      int y = 24 + i * 7;
      if (i == menuSelection) {
        oled.drawBox(0, y - 6, 128, 8);
        oled.setDrawColor(0);
      }
      oled.setCursor(4, y); oled.print(i + 1); oled.print(". "); oled.print(menuItems[i]);
      if (i == 5) {
        oled.setCursor(94, y); oled.print(fastMode ? "FAST" : "SMOOTH");
      }
      if (i == menuSelection) oled.setDrawColor(1);
    }
    oled.drawHLine(0, 63, 128);
  } while (oled.nextPage());
}

void drawRadarScreen() {
  oled.firstPage();
  do {
    oled.setFont(u8g2_font_5x8_tf);
    oled.drawStr(0, 7, "RADAR");
    oled.setCursor(91, 7); oled.print(fastMode ? "FAST" : "SMOOTH");
    const int cx = 64, cy = 57;
    oled.drawArc(cx, cy, 15, 15, 180, 360);
    oled.drawArc(cx, cy, 29, 29, 180, 360);
    oled.drawArc(cx, cy, 43, 43, 180, 360);
    oled.drawHLine(10, cy, 108);
    int radX = cx + (int)(48.0f * cos((180 - angleNow) * 0.0174533f));
    int radY = cy - (int)(48.0f * sin((180 - angleNow) * 0.0174533f));
    oled.drawLine(cx, cy, radX, radY);
    if (ultrasonicHasEcho) {
      float scaled = distanceCM;
      if (scaled > 200) scaled = 200;
      int r = (int)(scaled / 200.0f * 43.0f);
      int x = cx + (int)(r * cos((180 - angleNow) * 0.0174533f));
      int y = cy - (int)(r * sin((180 - angleNow) * 0.0174533f));
      oled.drawDisc(x, y, 2);
    }
    oled.setCursor(0, 19); oled.print("A:"); oled.print(angleNow);
    oled.setCursor(75, 19);
    if (ultrasonicHasEcho) { oled.print(distanceCM, 1); oled.print("cm"); }
    else oled.print("NO ECHO");
    oled.setCursor(0, 30); oled.print("R<="); oled.print(redThreshold);
    oled.print(" O<="); oled.print(orangeThreshold);
    oled.setCursor(0, 40); oled.print("MPU:"); oled.print(mpuOK ? "OK" : "ERR");
    oled.setCursor(72, 40); oled.print(shakeActive ? "SHAKE!" : "READY");
    oled.setCursor(0, 62); oled.print("BACK: MENU");
  } while (oled.nextPage());
}

void drawSettings() {
  oled.firstPage();
  do {
    oled.setFont(u8g2_font_6x12_tf);
    oled.drawStr(0, 11, "ALERT SETTINGS");
    oled.setFont(u8g2_font_5x8_tf);
    oled.drawStr(0, 25, "UP/DOWN: CHANGE VALUE");
    oled.drawStr(0, 35, "SELECT: NEXT / BACK: EXIT");
    if (settingSelection == 0) oled.drawBox(0, 39, 128, 10);
    if (settingSelection == 0) oled.setDrawColor(0);
    oled.setCursor(5, 47); oled.print("RED <= "); oled.print(redThreshold); oled.print(" cm");
    if (settingSelection == 0) oled.setDrawColor(1);
    if (settingSelection == 1) oled.drawBox(0, 50, 128, 10);
    if (settingSelection == 1) oled.setDrawColor(0);
    oled.setCursor(5, 58); oled.print("ORANGE <= "); oled.print(orangeThreshold); oled.print(" cm");
    if (settingSelection == 1) oled.setDrawColor(1);
  } while (oled.nextPage());
}

void drawMotion() {
  oled.firstPage();
  do {
    oled.setFont(u8g2_font_6x12_tf);
    oled.drawStr(0, 11, "MOTION MONITOR");
    oled.setFont(u8g2_font_5x8_tf);
    oled.setCursor(0, 25); oled.print("MPU: "); oled.print(mpuOK ? "CONNECTED" : "NOT RESPONDING");
    oled.setCursor(0, 36); oled.print("ACC: "); oled.print(accelMagnitude, 2); oled.print(" g");
    oled.setCursor(0, 47); oled.print("GYRO: "); oled.print(gx,0); oled.print(",");
    oled.print(gy,0); oled.print(","); oled.print(gz,0);
    oled.setFont(u8g2_font_6x12_tf);
    oled.setCursor(0, 62); oled.print(shakeActive ? "!! SHAKE DETECTED !!" : "STABLE");
  } while (oled.nextPage());
}

void drawDiagnostics() {
  oled.firstPage();
  do {
    oled.setFont(u8g2_font_6x12_tf);
    oled.drawStr(0, 11, "SELF DIAGNOSTICS");
    oled.setFont(u8g2_font_5x8_tf);
    oled.setCursor(0, 23); oled.print("OLED: "); oled.print(oledOK ? "OK" : "FAIL");
    oled.setCursor(67, 23); oled.print("MPU: "); oled.print(mpuOK ? "OK" : "FAIL");
    oled.setCursor(0, 34); oled.print("ULTRASONIC: ");
    oled.print(ultrasonicHasEcho ? "ECHO OK" : "NO ECHO");
    oled.setCursor(0, 45); oled.print("SERVO: SIGNAL TESTED");
    oled.setCursor(0, 56); oled.print("BUZZER: OUTPUT TESTED");
    oled.setCursor(0, 63); oled.print("SELECT: TEST  BACK: MENU");
  } while (oled.nextPage());
}

void drawPong() {
  oled.firstPage();
  do {
    oled.drawFrame(0, 0, 128, 64);
    oled.drawBox(4, paddleY, 3, 12);
    oled.drawBox(ballX, ballY, 3, 3);
    oled.setFont(u8g2_font_5x8_tf);
    oled.setCursor(88, 9); oled.print("SCORE "); oled.print(pongScore);
    oled.drawStr(4, 62, "UP/DN MOVE  BACK EXIT");
  } while (oled.nextPage());
}

void sendScanSerial() {
  if (millis() - lastSerial < 70) return;
  lastSerial = millis();
  Serial.print("{\"type\":\"scan\",\"angle\":"); Serial.print(angleNow);
  Serial.print(",\"distance\":");
  if (ultrasonicHasEcho) Serial.print(distanceCM, 1); else Serial.print("null");
  Serial.print(",\"zone\":\"");
  if (!ultrasonicHasEcho) Serial.print("NO_ECHO");
  else if (distanceCM <= redThreshold) Serial.print("RED");
  else if (distanceCM <= orangeThreshold) Serial.print("ORANGE");
  else Serial.print("GREEN");
  Serial.print("\",\"shake\":"); Serial.print(shakeActive ? "true" : "false");
  Serial.print(",\"mpu\":"); Serial.print(mpuOK ? "true" : "false");
  Serial.println("}");
}

void runRadar() {
  unsigned long now = millis();
  if (now - lastServoStep >= (unsigned long)scanStepDelay) {
    lastServoStep = now;
    angleNow += sweepDirection * 2;
    if (angleNow <= 0) { angleNow = 0; sweepDirection = 1; }
    if (angleNow >= 180) { angleNow = 180; sweepDirection = -1; }
    radarServo.write(angleNow);
    updateDistance();
    updateWarnings();
    sendScanSerial();
  }
  if (now - lastDisplay >= (fastMode ? 100UL : 280UL)) {
    lastDisplay = now;
    drawRadarScreen();
  }
}

void runDiagnosticsTest() {
  // A software test only: the Uno cannot sense physical servo travel or buzzer sound.
  beep(1700, 100);
  radarServo.write(35); delay(220);
  radarServo.write(145); delay(220);
  radarServo.write(angleNow);
  beep(2200, 100);
  drawDiagnostics();
}

void updatePong() {
  if (buttonPressed[0] && paddleY > 17) paddleY -= 4;
  if (buttonPressed[1] && paddleY < 48) paddleY += 4;
  if (millis() - lastPong < 35) return;
  lastPong = millis();
  ballX += ballVX; ballY += ballVY;
  if (ballY <= 2 || ballY >= 59) ballVY = -ballVY;
  if (ballX >= 124) ballVX = -ballVX;
  if (ballX <= 8) {
    if (ballY >= paddleY - 2 && ballY <= paddleY + 14) {
      ballVX = abs(ballVX); pongScore++; beep(1000, 25);
    } else {
      ballX = 64; ballY = 32; ballVX = -2; pongScore = 0;
    }
  }
  drawPong();
}

void handleButtons() {
  if (currentScreen == MENU) {
    if (buttonPressed[0]) { menuSelection--; if (menuSelection < 0) menuSelection = MENU_COUNT - 1; drawMenu(); }
    if (buttonPressed[1]) { menuSelection++; if (menuSelection >= MENU_COUNT) menuSelection = 0; drawMenu(); }
    if (buttonPressed[2]) {
      switch (menuSelection) {
        case 0: currentScreen = RADAR; break;
        case 1: currentScreen = SETTINGS; settingSelection = 0; break;
        case 2: currentScreen = MOTION; break;
        case 3: currentScreen = DIAGNOSTICS; break;
        case 4: currentScreen = PONG; ballX=64; ballY=32; pongScore=0; break;
        case 5: fastMode = !fastMode; break;
      }
      if (currentScreen == MENU) drawMenu();
      else if (currentScreen == RADAR) drawRadarScreen();
      else if (currentScreen == SETTINGS) drawSettings();
      else if (currentScreen == MOTION) drawMotion();
      else if (currentScreen == DIAGNOSTICS) drawDiagnostics();
      else if (currentScreen == PONG) drawPong();
    }
  } else if (currentScreen == SETTINGS) {
    if (buttonPressed[0]) {
      if (settingSelection == 0 && redThreshold > 2) redThreshold--;
      if (settingSelection == 1 && orangeThreshold > redThreshold + 1) orangeThreshold--;
      drawSettings();
    }
    if (buttonPressed[1]) {
      if (settingSelection == 0 && redThreshold < orangeThreshold - 1) redThreshold++;
      if (settingSelection == 1 && orangeThreshold < 100) orangeThreshold++;
      drawSettings();
    }
    if (buttonPressed[2]) { settingSelection = 1 - settingSelection; drawSettings(); }
    if (buttonPressed[3]) { currentScreen = MENU; drawMenu(); }
  } else if (currentScreen == DIAGNOSTICS) {
    if (buttonPressed[2]) runDiagnosticsTest();
    if (buttonPressed[3]) { currentScreen = MENU; drawMenu(); }
  } else if (currentScreen == RADAR || currentScreen == MOTION || currentScreen == PONG) {
    if (buttonPressed[3]) { currentScreen = MENU; allLedsOff(); noTone(BUZZER_PIN); currentTone=0; drawMenu(); }
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin();
  pinMode(TRIG_PIN, OUTPUT); pinMode(ECHO_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  for (byte i=0; i<4; i++) pinMode(buttonPins[i], INPUT_PULLUP);
  allLedsOff();
  radarServo.attach(SERVO_PIN);
  radarServo.write(180);
  oledOK = oled.begin();
  if (oledOK) drawStartup();
  mpuOK = initMPU();
  if (!oledOK) {
    // Keep the rest of the station running even if the display is absent.
    Serial.println("{\"type\":\"diagnostic\",\"device\":\"OLED\",\"status\":\"FAIL\"}");
  }
  Serial.println("{\"type\":\"ready\",\"name\":\"RADAR_STATION_V4\"}");
  drawMenu();
}

void loop() {
  updateButtons();
  updateMotion();
  updateBuzzer();
  handleButtons();

  if (currentScreen == RADAR) {
    runRadar();
  } else if (currentScreen == MOTION) {
    if (millis() - lastDisplay >= (fastMode ? 120UL : 300UL)) {
      lastDisplay = millis(); drawMotion();
    }
  } else if (currentScreen == DIAGNOSTICS) {
    if (millis() - lastDisplay >= 600UL) {
      lastDisplay = millis();
      // Refresh sensor checks while diagnostics screen is open.
      if (millis() - lastUltrasonic > 250) updateDistance();
      drawDiagnostics();
    }
  } else if (currentScreen == PONG) {
    updatePong();
  }
}
