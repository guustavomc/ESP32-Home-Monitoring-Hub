# ESP32 Home Monitoring Hub

The ESP32 Home Monitoring Hub is a versatile IoT project that leverages the ESP32 microcontroller to monitor environmental parameters such as temperature, humidity, pressure, and light intensity. It integrates multiple sensors and a display to provide real-time data visualization, making it ideal for home automation, environmental monitoring, or educational purposes.

## Table of Contents
- [Features](#features)
- [Hardware Requirements](#hardware-requirements)
- [Software Requirements](#software-requirements)
- [Installation](#installation)
- [Wiring](#wiring)
- [Usage](#usage)
- [Libraries Used](#libraries-used)
- [Code examples](#code-examples)
- [Next Steps](#next-steps)
- [Contributing](#contributing)
- [License](#license)

## Features
- Real-time monitoring of temperature, humidity, atmospheric pressure, and light intensity.
- Visual display of sensor data on an ST7789 TFT screen.
- Publishes sensor readings as JSON over MQTT (Wi-Fi), with NTP timestamps.
- Keeps running when a sensor fails: missing readings are sent as `null`.
- Reports its online/offline status over MQTT, and recovers on its own: a watchdog reboots it if the firmware hangs or MQTT stays disconnected.
- Supports Over-The-Air (OTA) firmware updates over Wi-Fi directly from the Arduino IDE.
- Easy-to-use interface for home monitoring applications.
- Modular design supporting multiple sensors.
- Low-power operation suitable for continuous monitoring.

## Hardware Requirements
- **ESP32 Development Board** (e.g., ESP32-WROOM-32)
- **SHT41 Sensor** (I2C, primary temperature and humidity)
- **AHT20 + BMP280 Sensor** (I2C, atmospheric pressure, altitude, and fallback temperature/humidity)
- **BH1750 Sensor** (for light intensity)
- **ST7789 TFT Display** (240x280 SPI TFT display)
- Jumper wires
- 2 Push Buttons
- 2 × 10kΩ resistors (pull-downs for the buttons)
- Breadboard or custom PCB
- USB cable for programming and power
- **MQTT broker** on your network (e.g., Mosquitto on a Raspberry Pi) to receive the data

## Software Requirements
- **Arduino IDE** or **PlatformIO** for programming the ESP32
- ESP32 board support package installed in the Arduino IDE
- Required libraries (listed below)

## Installation
1. **Set up the Arduino IDE**:
   - Install the Arduino IDE from [arduino.cc](https://www.arduino.cc/en/software).
   - Add ESP32 board support by following the [ESP32 Arduino setup guide](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html) and [Installing the ESP32 Board in Arduino IDE 2](https://randomnerdtutorials.com/installing-esp32-arduino-ide-2-0/).

2. **Install the required libraries**:
   - Open the Arduino IDE Library Manager and install the following libraries:
     - `Adafruit_Sensor`
     - `Adafruit SHT4x Library`
     - `Adafruit AHTX0`
     - `Adafruit_BMP280_Library`
     - `BH1750`
     - `Adafruit_ST7735_Library`
     - `EspMQTTClient`
   - Alternatively, download them from the links in the [Libraries Used](#libraries-used) section and add them manually.

3. **Clone the repository**:
   ```bash
   git clone https://github.com/guustavomc/ESP32-Home-Monitoring-Hub.git
   ```

4. **Create `src/main/config.h`** (it is gitignored, since it holds your credentials):
   ```cpp
   #pragma once

   // Wi-Fi credentials
   #define WIFI_SSID     "your-wifi-name"
   #define WIFI_PASSWORD "your-wifi-password"

   // MQTT broker: your Raspberry Pi's local IP
   #define MQTT_BROKER   "192.168.1.100"
   #define MQTT_TOPIC    "home/sensors"

   // NTP: UTC offset in seconds (e.g. -10800 for BRT/GMT-3)
   #define NTP_UTC_OFFSET_SEC -10800

   // OTA: password required to flash new firmware over Wi-Fi
   #define OTA_PASSWORD  "your-ota-password"
   ```

5. **Upload the code**:
   - Open the main sketch `src/main/main.ino` in the Arduino IDE.
   - Connect your ESP32 to your computer via USB.
   - Select the appropriate board and port in the Arduino IDE.
   - Upload the code to the ESP32.

## Wiring
Below is a general wiring guide for connecting the sensors and display to the ESP32. Adjust pin assignments based on your specific code configuration.

<img src="component-integration-tests\4-Sensor-Station-Interface-Control\breadboard-circuit.jpg" alt="Breadboard Circuit">

| Component       | ESP32 Pin | Notes                              |
|-----------------|-----------|------------------------------------|
| SHT41 (SDA)     | GPIO 21   | I2C SDA (shared I2C bus, address 0x44) |
| SHT41 (SCL)     | GPIO 22   | I2C SCL (shared I2C bus)           |
| AHT20 + BMP280 (SDA) | GPIO 21 | I2C SDA (shared I2C bus; AHT20 at 0x38, BMP280 at 0x77 or 0x76) |
| AHT20 + BMP280 (SCL) | GPIO 22 | I2C SCL (shared I2C bus)      |
| BH1750 (SDA)    | GPIO 21   | I2C SDA (shared I2C bus)           |
| BH1750 (SCL)    | GPIO 22   | I2C SCL (shared I2C bus)           |
| ST7789 (TFT_CS) | GPIO 14   | Chip Select                        |
| ST7789 (DC)     | GPIO 32   | Data/Command                       |
| ST7789 (RST)    | GPIO 15   | Reset                              |
| ST7789 (SCL)    | GPIO 18   | SPI Clock                          |
| ST7789 (SDA)    | GPIO 23   | SPI MOSI                           |
| On/Off Button   | GPIO 34   | Activate or deactivate display; 10kΩ pull-down to GND |
| Change Info Button | GPIO 33 | Change sensor data on display; 10kΩ pull-down to GND |


**Notes**:
- Ensure a common ground (GND) for all components.
- The I2C sensors (SHT41, AHT20 + BMP280, BH1750) run on 3.3V and share GPIO 21 (SDA) and GPIO 22 (SCL).
- Power the sensors and display with 3.3V or 5V as per their specifications.
- Verify pin assignments in the code before wiring.
- Wire each button between 3.3V and its GPIO, with a 10kΩ resistor from that GPIO to GND. Without it the pin floats when the button is released and presses are missed (GPIO 34 has no internal pull resistors, so the external one is required).

## Usage
1. Power the ESP32 via USB or an external power source.
2. The ST7789 display will show real-time data from the connected sensors:
   - **Temperature** and **Humidity** from the SHT41 (primary), falling back to the AHT20 (and BMP280 for temperature as a last resort) if the SHT41 is unavailable.
   - **Atmospheric Pressure** and **Altitude** from the BMP280.
   - **Light Intensity** (in lux) from the BH1750.
3. Button connected to GPIO 34 will switch On and Off the display.
4. Button connected to GPIO 33 will alter from data summary to specific sensor data (Main, SHT41, AHT20, BH1750, BMP280).
5. The dot next to the display header shows the MQTT connection: green = connected, red = disconnected.
6. Every 5 seconds the readings are published to `MQTT_TOPIC`, once NTP has synced:
   ```json
   {"timestamp":"2026-10-19T14:30:00-03:00","temperature":23.4,"humidity":55.0,"light":312.5,"pressure":1013.25,"altitude":12.3}
   ```
   Temperature uses SHT41 → AHT20 → BMP280 priority and humidity uses SHT41 → AHT20 priority; pressure is in hPa, and any reading whose sensors all failed is sent as `null`.
7. The hub's status is published to `home/hub/status` as a retained message: `online` when it connects, and `offline` from the broker (MQTT last will) about 20–25 s after the hub disappears. To watch it:
   ```bash
   docker compose exec mosquitto mosquitto_sub -t home/hub/status -v
   ```
8. **Auto-recovery:**
   - A hardware watchdog reboots the ESP32 if `loop()` stops running for 30 s.
   - If MQTT stays disconnected for 5 minutes, the hub restarts itself.
   - At boot, the Serial Monitor prints the reason for the last restart (e.g. `Reset reason: brownout (power dip)`), which helps diagnose dropouts. A brownout usually points to a weak USB cable or power supply.
9. **OTA updates:**
   - Flash the OTA-enabled firmware once over USB (using an OTA-capable partition scheme such as Arduino IDE's default `Default 4MB with spiffs`).
   - For future updates, make sure your computer and the ESP32 are on the same Wi-Fi network, pick the network port (`ESP32SensorHub at <IP>`) under **Tools → Port** in the Arduino IDE, click **Upload**, and enter `OTA_PASSWORD`.
   - OTA starts as soon as Wi-Fi connects (even if the MQTT broker is unreachable), and resets the watchdog during upload so slow transfers don't trigger a reboot.

## Libraries Used
The project relies on the following open-source libraries:
- [Adafruit_Sensor](https://github.com/adafruit/Adafruit_Sensor) - Base library for Adafruit sensors
- [Adafruit_SHT4X](https://github.com/adafruit/Adafruit_SHT4X) - For the SHT41 temperature and humidity sensor
- [Adafruit_AHTX0](https://github.com/adafruit/Adafruit_AHTX0) - For the AHT20 fallback temperature and humidity sensor
- [Adafruit_BMP280_Library](https://github.com/adafruit/Adafruit_BMP280_Library) - For BMP280 pressure sensor
- [BH1750](https://github.com/claws/BH1750) - For BH1750 light sensor
- [Adafruit_ST7735_Library](https://github.com/adafruit/Adafruit-ST7735-Library) - ST77xx driver, used for the ST7789 TFT display
- [EspMQTTClient](https://github.com/plapointe6/EspMQTTClient) - For MQTT Client

## Code Examples
The project used as a base multiple example projects from the community, examples used for each component:
- [Display ST7789](https://github.com/adafruit/Adafruit-ST7735-Library/blob/master/examples/graphicstest_st7789/graphicstest_st7789.ino) - Display example
- [Sensor BH1750](https://randomnerdtutorials.com/esp32-bh1750-ambient-light-sensor/) - For BH1750 sensors
- [Sensor BMP280](https://circuitdigest.com/microcontroller-projects/interfacing-bmp280-sensor-with-arduino) - For BMP280 sensor
- [Sensor SHT41](https://randomnerdtutorials.com/esp32-sht41-temperature-humidity-arduino/) - For SHT41 sensor
- [Sensor AHT20](https://github.com/adafruit/Adafruit_AHTX0) - For AHT20 sensor (on the AHT20 + BMP280 combo board)
- [Sensor PIR Motion](https://randomnerdtutorials.com/arduino-with-pir-motion-sensor/) - For PIR Motion Sensor
- [MQTT Client](https://github.com/plapointe6/EspMQTTClient/blob/master/examples/SimpleMQTTClient/SimpleMQTTClient.ino) - For MQTT

## Next Steps
The following features are planned to enhance the ESP32 Home Monitoring Hub:
- ~~**Sharing Sensor Data to a Separate Server**~~: Done. Readings are published over MQTT using [EspMQTTClient](https://github.com/plapointe6/EspMQTTClient).
- ~~**Server side**~~: Done in [Home-Monitoring-Hub-Backend](https://github.com/guustavomc/Home-Monitoring-Hub-Backend): Mosquitto, a Spring Boot service that saves readings to PostgreSQL, and a REST API. Grafana and the move to a Raspberry Pi are tracked in its roadmap.
- ~~**DHT11 reliability**~~: Done. The DHT11 kept failing to read humidity, so it was replaced by an SHT41 on the I2C bus.
- ~~**Online/offline status**~~: Done. Retained `online` / `offline` (MQTT last will) on `home/hub/status`. Storing it in the backend and showing it in Grafana is tracked in the backend roadmap.
- ~~**Watchdog / auto-recovery**~~: Done. A hardware watchdog (30 s), a reboot after 5 minutes without MQTT, and the reset reason printed at boot.
- **Point to the Raspberry Pi**: change `MQTT_BROKER` to the Pi's IP once the backend stack moves there.
- **PIR motion sensor**: wake the display and log room occupancy.
- **Alerts**: notifications when readings cross thresholds (e.g., high humidity).
- ~~**OTA updates**~~: Done. Supports password-protected `ArduinoOTA` firmware updates over Wi-Fi with watchdog handling.

## Contributing
Contributions are welcome! To contribute:
1. Fork the repository.
2. Create a new branch (`git checkout -b feature/your-feature`).
3. Make your changes and commit (`git commit -m "Add your feature"`).
4. Push to the branch (`git push origin feature/your-feature`).
5. Open a Pull Request.

Please ensure your code follows the project's coding style and includes appropriate documentation.
