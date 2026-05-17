#include <WiFi.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <WebServer.h>
#include <OneWire.h>
#include <DallasTemperature.h>

U8G2_SH1106_128X64_NONAME_F_HW_I2C display(U8G2_R0);

#define ONE_WIRE_BUS 15
#define SENSOR_PIN 18
#define PUMP_RELAY 19
#define FAN_RELAY 23


OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);

WebServer server(80);

const char* ssid = "Brotherhood";
const char* password = "creed321";
int buttonPin = 4;
int page = 0;

bool pumpOn = false;

unsigned long pumpStartTime = 0;
unsigned long lastSensorChangeTime = 0;

const unsigned long MAX_PUMP_RUNTIME = 45000; // 45 sec
const unsigned long SENSOR_TIMEOUT = 45000;   // 3 sec

// Fan control limits
float fanON = 26.5;
float fanOFF = 25.5;

bool fanState = false;

int lastLevel = -1;
float temperature;

String getHTML() {
  int level = digitalRead(SENSOR_PIN);
  String levelText = (level == HIGH) ? "LOW" : "OK";
  String pumpText = pumpOn ? "ON" : "OFF";
  String fanText = fanState ? "ON" : "OFF";

  sensors.requestTemperatures();
  float temp = sensors.getTempCByIndex(0);

  String color = pumpOn ? "red" : "green";
  String fancolor = fanState ? "red" : "green";

  String html = "<!DOCTYPE html><html><head>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1'>";
  html += "<meta http-equiv='refresh' content='3'>"; // auto refresh
  html += "<style>";
  html += "body{font-family:Arial;text-align:center;background:#111;color:white;}";
  html += ".card{background:#222;padding:20px;margin:10px;border-radius:10px;}";
  html += "button{padding:15px 30px;font-size:18px;border:none;border-radius:10px;margin:10px;}";
  html += ".on{background:red;color:white;}";
  html += ".off{background:green;color:white;}";
  html += "</style></head><body>";

  html += "<h2>Smart ATO System</h2>";

  html += "<div class='card'>";
  html += "<h3>Temperature</h3>";
  html += "<p>" + String(temperature) + " °C</p>";
  html += "</div>";

  html += "<div class='card'>";
  html += "<h3>Water Level</h3>";
  html += "<p>" + levelText + "</p>";
  html += "</div>";

  html += "<div class='card'>";
  html += "<h3>Pump Status</h3>";
  html += "<p style='color:" + color + "'>" + pumpText + "</p>";
  html += "</div>";

  html += "<div class='card'>";
  html += "<h3>Cooling Status</h3>";
  html += "<p style='color:" + fancolor + "'>" + fanText + "</p>";
  html += "</div>";

  html += "<a href='/on'><button class='on'>Turn ON</button></a>";
  html += "<a href='/off'><button class='off'>Turn OFF</button></a>";
  html += "<a href='/display'><button class='off'>Change display</button></a>";

  html += "</body></html>";

  return html;
}

void handleRoot() {
  server.send(200, "text/html", getHTML());
}

void handleOn() {
  digitalWrite(PUMP_RELAY, LOW);
  pumpOn = true;
  server.sendHeader("Location", "/");
  server.send(303);
}

void handleOff() {
  digitalWrite(PUMP_RELAY, HIGH);
  pumpOn = false;
  server.sendHeader("Location", "/");
  server.send(303);
}

void handleDisplay() {
  page++;
  server.sendHeader("Location", "/");
  server.send(303);
}


void setup() {
  Serial.begin(115200);
  WiFi.begin(ssid, password);

  Serial.print("Connecting to WiFi");

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("WiFi connected!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());


  Wire.begin(21,22);  
  display.begin();
  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(SENSOR_PIN, INPUT_PULLUP);
  pinMode(PUMP_RELAY, OUTPUT);
  pinMode(FAN_RELAY, OUTPUT);

  digitalWrite(PUMP_RELAY, LOW); // Relay OFF
  digitalWrite(FAN_RELAY, LOW);

  sensors.begin();

  server.on("/", handleRoot);
  server.on("/on", handleOn);
  server.on("/off", handleOff);
  server.on("/display", handleDisplay);

  server.begin();
}

void loop() {

  server.handleClient();

  if(digitalRead(buttonPin) == LOW) {
    page++;
    if(page > 4) page = 0;
    delay(300);
  }

  sensors.requestTemperatures();
  temperature = sensors.getTempCByIndex(0);

  if (temperature != -127.00) {

    // FAN ON
    if (temperature > fanON && !fanState) {
      digitalWrite(FAN_RELAY, HIGH);
      fanState = true;
    }

    // FAN OFF
    if (temperature < fanOFF && fanState) {
      digitalWrite(FAN_RELAY, LOW);
      fanState = false;
    }
  }

  display.clearBuffer();
  display.setFont(u8g2_font_ncenB08_tr);

  if(page == 0) {
    display.drawStr(0,15,"Temperature");
    display.setCursor(0,40);
    display.print(temperature);
    display.print(" C");
  }

  if(page == 1) {
    display.drawStr(0,15,"WiFi Info");
    display.setCursor(0,35);
    display.print(WiFi.localIP());
  }

  if(page == 2) {
    display.drawStr(0,15,"System");
    display.setCursor(0,35);
    display.print("Devices:");
    display.print(sensors.getDeviceCount());
  }

  
  int level = digitalRead(SENSOR_PIN);

  // Detect sensor change
  if(level != lastLevel) {
    lastSensorChangeTime = millis();
    lastLevel = level;
  }

  // NORMAL LOGIC
  if(level == LOW) {
    digitalWrite(PUMP_RELAY, LOW);
    pumpOn = false;

  } else {
    digitalWrite(PUMP_RELAY, HIGH);
    if(!pumpOn) {
      pumpStartTime = millis(); // record start time
    }
    pumpOn = true;
  }

  // FAIL-SAFE: Turn OFF if running too long
  if(pumpOn && (millis() - pumpStartTime > MAX_PUMP_RUNTIME)) {
    digitalWrite(PUMP_RELAY, LOW);
    pumpOn = false;
    Serial.println("⚠️ Pump stopped: Max runtime exceeded");
  }

  // FAIL-SAFE: Sensor not changing
  if(pumpOn && (millis() - lastSensorChangeTime > SENSOR_TIMEOUT)) {
    digitalWrite(PUMP_RELAY, LOW);
    pumpOn = false;
    Serial.println("⚠️ Pump stopped: Sensor not responding");
  }

  if(page == 3) {
    display.drawStr(0,15,"Motor");
    display.setCursor(0,35);
    display.print("Status:");
    if (pumpOn == true) {
      display.print("ON");
    } else {
      display.print("OFF");
    }
  }

  if(page == 4) {
    display.drawStr(0,15,"Cooling Fan");
    display.setCursor(0,35);
    if (fanState) {
      display.print("Status: ON");
    } else {
      display.print("Status: OFF");
    }
  }
  display.sendBuffer();
}