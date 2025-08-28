/* 
 * LaskaKit LED Czech Map
 * Display current temperatures and rainfall with a history of 1 hour.
 * Majority of the behavior can be influenced by the user parameter settings, feel free to find the combination that suits you the most.
 * Temperatures: displayed on a basic scale of 0°C to 25°C. In case the temperature is lower or higher the scale is adapted acccordingly.
 * Rainfall: rainfall is displayed only in case any rainfall is currently detected. In such case the map will show first 5 history snapshots
 * per 1 second followed by the current rainfall. This is to illustrate not only the current rainfall, but also the trend (i.e. if the rain
 * is coming towards you or away from you).
 * 
 * Big thanks to: LaskaKit, Jakub Cizek and TvojeMama for insipration.
 */

#include "config.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Adafruit_NeoPixel.h>
#define LEDS_COUNT 72
#define LEDS_PIN 25

// URL with JSON data
const char* tempUrl = "http://cdn.tmep.cz/app/export/okresy-cr-teplota.json";
const char* rainUrl = "http://kloboukuv.cloud/radarmapa/?chcu=posledni_v2.json";

// User Parameters
// Min temperature range for regular operation, will be lowered in case minimal temperature is lower
float minRange = 0;
// Max temperature range for regular operation, will be increased in case maximal temperature is higher
float maxRange = 25;
// LED brightness
int brightness = 10;
// Delay between rotating temperatures or rainfall (seconds)
int switchDelay = 10;
// Delay between rotating rainfall history (seconds)
int fadeDelay = 1;

unsigned long lastTime = 0;
unsigned long runs = 0;
unsigned long timerDelay = 60000;
float maxTemp;
float minTemp;
float currentMinRange;
float currentMaxRange;
int lastid, value, color, first_time;
Adafruit_NeoPixel strip = Adafruit_NeoPixel(LEDS_COUNT, LEDS_PIN, NEO_GRB + NEO_KHZ800);
String tempReadings, rainReadings, tmp;
float tempReadingsArr[3];

// Initialize array with number of districts readed from TMEP,
// which we will later populate with values from JSON
float TMEPDistrictTemperatures[77];

// We need to map our LED order with district order from TMEP,
// so here we have array with positions of districts on TMEP that we get from JSON
// starting from zero, so: index 0 (first LED) is district with ID 9 and so on
// until we have district for every from our 72 LEDs
int TMEPDistrictPosition[LEDS_COUNT] = {
  9, 11, 12, 8, 10, 13, 6, 15, 7, 5, 3, 14, 16, 67, 66, 4, 2, 24, 17, 1, 68, 18, 65, 64, 0,
  25, 76, 20, 69, 19, 27, 23, 73, 70, 21, 29, 28, 59, 22, 71, 61, 63, 30, 72, 31, 26, 48,
  46, 33, 39, 58, 49, 51, 47, 57, 40, 32, 35, 56, 38, 55, 34, 45, 41, 50, 36, 54, 52, 37,
  44, 53, 43
};

// Initial rain history population
int history1[LEDS_COUNT] = {
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};
int history2[LEDS_COUNT];
int history3[LEDS_COUNT];
int history4[LEDS_COUNT];
int history5[LEDS_COUNT];

void setup() {
  Serial.begin(115200);
  delay(10);
  Serial.println();
  Serial.println();
  Serial.print("Connecting to ");
  Serial.println(ssid);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("");
  Serial.println("WiFi connected");
  Serial.println("IP address: ");
  Serial.println(WiFi.localIP());
  strip.begin();
  strip.setBrightness(brightness);

  // Populate history2 - history5
  std::copy(std::begin(history1), std::end(history1), std::begin(history2));
  std::copy(std::begin(history1), std::end(history1), std::begin(history3));
  std::copy(std::begin(history1), std::end(history1), std::begin(history4));
  std::copy(std::begin(history1), std::end(history1), std::begin(history5));
}

void loop() {
  // Did we wait long enough or was it just powered on?
  if ((millis() - lastTime) > timerDelay || first_time == 0) {
    if (WiFi.status() == WL_CONNECTED) {
      first_time = 1;

      // Reset ranges and min max temperatures
      currentMinRange = minRange;
      currentMaxRange = maxRange;
      minTemp = maxRange;
      maxTemp = minRange;
      Serial.println((String) "Resetting temperature range back to " + currentMinRange + "°C - " + currentMaxRange + "°C");

      // Read temperatures
      tempReadings = httpGETRequest(tempUrl);
      DynamicJsonDocument tempDoc(6144);
      DeserializationError error = deserializeJson(tempDoc, tempReadings);
      if (error) {
        Serial.print(F("deserializeJson() failed: "));
        Serial.println(error.f_str());
        return;
      }

      // Read rain
      rainReadings = httpGETRequest(rainUrl);
      DynamicJsonDocument rainDoc(10000);
      error = deserializeJson(rainDoc, rainReadings);
      if (error) {
        Serial.print(F("deserializeJson() failed: "));
        Serial.println(error.f_str());
        return;
      }

      displayData(tempDoc, rainDoc);

      recalculateRainHistory(rainDoc);

    } else {
      Serial.println("WiFi Disconnected");
    }
    runs++;
    lastTime = millis();
  }
}

/**
* Displays data
* @param tempDoc The current rain
* @param rainDoc The current rain
*/
void displayData(const DynamicJsonDocument tempDoc, const DynamicJsonDocument rainDoc) {
  // Read all TMEP districts with their indexes
  for (JsonObjectConst item : tempDoc.as<JsonArrayConst>()) {
    int index = item["id"];
    // Substract 1, so index will start from 0
    index -= 1;
    TMEPDistrictTemperatures[index] = item["h"];

    // find the min and max temperature for adjusting of color layout
    tmp = TMEPDistrictTemperatures[index];
    if (tmp.toFloat() < minTemp) {
      Serial.println((String) "Found new minimum " + tmp.toFloat() + " °C for id " + index);
      minTemp = tmp.toFloat();
    }
    if (tmp.toFloat() > maxTemp) {
      Serial.println((String) "Found new maximum " + tmp.toFloat() + " °C for id " + index);
      maxTemp = tmp.toFloat();
    }
  }

  Serial.println((String) "Minimum temperature is " + minTemp + "°C, maximum is " + maxTemp + "°C");

  // Move lower or upper ranges in case either of them are exceeded
  if (minTemp < currentMinRange) {
    currentMinRange = minTemp;
    Serial.println((String) "Lowering min range to " + currentMinRange + "°C");
  }
  if (maxTemp > currentMaxRange) {
    currentMaxRange = maxTemp;
    Serial.println((String) "Increasing max range to " + currentMaxRange + "°C");
  }

  Serial.println((String) "Temperature range is " + currentMinRange + "°C to " + currentMaxRange + "°C");

  int repeats = (timerDelay / 100) / (switchDelay + (switchDelay + (fadeDelay * 5)));
  Serial.println((String) "Starting display cycling for " + repeats + " times");

  for (int i = 0; i < repeats; i++) {
    displayTemp(TMEPDistrictTemperatures, currentMinRange, currentMaxRange);
    delay(switchDelay * 1000);
    displayRain(rainDoc);
    delay(switchDelay * 1000);
  }
  Serial.println("Ending display cycle");
}

/**
* Displays rain
* @param rainDoc The current rain
*/
void displayRain(const DynamicJsonDocument rainDoc) {
  JsonArrayConst cities = rainDoc["seznam"].as<JsonArrayConst>();
  // Display rain only in case it is raining
  if (cities.size() == 0) {
    return;
  }

  int currentColors[LEDS_COUNT];
  int colors[LEDS_COUNT];

  // Store old colors and generate current ones
  for (int LED = 0; LED <= LEDS_COUNT - 1; LED++) {
    currentColors[LED] = strip.getPixelColor(LED);
    colors[LED] = strip.Color(0, 0, 0);
  }

  // Replace new colors for cities that do have data
  for (JsonObjectConst city : cities) {
    int id = city["id"];
    int r = city["r"];
    int g = city["g"];
    int b = city["b"];
    colors[id] = strip.Color(r, g, b);
  }

  // Crossfade through history
  crossFadeRain(currentColors, colors);
}

/**
* Fades Rain LEDs from the old colors to the new ones using history
* @param currentColors[LEDS_COUNT] The array with old colors
* @param colors[LEDS_COUNT] The array with new colors
*/
void crossFadeRain(const int currentColors[LEDS_COUNT], const int colors[LEDS_COUNT]) {
  if (runs == 0) {
    crossFade(currentColors, colors);
  } else if (runs == 1) {
    crossFade(currentColors, history5);
    delay(fadeDelay * 1000);
    crossFade(history5, colors);
  } else if (runs == 2) {
    crossFade(currentColors, history4);
    delay(fadeDelay * 1000);
    crossFade(history4, history5);
    delay(fadeDelay * 1000);
    crossFade(history5, colors);
  } else if (runs == 3) {
    crossFade(currentColors, history3);
    delay(fadeDelay * 1000);
    crossFade(history3, history4);
    delay(fadeDelay * 1000);
    crossFade(history4, history5);
    delay(fadeDelay * 1000);
    crossFade(history5, colors);
  } else if (runs == 4) {
    crossFade(currentColors, history2);
    delay(fadeDelay * 1000);
    crossFade(history2, history3);
    delay(fadeDelay * 1000);
    crossFade(history3, history4);
    delay(fadeDelay * 1000);
    crossFade(history4, history5);
    delay(fadeDelay * 1000);
    crossFade(history5, colors);
  } else {
    crossFade(currentColors, history1);
    delay(fadeDelay * 1000);
    crossFade(history1, history2);
    delay(fadeDelay * 1000);
    crossFade(history2, history3);
    delay(fadeDelay * 1000);
    crossFade(history3, history4);
    delay(fadeDelay * 1000);
    crossFade(history4, history5);
    delay(fadeDelay * 1000);
    crossFade(history5, colors);
  }
}

/**
* Recalculate rain history and insert current rain to the latest postition
* @param rainDoc The current rain
*/
void recalculateRainHistory(const DynamicJsonDocument rainDoc) {

  int colors[LEDS_COUNT];
  // Store old colors and generate current ones
  for (int LED = 0; LED <= LEDS_COUNT - 1; LED++) {
    colors[LED] = strip.Color(0, 0, 0);
  }

  // Replace new colors for cities that do have data
  JsonArrayConst cities = rainDoc["seznam"].as<JsonArrayConst>();
  for (JsonObjectConst city : cities) {
    int id = city["id"];
    int r = city["r"];
    int g = city["g"];
    int b = city["b"];
    colors[id] = strip.Color(r, g, b);
  }

  // Shift rain history
  Serial.println("Shifting rain history");
  std::copy(std::begin(history2), std::end(history2), std::begin(history1));
  std::copy(std::begin(history3), std::end(history3), std::begin(history2));
  std::copy(std::begin(history4), std::end(history4), std::begin(history3));
  std::copy(std::begin(history5), std::end(history5), std::begin(history4));
  std::copy(std::begin(colors), std::end(colors), std::begin(history5));
}

void displayTemp(const float TMEPDistrictTemperatures[LEDS_COUNT], const int currentMinRange, const int currentMaxRange) {

  int oldColors[LEDS_COUNT];
  int colors[LEDS_COUNT];

  // Go through our LEDs and store the old and new color
  for (int LED = 0; LED <= LEDS_COUNT - 1; LED++) {
    oldColors[LED] = strip.getPixelColor(LED);
    colors[LED] = strip.ColorHSV(map(TMEPDistrictTemperatures[TMEPDistrictPosition[LED]], currentMinRange, currentMaxRange, 170, 0) * 256);
  }

  crossFade(oldColors, colors);
}

/**
* Fades LEDs from the old colors to the new ones
* @param startColors[LEDS_COUNT] The array with old colors
* @param endColors[LEDS_COUNT] The array with new colors
*/
void crossFade(const int startColors[LEDS_COUNT], const int endColors[LEDS_COUNT]) {
  crossFade(startColors, endColors, false);
}

void crossFade(const int startColors[LEDS_COUNT], const int endColors[LEDS_COUNT], const boolean skipEmpty) {
  // for each step in the cross-fade
  for (int step = 0; step < 256; step++) {
    for (int LED = 0; LED <= LEDS_COUNT - 1; LED++) {
      byte startRed = (startColors[LED] >> 16) & 0xff;
      byte startGreen = (startColors[LED] >> 8) & 0xff;
      byte startBlue = startColors[LED] & 0xff;

      byte endRed = (endColors[LED] >> 16) & 0xff;
      byte endGreen = (endColors[LED] >> 8) & 0xff;
      byte endBlue = endColors[LED] & 0xff;

      byte red = map(step, 0, 255, startRed, endRed);
      byte green = map(step, 0, 255, startGreen, endGreen);
      byte blue = map(step, 0, 255, startBlue, endBlue);

      strip.setPixelColor(LED, red, green, blue);
    }
    strip.show();
  }
}

/**
* Gets request from server name
* @param serverName The URL to get the payload from
* @return String with the result
*/
String httpGETRequest(const char* serverName) {
  Serial.println((String) "Reading data from " + serverName);
  WiFiClient client;
  HTTPClient http;
  http.begin(client, serverName);
  int httpResponseCode = http.GET();
  String payload = "{}";
  if (httpResponseCode > 0) {
    Serial.print("HTTP Response code: ");
    Serial.println(httpResponseCode);
    payload = http.getString();
  } else {
    Serial.print("Error code: ");
    Serial.println(httpResponseCode);
  }
  http.end();
  return payload;
}