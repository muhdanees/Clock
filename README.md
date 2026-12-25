# ESP32 Smart Digital Clock

An IoT-based Smart Namaz Clock powered by ESP32, featuring a custom WS2812B LED display, automatic Islamic prayer timings, real-time clock synchronization, weather information, buzzer alerts, and a responsive web dashboard.

## Overview

The ESP32 Smart Namaz Clock is designed to display the current time, date, environmental information, and daily Islamic prayer timings using a custom-built LED display.

It combines embedded electronics, Wi-Fi connectivity, sensors, and a web-based control panel into one integrated clock system.

## Features

### Digital LED Display
- Custom 4-digit WS2812B LED display.
- Configurable LED colors.
- Adjustable brightness.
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
- DS3231 RTC module.
- Automatic time synchronization through NTP.
- Internet-independent timekeeping using the RTC.
- Software clock fallback.

### Weather and Sensors
- DHT22 temperature and humidity sensor.
- LDR-based ambient light detection.
- Automatic city detection using Wi-Fi location.
- Outdoor temperature information.
- Sunrise and sunset timings.

### Buzzer Alerts
- Prayer-time notifications.
- Hourly chime.
- Button feedback sounds.
- Differential two-pin buzzer output using ESP32 LEDC PWM.
- Dashboard buzzer testing.

### Web Dashboard
- Responsive desktop and mobile interface.
- Live clock and prayer information.
- LED color selection.
- Brightness adjustment.
- Automatic brightness control.
- 12/24-hour format selection.
- Prayer timing configuration.
- Buzzer testing.
- Settings saved using ESP32 Preferences.

## Hardware Components

| Component | Purpose |
|---|---|
| ESP32 (30-pin) | Main controller |
| WS2812B LED Strip | Digital clock display |
| DS3231 RTC | Real-time clock |
| DHT22 | Temperature and humidity |
| LDR | Automatic brightness |
| Passive Buzzer | Audio notifications |
| Push Buttons | Display controls |
| 5V Power Supply | Power source |

## Pin Configuration

| Component | ESP32 GPIO |
|---|---:|
| WS2812B LED Data | GPIO 16 |
| DHT22 Data | GPIO 4 |
| LDR Analog Output | GPIO 34 |
| Mode Button | GPIO 32 |
| Color Button | GPIO 33 |
| Buzzer A | GPIO 25 |
| Buzzer B | GPIO 26 |
| DS3231 SDA | GPIO 21 |
| DS3231 SCL | GPIO 22 |

## Software and Libraries

- Arduino Framework
- PlatformIO
- FastLED
- RTClib
- DHT Sensor Library
- Adafruit Unified Sensor
- ESP32 Wi-Fi
- WebServer
- Preferences
- HTTPClient
- WiFiClientSecure

## APIs and Online Services

- **AlAdhan API:** Islamic prayer timings.
- **Open-Meteo API:** Weather and sunrise/sunset information.
- **IP-API:** Approximate city and location detection.
- **NTP:** Internet time synchronization.

## Getting Started

### 1. Clone the Repository

```bash
git clone https://github.com/YOUR_USERNAME/ESP32-Smart-Namaz-Clock.git
```

### 2. Open the Project

Open the cloned project folder in Visual Studio Code with PlatformIO installed.

### 3. Configure Wi-Fi

Update the Wi-Fi credentials in the source code:

```cpp
const char* WIFI_NAME = "YOUR_WIFI_NAME";
const char* WIFI_PASS = "YOUR_WIFI_PASSWORD";
```

Keep your actual credentials private. Do not commit them to a public repository.

### 4. Install Dependencies

PlatformIO will install the libraries specified in `platformio.ini`.

### 5. Upload Firmware

Connect the ESP32 to your computer, select the correct serial port, and upload the firmware using PlatformIO.

### 6. Open the Dashboard

After the ESP32 connects to Wi-Fi, check the IP address in the Serial Monitor.

Open the displayed IP address in a browser on the same network.

## Project Status

- [x] ESP32 hardware integration
- [x] WS2812B LED display
- [x] RTC synchronization
- [x] Temperature and humidity monitoring
- [x] Automatic brightness control
- [x] Online weather information
- [x] Automatic prayer timings
- [x] Manual prayer timing configuration
- [x] Buzzer notifications
- [x] Responsive web dashboard
- [ ] Custom PCB development
- [ ] Final enclosure and assembly

## Project Goal

The goal of this project is to build a practical, customizable, and connected Islamic prayer clock using affordable electronics and open-source technologies.

## Author

**Mohd Anees**

Built with ESP32, electronics, and a passion for DIY IoT projects.

## License

This project is open-source. Add a suitable license file, such as MIT, if you want others to reuse and modify the code under those terms.
