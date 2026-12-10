/*********
  Rui Santos & Sara Santos - Random Nerd Tutorials
  Complete project details at https://RandomNerdTutorials.com/esp32-web-server-sent-events-sse/
  Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files.  
  The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
*********/
#include <Wire.h>
#include <WiFi.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <Adafruit_Sensor.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include "FreeSans15pt7b.h"
#include <Fonts/FreeSansBold9pt7b.h>
#include <LittleFS.h>
#include <time.h>

#define SCREEN_WIDTH 128 // OLED display width, in pixels
#define SCREEN_HEIGHT 32 // OLED display height, in pixels
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);


// Network credentials live in secrets.h (copy secrets.example.h)
#include "secrets.h"
const char* ssid = WIFI_SSID;
const char* password = WIFI_PASSWORD;

// Create AsyncWebServer object on port 80
AsyncWebServer server(80);

static AsyncCallbackJsonWebHandler *handler = new AsyncCallbackJsonWebHandler("/json2");

// Create an Event Source on /events
AsyncEventSource events("/events");
// Timer variables
unsigned long lastTime = 0;  
unsigned long timerDelay = 30000;


const char* FILE_PATH = "/samples.ndjson";
const size_t MAX_FILE_SIZE = 3000*35; // adjust

float temperature;
float humidity;
float pressure;
long wakeCounter;
bool refresh = false;

void initDisplay(){
 if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) { // Address 0x3D for 128x64
    Serial.println(F("SSD1306 allocation failed"));
    for(;;);
  }
  delay(2000);
  display.dim(true);
  display.clearDisplay();
}
void displayReading(){
   display.clearDisplay();
  // Temperature on left (1 decimal)
  display.setFont(&FreeSans15pt7b);
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 28); // adjust Y for vertical alignment
  display.print(temperature, 1); // 1 decimal
  display.print("°");           // degree symbol °
  display.print("C");

  // Humidity on right (integer)
  display.setFont(&FreeSansBold9pt7b);
  display.setCursor(90, 28);   // adjust X,Y for alignment
  display.print((int)humidity); 
  display.print("%");

  display.display();

}

// Initialize WiFi
void initWiFi() {
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, password);
    Serial.print("Connecting to WiFi ..");
    while (WiFi.status() != WL_CONNECTED) {
        Serial.print('.');
        delay(1000);
    }
    if (MDNS.begin("esp32")) 
      Serial.println("mDNS started: esp32.local");
    else 
      Serial.println("mDNS failed to start");
}


void setupTime() {
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");

  time_t now;
  while (time(&now) < 100000) {
    delay(100);
  }
}

String processor(const String& var){
  //Serial.println(var);
  if(var == "TEMPERATURE"){
    return String(temperature);
  }
  else if(var == "HUMIDITY"){
    return String(humidity);
  }
  else if(var == "PRESSURE"){
    return String(pressure);
  }
  return String();
}



void writeFileCircular() {
  // 1. Append new line
  
  File f = LittleFS.open(FILE_PATH, FILE_APPEND);
  if (!f) return;

 
  //get timestamp
  time_t now;
  time(&now);
  uint64_t ts_ms = (uint64_t)now * 1000;
  //Serial.println(ts_ms);

  StaticJsonDocument<64> doc;
  JsonArray arr = doc.to<JsonArray>();
  arr.add(ts_ms);
  arr.add(temperature);
  arr.add(humidity);

  serializeJson(doc, f);
  f.write('\n');
  f.close();
  

  // 2. Enforce size limit
  f = LittleFS.open(FILE_PATH, FILE_READ);
  if (!f) return;

  size_t size = f.size();
  if (size <= MAX_FILE_SIZE) {
    f.close();
    return;
  }
  Serial.println("FILE WRAPPED!!!");
  // 3. Keep only last portion
  const size_t KEEP_SIZE = MAX_FILE_SIZE / 2; // keep newest half
  size_t start = size - KEEP_SIZE;
  f.seek(start);

  // Skip partial line
  while (f.available() && f.read() != '\n') {}
  String tail;
  while (f.available()) {
    tail += char(f.read());
  }
  f.close();

  // 4. Rewrite file
  File w = LittleFS.open(FILE_PATH, FILE_WRITE);
  Serial.println("FILE WRAPPED!!!");
  if (!w) return;
  w.print(tail);
  w.close();
}
void dumpSamplesToSerial() {
  File f = LittleFS.open("/samples.ndjson", FILE_READ);
  if (!f) {
    Serial.println("X Failed to open /samples.ndjson");
    return;
  }

  Serial.println("----- /samples.ndjson -----");

  size_t lines = 0;
  while (f.available()) {
    char c = f.read();
    Serial.write(c);
    if (c == '\n') lines++;
  }

  Serial.println();
  Serial.printf("----- %u lines -----\n", (unsigned)lines);
  Serial.print("  SIZE: ");
  Serial.println(f.size());
  f.close();
}

void setup() {
  Serial.begin(115200);
  initWiFi();
  initDisplay();
  setupTime();
  // Initialize LittleFS
  if(!LittleFS.begin()){
    Serial.println("An Error has occurred while mounting LittleFS");
        return;
  }


  
    // Handle Web Server
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(LittleFS, "/index.html", "text/html");
  });


 server.on("/history", HTTP_GET, [](AsyncWebServerRequest *request){
    File f = LittleFS.open("/samples.ndjson", FILE_READ);
    if (!f) {
      request->send(404, "text/plain", "File not found");
      return;
    }
    request->send(LittleFS, "/samples.ndjson", "application/x-ndjson");
    // Stream file content directly to client
    
  });

  server.on("/json3", HTTP_POST, [](AsyncWebServerRequest *request, JsonVariant &json) {
    Serial.printf("Body request : ");
    serializeJson(json, Serial);
    Serial.println();

    JsonObject obj = json.as<JsonObject>();

      // Extract values
    if (obj.containsKey("temperature")) {
        temperature = obj["temperature"].as<float>();
    }
    if (obj.containsKey("humidity")) {
        humidity = obj["humidity"].as<float>();
    }
      if (obj.containsKey("wake")) {
        wakeCounter = obj["wake"].as<long>();
    }

    Serial.printf(
        "Parsed -> Temp: %.1f C, Humidity: %.1f %%\n",
        temperature, humidity
    );
    refresh = true;

    AsyncJsonResponse *response = new AsyncJsonResponse();
    JsonObject root = response->getRoot().to<JsonObject>();
    root["hello"] = json.as<JsonObject>()["name"];
    response->setLength();
    request->send(response);
  });

  // Handle Web Server Events
  events.onConnect([](AsyncEventSourceClient *client){
    if(client->lastId()){
      Serial.printf("Client reconnected! Last message ID that it got is: %u\n", client->lastId());
    }
    // send event with message "hello!", id current millis
    // and set reconnect delay to 1 second
    client->send("hello!", NULL, millis(), 10000);
  });

  server.addHandler(&events);
  server.begin();
}

/*
void genData(){
  for(int i = 0; i < 3000; i++){
    temperature = i;
    humidity = random(0,95);
    writeFileCircular();
    if(i % 10 == 0)
      Serial.println(i);
  }
  refresh = true;
}
*/
int refreshTime = 0;
void loop() {
  if ((millis() - lastTime) > timerDelay) {
    if((millis() - refreshTime) > 120000){
        display.setCursor(90, 10);   // adjust X,Y for alignment
        display.print("---");
        display.display();
        Serial.println("went in");

    }else{
        displayReading();
        Serial.printf("Temperature = %.2f ºC \n", temperature);
        Serial.printf("Humidity = %.2f \n", humidity);
        Serial.printf("Wake cycle: %ld\n", wakeCounter);
        Serial.println();

    }
    lastTime = millis();

  }
  
  if(refresh){
    delay(200);
    events.send("ping",NULL,millis());
    events.send(String(temperature).c_str(),"temperature",millis());
    events.send(String(humidity).c_str(),"humidity",millis());
    writeFileCircular();
    refresh = false;
    refreshTime = millis();


  }
}
