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

constexpr uint16_t SAMPLE_SIZE = 48*60;

struct sample{
  float temp;
  float hum;
  uint64_t ts;
};

sample buff[SAMPLE_SIZE];
uint16_t head = 0;
uint16_t size = 0;


const char* FILE_PATH = "/samples.ndjson";
const size_t MAX_FILE_SIZE = 512 * 1024; // adjust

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


void writeBuff(){
  time_t now;
  time(&now);
  uint64_t ts_ms = (uint64_t)now * 1000;
  Serial.println(ts_ms);
  buff[head] = {temperature, humidity,ts_ms};
  head = (head + 1) % SAMPLE_SIZE;
  if(size < SAMPLE_SIZE)
    size++;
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
  


 /* // Handle Web Server
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
  request->send(LittleFS, "/index.html", "text/html", false, processor);
  });*/

    // Handle Web Server
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(LittleFS, "/index.html", "text/html");
  });


  server.on("/history", HTTP_GET,[](AsyncWebServerRequest *req){
      AsyncResponseStream *res = req->beginResponseStream("application/json");

      uint16_t start = (head + SAMPLE_SIZE - size) % SAMPLE_SIZE;   
      res->print("{\"temperature\":[");

      uint32_t dram = esp_get_minimum_free_heap_size();
      Serial.printf("free bytes: %ld", dram);

      for(int i = 0; i < size; i++){
        if(i)
          res->print(",");
        sample &s = buff[(start + i) % SAMPLE_SIZE];
        res->printf("[%lld, %.1f]", s.ts, s.temp);
      }

      Serial.printf("free bytes: %ld", dram);

      res->print("],\"humidity\":[");
      for(int i = 0; i < size; i++){
        if(i)
          res->print(",");
        sample &s = buff[(start + i) % SAMPLE_SIZE];
        res->printf("[%lld, %.1f]", s.ts, s.hum);
      }

      Serial.printf("free bytes: %ld\n", dram);

      res->print("]}");
      req->send(res);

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

  genData();
  server.addHandler(&events);
  server.begin();
}


void genData(){
  for(int i = 0; i < 550; i++){
    temperature = random(0,25);
    humidity = random(0,95);
    writeBuff();

  }
  refresh = true;
}

void loop() {
  if ((millis() - lastTime) > timerDelay) {
    displayReading();
    Serial.printf("Temperature = %.2f ºC \n", temperature);
    Serial.printf("Humidity = %.2f \n", humidity);
    Serial.printf("Wake cycle: %ld\n", wakeCounter);
    Serial.println();

    // Send Events to the Web Client with the Sensor Readings
    /*events.send("ping",NULL,millis());
    events.send(String(temperature).c_str(),"temperature",millis());
    events.send(String(humidity).c_str(),"humidity",millis());*/
    
    lastTime = millis();
  }
  
  if(refresh){
    delay(200);
    events.send("ping",NULL,millis());
    events.send(String(temperature).c_str(),"temperature",millis());
    events.send(String(humidity).c_str(),"humidity",millis());
      writeBuff();
    refresh = false;

  }
}
