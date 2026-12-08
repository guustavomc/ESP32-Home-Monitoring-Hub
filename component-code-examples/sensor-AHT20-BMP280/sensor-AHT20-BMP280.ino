// Based on the Adafruit AHTX0 and BMP280 examples:
// https://github.com/adafruit/Adafruit_AHTX0
// https://github.com/adafruit/Adafruit_BMP280_Library

/*
  Reads temperature and humidity from an AHT20 (I2C, address 0x38) and
  pressure/temperature/altitude from a BMP280 (I2C, address 0x77 or 0x76)
  on an AHT20 + BMP280 combo module every 2 seconds.
  Wiring: VIN -> 3.3V, GND -> GND, SDA -> GPIO 21, SCL -> GPIO 22
*/

#include <Wire.h>
#include <Adafruit_AHTX0.h>
#include <Adafruit_BMP280.h>

#define BMP280_ADDR_PRIMARY   0x77
#define BMP280_ADDR_SECONDARY 0x76

Adafruit_AHTX0 aht;
Adafruit_BMP280 bmp;

void setup() {
  Serial.begin(9600);
  Wire.begin();

  if (!aht.begin(&Wire)) {
    Serial.println(F("Could not find AHT20 sensor, check wiring"));
    while (1) delay(10);
  }
  Serial.println(F("AHT20 found at 0x38"));

  uint8_t bmpAddr = BMP280_ADDR_PRIMARY;
  if (!bmp.begin(BMP280_ADDR_PRIMARY)) {
    bmpAddr = BMP280_ADDR_SECONDARY;
    if (!bmp.begin(BMP280_ADDR_SECONDARY)) {
      Serial.println(F("Could not find BMP280 sensor at 0x77 or 0x76, check wiring"));
      while (1) delay(10);
    }
  }
  Serial.print(F("BMP280 found at 0x"));
  Serial.println(bmpAddr, HEX);

  bmp.setSampling(Adafruit_BMP280::MODE_NORMAL,
                  Adafruit_BMP280::SAMPLING_X2,
                  Adafruit_BMP280::SAMPLING_X16,
                  Adafruit_BMP280::FILTER_X16,
                  Adafruit_BMP280::STANDBY_MS_500);
}

void loop() {
  sensors_event_t humidity, temp;
  if (aht.getEvent(&humidity, &temp)) {
    Serial.print(F("AHT20 Temperature: "));
    Serial.print(temp.temperature);
    Serial.println(F(" *C"));
    Serial.print(F("AHT20 Humidity: "));
    Serial.print(humidity.relative_humidity);
    Serial.println(F(" %"));
  } else {
    Serial.println(F("Error reading AHT20"));
  }

  Serial.print(F("BMP280 Temperature: "));
  Serial.print(bmp.readTemperature());
  Serial.println(F(" *C"));

  Serial.print(F("BMP280 Pressure: "));
  Serial.print(bmp.readPressure() / 100.0F);
  Serial.println(F(" hPa"));

  Serial.print(F("BMP280 Approx altitude: "));
  Serial.print(bmp.readAltitude(1013.25));
  Serial.println(F(" m"));

  Serial.println();
  delay(2000);
}
