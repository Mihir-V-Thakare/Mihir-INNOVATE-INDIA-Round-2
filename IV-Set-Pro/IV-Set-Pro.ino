#include "HX711.h"
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <WiFi.h>
#include "Firebase_ESP_Client.h"
#include <addons/TokenHelper.h>
#include <addons/RTDBHelper.h>
#include <time.h>

#define DT 4
#define SCK 5
#define FLOW_PIN 27
#define PRESSURE_PIN 34

HX711 scale;

// LCD setup
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ===== WiFi ====
#define WIFI_SSID "Pushparaj"
#define WIFI_PASSWORD "7822873492"

// ===== Firebase =====
#define API_KEY "AIzaSyAG2iD_-Y8y_uPiPAd1E-EzPa2AmJY4mrY"
#define DATABASE_URL "https://iv-monitoring-system-e8f10-default-rtdb.asia-southeast1.firebasedatabase.app/"

FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

// ===== Load Cell =====
float CAL = 418.0;
float tare_offset = 0;

// ===== Flow Sensor =====
volatile int pulseCount = 0;
float flowRate = 0;

// ===== Pressure Sensor =====
float pressure = 0;

void IRAM_ATTR pulseCounter() {
  pulseCount++;
}

void setup() {
  Serial.begin(9600);

  WiFi.setSleep(false);  // ⭐ ADDED

  // ===== WiFi =====
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting WiFi");

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(" Connected!");

  // ===== TIME SYNC =====
  configTime(0, 0, "pool.ntp.org");

  Serial.print("Syncing time");
  while (time(nullptr) < 100000) {
    Serial.print(".");
    delay(500);
  }
  Serial.println(" done");

  // ===== Firebase =====
  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;
  config.timeout.serverResponse = 10000;

  if (Firebase.signUp(&config, &auth, "", "")) {
    Serial.println("Firebase SignUp OK");
  } else {
    Serial.printf("SignUp Error: %s\n", config.signer.signupError.message.c_str());
  }

  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);
  fbdo.setBSSLBufferSize(4096, 1024);

  Firebase.setDoubleDigits(5);   // ⭐ ADDED

  // LCD init
  lcd.init();
  lcd.backlight();

  lcd.setCursor(0, 0);
  lcd.print("System Starting");

  // Load Cell Setup
  scale.begin(DT, SCK);
  delay(2000);
  scale.set_scale(CAL);
  scale.tare();

  Serial.println("Place empty bottle...");
  lcd.clear();
  lcd.print("Place Bottle");
  delay(2000);

  tare_offset = scale.get_units(10);

  // Flow Sensor Setup
  pinMode(FLOW_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(FLOW_PIN), pulseCounter, FALLING);

  // Pressure Sensor
  pinMode(PRESSURE_PIN, INPUT);

  lcd.clear();
}

// ===== Load Cell Function =====
float getWeight() {
  float sum = 0;
  for(int i = 0; i < 5; i++) {
    sum += scale.get_units(5);   // ⭐ reduced from 10
  }
  float weight = (sum / 5) - tare_offset;
  if (weight < 0) weight = 0;
  return weight;
}
//Get flow rate
float getFlowRate() {
  static unsigned long lastTime = 0;
  static int lastPulseCount = 0;
  float rate = 0;

  if (millis() - lastTime >= 1000) {   // 1 second window
    noInterrupts();
    int count = pulseCount;
    pulseCount = 0;
    interrupts();

    rate = count / 7.5;   // L/min conversion
    lastTime = millis();
  }

  return rate;
}

void loop() {

  float weight = getWeight();
  float flow = getFlowRate();

  // Pressure
  int raw = analogRead(PRESSURE_PIN);
  float voltage = raw * (3.3 / 4095.0);
  float V_actual = voltage * (32.0 / 22.0);

  pressure = ((V_actual - 0.2) / 4.5) * 10.0;
  if (pressure < 0) pressure = 0;

  // ===== SERIAL =====
  Serial.print("Weight: ");
  Serial.print(weight);
  Serial.print(" g | Flow: ");
  Serial.print(flow);
  Serial.print(" L/min | Pressure: ");
  Serial.print(pressure);
  Serial.println(" kPa");

  // ===== LCD DISPLAY =====
lcd.setCursor(0, 0);
lcd.print("W:");
lcd.print(weight, 0);
lcd.print("g F:");
lcd.print(flow, 1);
lcd.print("L/m");

lcd.setCursor(0, 1);
lcd.print("P:");
lcd.print(pressure, 1);
lcd.print(" kPa");

  // ===== FIREBASE SEND =====
  if (Firebase.RTDB.setFloat(&fbdo, "/IV/weight", weight)) {
    Serial.println("Weight Sent");
  } else {
    Serial.println(fbdo.errorReason());
  }

  if (Firebase.RTDB.setFloat(&fbdo, "/IV/flow", flow)) {
    Serial.println("Flow Sent");
  } else {
    Serial.println(fbdo.errorReason());
  }

  if (Firebase.RTDB.setFloat(&fbdo, "/IV/pressure", pressure)) {
    Serial.println("Pressure Sent");
  } else {
    Serial.println(fbdo.errorReason());
  }

  delay(300);   // ⭐ reduced from 1000
}