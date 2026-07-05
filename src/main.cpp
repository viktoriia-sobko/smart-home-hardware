#include <Arduino.h>
#include <WiFi.h>

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <HTTPClient.h>
#include <DHT.h>
#include <ESP32Servo.h>
#include <ArduinoJson.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64

#define DHT_PIN 4
#define DHT_TYPE DHT22

#define PIR_PIN   27
#define GAS_PIN   34
#define LDR_PIN   35

#define RELAY_PIN 26
#define SERVO_PIN 18
#define BUZZER_PIN 23
#define ALARM_LED_PIN 25
#define STATUS_LED_PIN 32

const char* ssid = "Wokwi-GUEST";
const char* password = "";

Adafruit_SSD1306 display(
  SCREEN_WIDTH,
  SCREEN_HEIGHT,
  &Wire,
  -1
);

DHT dht(DHT_PIN, DHT_TYPE);

unsigned long lastSensorUpdate = 0;
unsigned long lastDeviceSync = 0;

Servo doorServo;
bool lightState = false;
bool doorState = false;
bool alarmState = false;
bool statusState = false;

void showMessage(String line1, String line2 = "");

void updateSensor(int id, float value);

void syncDevices();

void setup() {
  pinMode(PIR_PIN, INPUT);

  pinMode(RELAY_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(ALARM_LED_PIN, OUTPUT);
  pinMode(STATUS_LED_PIN, OUTPUT);


  Wire.begin(21, 22);

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    while (true);
  }

  showMessage("Connecting WiFi...");

  WiFi.begin(ssid, password);

  int attempts = 0;

  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    showMessage(
      "WiFi connected",
      WiFi.localIP().toString()
    );

    HTTPClient http;

    http.begin("http://192.168.56.1:8081/api/system/health");

    int code = http.GET();

    String body = "";

    if (code > 0) {
      body = http.getString();
    }

    http.end();

    showMessage(
      "HTTP: " + String(code),
      body
    );


  } else {
    showMessage("WiFi FAILED");
  }

  doorServo.attach(SERVO_PIN);
  
  dht.begin();
}

void loop() {

  float temp = dht.readTemperature();
  float hum = dht.readHumidity();
  int motion = digitalRead(PIR_PIN);
  int gas = analogRead(GAS_PIN);
  int light = analogRead(LDR_PIN);
  int lightPercent = 100 - map(light, 0, 4095, 0, 100);

  if (millis() - lastSensorUpdate > 5000) {

    updateSensor(1, temp);
    updateSensor(2, hum);
    updateSensor(3, motion);
    updateSensor(4, gas);
    updateSensor(5, lightPercent);

    lastSensorUpdate = millis();
  }

  if (millis() - lastDeviceSync > 5000) {

    syncDevices();

    lastDeviceSync = millis();
  }  

  if (isnan(temp) || isnan(hum)) {
    showMessage("DHT Error");
    delay(2000);
    return;
  }

  display.clearDisplay();

  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print("Temp: ");
  display.print(temp);
  display.println(" C");

  display.setCursor(0, 12);
  display.print("Hum: ");
  display.print(hum);
  display.println(" %");
  
  display.setCursor(0, 24);
  display.print("Motion: ");
  display.print(motion);
  
  display.setCursor(0, 36);
  display.print("Gas: ");
  display.print(gas);
  display.println(" LSB");
  
  display.setCursor(0, 48);
  display.print("Light: ");
  display.print(lightPercent);
  display.println(" %");

  display.display();

  delay(2000);
}

void showMessage(String line1, String line2) {
  display.clearDisplay();

  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(0, 0);
  display.println(line1);

  display.setCursor(0, 16);
  display.println(line2);

  display.display();
}

void updateSensor(int id, float value) {

  if (WiFi.status() != WL_CONNECTED) {
    return;
  }

  HTTPClient http;

  String url =
      "http://192.168.56.1:8081/api/sensors/"
      + String(id)
      + "/value";

  http.begin(url);
  http.setAuthorization("esp32", "esp32");
  http.addHeader("Content-Type", "application/json");
  
  String body =
      "{\"value\":"
      + String(value, 2)
      + "}";

  int code = http.PATCH(body);

  http.end();
}

void syncDevices() {

  HTTPClient http;

  http.begin("http://192.168.56.1:8081/api/devices");
  http.setAuthorization("esp32", "esp32");

  int code = http.GET();

  if (code != 200) {
    http.end();
    return;
  }

  String json = http.getString();
  http.end();

  JsonDocument doc;
  deserializeJson(doc, json);

  lightState = false;
  doorState = false;
  alarmState = false;
  statusState = false;

  
  for (JsonObject device : doc.as<JsonArray>()) {

    String type = device["type"];
    bool status = device["status"];

    if (type == "LIGHT" && status)
      lightState = true;

    if (type == "DOOR" && status)
      doorState = true;

    if (type == "ALARM" && status)
      alarmState = true;

    if (type == "STATUS" && status)
      statusState = true;
  }

  digitalWrite(RELAY_PIN, lightState);

  digitalWrite(ALARM_LED_PIN, alarmState);

  digitalWrite(STATUS_LED_PIN, statusState);

  if (doorState)
    doorServo.write(90);
  else
    doorServo.write(0);

  if (alarmState) {
    tone(BUZZER_PIN, 1000);
  }
  else {

    noTone(BUZZER_PIN);
  }
}