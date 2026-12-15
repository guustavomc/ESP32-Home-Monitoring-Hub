#include <Adafruit_GFX.h>    
#include <Adafruit_ST7789.h> 
#include <SPI.h>

#include <Wire.h>
#include <BH1750.h>

#include <Adafruit_Sensor.h>                       
#include <Adafruit_SHT4x.h>
#include <Adafruit_AHTX0.h>

#include <Adafruit_BMP280.h>

#include "config.h"
#include <WiFi.h>
#include <ArduinoOTA.h>
#include <EspMQTTClient.h>
#include <time.h>

#include <esp_task_wdt.h>

// ================= TFT Pins ==================

#define TFT_CS         14
#define TFT_RST        15
#define TFT_DC         32

//SCL Pin	          - GPIO 18
//MOSI (SDA pin)	  - GPIO 23

Adafruit_ST7789 tft = Adafruit_ST7789(TFT_CS, TFT_DC, TFT_RST);

// ================= Sensors ===================

BH1750 lightMeter;

// SHT41 (I2C, address 0x44) — primary temperature & humidity
Adafruit_SHT4x sht4;
bool shtAvailable = false;

// AHT20 (I2C, address 0x38) — fallback temperature & humidity (on AHT20+BMP280 board)
Adafruit_AHTX0 aht;
bool ahtAvailable = false;

// BMP280 (I2C, 0x77 on most AHT20+BMP280 boards, or 0x76 standalone)
#define BMP280_ADDR_PRIMARY   0x77
#define BMP280_ADDR_SECONDARY 0x76
Adafruit_BMP280 bmp;
uint8_t bmpAddress = BMP280_ADDR_PRIMARY;
bool bmpAvailable = false;
//SCK (SCL Pin)	  - GPIO 22
//SDI (SDA pin)	  - GPIO 21

EspMQTTClient mqttClient(
  WIFI_SSID,
  WIFI_PASSWORD,
  MQTT_BROKER,
  "ESP32SensorHub"
);

// ================= Global ====================

struct MainData {
  float temperature;
  float humidity;
  float light;
  float pressure;
  float altitude;
};

// Define struct globally for SHT41 data
struct SHT41Data {
  float temperature;
  float humidity;
};

// Define struct globally for AHT20 data
struct AHT20Data {
  float temperature;
  float humidity;
};

// Define struct globally for BH1750 data
struct BH1750Data{
  float light;
};

// Define struct globally for BMP280 data
struct BMP280Data{
  float temperature;
  float pressure; 
  float altitude;
};

uint8_t displayMode = 0;          // 0 = Main, 1 = SHT41, 2 = AHT20, 3 = BH1750, 4 = BMP280
const uint8_t MAX_MODES = 5;

// Buttons
#define activateDisplayButton 34
#define changeDisplayInformation 33

#define WDT_TIMEOUT_MS 30000   // reboot if loop() doesn't run for 30 s
const unsigned long MAX_DISCONNECTED_MS = 5UL * 60 * 1000;   // 5 minutes
unsigned long lastConnectedMillis = 0;

// Define millis delay globally
unsigned long sensorReadDelay = 5000;
unsigned long previousMillis = 0;
bool newSensorData = false;  // Tracks if new sensor data is available
bool currentDisplayState = false;  // Tracks if display is currently active

#define MQTT_STATUS_TOPIC "home/hub/status"
#define OTA_HOSTNAME      "ESP32SensorHub"

bool otaInitialized = false;
int lastOtaBucket = -1;

MainData lastMainData = {NAN, NAN, NAN, NAN, NAN};
SHT41Data lastSHT41Data = {NAN, NAN};
AHT20Data lastAHT20Data = {NAN, NAN};
BH1750Data lastBH1750Data = {NAN};
BMP280Data lastBMP280Data = {NAN, NAN, NAN};

void onConnectionEstablished() {
  Serial.println("MQTT broker connected");
  mqttClient.publish(MQTT_STATUS_TOPIC, "online", true);   // retained
}

String getTimestamp() {
  time_t now;
  time(&now);
  if (now < 1700000000) return "";        // NTP not synced yet

  now += NTP_UTC_OFFSET_SEC;              // shift to local time
  struct tm timeinfo;
  gmtime_r(&now, &timeinfo);
  char buf[25];
  strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &timeinfo);

  int offsetMin = NTP_UTC_OFFSET_SEC / 60;
  char tz[8];
  snprintf(tz, sizeof(tz), "%c%02d:%02d",
           offsetMin < 0 ? '-' : '+', abs(offsetMin) / 60, abs(offsetMin) % 60);
  return String(buf) + tz;                // e.g. 2026-10-19T14:30:00-03:00
}

String jsonNumber(float value, int decimals) {
  return isnan(value) ? "null" : String(value, decimals);
}

void publishSensorData() {
  if (!mqttClient.isConnected()) return;

  String timestamp = getTimestamp();
  if (timestamp == "") {
    Serial.println("Skipping publish: waiting for NTP sync");
    return;
  }

    String payload = "{";
  payload += "\"timestamp\":\"" + timestamp + "\",";
  payload += "\"temperature\":" + jsonNumber(lastMainData.temperature, 1) + ",";
  payload += "\"humidity\":"    + jsonNumber(lastMainData.humidity, 1) + ",";
  payload += "\"light\":"       + jsonNumber(lastMainData.light, 1) + ",";
  payload += "\"pressure\":"    + jsonNumber(lastMainData.pressure / 100.0F, 2) + ",";
  payload += "\"altitude\":"    + jsonNumber(lastMainData.altitude, 1);
  payload += "}";

  mqttClient.publish(MQTT_TOPIC, payload);
  Serial.println("MQTT published: " + payload);
}

const char* resetReasonName(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:  return "power on";
    case ESP_RST_SW:       return "software restart";
    case ESP_RST_PANIC:    return "crash (panic)";
    case ESP_RST_INT_WDT:  return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT:      return "other watchdog";
    case ESP_RST_BROWNOUT: return "brownout (power dip)";
    case ESP_RST_EXT:      return "reset button/pin";
    default:               return "other";
  }
}

bool initBMP280() {
  if (bmp.begin(BMP280_ADDR_PRIMARY)) {
    bmpAddress = BMP280_ADDR_PRIMARY;
  } else if (bmp.begin(BMP280_ADDR_SECONDARY)) {
    bmpAddress = BMP280_ADDR_SECONDARY;
  } else {
    return false;
  }

  bmp.setSampling(Adafruit_BMP280::MODE_NORMAL,
                  Adafruit_BMP280::SAMPLING_X2,
                  Adafruit_BMP280::SAMPLING_X16,
                  Adafruit_BMP280::FILTER_X16,
                  Adafruit_BMP280::STANDBY_MS_500);
  delay(50);   // allow first conversion to complete after init/replug
  return true;
}

void setupOTA() {
  ArduinoOTA.setHostname(OTA_HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASSWORD);

  ArduinoOTA.onStart([]() {
    esp_task_wdt_reset();
    lastConnectedMillis = millis();
    lastOtaBucket = -1;
    Serial.println(F("OTA update starting..."));
    if (currentDisplayState) {
      tft.fillScreen(ST77XX_BLACK);
      tft.setCursor(20, 100);
      tft.setTextColor(ST77XX_YELLOW);
      tft.setTextSize(2);
      tft.println("OTA Updating...");
    }
  });

  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    esp_task_wdt_reset();
    lastConnectedMillis = millis();

    int percent = (total > 0) ? (int)((progress * 100UL) / total) : 0;
    int bucket = percent / 10;
    if (bucket != lastOtaBucket) {   // log every 10% (keeps 9600-baud Serial fast)
      lastOtaBucket = bucket;
      Serial.print(F("OTA progress: "));
      Serial.print(percent);
      Serial.println('%');
    }
  });

  ArduinoOTA.onEnd([]() {
    esp_task_wdt_reset();
    Serial.println(F("OTA update complete, rebooting..."));
  });

  ArduinoOTA.onError([](ota_error_t error) {
    Serial.print(F("OTA error: "));
    switch (error) {
      case OTA_AUTH_ERROR:    Serial.println(F("Auth failed"));    break;
      case OTA_BEGIN_ERROR:   Serial.println(F("Begin failed"));   break;
      case OTA_CONNECT_ERROR: Serial.println(F("Connect failed")); break;
      case OTA_RECEIVE_ERROR: Serial.println(F("Receive failed")); break;
      case OTA_END_ERROR:     Serial.println(F("End failed"));     break;
      default:                Serial.println(F("Unknown"));        break;
    }
    if (currentDisplayState) {
      tftPrintCurrentPage();
    }
  });

  ArduinoOTA.begin();
  Serial.print(F("OTA ready at "));
  Serial.print(WiFi.localIP());
  Serial.print(F(" ("));
  Serial.print(OTA_HOSTNAME);
  Serial.println(F(".local)"));
}

void setup(void) {

  Serial.begin(9600);
  Serial.print(F("Reset reason: "));
  Serial.println(resetReasonName(esp_reset_reason()));
  // Broker publishes "offline" (retained) if the hub disappears
  mqttClient.enableLastWillMessage(MQTT_STATUS_TOPIC, "offline", true);
  Serial.print(F("Starting system..."));

  //Button 
  pinMode(activateDisplayButton, INPUT);// GPIO34 = input-only, no internal pull resistors: needs external 10k pull-down
  pinMode(changeDisplayInformation, INPUT);// GPIO33 supports internal pull-down


  // TFT
  tft.init(240, 280);
  tft.fillScreen(ST77XX_BLACK);
  tft.setRotation(2);

  // I2C devices
  Wire.begin();

  // SHT41 (primary temp/humidity)
  shtAvailable = sht4.begin(&Wire);
  if (!shtAvailable) {
    Serial.println(F("Could not find a valid SHT41 sensor! Continuing without it."));
  }
  else {
    sht4.setPrecision(SHT4X_HIGH_PRECISION);
    sht4.setHeater(SHT4X_NO_HEATER);
  }

  // AHT20 (fallback temp/humidity)
  ahtAvailable = aht.begin(&Wire);
  if (!ahtAvailable) {
    Serial.println(F("Could not find a valid AHT20 sensor! Continuing without it."));
  }

  configTime(NTP_UTC_OFFSET_SEC, 0, "pool.ntp.org");
  Serial.println("Waiting for NTP sync...");

  // BH1750
  lightMeter.begin();

  // BMP280 (tries 0x77 first, then 0x76)
  bmpAvailable = initBMP280();
  if (!bmpAvailable) {
    Serial.println(F("Could not find a valid BMP280 sensor! Continuing without it."));
  } 
  else {
    Serial.print(F("BMP280 found at 0x"));
    Serial.println(bmpAddress, HEX);
  }
  
  //Initial Sensor read
  updateIndividualSensorData();
  newSensorData = true;  // Flag initial data

  // Watchdog: reboot if loop() stops running (keep Core 0 idle task watched too)
  esp_task_wdt_config_t wdtConfig = {
    .timeout_ms = WDT_TIMEOUT_MS,
    .idle_core_mask = (1 << 0),
    .trigger_panic = true,
  };
  if (esp_task_wdt_reconfigure(&wdtConfig) == ESP_ERR_INVALID_STATE) {
    esp_task_wdt_init(&wdtConfig);          // fallback if TWDT wasn't started by the core
  }
  if (esp_task_wdt_status(NULL) == ESP_ERR_NOT_FOUND) {
    esp_task_wdt_add(NULL);                 // watch the task running loop()
  }

}

void loop() {
  esp_task_wdt_reset();   // "still alive"
  mqttClient.loop();

  // Start OTA once Wi-Fi connects (works even if MQTT broker is unreachable)
  if (!otaInitialized && mqttClient.isWifiConnected()) {
    setupOTA();
    otaInitialized = true;
  }
  if (otaInitialized) {
    ArduinoOTA.handle();
  }

  // Reboot if MQTT has been down for too long
  if (mqttClient.isConnected()) {
    lastConnectedMillis = millis();
  } else if (millis() - lastConnectedMillis > MAX_DISCONNECTED_MS) {
    Serial.println("MQTT disconnected for 5 minutes, restarting...");
    ESP.restart();
  }

  unsigned long currentMillis = millis();

  // ---- read sensors on a fixed interval ----
  if(currentMillis-previousMillis >= sensorReadDelay){
    previousMillis = currentMillis;
    updateIndividualSensorData();
    publishSensorData(); 
    newSensorData = true;
  }

  // ---- BUTTON 1: activate / deactivate display ----
  if (checkButtonPress()) {
    currentDisplayState = !currentDisplayState;
    if (currentDisplayState) {
      displayMode = 0;
      tftPrintCurrentPage();
      serialPrintSensorData();
    } 
    else {
      tftBlankDisplay();
    }
  }

  // ---- BUTTON 2: change information page ----
  if (currentDisplayState && checkChangeButtonPress()) {
    displayMode = (displayMode + 1) % MAX_MODES;
    tftPrintCurrentPage();
  }

  // ---- refresh display only when new sensor data arrives ----
  if (currentDisplayState && newSensorData) {
    tftPrintCurrentPage();
    serialPrintSensorData();
    newSensorData = false;
  }
}

void updateIndividualSensorData(){
  lastSHT41Data = readSHT41Data();
  lastAHT20Data = readAHT20Data();
  lastBH1750Data = readBH1750Data();
  lastBMP280Data = readBMP280Data();
  updateMainData();
}

void updateMainData(){
  // Temperature priority: SHT41 (primary) -> AHT20 (fallback) -> BMP280 (last resort)
  if (!isnan(lastSHT41Data.temperature)) {
    lastMainData.temperature = lastSHT41Data.temperature;
  } 
  else if (!isnan(lastAHT20Data.temperature)) {
    lastMainData.temperature = lastAHT20Data.temperature;
  } 
  else {
    lastMainData.temperature = lastBMP280Data.temperature;   // may still be NAN if all failed
  }

  // Humidity priority: SHT41 (primary) -> AHT20 (fallback)
  if (!isnan(lastSHT41Data.humidity)) {
    lastMainData.humidity = lastSHT41Data.humidity;
  } 
  else {
    lastMainData.humidity = lastAHT20Data.humidity;          // may still be NAN if both failed
  }

  lastMainData.light = lastBH1750Data.light;
  lastMainData.pressure = lastBMP280Data.pressure;
  lastMainData.altitude = lastBMP280Data.altitude;
}

bool checkButtonPress() {
  static bool lastStableState = LOW;       // Last stable state
  static bool lastReading = LOW;           // Last raw reading
  static unsigned long lastDebounceTime = 0;
  const unsigned long debounceDelay = 50;  // Short enough to catch quick taps

  bool currentReading = digitalRead(activateDisplayButton);

  // If the state changed since the last reading, reset the timer
  if (currentReading != lastReading) {
    lastDebounceTime = millis();
  }

  // Enough time has passed and the reading differs from the last stable state
  if ((millis() - lastDebounceTime) > debounceDelay) {
    if (currentReading != lastStableState) {
      lastStableState = currentReading;

      // Detect rising edge (LOW -> HIGH)
      if (lastStableState == HIGH) {
        return true;
      }
    }
  }

  lastReading = currentReading;
  return false;
}

bool checkChangeButtonPress() {
  static bool lastStableState = LOW;
  static bool lastReading     = LOW;
  static unsigned long lastDebounceTime = 0;
  const unsigned long debounceDelay = 50;

  bool currentReading = digitalRead(changeDisplayInformation);

  if (currentReading != lastReading) {
    lastDebounceTime = millis();
  }

  if ((millis() - lastDebounceTime) > debounceDelay) {
    if (currentReading != lastStableState) {
      lastStableState = currentReading;
      if (lastStableState == HIGH) {          // rising edge
        return true;
      }
    }
  }
  lastReading = currentReading;
  return false;
}

void tftPrintCurrentPage() {
  tftPrintDisplayHeader();          // common header for every mode
  switch (displayMode) {
    case 0:  
      tftPrintMainSensorData(); 
      break;
    case 1:  
      tftPrintSHT41Data();      
      break;
    case 2:
      tftPrintAHT20Data();
      break;
    case 3:  
      tftPrintBH1750Data();     
      break;
    case 4:  
      tftPrintBMP280Data();     
      break;
  }
}

SHT41Data readSHT41Data(){
  SHT41Data data;
  data.temperature = NAN;
  data.humidity = NAN;

  if (!shtAvailable) {
    // Retry in case the sensor was connected after boot
    shtAvailable = sht4.begin(&Wire);
    if (!shtAvailable) {
      Serial.println("SHT41 not found, skipping temperature and humidity");
      return data;
    }
    sht4.setPrecision(SHT4X_HIGH_PRECISION);
    sht4.setHeater(SHT4X_NO_HEATER);
  }

  sensors_event_t humidEvent;
  sensors_event_t tempEvent;
  if (!sht4.getEvent(&humidEvent, &tempEvent) ||
      isnan(tempEvent.temperature) || isnan(humidEvent.relative_humidity)) {
    Serial.println("Error reading SHT41 temperature and humidity data");
    shtAvailable = false;
    return data;
  }

  data.temperature = tempEvent.temperature;
  data.humidity = humidEvent.relative_humidity;
  return data;
}

AHT20Data readAHT20Data(){
  AHT20Data data;
  data.temperature = NAN;
  data.humidity = NAN;

  if (!ahtAvailable) {
    // Retry in case the sensor was connected after boot
    ahtAvailable = aht.begin(&Wire);
    if (!ahtAvailable) {
      Serial.println("AHT20 not found, skipping fallback temperature and humidity");
      return data;
    }
  }

  sensors_event_t humidEvent;
  sensors_event_t tempEvent;
  if (!aht.getEvent(&humidEvent, &tempEvent) ||
      isnan(tempEvent.temperature) || isnan(humidEvent.relative_humidity)) {
    Serial.println("Error reading AHT20 temperature and humidity data");
    ahtAvailable = false;
    return data;
  }

  data.temperature = tempEvent.temperature;
  data.humidity = humidEvent.relative_humidity;
  return data;
}

BH1750Data readBH1750Data(){
  float lightData = lightMeter.readLightLevel();
  BH1750Data data;
  if (lightData < 0) {
    Serial.println("Error reading BH1750 light data");
    data.light = NAN;
    return data;

  } 
  data.light = lightData;

  return data;
}

BMP280Data readBMP280Data(){
  BMP280Data data;
  data.temperature = NAN;
  data.pressure = NAN;
  data.altitude = NAN;

  if (!bmpAvailable) {
    // Retry in case the sensor was connected after boot
    bmpAvailable = initBMP280();
    if (!bmpAvailable) {
      Serial.println("BMP280 not found, skipping pressure and altitude");
      return data;
    }
  }

  // Verify the sensor still ACKs on I2C so a loose wire doesn't return stale/bogus readings
  Wire.beginTransmission(bmpAddress);
  if (Wire.endTransmission() != 0) {
    Serial.println("Error reading BMP280 data (I2C disconnected)");
    bmpAvailable = false;
    return data;
  }

  float temperature = bmp.readTemperature();
  float pressure = bmp.readPressure();
  float altitude = bmp.readAltitude(1013.25);

  if (isnan(temperature) || isnan(pressure) || pressure <= 0) {
    Serial.println("Error reading BMP280 pressure and altitude data");
    bmpAvailable = false;
    return data;
  }

  data.temperature = temperature;
  data.pressure = pressure;
  data.altitude = altitude;
  return data;
}

void tftPrintDisplayHeader(){
  tft.setTextWrap(false);
  tft.fillScreen(ST77XX_BLACK);
  tft.setCursor(70, 0);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(2);
  tft.println("Sensor Data");

  // Green = MQTT connected, Red = disconnected
  uint16_t dotColor = mqttClient.isConnected() ? ST77XX_GREEN : ST77XX_RED;
  tft.fillCircle(60, 8, 5, dotColor);
}

void tftBlankDisplay(){
  tft.fillScreen(ST77XX_BLACK);
}

void serialPrintSensorData(){
  Serial.print("Temperature: ");
  Serial.print(lastMainData.temperature);
  Serial.println(" *C");

  Serial.print("Humidity: ");
  Serial.print(lastMainData.humidity);
  Serial.println("%");

  Serial.print("Light: ");
  Serial.print(lastMainData.light);
  Serial.println("lx");

  Serial.print("Pressure: ");
  Serial.print(lastMainData.pressure);
  Serial.println(" Pa");

  Serial.print("Altitude: ");
  Serial.print(lastMainData.altitude);
  Serial.println(" m");
}

void tftPrintMainSensorData() {
  tft.setTextWrap(false);
  tft.setCursor(0, 35);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(2);

  tft.print("Temp.: ");
  tft.print(lastMainData.temperature);  
  tft.println(" *C");
  
  tft.print("Humid.: ");
  tft.print(lastMainData.humidity);
  tft.println(" %");

  tft.print("Light: ");
  tft.print(lastMainData.light);
  tft.println(" lx");

  tft.print("Press.: ");
  tft.print(lastMainData.pressure/100.0F);
  tft.println(" hPa");

  tft.print("Alt.: ");
  tft.print(lastMainData.altitude);
  tft.println(" m");
}

void tftPrintSHT41Data(){
  tft.setTextWrap(false);
  tft.setCursor(0, 35);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(2);

  tft.println("SHT41 Sensor");

  tft.print("Temp.: ");
  tft.print(lastSHT41Data.temperature);  
  tft.println(" *C");
  
  tft.print("Humid.: ");
  tft.print(lastSHT41Data.humidity);
  tft.println(" %");
}

void tftPrintAHT20Data(){
  tft.setTextWrap(false);
  tft.setCursor(0, 35);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(2);

  tft.println("AHT20 Sensor");

  tft.print("Temp.: ");
  tft.print(lastAHT20Data.temperature);  
  tft.println(" *C");
  
  tft.print("Humid.: ");
  tft.print(lastAHT20Data.humidity);
  tft.println(" %");
}

void tftPrintBH1750Data(){
  tft.setTextWrap(false);
  tft.setCursor(0, 35);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(2);

  tft.println("BH1750 Sensor");

  tft.print("Light.: ");
  tft.print(lastBH1750Data.light);  
  tft.println(" lx");
}

void tftPrintBMP280Data(){
  tft.setTextWrap(false);
  tft.setCursor(0, 35);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(2);

  tft.println("BMP280 Sensor");

  tft.print("Temp.: ");
  tft.print(lastBMP280Data.temperature);  
  tft.println(" *C");

  tft.print("Press.: ");
  tft.print(lastBMP280Data.pressure/100.0F);
  tft.println(" hPa");

  tft.print("Alt.: ");
  tft.print(lastBMP280Data.altitude);
  tft.println(" m");
}