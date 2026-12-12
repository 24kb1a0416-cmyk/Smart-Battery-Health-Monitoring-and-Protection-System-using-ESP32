#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <OneWire.h>
#include <DallasTemperature.h>

// ------------ PINS ------------
#define VOLTAGE_PIN 34
#define ACS_PIN 35
#define DS18B20_PIN 27
#define BUZZER_PIN 25

#define LCD_SDA 21
#define LCD_SCL 22

// ------------ LCD ------------
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ------------ TEMPERATURE ------------
OneWire oneWire(DS18B20_PIN);
DallasTemperature tempSensor(&oneWire);

// ------------ VOLTAGE CALIBRATION ------------
float VOLTAGE_RATIO = 4.55;
const int VOLTAGE_SAMPLES = 40;

// ------------ CURRENT SENSOR ------------
const float ACS_ZERO_MV = 2500.0;
const float ACS_MV_PER_AMP = 66.0;
const int CURRENT_SAMPLES = 30;

// ------------ BATTERY SETTINGS ------------
const float EMPTY_VOLTAGE = 9.00;
const float FULL_VOLTAGE = 12.60;

// ------------ TEMPERATURE LIMITS ------------
const float TEMP_HIGH_LIMIT = 36.0;
const float TEMP_RESUME_LIMIT = 33.0;

// ------------ BATTERY LOW LIMITS ------------
const float LOW_BATTERY_LIMIT = 60.0;
const float LOW_BATTERY_RESUME = 63.0;

// ------------ CHARGING DETECTION ------------
const float CHARGE_RISE_V = 0.08;
const float CHARGE_FALL_V = 0.08;

const unsigned long CHARGE_CONFIRM_MS = 3000;

// ------------ BUZZER ------------
const unsigned long BUZZER_DURATION = 3000;

bool buzzerActive = false;
unsigned long buzzerStart = 0;

// ------------ SENSOR VALUES ------------
float batteryVoltage = 0;
float batteryCurrent = 0;
float batteryPercent = 0;
float temperatureC = DEVICE_DISCONNECTED_C;

// ------------ CHARGING STATE ------------
float chargeReferenceVoltage = 0;
float chargePeakVoltage = 0;

bool charging = false;
bool chargeCandidate = false;
unsigned long chargeCandidateStart = 0;

// ------------ WARNING STATES ------------
bool temperatureHigh = false;
bool batteryLow = false;

bool temperatureWarningMessage = false;
bool lowBatteryMessage = false;

unsigned long warningMessageStart = 0;
const unsigned long WARNING_MESSAGE_TIME = 3000;

// ------------ CHARGING MESSAGE ------------
bool chargingMessageShown = false;
unsigned long chargingMessageStart = 0;

const unsigned long CHARGING_MESSAGE_TIME = 2500;

// ------------ TIMING ------------
unsigned long lastSensorRead = 0;
unsigned long lastTempRequest = 0;

bool tempConversionPending = false;

// ------------ VOLTAGE READING ------------
float readBatteryVoltage() {

  uint32_t totalMilliVolts = 0;

  for (int i = 0; i < VOLTAGE_SAMPLES; i++) {
    totalMilliVolts += analogReadMilliVolts(VOLTAGE_PIN);
    delay(2);
  }

  float pinVoltage =
    (totalMilliVolts / (float)VOLTAGE_SAMPLES) / 1000.0;

  return pinVoltage * VOLTAGE_RATIO;
}

// ------------ CURRENT READING ------------
float readBatteryCurrent() {

  uint32_t totalMilliVolts = 0;

  for (int i = 0; i < CURRENT_SAMPLES; i++) {
    totalMilliVolts += analogReadMilliVolts(ACS_PIN);
    delay(2);
  }

  float sensorMilliVolts =
    totalMilliVolts / (float)CURRENT_SAMPLES;

  float amps =
    (sensorMilliVolts - ACS_ZERO_MV) / ACS_MV_PER_AMP;

  if (amps > -0.08 && amps < 0.08) {
    amps = 0;
  }

  return amps;
}

// ------------ BATTERY PERCENTAGE ------------
float calculateBatteryPercent(float voltage) {

  float percent =
    (voltage - EMPTY_VOLTAGE) * 100.0 /
    (FULL_VOLTAGE - EMPTY_VOLTAGE);

  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;

  return percent;
}

// ------------ TEMPERATURE SENSOR ------------
void updateTemperature() {

  unsigned long now = millis();

  if (!tempConversionPending &&
      now - lastTempRequest >= 1000) {

    tempSensor.requestTemperatures();

    lastTempRequest = now;
    tempConversionPending = true;
  }

  if (tempConversionPending &&
      now - lastTempRequest >= 750) {

    float t = tempSensor.getTempCByIndex(0);

    if (t != DEVICE_DISCONNECTED_C &&
        t >= -55 && t <= 125) {

      temperatureC = t;
    }
    else {
      temperatureC = DEVICE_DISCONNECTED_C;
    }

    tempConversionPending = false;
  }
}

// ------------ BUZZER CONTROL ------------
void startBuzzer() {

  digitalWrite(BUZZER_PIN, HIGH);

  buzzerActive = true;
  buzzerStart = millis();
}

void updateBuzzer() {

  if (buzzerActive &&
      millis() - buzzerStart >= BUZZER_DURATION) {

    digitalWrite(BUZZER_PIN, LOW);
    buzzerActive = false;
  }
}

// ------------ CHARGING DETECTION ------------
void updateChargingStatus(float voltage) {

  unsigned long now = millis();

  if (chargeReferenceVoltage <= 0) {
    chargeReferenceVoltage = voltage;
    chargePeakVoltage = voltage;
    return;
  }

  if (!charging) {

    if (voltage >=
        chargeReferenceVoltage + CHARGE_RISE_V) {

      if (!chargeCandidate) {

        chargeCandidate = true;
        chargeCandidateStart = now;
      }

      else if (now - chargeCandidateStart >=
               CHARGE_CONFIRM_MS) {

        charging = true;
        chargePeakVoltage = voltage;

        chargingMessageShown = true;
        chargingMessageStart = now;

        chargeCandidate = false;
      }
    }

    else {

      chargeCandidate = false;

      chargeReferenceVoltage =
        chargeReferenceVoltage * 0.98 +
        voltage * 0.02;
    }
  }

  else {

    if (voltage > chargePeakVoltage) {
      chargePeakVoltage = voltage;
    }

    if (voltage <=
        chargePeakVoltage - CHARGE_FALL_V) {

      charging = false;

      chargeReferenceVoltage = voltage;
      chargePeakVoltage = voltage;
    }
  }
}

// ------------ TEMPERATURE WARNING ------------
void checkTemperatureWarning() {

  if (temperatureC == DEVICE_DISCONNECTED_C) {
    return;
  }

  if (!temperatureHigh &&
      temperatureC > TEMP_HIGH_LIMIT) {

    temperatureHigh = true;

    temperatureWarningMessage = true;
    warningMessageStart = millis();

    startBuzzer();
  }

  if (temperatureHigh &&
      temperatureC < TEMP_RESUME_LIMIT) {

    temperatureHigh = false;
    temperatureWarningMessage = false;
  }
}

// ------------ LOW BATTERY WARNING ------------
void checkBatteryWarning() {

  if (!batteryLow &&
      batteryPercent < LOW_BATTERY_LIMIT) {

    batteryLow = true;

    lowBatteryMessage = true;
    warningMessageStart = millis();

    startBuzzer();
  }

  if (batteryLow &&
      batteryPercent >= LOW_BATTERY_RESUME) {

    batteryLow = false;
    lowBatteryMessage = false;
  }
}

// ------------ TEMPERATURE WARNING DISPLAY ------------
void showTemperatureWarning() {

  lcd.setCursor(0, 0);
  lcd.print("TEMPERATURE HIGH");

  lcd.setCursor(0, 1);
  lcd.print("CHARGING STOPPED");
}

// ------------ LOW BATTERY DISPLAY ------------
void showLowBatteryWarning() {

  lcd.setCursor(0, 0);
  lcd.print("BATTERY LOW");

  lcd.setCursor(0, 1);
  lcd.print("CHARGE BATTERY");
}

// ------------ CHARGING DISPLAY ------------
void showChargingMessage() {

  lcd.setCursor(0, 0);
  lcd.print("BATTERY IS IN");

  lcd.setCursor(0, 1);
  lcd.print("CHARGING");
}

// ------------ NORMAL DISPLAY ------------
void showNormalDisplay() {

  char line1[17];
  char line2[17];

  snprintf(line1, sizeof(line1),
           "V:%5.2f I:%4.1fA",
           batteryVoltage, batteryCurrent);

  if (temperatureC == DEVICE_DISCONNECTED_C) {

    if (charging) {
      snprintf(line2, sizeof(line2),
               "P:%3.0f%% T:--- CHD",
               batteryPercent);
    }
    else {
      snprintf(line2, sizeof(line2),
               "P:%3.0f%% T:---",
               batteryPercent);
    }
  }

  else if (charging) {

    snprintf(line2, sizeof(line2),
             "P:%3.0f%% T:%2.0fC CHD",
             batteryPercent, temperatureC);
  }

  else {

    snprintf(line2, sizeof(line2),
             "P:%3.0f%% T:%2.0fC",
             batteryPercent, temperatureC);
  }

  lcd.setCursor(0, 0);
  lcd.print("                ");

  lcd.setCursor(0, 0);
  lcd.print(line1);

  lcd.setCursor(0, 1);
  lcd.print("                ");

  lcd.setCursor(0, 1);
  lcd.print(line2);
}

// ------------ SETUP ------------
void setup() {

  Serial.begin(115200);

  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  analogReadResolution(12);

  analogSetPinAttenuation(VOLTAGE_PIN, ADC_11db);
  analogSetPinAttenuation(ACS_PIN, ADC_11db);

  Wire.begin(LCD_SDA, LCD_SCL);

  lcd.init();
  lcd.backlight();

  tempSensor.begin();
  tempSensor.setResolution(12);
  tempSensor.setWaitForConversion(false);

  lcd.clear();

  lcd.setCursor(0, 0);
  lcd.print("SMART BATTERY");

  lcd.setCursor(0, 1);
  lcd.print("SYSTEM READY");

  delay(2000);

  batteryVoltage = readBatteryVoltage();

  chargeReferenceVoltage = batteryVoltage;
  chargePeakVoltage = batteryVoltage;

  lastSensorRead = millis();
  lastTempRequest = millis();
}

// ------------ MAIN LOOP ------------
void loop() {

  updateTemperature();
  updateBuzzer();

  unsigned long now = millis();

  if (now - lastSensorRead >= 500) {

    lastSensorRead = now;

    batteryVoltage = readBatteryVoltage();

    batteryCurrent = readBatteryCurrent();

    batteryPercent =
      calculateBatteryPercent(batteryVoltage);

    updateChargingStatus(batteryVoltage);

    checkTemperatureWarning();
    checkBatteryWarning();

    Serial.print("V: ");
    Serial.print(batteryVoltage, 2);

    Serial.print(" | I: ");
    Serial.print(batteryCurrent, 2);

    Serial.print(" | P: ");
    Serial.print(batteryPercent, 0);

    Serial.print("% | T: ");
    Serial.print(temperatureC);

    Serial.print(" | CHG: ");
    Serial.print(charging ? "YES" : "NO");

    Serial.print(" | TEMP HIGH: ");
    Serial.println(temperatureHigh ? "YES" : "NO");
  }

  // Highest priority: temperature warning
  if (temperatureHigh) {

    showTemperatureWarning();
  }

  // Next priority: low battery warning
  else if (batteryLow &&
           lowBatteryMessage &&
           millis() - warningMessageStart <
           WARNING_MESSAGE_TIME) {

    showLowBatteryWarning();
  }

  // Charging message
  else if (chargingMessageShown) {

    showChargingMessage();

    if (millis() - chargingMessageStart >=
        CHARGING_MESSAGE_TIME) {

      chargingMessageShown = false;
      lcd.clear();
    }
  }

  // Normal readings
  else {

    lowBatteryMessage = false;
    showNormalDisplay();
  }

  updateBuzzer();

  delay(100);
}
