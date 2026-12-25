# ESP32 Smart Digital Clock

An IoT-based Smart Digital Clock powered by ESP32, featuring a custom WS2812B RGB LED display, automatic Islamic prayer timings, real-time clock synchronization, weather information, environmental monitoring, buzzer alerts, and a responsive web dashboard.

## Overview

The ESP32 Smart Digital Clock is a custom-built IoT clock designed to display the current time, date, temperature, humidity, and daily Islamic prayer timings.

The project combines embedded electronics, addressable RGB LEDs, Wi-Fi connectivity, real-time clock synchronization, environmental sensors, and a responsive web-based control panel into one integrated system.

It provides automatic prayer timing updates, online weather information, automatic brightness adjustment, hourly chimes, and configurable display settings.

## Features

### Digital LED Display
- Custom 4-digit WS2812B LED display.
- Individually addressable RGB LEDs.
- Configurable LED colors.
- Adjustable display brightness.
- Automatic brightness control using an LDR sensor.
- 12-hour and 24-hour time formats.
- Time, date, year, and weekday display.

### Prayer Timings
- Automatic prayer timing updates through the AlAdhan API.
- Supports Fajr, Dhuhr, Asr, Maghrib, and Isha.
- Karachi calculation method.
- Hanafi Asr calculation.
- Manual prayer timing configuration through the web dashboard.
- Prayer-time reminders using buzzer alerts.

### Clock and Time Synchronization
- DS3231 Real-Time Clock (RTC) module.
- Automatic time synchronization through NTP.
- Internet-independent timekeeping using the RTC.
- Software clock fallback.
- Automatic RTC synchronization when internet connectivity is available.

### Weather and Environmental Monitoring
- DHT22 temperature and humidity sensor.
- LDR-based ambient light detection.
- Automatic approximate city detection using IP-API.
- Outdoor temperature information.
- Sunrise and sunset timings.
- Automatic display brightness adjustment based on ambient light.

### Buzzer Alerts
- Prayer-time notifications.
- Hourly chime.
- Button feedback sounds.
- Differential two-pin buzzer output using ESP32 LEDC PWM.
- Independent buzzer output connections through GPIO 25 and GPIO 26.
- Dashboard buzzer testing.

### Web Dashboard
- Responsive desktop and mobile interface.
- Live clock and prayer information.
- LED color selection.
- Brightness adjustment.
- Automatic brightness control.
- 12-hour and 24-hour format selection.
- Prayer timing configuration.
- Buzzer testing.
- Settings saved using ESP32 Preferences.

---

## Hardware Components

| Component | Specification | Purpose |
|---|---|---|
| ESP32 | 30-pin development board | Main controller |
| WS2812B LED Strip | 5V addressable RGB LEDs | Digital clock display |
| DS3231 | RTC module | Real-time clock |
| DHT22 | Temperature and humidity sensor | Environmental monitoring |
| LDR | Two-pin photoresistor | Automatic brightness |
| Resistor | 10KΩ | LDR voltage divider |
| Resistor | 330Ω | General-purpose circuit resistor |
| Passive Buzzer | Two-pin | Audio notifications |
| Push Buttons | Two buttons | Display controls |
| Capacitor | 1000µF, 50V | LED power supply filtering |
| SMPS | Regulated 5V supply | LED power source |
| Breadboard | Prototype board | Circuit connections |
| Jumper Wires | Connecting wires | Hardware interconnections |

## Pin Configuration

The following GPIO configuration is used in the working project.

| Component | ESP32 GPIO | Function |
|---|---:|---|
| WS2812B LED Data | GPIO 16 | LED data output |
| DHT22 Data | GPIO 4 | Temperature and humidity |
| LDR Analog Output | GPIO 34 | Ambient light measurement |
| Mode Button | GPIO 32 | Display mode control |
| Color Button | GPIO 33 | LED color selection |
| Buzzer A | GPIO 25 | Buzzer output |
| Buzzer B | GPIO 26 | Buzzer output |
| DS3231 SDA | GPIO 21 | I2C data |
| DS3231 SCL | GPIO 22 | I2C clock |

---

## Complete Hardware Wiring

### 1. ESP32 to WS2812B LED Strip

The WS2812B LED strip operates using a regulated 5V power supply and receives its data signal from the ESP32.

| WS2812B Connection | Connect To |
|---|---|
| 5V | SMPS +5V |
| GND | SMPS GND |
| DIN | ESP32 GPIO 16 |

**Recommended data-line protection:**

Connection: ESP32 GPIO 16 → 330Ω–470Ω resistor → WS2812B DIN.

 **Note:** The current working prototype uses a direct GPIO 16 to DIN connection without a series resistor; the resistor is a recommended improvement, not an existing connection. ```

The working prototype uses a direct GPIO 16 to DIN connection. The series resistor is a recommended improvement for signal integrity and protection.

**Important:**
- WS2812B LEDs require a regulated 5V supply.
- ESP32 GND and LED power supply GND must be connected together.
- Do not power the entire LED strip through the ESP32 3.3V pin.
- Connect the data wire to DIN, not DOUT.
- A suitable 5V logic-level buffer is recommended for reliable data signaling when driving 5V WS2812B LEDs from the ESP32's 3.3V GPIO.

### 2. ESP32 to DS3231 RTC Module

The DS3231 communicates with the ESP32 through the I2C interface.

| DS3231 Pin | ESP32 Connection |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SDA | GPIO 21 |
| SCL | GPIO 22 |
| SQW | Not connected |
| 32K | Not connected |

The RTC maintains accurate time even when internet connectivity is unavailable.

### 3. ESP32 to DHT22 Sensor

The DHT22 measures temperature and humidity.

| DHT22 Pin | ESP32 Connection |
|---|---|
| VCC | 3V3 |
| DATA | GPIO 4 |
| GND | GND |

The sensor provides environmental information for the clock and web dashboard.

### 4. ESP32 to LDR Sensor

The LDR detects surrounding light intensity and allows the clock to adjust LED brightness automatically.

The LDR is connected using a voltage divider with a 10KΩ resistor.

**Voltage divider connection:**

- One LDR terminal → 3V3.
- Other LDR terminal → GPIO 34.
- 10KΩ resistor → Between GPIO 34 junction and GND.

Connection diagram:

```text
       ESP32 3V3
           |
          LDR
           |
           +---------- GPIO 34
           |
          10KΩ
           |
       ESP32 GND
```

GPIO 34 is used as an analog input to measure voltage variation according to ambient light.

### 5. ESP32 to Push Buttons

Two push buttons are used to control the clock display.

| Button | ESP32 GPIO | Function |
|---|---|---|
| Mode Button | GPIO 32 | Display mode |
| Color Button | GPIO 33 | LED color selection |

The buttons provide manual control over the display.

### 6. ESP32 to Passive Buzzer

The passive buzzer generates audio notifications using ESP32 LEDC PWM.

| Buzzer Connection | ESP32 GPIO |
|---|---|
| Buzzer A | GPIO 25 |
| Buzzer B | GPIO 26 |

The two GPIO pins provide differential buzzer output according to the firmware.

Buzzer functions include:
- Prayer-time alerts.
- Hourly chimes.
- Button feedback.
- Manual dashboard testing.

### 7. Power Supply Connections

The project uses a regulated 5V SMPS to power the WS2812B LED display.

| Power Supply | Connection |
|---|---|
| SMPS +5V | WS2812B 5V |
| SMPS GND | WS2812B GND |
| SMPS GND | Common ESP32 GND |
| ESP32 | Main controller and sensor supply |

The ESP32 is powered through its development-board USB connection in the prototype.

**Important power considerations:**
- Maintain a common ground between the ESP32 and LED power supply.
- Use appropriately rated power wires for LED current.
- Avoid drawing the LED strip's full current through the ESP32 board.
- Check the SMPS output voltage before connecting electronics.

### 8. Capacitor Connection

A 1000µF, 50V electrolytic capacitor is connected across the LED power supply.

| Capacitor Terminal | Connection |
|---|---|
| Positive (+) | SMPS +5V |
| Negative (-) | SMPS GND |

The capacitor helps reduce sudden voltage fluctuations caused by LED current changes.

**Important:** Observe capacitor polarity. Never reverse the positive and negative terminals.

---

## Software and Development Environment

| Software / Library | Purpose |
|---|---|
| Arduino Framework | Embedded development |
| PlatformIO | Project development and build |
| FastLED | WS2812B LED control |
| RTClib | DS3231 RTC communication |
| DHT Sensor Library | DHT22 sensor |
| Adafruit Unified Sensor | Sensor support |
| ESP32 Wi-Fi | Wireless connectivity |
| WebServer | Local web dashboard |
| Preferences | Persistent settings |
| Wire | I2C communication |
| HTTPClient | HTTP requests |
| WiFiClientSecure | Secure internet communication |

## APIs and Online Services

| Service | Purpose |
|---|---|
| AlAdhan API | Islamic prayer timings |
| Open-Meteo API | Weather and sunrise/sunset information |
| IP-API | Approximate city and location detection |
| NTP | Internet time synchronization |

---

## Getting Started

### 1. Clone the Repository

```bash
git clone https://github.com/YOUR_USERNAME/ESP32-Smart-Digital-Clock.git
```

### 2. Open the Project

Open the cloned project folder in Visual Studio Code with PlatformIO installed.

### 3. Configure Wi-Fi

Update your Wi-Fi credentials in the source code:

```cpp
const char* WIFI_NAME = "YOUR_WIFI_NAME";
const char* WIFI_PASS = "YOUR_WIFI_PASSWORD";
```

Keep your actual Wi-Fi credentials private. Never commit passwords or private credentials to a public repository.

### 4. Install Dependencies

PlatformIO will install the required libraries specified in `platformio.ini`.

### 5. Upload Firmware

1. Connect the ESP32 to your computer.
2. Open the project in Visual Studio Code.
3. Select the correct PlatformIO environment.
4. Select the correct serial port.
5. Build and upload the firmware.

### 6. Open the Web Dashboard

After the ESP32 connects to Wi-Fi:

1. Open the Serial Monitor.
2. Check the IP address displayed by the ESP32.
3. Connect your computer or mobile device to the same local network.
4. Open the displayed IP address in a web browser.

The clock dashboard will be accessible through the local network.

---

## Project Architecture

```text
                   INTERNET
                      |
           +----------+----------+
           |          |          |
        AlAdhan    Open-Meteo   NTP
           |          |          |
           +----------+----------+
                      |
                    Wi-Fi
                      |
                    ESP32
                      |
       +--------------+--------------+
       |              |              |
    WS2812B          DS3231          DHT22
    LED Strip          RTC           Sensor
       |
       |
   LED Display

ESP32 GPIO 34 -------- LDR
ESP32 GPIO 32 -------- Mode Button
ESP32 GPIO 33 -------- Color Button
ESP32 GPIO 25/26 ----- Passive Buzzer

5V SMPS --------------- WS2812B LED Power

Common GND ------------ ESP32 / LED Power Supply
```

## Project Status

| Feature | Status |
|---|---|
| ESP32 hardware integration | Completed |
| WS2812B LED display | Completed |
| RTC synchronization | Completed |
| Temperature monitoring | Completed |
| Humidity monitoring | Completed |
| Automatic brightness control | Completed |
| Online weather information | Completed |
| Automatic prayer timings | Completed |
| Manual prayer timing configuration | Completed |
| Buzzer notifications | Completed |
| Hourly chime | Completed |
| Push button controls | Completed |
| Responsive web dashboard | Completed |
| Custom PCB development | Planned |
| Final enclosure and assembly | Planned |

## Future Improvements

- Custom PCB development for integrated hardware.
- Improved wiring and component mounting.
- Final enclosure and professional assembly.
- Improved LED data-line protection.
- Further optimization of power distribution.
- Additional display animations and features.

## Project Goal

The goal of this project is to develop a practical, customizable, and connected smart digital clock using affordable electronics and open-source technologies.

The project combines embedded systems, IoT, electronics, automation, and software development into a single working product.

## Author

**Mohd Anees**

Built with ESP32, electronics, and a passion for DIY IoT projects.

## License

This project can be distributed under the MIT License.

To officially apply this license, add a `LICENSE` file containing the MIT License text and your copyright information.

---

**ESP32 Smart Digital Clock — Built with Electronics, IoT, and Innovation.**
