#include <WiFi.h>
#include <Preferences.h>
#include <HTTPClient.h>
#include "DHT.h"

#define DHTPIN 4
#define DHTPWR 18
#define DHTTYPE DHT22
#define debug

RTC_DATA_ATTR uint32_t wakeCounter = 0;
Preferences prefs;

#include "secrets.h"
const char* ssid = WIFI_SSID;
const char* password = WIFI_PASSWORD;

const char* localName = "http://esp32.local/json3";
const char* serverName = BACKEND_URL;

DHT dht(DHTPIN, DHTTYPE);

void maybeBackupFlash() {
  if (wakeCounter % 30 != 0) return;

  prefs.begin("backup", false);
  prefs.putUInt("wake", wakeCounter);
  prefs.end();

}

void restoreFromFlash() {
  if(wakeCounter != 0)
    return;
  prefs.begin("backup", true);
  uint32_t saved = prefs.getUInt("wake", 0);
  prefs.end();

  if (wakeCounter == 0 && saved > 0) {
    wakeCounter = saved;
    Serial.printf("Restored wakeCounter from flash: %u\n", wakeCounter);
  }
}


void setup() {
  #ifdef debug
  Serial.begin(115200);
  #endif

  restoreFromFlash();
  wakeCounter++;
  maybeBackupFlash();


  float humidity = NAN, temperature = NAN;
  for (int i = 0; i < 3; i++) {
    // Cut power; hold DATA low so the sensor can't stay powered through it
    pinMode(DHTPWR, OUTPUT);
    digitalWrite(DHTPWR, LOW);
    pinMode(DHTPIN, OUTPUT);
    digitalWrite(DHTPIN, LOW);
    delay(500);
    digitalWrite(DHTPWR, HIGH);
    dht.begin();
    delay(2000);  // let it stabilize
    humidity = dht.readHumidity();
    temperature = dht.readTemperature();
    if (!isnan(humidity) && !isnan(temperature)) break;
  }
  digitalWrite(DHTPWR, LOW);
  if (isnan(humidity) || isnan(temperature)) {
    Serial.println("DHT read failed, sleeping");
    esp_sleep_enable_timer_wakeup(60 * 1000000ULL);
    esp_deep_sleep_start();
  }
  temperature -= 1;

  #ifdef debug
  Serial.printf("temp: %f\n", temperature);
  Serial.printf("hum: %f%\n", humidity);
  #endif
 
  WiFi.begin(ssid, password);
  Serial.println("Connecting");
  int retries = 0;
  while(WiFi.status() != WL_CONNECTED) {
    delay(500);
    #ifdef debug
    Serial.print(".");
    #endif
    if (++retries > 20) {  // ~10s timeout
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      esp_sleep_enable_timer_wakeup(60 * 1000000ULL);
      esp_deep_sleep_start();
    }
  }
  #ifdef debug
  Serial.println("");
  Serial.print("Connected to WiFi network with IP Address: ");
  Serial.println(WiFi.localIP());
  #endif

  HTTPClient http;
  http.begin(serverName);
  http.addHeader("Content-Type", "application/json");
  String payload =
      "{"
        "\"temperature\":" + String(temperature, 1) + ","
        "\"humidity\":" + String(humidity, 1) + ","
        "\"wake\":" + String(1) +
      "}";
  int httpResponseCode = http.POST(payload);
  #ifdef debug
  Serial.println("Render HTTP Response Code:");
  Serial.println(httpResponseCode);
  #endif
  http.end();
  //local
  HTTPClient httpLocal;
  httpLocal.begin(localName);
  httpLocal.addHeader("Content-Type", "application/json");
  httpResponseCode = httpLocal.POST(payload);
  Serial.println("Local HTTP Response Code:");
  Serial.println(httpResponseCode);
  httpLocal.end();

  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);

  //Sleep for 60 seconds
  esp_sleep_enable_timer_wakeup(60 * 1000000ULL);
  esp_deep_sleep_start();

}

void loop() {
  
}
