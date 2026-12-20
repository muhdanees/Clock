#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <FastLED.h>
#include <RTClib.h>
#include <DHT.h>
#include <Wire.h>
#include <time.h>
#include <math.h>
#include <esp_timer.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include "driver/ledc.h"

// =====================================================
// 1. WIFI SETTINGS
// =====================================================

const char* WIFI_NAME = "MedamWifi";
const char* WIFI_PASS = "Anha#0881";

// =====================================================
// 2. OPTIONAL MODULES
// =====================================================

#define USE_DHT22 true
#define USE_LDR   true

// =====================================================
// 3. ESP32 PIN CONFIGURATION
// =====================================================

#define LED_PIN       16
#define NUM_LEDS      94

#define DHT_PIN       4
#define LDR_PIN       34

#define BTN_MODE      32
#define BTN_COLOR     33
// Differential passive buzzer: connect buzzer terminals between GPIO25 and GPIO26.
#define BUZ_A         25
#define BUZ_B         26
#define CH_A          0
#define CH_B          1
#define BUZ_RES       10
#define BUZ_SPEED_MODE LEDC_HIGH_SPEED_MODE

#define DHT_TYPE      DHT22
#define LEDS_PER_SEG  3

// =====================================================
// 4. LED CONFIGURATION
// =====================================================

CRGB leds[NUM_LEDS];

const uint8_t DIGIT_START[4] = {0, 21, 44, 65};

const uint8_t DOT1 = 42;
const uint8_t DOT2 = 43;

const uint8_t DAY_START = 86;
const uint8_t PM_LED = 93;

const uint8_t SEGMENT_START[7] = {
  3,  // a (top)
  6,  // b (upper-right)
  9,  // c (lower-right)
  12, // d (bottom)
  15, // e (lower-left)
  0,  // f (upper-left)
  18  // g (middle)
};

const CRGB AM_COLOR = CRGB(0, 255, 0);
const CRGB PM_COLOR = CRGB(255, 0, 0);

const uint8_t FONT[10] = {
  0x3F, 0x06, 0x5B, 0x4F, 0x66,
  0x6D, 0x7D, 0x07, 0x7F, 0x6F
};

const uint8_t SYM_DEG   = 0x63;
const uint8_t SYM_C     = 0x39;
const uint8_t SYM_H     = 0x76;
const uint8_t SYM_BLANK = 0x00;

// =====================================================
// 5. COLOR PRESETS
// =====================================================

const CRGB PRESETS[5] = {
  CRGB(255, 170, 90),
  CRGB(255, 255, 255),
  CRGB(80, 160, 255),
  CRGB(0, 255, 120),
  CRGB(255, 60, 40)
};

CRGB color = PRESETS[0];

int presetIndex = 0;

// =====================================================
// 6. HARDWARE OBJECTS
// =====================================================

RTC_DS3231 rtc;
DHT dht(DHT_PIN, DHT_TYPE);

WebServer server(80);
Preferences prefs;

// =====================================================
// 7. GLOBAL SETTINGS
// =====================================================

uint8_t maxBright = 150;
uint8_t currentBright = 100;

bool use24h = false;
bool autoBright = true;

bool rtcReady = false;
bool dhtReady = false;
bool ntpTimeValid = false;
bool wifiWasConnected = false;

int mode = 0;

float lastTemp = NAN;
float lastHum = NAN;

// Online location and weather

String detectedCity = "";

float outdoorTemp = NAN;
float locationLat = NAN;
float locationLon = NAN;

int sunriseHHMM = -1;
int sunsetHHMM = -1;

bool locationReady = false;
bool weatherReady = false;

// Daily prayer times: minutes after midnight (local time).
// Order: Fajr, Dhuhr, Asr, Maghrib, Isha.
int prayerMinutes[5] = {-1, -1, -1, -1, -1};
const char* prayerNames[5] = {"Fajr", "Dhuhr", "Asr", "Maghrib", "Isha"};
const char* prayerPreferenceKeys[5] = {"pFajr", "pDhuhr", "pAsr", "pMaghrib", "pIsha"};
const char* prayerFormKeys[5] = {"fajr", "dhuhr", "asr", "maghrib", "isha"};
bool prayerTimesReady = false;
int prayerTimesDateKey = -1;
bool prayerAutoMode = true; // true = download automatically; false = use web-entered times

// Forward declarations: required before updateOnlineData() and settings restore.
DateTime getClockTime();
int makeDateKey(DateTime t);

String formatPrayerTimeInput(int minutes) {
  if (minutes < 0 || minutes >= 1440) return "05:00";
  char value[6];
  snprintf(value, sizeof(value), "%02d:%02d", minutes / 60, minutes % 60);
  return String(value);
}

int parseTimeInput(const String &value) {
  String input = value;
  input.trim();
  if (input.length() != 5 || input.charAt(2) != ':') return -1;
  int h = input.substring(0, 2).toInt();
  int m = input.substring(3, 5).toInt();
  if (h < 0 || h > 23 || m < 0 || m > 59) return -1;
  return h * 60 + m;
}

int parsePrayerMinutes(const String &value) {
  String input = value;
  input.trim();

  // Aladhan may append a timezone label, e.g. "05:12 (IST)".
  int space = input.indexOf(' ');
  if (space >= 0) input = input.substring(0, space);

  int colon = input.indexOf(':');
  if (colon < 1 || input.length() < colon + 3) return -1;

  int hour = input.substring(0, colon).toInt();
  int minute = input.substring(colon + 1, colon + 3).toInt();

  if (hour < 0 || hour > 23 || minute < 0 || minute > 59) return -1;

  return hour * 60 + minute;
}

unsigned long lastOnlineUpdate = 0;

const unsigned long ONLINE_UPDATE_INTERVAL = 1800000UL;

uint8_t dhtFailures = 0;

unsigned long lastSensor = 0;
unsigned long lastShow = 0;
unsigned long lastSyncAttempt = 0;
unsigned long lastWifiAttempt = 0;

const unsigned long SENSOR_INTERVAL = 2500;
const unsigned long DISPLAY_INTERVAL = 50;
const unsigned long WIFI_INTERVAL = 10000;
const unsigned long NTP_RETRY_INTERVAL = 60000;
const unsigned long NTP_SYNC_INTERVAL = 21600000UL;

// Software clock fallback

DateTime compileTimeBase(__DATE__, __TIME__);

uint32_t fallbackEpochBase = compileTimeBase.unixtime();
uint64_t fallbackStartUs = 0;

// =====================================================
// 8. BUTTON DEBOUNCE
// =====================================================

struct ButtonState {
  bool stableState = HIGH;
  bool lastReading = HIGH;
  unsigned long lastChange = 0;
};

bool pressed(int pin, ButtonState &button) {

  bool reading = digitalRead(pin);

  if (reading != button.lastReading) {
    button.lastChange = millis();
    button.lastReading = reading;
  }

  if (millis() - button.lastChange >= 40) {

    if (reading != button.stableState) {

      button.stableState = reading;

      if (button.stableState == LOW) {
        return true;
      }
    }
  }

  return false;
}
// Drive the passive buzzer differentially for a stronger sound.
// GPIO25 and GPIO26 use LEDC channels 0 and 1, which share timer 0.
void buzzerTone(uint32_t freq) {
  if (freq == 0) {
    ledcWrite(BUZ_A, 0);
    ledcWrite(BUZ_B, 0);
    return;
  }

  ledcChangeFrequency(BUZ_A, freq, BUZ_RES);

  uint32_t duty = 1U << (BUZ_RES - 1); // 50% duty cycle

  // Start channel B half a period after channel A (opposite phase).
  ledc_set_duty_with_hpoint(BUZ_SPEED_MODE, (ledc_channel_t)CH_A, duty, 0);
  ledc_set_duty_with_hpoint(BUZ_SPEED_MODE, (ledc_channel_t)CH_B, duty, duty);
  ledc_update_duty(BUZ_SPEED_MODE, (ledc_channel_t)CH_A);
  ledc_update_duty(BUZ_SPEED_MODE, (ledc_channel_t)CH_B);
}

void beepModeButton() {
  buzzerTone(4100);
  delay(200);
  buzzerTone(0);
}

// =====================================================
// 9. DRAW DIGIT
// =====================================================

void drawDigit(uint8_t pos, uint8_t mask) {

  if (pos > 3) return;

  for (uint8_t s = 0; s < 7; s++) {

    bool on = mask & (1 << s);

    for (uint8_t i = 0; i < LEDS_PER_SEG; i++) {

      uint16_t index =
        DIGIT_START[pos] + SEGMENT_START[s] + i;

      if (index < NUM_LEDS) {
        leds[index] = on ? color : CRGB::Black;
      }
    }
  }
}

// =====================================================
// 10. DRAW DOTS
// =====================================================

void drawDots(bool upper, bool lower) {

  leds[DOT1] = upper ? color : CRGB::Black;
  leds[DOT2] = lower ? color : CRGB::Black;
}

// =====================================================
// 11. DISPLAY TIME
// =====================================================

void showTime(DateTime t) {

  int h = t.hour();

  if (!use24h) {

    h = h % 12;

    if (h == 0) h = 12;
  }

  if (!use24h && h < 10) {
    drawDigit(0, SYM_BLANK);
  } else {
    drawDigit(0, FONT[h / 10]);
  }

  drawDigit(1, FONT[h % 10]);

  drawDigit(2, FONT[t.minute() / 10]);
  drawDigit(3, FONT[t.minute() % 10]);

  bool blink = (t.second() % 2 == 0);

  drawDots(blink, blink);
}

// =====================================================
// 12. DISPLAY DATE
// =====================================================

void showDate(DateTime t) {

  drawDigit(0, FONT[t.day() / 10]);
  drawDigit(1, FONT[t.day() % 10]);

  drawDigit(2, FONT[t.month() / 10]);
  drawDigit(3, FONT[t.month() % 10]);

  drawDots(false, true);
}

// =====================================================
// 13. DISPLAY YEAR
// =====================================================

void showYear(DateTime t) {

  int y = t.year();

  drawDigit(0, FONT[(y / 1000) % 10]);
  drawDigit(1, FONT[(y / 100) % 10]);
  drawDigit(2, FONT[(y / 10) % 10]);
  drawDigit(3, FONT[y % 10]);

  drawDots(false, false);
}

// =====================================================
// 14. DISPLAY WEEKDAY
// =====================================================

void showDay(DateTime t) {

  for (uint8_t i = 0; i < 7; i++) {

    leds[DAY_START + i] =
      (i == t.dayOfTheWeek())
      ? color
      : CRGB::Black;
  }
}

// =====================================================
// 15. DISPLAY TEMPERATURE
// =====================================================

void showTemp() {

  if (isnan(lastTemp)) return;

  int v = constrain((int)round(lastTemp), 0, 99);

  drawDigit(0, FONT[v / 10]);
  drawDigit(1, FONT[v % 10]);

  drawDigit(2, SYM_DEG);
  drawDigit(3, SYM_C);

  drawDots(false, false);
}

// =====================================================
// 16. DISPLAY HUMIDITY
// =====================================================

void showHum() {

  if (isnan(lastHum)) return;

  int v = constrain((int)round(lastHum), 0, 99);

  drawDigit(0, FONT[v / 10]);
  drawDigit(1, FONT[v % 10]);

  drawDigit(2, SYM_BLANK);
  drawDigit(3, SYM_H);

  drawDots(false, false);
}

// =====================================================
// 17. ONLINE DISPLAY HELPERS
// =====================================================

uint8_t letterMask(char c) {

  switch (toupper((unsigned char)c)) {

    case 'A': return 0x77;
    case 'B': return 0x7C;
    case 'C': return 0x39;
    case 'D': return 0x5E;
    case 'E': return 0x79;
    case 'F': return 0x71;
    case 'G': return 0x3D;
    case 'H': return 0x76;
    case 'I': return 0x06;
    case 'J': return 0x1E;
    case 'L': return 0x38;
    case 'N': return 0x54;
    case 'O': return 0x3F;
    case 'P': return 0x73;
    case 'R': return 0x50;
    case 'S': return 0x6D;
    case 'T': return 0x78;
    case 'U': return 0x3E;
    case 'Y': return 0x6E;
    case '-': return 0x40;

    default: return SYM_BLANK;
  }
}

void showCity() {

  if (!locationReady || detectedCity.length() == 0) return;

  for (uint8_t i = 0; i < 4; i++) {

    char c = (i < detectedCity.length())
             ? detectedCity.charAt(i)
             : ' ';

    drawDigit(i, letterMask(c));
  }

  drawDots(false, false);
}

void showOutdoorTemp() {

  if (!weatherReady || isnan(outdoorTemp)) return;

  int v = constrain((int)round(outdoorTemp), 0, 99);

  drawDigit(0, FONT[v / 10]);
  drawDigit(1, FONT[v % 10]);
  drawDigit(2, SYM_DEG);
  drawDigit(3, SYM_C);

  drawDots(false, false);
}

void showOnlineTime(int hhmm) {

  if (hhmm < 0) return;

  int h = hhmm / 100;
  int m = hhmm % 100;

  drawDigit(0, (h < 10) ? SYM_BLANK : FONT[h / 10]);
  drawDigit(1, FONT[h % 10]);
  drawDigit(2, FONT[m / 10]);
  drawDigit(3, FONT[m % 10]);

  drawDots(true, true);
}

// =====================================================
// 18. JSON HELPERS
// =====================================================

String jsonObject(const String &json, const char *key) {

  String token = String("\"") + key + "\"";

  int keyPos = json.indexOf(token);

  if (keyPos < 0) return "";

  int colon = json.indexOf(':', keyPos + token.length());

  if (colon < 0) return "";

  int start = json.indexOf('{', colon);

  if (start < 0) return "";

  int depth = 0;
  bool inString = false;
  bool escaped = false;

  for (int i = start; i < (int)json.length(); i++) {

    char c = json[i];

    if (inString) {

      if (escaped) {
        escaped = false;
      }
      else if (c == '\\') {
        escaped = true;
      }
      else if (c == '"') {
        inString = false;
      }

      continue;
    }

    if (c == '"') {
      inString = true;
    }
    else if (c == '{') {
      depth++;
    }
    else if (c == '}') {

      depth--;

      if (depth == 0) {
        return json.substring(start, i + 1);
      }
    }
  }

  return "";
}

String jsonValue(const String &json, const char *key) {

  String token = String("\"") + key + "\"";

  int keyPos = json.indexOf(token);

  if (keyPos < 0) return "";

  int colon = json.indexOf(':', keyPos + token.length());

  if (colon < 0) return "";

  int start = colon + 1;

  while (start < (int)json.length() &&
         isspace((unsigned char)json[start])) {
    start++;
  }

  if (start >= (int)json.length()) return "";

  if (json[start] == '"') {

    int end = json.indexOf('"', start + 1);

    if (end < 0) return "";

    return json.substring(start + 1, end);
  }

  int end = start;

  while (end < (int)json.length() &&
         json[end] != ',' &&
         json[end] != '}' &&
         json[end] != ']') {
    end++;
  }

  String value = json.substring(start, end);
  value.trim();

  return value;
}

String jsonFirstArrayString(const String &json, const char *key) {

  String token = String("\"") + key + "\"";

  int keyPos = json.indexOf(token);

  if (keyPos < 0) return "";

  int colon = json.indexOf(':', keyPos + token.length());

  if (colon < 0) return "";

  int start = json.indexOf('"', colon + 1);

  if (start < 0) return "";

  int end = json.indexOf('"', start + 1);

  if (end < 0) return "";

  return json.substring(start + 1, end);
}

int parseHHMM(const String &isoTime) {

  int t = isoTime.indexOf('T');

  if (t < 0 || isoTime.length() < t + 6) return -1;

  int h = isoTime.substring(t + 1, t + 3).toInt();
  int m = isoTime.substring(t + 4, t + 6).toInt();

  if (h < 0 || h > 23 || m < 0 || m > 59) return -1;

  return h * 100 + m;
}


int makeDateKey(DateTime t) {
  return t.year() * 10000 + t.month() * 100 + t.day();
}

bool fetchPrayerTimes(DateTime now) {

  if (!prayerAutoMode || WiFi.status() != WL_CONNECTED || !locationReady) return false;

  char dateText[16];
  snprintf(dateText, sizeof(dateText), "%02d-%02d-%04d",
          now.day(), now.month(), now.year());

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient https;
  https.setTimeout(10000);

  // Method 1 = University of Islamic Sciences, Karachi.
  // School 1 = Hanafi Asr calculation.
  String url =
    String("https://api.aladhan.com/v1/timings/") + dateText +
    "?latitude=" + String(locationLat, 6) +
    "&longitude=" + String(locationLon, 6) +
    "&method=1&school=1";

  if (!https.begin(client, url)) {
    Serial.println("Prayer times: HTTPS begin failed");
    return false;
  }

  int code = https.GET();
  if (code != HTTP_CODE_OK) {
    Serial.printf("Prayer times: HTTP error %d\n", code);
    https.end();
    return false;
  }

  String body = https.getString();
  https.end();

  String timings = jsonObject(body, "timings");
  if (timings.length() == 0) {
    Serial.println("Prayer times: response did not contain timings");
    return false;
  }

  const char* keys[5] = {"Fajr", "Dhuhr", "Asr", "Maghrib", "Isha"};
  int parsed[5];

  for (int i = 0; i < 5; i++) {
    parsed[i] = parsePrayerMinutes(jsonValue(timings, keys[i]));
    if (parsed[i] < 0) {
      Serial.printf("Prayer times: invalid %s time\n", keys[i]);
      return false;
    }
  }

  for (int i = 0; i < 5; i++) {
    prayerMinutes[i] = parsed[i];
    Serial.printf("%s: %02d:%02d\n", prayerNames[i],
                  prayerMinutes[i] / 60, prayerMinutes[i] % 60);
  }

  prayerTimesDateKey = makeDateKey(now);
  prayerTimesReady = true;
  Serial.println("Prayer times: updated successfully");
  return true;
}

void playPrayerAlert() {
  // Three short beeps distinguish a prayer reminder from the hourly chime.
  for (int i = 0; i < 3; i++) {
    buzzerTone(2200);
    delay(130);
    buzzerTone(0);
    if (i < 2) delay(100);
  }
}

void checkClockAlerts(DateTime now) {

  static int lastCheckedMinute = -1;
  static uint32_t lastHourlyChime = 0xFFFFFFFF;

  uint32_t epochMinute = now.unixtime() / 60;
  if ((int)epochMinute == lastCheckedMinute) return;
  lastCheckedMinute = (int)epochMinute;

  int dateKey = makeDateKey(now);
  // Manually entered prayer times repeat every calendar day.
  if (!prayerAutoMode && prayerTimesReady) prayerTimesDateKey = dateKey;
  int minuteOfDay = now.hour() * 60 + now.minute();
  bool prayerAlertPlayed = false;

  // Only alert when today's prayer schedule has been downloaded.
  if (prayerTimesReady && prayerTimesDateKey == dateKey) {
    for (int i = 0; i < 5; i++) {
      if (minuteOfDay == prayerMinutes[i]) {
        Serial.printf("Prayer reminder: %s\n", prayerNames[i]);
        playPrayerAlert();
        prayerAlertPlayed = true;
        break;
      }
    }
  }

  // One short beep at the start of every hour. Avoid double-alerting
  // if a prayer time happens to fall at exactly HH:00.
  // Hourly chime: beep count according to the hour
uint32_t hourKey = now.unixtime() / 3600;

if (now.minute() == 0 && hourKey != lastHourlyChime) {
  lastHourlyChime = hourKey;

  if (!prayerAlertPlayed) {
    int beepCount = now.hour() % 12;

    if (beepCount == 0) beepCount = 12;

    Serial.println("Hourly chime");
    Serial.printf("Hourly chime: %d beeps\n", beepCount);

    for (int i = 0; i < beepCount; i++) {
      buzzerTone(2000);
      delay(200);
      buzzerTone(0);

      if (i < beepCount - 1) {
        delay(250);
      }
    }
  }
}

} // End of checkClockAlerts()

// =====================================================
// 19. FETCH CITY LOCATION
// =====================================================

bool fetchCityLocation() {

  if (WiFi.status() != WL_CONNECTED) return false;

  HTTPClient http;

  http.setTimeout(7000);

  if (!http.begin(
    "http://ip-api.com/json/?fields=status,city,regionName,country,lat,lon"
  )) {
    Serial.println("Location: HTTP begin failed");
    return false;
  }

  int code = http.GET();

  if (code != HTTP_CODE_OK) {

    Serial.printf("Location: HTTP error %d\n", code);

    http.end();

    return false;
  }

  String body = http.getString();

  http.end();

  if (jsonValue(body, "status") != "success") {
    Serial.println("Location: IP geolocation unavailable");
    return false;
  }

  String city = jsonValue(body, "city");
  String latText = jsonValue(body, "lat");
  String lonText = jsonValue(body, "lon");

  if (city.length() == 0 ||
      latText.length() == 0 ||
      lonText.length() == 0) {
    return false;
  }

  detectedCity = city;

  locationLat = latText.toFloat();
  locationLon = lonText.toFloat();

  locationReady = true;

  Serial.print("Detected city (approximate): ");
  Serial.println(detectedCity);

  return true;
}

// =====================================================
// 20. FETCH ONLINE WEATHER
// =====================================================

bool fetchOnlineWeather() {

  if (WiFi.status() != WL_CONNECTED || !locationReady) {
    return false;
  }

  WiFiClientSecure client;

  // Certificate validation is disabled here.
  client.setInsecure();

  HTTPClient https;

  https.setTimeout(10000);

  String url =
    "https://api.open-meteo.com/v1/forecast?latitude=" +
    String(locationLat, 5) +
    "&longitude=" +
    String(locationLon, 5) +
    "&current=temperature_2m&daily=sunrise,sunset&timezone=auto&forecast_days=1";

  if (!https.begin(client, url)) {
    Serial.println("Weather: HTTPS begin failed");
    return false;
  }

  int code = https.GET();

  if (code != HTTP_CODE_OK) {

    Serial.printf("Weather: HTTP error %d\n", code);

    https.end();

    return false;
  }

  String body = https.getString();

  https.end();

  // Extract the current object first, avoiding current_units.
  String currentObject = jsonObject(body, "current");
  String dailyObject = jsonObject(body, "daily");

  String tempText = jsonValue(currentObject, "temperature_2m");
  String sunriseText = jsonFirstArrayString(dailyObject, "sunrise");
  String sunsetText = jsonFirstArrayString(dailyObject, "sunset");

  if (tempText.length() == 0) return false;

  outdoorTemp = tempText.toFloat();

  sunriseHHMM = parseHHMM(sunriseText);
  sunsetHHMM = parseHHMM(sunsetText);

  weatherReady = true;

  Serial.printf("Outdoor temperature: %.1f C\n", outdoorTemp);
  Serial.printf("Sunrise: %04d | Sunset: %04d\n",
                sunriseHHMM, sunsetHHMM);

  return true;
}

// =====================================================
// 21. UPDATE ONLINE DATA
// =====================================================

void updateOnlineData(bool force = false) {

  if (WiFi.status() != WL_CONNECTED) return;

  if (!force &&
      millis() - lastOnlineUpdate < ONLINE_UPDATE_INTERVAL) {
    return;
  }

  Serial.println("Online data: updating city and weather...");

  bool cityOK = locationReady || fetchCityLocation();

  bool weatherOK = cityOK && fetchOnlineWeather();

  // Refresh prayer times when missing or when the calendar date changes.
  DateTime now = getClockTime();
  if (prayerAutoMode && cityOK &&
      (!prayerTimesReady || prayerTimesDateKey != makeDateKey(now))) {
    fetchPrayerTimes(now);
  }

  if (cityOK && weatherOK &&
      (!prayerAutoMode || (prayerTimesReady &&
       prayerTimesDateKey == makeDateKey(now)))) {
    lastOnlineUpdate = millis();
  } else {
    // Retry after five minutes if weather or prayer times are unavailable.
    lastOnlineUpdate = millis() - ONLINE_UPDATE_INTERVAL + 300000UL;
  }
}

// =====================================================
// 22. GET CURRENT TIME
// =====================================================

DateTime getClockTime() {

  if (rtcReady) {
    return rtc.now();
  }

  if (ntpTimeValid) {

    struct tm ti;

    if (getLocalTime(&ti, 0)) {

      return DateTime(
        ti.tm_year + 1900,
        ti.tm_mon + 1,
        ti.tm_mday,
        ti.tm_hour,
        ti.tm_min,
        ti.tm_sec
      );
    }
  }

  uint64_t elapsedSeconds =
    (esp_timer_get_time() - fallbackStartUs) / 1000000ULL;

  uint32_t currentEpoch =
    fallbackEpochBase + (uint32_t)elapsedSeconds;

  return DateTime(currentEpoch);
}

// =====================================================
// 23. SAVE SETTINGS
// =====================================================

void saveSettings() {

  if (!prefs.begin("clock", false)) {
    Serial.println("ERROR: Cannot open Preferences");
    return;
  }

  uint32_t c =
    ((uint32_t)color.r << 16) |
    ((uint32_t)color.g << 8) |
    color.b;

  prefs.putUInt("color", c);
  prefs.putUChar("bright", maxBright);
  prefs.putBool("h24", use24h);
  prefs.putBool("auto", autoBright);
  prefs.putInt("mode", mode);
  prefs.putInt("preset", presetIndex);
  prefs.putBool("prayerAuto", prayerAutoMode);
  for (int i = 0; i < 5; i++) {
    prefs.putInt(prayerPreferenceKeys[i], prayerMinutes[i]);
  }

  prefs.end();
}

// =====================================================
// 24. LOAD SETTINGS
// =====================================================

void loadSettings() {

  uint32_t c = prefs.getUInt("color", 0xFFAA5A);

  color = CRGB(
    (c >> 16) & 0xFF,
    (c >> 8) & 0xFF,
    c & 0xFF
  );

  maxBright = prefs.getUChar("bright", 150);
  maxBright = constrain(maxBright, 10, 255);

  use24h = prefs.getBool("h24", false);
  autoBright = prefs.getBool("auto", true);
  prayerAutoMode = prefs.getBool("prayerAuto", true);
  bool savedManualTimes = true;
  for (int i = 0; i < 5; i++) {
    prayerMinutes[i] = prefs.getInt(prayerPreferenceKeys[i], -1);
    if (prayerMinutes[i] < 0 || prayerMinutes[i] >= 1440) savedManualTimes = false;
  }
  if (!prayerAutoMode && savedManualTimes) {
    prayerTimesReady = true;
    prayerTimesDateKey = makeDateKey(getClockTime());
  }

  mode = prefs.getInt("mode", 0);

  if (mode < 0 || mode > 9) {
    mode = 0;
  }

  presetIndex = prefs.getInt("preset", -2);

  if (presetIndex < -2 || presetIndex > 4) {
    presetIndex = -1;
  }

  if (presetIndex == -2) {

    presetIndex = -1;

    for (int i = 0; i < 5; i++) {

      if (color == PRESETS[i]) {
        presetIndex = i;
        break;
      }
    }
  }
}

// =====================================================
// 25. DHT22 SENSOR
// =====================================================

void updateSensor() {

  if (!USE_DHT22 ||
      millis() - lastSensor < SENSOR_INTERVAL) {
    return;
  }

  lastSensor = millis();

  float temperature = dht.readTemperature();
  float humidity = dht.readHumidity();

  if (isnan(temperature) || isnan(humidity) ||
      temperature < -40 || temperature > 80 ||
      humidity < 0 || humidity > 100) {

    if (dhtFailures < 255) {
      dhtFailures++;
    }

    if (dhtFailures >= 3) {

      dhtReady = false;

      lastTemp = NAN;
      lastHum = NAN;

      Serial.println("DHT22: Sensor unavailable");
    }

    return;
  }

  dhtFailures = 0;
  dhtReady = true;

  lastTemp = temperature;
  lastHum = humidity;
}

// =====================================================
// 26. AUTOMATIC BRIGHTNESS
// =====================================================

void updateBrightness() {

  uint8_t target = maxBright;

  if (USE_LDR && autoBright) {

    int sensorValue = analogRead(LDR_PIN);

    target = map(sensorValue, 0, 4095, 8, maxBright);

    target = constrain(target, 8, maxBright);
  }

  currentBright = (currentBright * 9 + target) / 10;

  FastLED.setBrightness(currentBright);
}

// =====================================================
// 27. WIFI STATUS
// =====================================================

void printWiFiStatus() {

  Serial.println();
  Serial.println("========== WIFI STATUS ==========");

  Serial.print("SSID: ");
  Serial.println(WiFi.SSID());

  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  Serial.print("Signal Strength: ");
  Serial.print(WiFi.RSSI());
  Serial.println(" dBm");

  Serial.print("Gateway: ");
  Serial.println(WiFi.gatewayIP());

  Serial.println("=================================");
}

// =====================================================
// 28. NTP TIME SYNCHRONIZATION
// =====================================================

bool syncNTP() {

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("NTP: WiFi not connected");
    return false;
  }

  Serial.println("NTP: Synchronizing time...");

  configTime(
    19800,
    0,
    "pool.ntp.org",
    "time.google.com"
  );

  struct tm ti;

  if (!getLocalTime(&ti, 10000)) {
    Serial.println("NTP: Synchronization failed");
    return false;
  }

  if (ti.tm_year + 1900 < 2024) {
    Serial.println("NTP: Invalid date received");
    return false;
  }

  DateTime networkTime(
    ti.tm_year + 1900,
    ti.tm_mon + 1,
    ti.tm_mday,
    ti.tm_hour,
    ti.tm_min,
    ti.tm_sec
  );

  if (rtcReady) {

    rtc.adjust(networkTime);

    Serial.println("RTC: Updated from NTP");
  }

  fallbackEpochBase = networkTime.unixtime();
  fallbackStartUs = esp_timer_get_time();

  ntpTimeValid = true;
  lastSyncAttempt = millis();

  Serial.println("NTP: Time synchronized successfully");

  return true;
}

// =====================================================
// 29. WIFI MANAGEMENT
// =====================================================

void manageWiFi() {

  bool connected = WiFi.status() == WL_CONNECTED;

  if (connected && !wifiWasConnected) {

    wifiWasConnected = true;

    printWiFiStatus();

    syncNTP();

    updateOnlineData(true);
  }

  if (!connected && wifiWasConnected) {

    wifiWasConnected = false;

    Serial.println("WiFi: Connection lost");
  }

  if (!connected &&
      millis() - lastWifiAttempt >= WIFI_INTERVAL) {

    lastWifiAttempt = millis();

    Serial.println("WiFi: Reconnecting...");

    WiFi.disconnect(false);
    WiFi.begin(WIFI_NAME, WIFI_PASS);
  }
}

// =====================================================
// 30. WEB SERVER HOME PAGE
// =====================================================

void handleRoot() {

  DateTime now = getClockTime();
  char timeText[20];
  char dateText[32];
  char colorHex[8];

  if (use24h) {
    snprintf(timeText, sizeof(timeText), "%02d:%02d:%02d",
            now.hour(), now.minute(), now.second());
  } else {
    int hour12 = now.hour() % 12;
    if (hour12 == 0) hour12 = 12;
    snprintf(timeText, sizeof(timeText), "%02d:%02d:%02d %s",
            hour12, now.minute(), now.second(),
            now.hour() < 12 ? "AM" : "PM");
  }

  snprintf(dateText, sizeof(dateText), "%04d-%02d-%02d",
          now.year(), now.month(), now.day());
  snprintf(colorHex, sizeof(colorHex), "#%02X%02X%02X",
          color.r, color.g, color.b);

  String html = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<meta name="theme-color" content="#061018">
<title>Smart Namaz Clock | Dashboard</title>
<style>:root{--bg:#061018;--panel:#0b1c27;--panel2:#102633;--line:#294858;--text:#f2f8f8;--muted:#9bb0ba;--green:#28e58e;--green2:#12bd78;--gold:#ffc45b;--red:#ff7b86;--blue:#69c9ff}*{box-sizing:border-box}html{scroll-behavior:smooth;scroll-padding-top:18px}body{margin:0;min-height:100vh;color:var(--text);font-family:Inter,ui-sans-serif,system-ui,-apple-system,"Segoe UI",Arial,sans-serif;background:radial-gradient(ellipse at 76% -15%,rgba(26,130,111,.22),transparent 42%),radial-gradient(ellipse at 10% 65%,rgba(19,85,99,.13),transparent 38%),var(--bg)}button,input{font:inherit}.app{display:flex;min-height:100vh}.sidebar{width:252px;flex:0 0 252px;display:flex;flex-direction:column;padding:25px 17px 18px;background:linear-gradient(180deg,#07151d,#06121a);border-right:1px solid rgba(92,150,164,.2)}.brand{display:flex;align-items:center;gap:12px;padding:0 9px 26px;border-bottom:1px solid rgba(92,150,164,.14)}.brand-icon{width:45px;height:45px;display:grid;place-items:center;border-radius:15px;color:#04180f;font-size:25px;background:linear-gradient(135deg,#3af0a0,#0da873);box-shadow:0 8px 24px rgba(23,220,133,.18)}.brand strong{display:block;font-size:16px;line-height:1.2}.brand small{display:block;color:var(--muted);font-size:11px;margin-top:4px}.nav-label{margin:25px 10px 10px;color:#6e8994;font-size:10px;letter-spacing:1.8px}.nav{display:grid;gap:6px}.nav a{display:flex;align-items:center;gap:12px;padding:12px 13px;border-radius:12px;color:#b4c5ca;text-decoration:none;font-size:13px;border:1px solid transparent;transition:.18s}.nav a .ico{width:22px;text-align:center;font-size:17px}.nav a:hover{background:rgba(39,210,143,.08);color:white}.nav a.active{color:#eafff4;background:linear-gradient(100deg,rgba(28,205,124,.23),rgba(28,205,124,.06));border-color:rgba(49,222,146,.25);box-shadow:inset 3px 0 #2be18e}.side-status{margin-top:auto;padding:14px;border:1px solid rgba(83,143,151,.25);border-radius:15px;background:rgba(10,32,42,.8)}.side-status b{display:block;color:#65efad;font-size:13px}.side-status small{display:block;color:var(--muted);margin-top:4px;font-size:11px}.main{width:calc(100% - 252px);min-width:0;max-width:1700px;margin:0 auto;padding:25px clamp(18px,2.3vw,36px) 28px}.top{display:flex;justify-content:space-between;align-items:center;gap:18px;margin-bottom:22px}.eyebrow{color:#55e8ae;font-size:10px;letter-spacing:2px;text-transform:uppercase;font-weight:700}.top h1{font-size:clamp(24px,2.2vw,32px);letter-spacing:-.7px;margin:5px 0 0}.top-sub{color:#a6bac0;font-size:13px;margin-top:4px}.top-right{display:flex;align-items:center;gap:12px;flex-wrap:wrap}.top-chip{display:flex;align-items:center;gap:9px;padding:9px 13px;border:1px solid rgba(77,137,148,.26);border-radius:13px;background:rgba(9,30,40,.7);font-size:12px}.top-chip strong{display:block;font-size:12px}.top-chip small{display:block;color:var(--muted);font-size:10px;margin-top:2px}.dot{width:8px;height:8px;border-radius:50%;background:var(--green);box-shadow:0 0 11px var(--green);display:inline-block}.online{color:#8cf2bd;border-color:rgba(47,220,145,.28);background:rgba(18,74,56,.34);border-radius:30px}.hero-row{display:grid;grid-template-columns:minmax(0,1.25fr) minmax(290px,.9fr);gap:17px;margin-bottom:17px}.hero,.next-card,.card{min-width:0;border:1px solid rgba(78,143,157,.3);border-radius:19px;background:linear-gradient(145deg,rgba(12,36,48,.97),rgba(7,24,34,.98));box-shadow:0 14px 38px rgba(0,0,0,.18),inset 0 1px rgba(255,255,255,.025)}.hero{position:relative;overflow:hidden;min-height:204px;padding:23px 26px;display:flex;align-items:center}.hero:before{content:"";position:absolute;inset:0;background:radial-gradient(circle at 84% 76%,rgba(255,147,76,.18),transparent 28%),linear-gradient(90deg,transparent 50%,rgba(4,15,22,.08));pointer-events:none}.mosque{position:absolute;right:0;bottom:0;width:42%;height:100%;opacity:.55;pointer-events:none}.hero-content{position:relative;z-index:1}.section-kicker{display:flex;align-items:center;gap:10px;color:#eaf8f5;font-weight:700;font-size:15px}.section-kicker .ico{color:#38e99b;font-size:20px}.hero-time{font-size:clamp(39px,5vw,66px);font-weight:800;letter-spacing:1px;line-height:1.1;margin:18px 0 9px;font-variant-numeric:tabular-nums}.hero-time .seconds{color:#31e796}.hero-date{color:#bfd0d2;font-size:14px}.next-card{padding:21px 23px;display:flex;flex-direction:column;justify-content:center}.next-head{display:flex;align-items:center;justify-content:space-between;gap:10px}.next-name{font-size:clamp(25px,3vw,37px);font-weight:800;color:#39e99a;margin:14px 0}.countdown{font-size:14px;color:#e7f3f3;white-space:nowrap;font-variant-numeric:tabular-nums}.progress{height:11px;border-radius:20px;background:#1c3a48;overflow:hidden}.progress-fill{height:100%;width:0;background:linear-gradient(90deg,#42f19d,#13c879);border-radius:20px;transition:width .4s}.next-foot{display:flex;justify-content:space-between;gap:10px;color:#c1d0d2;font-size:11px;margin-top:12px;flex-wrap:wrap}.dashboard-grid{display:grid;grid-template-columns:minmax(0,1.15fr) minmax(330px,.9fr);gap:17px;align-items:start}.column{display:grid;gap:17px;min-width:0}.card{padding:19px}.card-head{display:flex;align-items:center;justify-content:space-between;gap:12px;margin-bottom:16px}.card-title{display:flex;align-items:center;gap:11px;font-size:16px;font-weight:750}.card-title .ico{color:#37e99a;font-size:21px}.card-sub{color:var(--muted);font-size:11px;line-height:1.5;margin-top:4px}.tag{font-size:10px;font-weight:700;color:#8cf0bd;background:rgba(24,117,79,.2);border:1px solid rgba(59,213,143,.2);padding:7px 10px;border-radius:20px;white-space:nowrap}.prayer-cards{display:grid;grid-template-columns:repeat(5,minmax(0,1fr));gap:9px}.prayer-card{min-width:0;text-align:center;padding:13px 6px 12px;border:1px solid rgba(99,135,160,.32);border-radius:13px;background:linear-gradient(150deg,rgba(39,55,83,.7),rgba(17,37,52,.75))}.prayer-card:nth-child(2){background:linear-gradient(150deg,rgba(93,76,34,.35),rgba(37,39,35,.7));border-color:rgba(224,173,69,.32)}.prayer-card:nth-child(3){background:linear-gradient(150deg,rgba(92,66,31,.35),rgba(37,39,35,.7));border-color:rgba(224,173,69,.32)}.prayer-card:nth-child(4){background:linear-gradient(150deg,rgba(96,43,58,.38),rgba(37,28,42,.75));border-color:rgba(237,112,132,.3)}.prayer-card:nth-child(5){background:linear-gradient(150deg,rgba(25,67,99,.48),rgba(16,38,58,.8));border-color:rgba(76,171,225,.3)}.prayer-icon{font-size:22px;color:#b7b5ff}.prayer-card:nth-child(2) .prayer-icon,.prayer-card:nth-child(3) .prayer-icon{color:#ffc34d}.prayer-card:nth-child(4) .prayer-icon{color:#ff8491}.prayer-card:nth-child(5) .prayer-icon{color:#6bcaff}.prayer-name{font-size:12px;margin:7px 0 8px;color:#eaf2f3}.prayer-value{font-size:clamp(11px,1.1vw,14px);font-weight:800;white-space:nowrap;font-variant-numeric:tabular-nums}.control-row{display:flex;align-items:center;gap:13px;flex-wrap:wrap}.color-picker{width:52px;height:43px;border:0;background:transparent;padding:0;cursor:pointer}.hex{width:100px;max-width:100%;padding:10px;border:1px solid var(--line);border-radius:9px;background:#071721;color:#effafa}.color-spectrum{flex:1;min-width:120px;accent-color:#22df8b}.quick{display:flex;gap:9px;flex-wrap:wrap;margin-top:14px}.swatch{width:25px;height:25px;border-radius:50%;border:2px solid #ffffff35;cursor:pointer;padding:0}.range-line{display:flex;align-items:center;gap:12px;margin-top:17px}.range{flex:1;min-width:0;accent-color:#2bdb8e}.value-pill{font-size:12px;font-weight:800;color:#b6ffda;background:rgba(22,131,82,.2);border:1px solid rgba(48,219,142,.18);padding:7px 10px;border-radius:9px;white-space:nowrap}.setting{display:flex;align-items:center;justify-content:space-between;gap:12px;padding:12px 0;border-bottom:1px solid rgba(84,133,146,.18)}.setting:last-child{border-bottom:0}.setting strong{display:block;font-size:12px}.setting small{display:block;color:var(--muted);font-size:10px;margin-top:4px;line-height:1.4}.switch{position:relative;width:45px;height:25px;flex-shrink:0}.switch input{opacity:0;width:0;height:0}.track{position:absolute;inset:0;background:#354956;border-radius:30px;cursor:pointer;transition:.2s}.track:before{content:"";position:absolute;width:17px;height:17px;left:4px;top:4px;background:#eef8f7;border-radius:50%;transition:.2s}.switch input:checked+.track{background:#1fc77c;box-shadow:0 0 13px rgba(31,199,124,.18)}.switch input:checked+.track:before{transform:translateX(20px)}.prayer-grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}.prayer-grid label{display:flex;flex-direction:column;gap:6px;color:var(--muted);font-size:11px}.prayer-time{width:100%;min-width:0;padding:10px;border:1px solid var(--line);border-radius:9px;background:#071721;color:var(--text)}.status-grid{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:9px}.status-item{min-width:0;padding:11px;border:1px solid rgba(71,127,144,.25);border-radius:12px;background:linear-gradient(145deg,rgba(10,30,41,.95),rgba(8,24,34,.95))}.status-item span{display:block;color:#9ab0ba;font-size:10px;margin-bottom:5px}.status-item strong{display:block;color:#effaf8;font-size:12px;font-weight:700;overflow-wrap:anywhere}.alert-row{display:flex;align-items:center;justify-content:space-between;gap:12px;padding:12px;border:1px solid rgba(78,135,148,.2);border-radius:11px;background:rgba(8,27,37,.55);margin-top:8px}.alert-row strong{font-size:12px}.alert-row small{display:block;color:var(--muted);font-size:10px;margin-top:3px}.alert-state{color:#83efb6;font-size:10px;font-weight:700;white-space:nowrap}.buzzer-test{width:100%;margin-top:12px;padding:11px 13px;border:1px solid rgba(58,221,145,.32);border-radius:10px;color:#a8f8ce;background:rgba(25,133,84,.16);font-weight:700;cursor:pointer}.buzzer-test:active{transform:scale(.99)}.actions{display:flex;justify-content:flex-end;gap:11px;margin:17px 0}.btn{border:0;border-radius:13px;padding:13px 23px;font-size:13px;font-weight:800;cursor:pointer}.save{color:#04160f;background:linear-gradient(105deg,#31e58e,#14bd78);box-shadow:0 9px 24px rgba(26,205,126,.18)}.reset{color:#d3e1e5;background:#142a37;border:1px solid #315060}.footer{display:flex;justify-content:space-between;gap:12px;border-top:1px solid rgba(84,133,146,.18);padding-top:14px;color:#8097a0;font-size:10px}#manualTimes{margin-top:13px;padding-top:12px;border-top:1px solid rgba(84,133,146,.17)}#manualTimes summary{cursor:pointer;color:#b8cbd0;font-size:11px;font-weight:700;margin-bottom:12px}@media(min-width:1450px){.status-grid{grid-template-columns:repeat(3,minmax(0,1fr))}}@media(max-width:1120px){.sidebar{width:205px;flex-basis:205px}.main{width:calc(100% - 205px)}.hero-row{grid-template-columns:1fr}.dashboard-grid{grid-template-columns:1fr}.column{grid-template-columns:repeat(2,minmax(0,1fr));align-items:start}.column .card{min-width:0}}@media(max-width:760px){.app{display:block}.sidebar{width:100%;padding:12px 13px 9px;border-right:0;border-bottom:1px solid rgba(92,150,164,.18)}.brand{padding:0 3px 10px;border:0}.brand-icon{width:36px;height:36px;border-radius:12px}.nav-label,.side-status{display:none}.nav{display:flex;gap:6px;overflow-x:auto;white-space:nowrap;padding:0 0 3px;scrollbar-width:none}.nav::-webkit-scrollbar{display:none}.nav a{flex:0 0 auto;padding:9px 11px;font-size:11px}.nav a .ico{font-size:14px;width:auto}.main{width:100%;padding:16px 12px 22px}.top{align-items:flex-start;margin-bottom:14px}.top h1{font-size:22px}.top-sub{font-size:11px}.top-right{gap:6px}.top-chip{padding:7px 9px;font-size:10px}.top-chip small{font-size:9px}.hero-row{grid-template-columns:1fr;gap:11px}.hero{min-height:175px;padding:18px}.hero-time{font-size:clamp(35px,9vw,52px)}.next-card{padding:16px 18px}.dashboard-grid{grid-template-columns:1fr;gap:11px}.column{grid-template-columns:1fr;gap:11px}.card{padding:15px;border-radius:15px}.card-head{margin-bottom:13px}.prayer-cards{grid-template-columns:repeat(5,minmax(0,1fr));gap:5px}.prayer-card{padding:10px 2px}.prayer-icon{font-size:17px}.prayer-name{font-size:10px}.prayer-value{font-size:10px}.status-grid{grid-template-columns:repeat(2,minmax(0,1fr))}.actions{flex-direction:column}.btn{width:100%}.footer{flex-direction:column}}@media(max-width:390px){.main{padding-left:9px;padding-right:9px}.top{display:block}.top-right{margin-top:10px}.prayer-cards{grid-template-columns:repeat(2,minmax(0,1fr))}.prayer-card:last-child{grid-column:1/-1}.hero-time{font-size:32px}.status-grid{grid-template-columns:repeat(2,minmax(0,1fr))}.card{padding:13px}}body{background:radial-gradient(ellipse at 78% 3%,rgba(222,151,86,.12),transparent 29%),radial-gradient(ellipse at 4% 38%,rgba(20,151,113,.15),transparent 34%),radial-gradient(ellipse at 90% 88%,rgba(19,93,110,.13),transparent 36%),repeating-linear-gradient(45deg,rgba(124,190,174,.018) 0 1px,transparent 1px 34px),repeating-linear-gradient(-45deg,rgba(124,190,174,.014) 0 1px,transparent 1px 34px),#040e15;background-attachment:fixed;}.sidebar{background:radial-gradient(circle at 40% 5%,rgba(32,194,133,.12),transparent 30%),linear-gradient(180deg,rgba(5,22,29,.98),rgba(3,14,21,.99));box-shadow:12px 0 42px rgba(0,0,0,.12);}.brand-icon{position:relative;overflow:hidden}.brand-icon:after{content:"";position:absolute;inset:-30%;background:linear-gradient(115deg,transparent 35%,rgba(255,255,255,.22) 48%,transparent 60%);transform:translateX(-65%);animation:brandShimmer 8s ease-in-out infinite;}@keyframes brandShimmer{0%,70%,100%{transform:translateX(-65%)}85%{transform:translateX(65%)}}.main{position:relative}.top{position:relative}.top:after{content:"";position:absolute;right:5%;top:-28px;width:270px;height:115px;pointer-events:none;background:radial-gradient(ellipse,rgba(225,160,100,.12),transparent 70%);filter:blur(8px);}.hero{isolation:isolate;background:linear-gradient(90deg,rgba(7,26,35,.97) 0%,rgba(8,29,38,.88) 46%,rgba(8,26,34,.38) 100%),radial-gradient(ellipse at 84% 76%,rgba(235,153,87,.28),transparent 42%),linear-gradient(135deg,#102c36,#071923);border-color:rgba(112,174,170,.34);box-shadow:0 22px 54px rgba(0,0,0,.27),inset 0 1px rgba(255,255,255,.08);}.hero:before{background:linear-gradient(90deg,rgba(4,17,24,.08),rgba(4,17,24,.02) 45%,rgba(4,17,24,.12)),radial-gradient(circle at 82% 82%,rgba(255,177,104,.2),transparent 35%);}.mosque{width:66%;height:118%;right:-1%;bottom:-3%;opacity:.9;filter:drop-shadow(0 0 25px rgba(235,157,92,.16));mask-image:linear-gradient(90deg,transparent 0%,black 26%);}.hero-time{text-shadow:0 4px 30px rgba(0,0,0,.28);letter-spacing:.5px}.hero-date{display:flex;align-items:center;gap:9px}.hero-date:before{content:"▦";color:#eac18a;font-size:15px}.next-card{position:relative;isolation:isolate;overflow:hidden;background:radial-gradient(circle at 92% 8%,rgba(41,217,143,.15),transparent 33%),linear-gradient(145deg,rgba(12,43,52,.97),rgba(6,24,34,.98));box-shadow:0 20px 48px rgba(0,0,0,.24),inset 0 1px rgba(255,255,255,.07);}.next-card:after{content:"☾";position:absolute;right:18px;bottom:-38px;z-index:-1;font-size:160px;line-height:1;color:rgba(216,190,137,.055);transform:rotate(-18deg);pointer-events:none;}.card{background:linear-gradient(145deg,rgba(12,39,50,.96),rgba(5,22,32,.97));border-color:rgba(94,158,164,.29);box-shadow:0 18px 44px rgba(0,0,0,.19),inset 0 1px rgba(255,255,255,.055);backdrop-filter:blur(14px);}.card:hover,.next-card:hover{border-color:rgba(57,225,155,.42);box-shadow:0 20px 48px rgba(0,0,0,.23),0 0 28px rgba(34,195,129,.055)}.prayer-card{box-shadow:inset 0 1px rgba(255,255,255,.055),0 8px 20px rgba(0,0,0,.12)}.prayer-card:nth-child(1){background:linear-gradient(145deg,rgba(54,67,112,.55),rgba(14,35,52,.92))}.prayer-card:nth-child(2),.prayer-card:nth-child(3){background:linear-gradient(145deg,rgba(95,78,39,.42),rgba(27,36,36,.92))}.prayer-card:nth-child(4){background:linear-gradient(145deg,rgba(100,48,65,.42),rgba(34,25,39,.94))}.prayer-card:nth-child(5){background:linear-gradient(145deg,rgba(26,76,111,.5),rgba(12,34,53,.94))}.status-item{box-shadow:inset 0 1px rgba(255,255,255,.035)}.tag,.value-pill{box-shadow:inset 0 1px rgba(255,255,255,.05)}.save{box-shadow:0 10px 28px rgba(24,205,126,.24),inset 0 1px rgba(255,255,255,.3)}@media(max-width:760px){body{background-attachment:scroll}.hero{min-height:190px}.mosque{width:88%;height:112%;right:-14%;opacity:.68;mask-image:linear-gradient(90deg,transparent 0%,black 36%)}.hero-time{text-shadow:0 3px 20px rgba(0,0,0,.4)}.next-card:after{font-size:125px;right:8px;bottom:-28px}}@media(max-width:390px){.mosque{width:105%;right:-25%;opacity:.48}}</style>
</head>
<body>
<div class="app">
<aside class="sidebar">
  <div class="brand"><div class="brand-icon">☾</div><div><strong>Smart Namaz Clock</strong><small>ESP32 · Local Control</small></div></div>
  <div class="nav-label">CONTROL PANEL</div>
  <nav class="nav">
    <a class="active" href="#home"><span class="ico">⌂</span>Dashboard</a>
    <a href="#display"><span class="ico">▣</span>Display &amp; LED</a>
    <a href="#prayers"><span class="ico">☾</span>Prayer Timings</a>
    <a href="#alerts"><span class="ico">♧</span>Alerts &amp; Buzzer</a>
    <a href="#system"><span class="ico">▤</span>System Status</a>
  </nav>
  <div class="side-status"><b><i class="dot"></i> &nbsp; %WIFI_STATUS%</b><small>ESP32 local dashboard</small><small>IP: %IP%</small></div>
</aside>
<main class="main" id="home">
  <header class="top">
    <div><div class="eyebrow">SMART CLOCK · CONTROL CENTER</div><h1>Dashboard</h1><div class="top-sub">Monitor and manage your Namaz Clock</div></div>
    <div class="top-right">
      <div class="top-chip"><span style="color:#39e99a;font-size:19px">⌁</span><div><strong>Wi-Fi</strong><small>%WIFI%</small></div></div>
      <div class="top-chip"><span style="font-size:19px">☁</span><div><strong>%CITY%</strong><small>%WEATHER%</small></div></div>
      <div class="top-chip online"><i class="dot"></i><strong>%WIFI_STATUS%</strong></div>
    </div>
  </header>
  <section class="hero-row">
    <div class="hero">
      <svg class="mosque" viewBox="0 0 620 300" preserveAspectRatio="xMaxYMax slice" aria-hidden="true">
        <defs>
          <linearGradient id="skyGlow" x1="0" y1="0" x2="1" y2="1">
            <stop offset="0" stop-color="#f9c27b" stop-opacity="0"/>
            <stop offset=".58" stop-color="#e98a55" stop-opacity=".18"/>
            <stop offset="1" stop-color="#f3b46b" stop-opacity=".55"/>
          </linearGradient>
          <linearGradient id="domeGlow" x1="0" y1="0" x2="0" y2="1">
            <stop stop-color="#f5c17a" stop-opacity=".45"/>
            <stop offset="1" stop-color="#e58a50" stop-opacity=".04"/>
          </linearGradient>
          <radialGradient id="moonGlow">
            <stop stop-color="#ffe7b5" stop-opacity=".5"/>
            <stop offset="1" stop-color="#ffe7b5" stop-opacity="0"/>
          </radialGradient>
        </defs>
        <circle cx="465" cy="72" r="92" fill="url(#moonGlow)"/>
        <path d="M476 28a34 34 0 1 0 36 49 39 39 0 1 1-36-49" fill="#f7d9a0" opacity=".88"/>
        <g fill="#f6d9a5" opacity=".72">
          <circle cx="355" cy="42" r="2"/><circle cx="405" cy="105" r="1.7"/><circle cx="550" cy="130" r="2"/>
          <circle cx="315" cy="94" r="1.4"/><circle cx="580" cy="40" r="1.5"/>
        </g>
        <path d="M0 300V260h36v-42h12v42h24v-58q28-10 44-48 16 38 44 48v98h25v-45q30-15 47-49 17 34 47 49v45h28v-75q40-20 60-68 20 48 60 68v75h30v-51q25-12 39-42 14 30 39 42v51z" fill="url(#skyGlow)"/>
        <g fill="#071923" opacity=".96">
          <path d="M0 300v-48h32v-38h15v38h26v-58q28-11 43-49 15 38 43 49v106z"/>
          <path d="M155 300v-54h29v-24h12v24h20v-66q34-16 51-55 17 39 51 55v120z"/>
          <path d="M300 300v-62h34v-28h14v28h25v-86q42-19 62-68 20 49 62 68v148z"/>
          <path d="M480 300v-56h25v-25h12v25h20v-59q26-12 40-43 14 31 40 43v115z"/>
        </g>
        <g fill="#0a2630" stroke="#d99a60" stroke-opacity=".23" stroke-width="2">
          <path d="M340 300v-95q0-62 70-90 70 28 70 90v95z" fill="url(#domeGlow)"/>
          <path d="M327 205q83-113 166 0z" fill="#102d36"/>
          <path d="M392 118v-28h8V70h8v20h8v28" fill="#102d36"/>
          <path d="M402 70l2-13 2 13" fill="#e8b36e"/>
          <path d="M360 300v-48q0-43 50-43t50 43v48z" fill="#06131b"/>
          <path d="M382 300v-38q0-27 28-27t28 27v38z" fill="#f2b46d" opacity=".28"/>
          <path d="M210 300v-45q0-48 43-68 43 20 43 68v45z" fill="#0d2630"/>
          <path d="M198 257q55-84 110 0z" fill="#102d36"/>
          <path d="M238 300v-26q0-19 15-19t15 19v26z" fill="#f2b46d" opacity=".22"/>
        </g>
        <g fill="#f4c17d" opacity=".55">
          <path d="M402 185q7-13 14 0v12h-14z"/><path d="M242 237q5-9 10 0v9h-10z"/>
          <circle cx="403" cy="185" r="3"/><circle cx="252" cy="237" r="2.5"/>
        </g>
      </svg>
      <div class="hero-content">
        <div class="section-kicker"><span class="ico">◷</span>Clock Overview</div>
        <div class="hero-time" id="liveClock">%TIME%</div>
        <div class="hero-date" id="liveDate">%DATE%</div>
      </div>
    </div>
    <section class="next-card" aria-live="polite">
      <div class="next-head"><div class="section-kicker"><span class="ico">☾</span>Next Prayer</div><div class="countdown" id="nextCountdown">Calculating…</div></div>
      <div class="next-name" id="nextPrayerName">--</div>
      <div class="progress"><div class="progress-fill" id="prayerProgress"></div></div>
      <div class="next-foot"><span id="currentPrayerLabel">Current: --</span><span id="nextPrayerLabel">Next: --</span></div>
    </section>
  </section>

  <form id="settingsForm" action="/set" method="GET">
    <div class="dashboard-grid">
      <div class="column">
        <section class="card" id="prayers">
          <div class="card-head"><div><div class="card-title"><span class="ico">▦</span>Prayer Timings <span style="font-weight:400;color:var(--muted);font-size:12px">(Today)</span></div><div class="card-sub">Daily prayer schedule · local clock time</div></div><span class="tag">%PRAYER_MODE_LABEL%</span></div>
          <div class="prayer-cards">
            <div class="prayer-card"><div class="prayer-icon">☀</div><div class="prayer-name">Fajr</div><div class="prayer-value" id="displayFajr">--</div></div>
            <div class="prayer-card"><div class="prayer-icon">☼</div><div class="prayer-name">Dhuhr</div><div class="prayer-value" id="displayDhuhr">--</div></div>
            <div class="prayer-card"><div class="prayer-icon">◉</div><div class="prayer-name">Asr</div><div class="prayer-value" id="displayAsr">--</div></div>
            <div class="prayer-card"><div class="prayer-icon">☀</div><div class="prayer-name">Maghrib</div><div class="prayer-value" id="displayMaghrib">--</div></div>
            <div class="prayer-card"><div class="prayer-icon">☾</div><div class="prayer-name">Isha</div><div class="prayer-value" id="displayIsha">--</div></div>
          </div>
          <div class="setting"><div><strong>Automatic Prayer Times</strong><small>Daily timings · Karachi calculation · Hanafi Asr</small></div><label class="switch"><input id="prayerAuto" type="checkbox" name="prayerAuto" value="1" %PRAYER_AUTO_CHECKED%><span class="track"></span></label></div>
          <details id="manualTimes" %MANUAL_OPEN%>
            <summary>Manual timetable settings (24-hour format)</summary>
            <div class="prayer-grid">
              <label>Fajr<input class="prayer-time" type="time" name="fajr" value="%FAJR%"></label>
              <label>Dhuhr<input class="prayer-time" type="time" name="dhuhr" value="%DHUHR%"></label>
              <label>Asr<input class="prayer-time" type="time" name="asr" value="%ASR%"></label>
              <label>Maghrib<input class="prayer-time" type="time" name="maghrib" value="%MAGHRIB%"></label>
              <label>Isha<input class="prayer-time" type="time" name="isha" value="%ISHA%"></label>
            </div>
            <div class="card-sub" style="margin-top:9px">When automatic timings are OFF, these saved times trigger the five prayer reminders.</div>
          </details>
          <div class="card-sub" style="margin-top:10px">Schedule: %PRAYER_STATUS%</div>
        </section>

        <section class="card" id="system">
          <div class="card-head"><div><div class="card-title"><span class="ico">▣</span>System Status</div><div class="card-sub">Live device, network and sensor information</div></div><span class="tag">DEVICE</span></div>
          <div class="status-grid">
            <div class="status-item"><span>Wi-Fi</span><strong>%WIFI%</strong></div>
            <div class="status-item"><span>IP Address</span><strong>%IP%</strong></div>
            <div class="status-item"><span>RTC</span><strong>%RTC%</strong></div>
            <div class="status-item"><span>NTP</span><strong>%NTP%</strong></div>
            <div class="status-item"><span>DHT22</span><strong>%DHT%</strong></div>
            <div class="status-item"><span>City</span><strong>%CITY%</strong></div>
            <div class="status-item"><span>Indoor Temperature</span><strong>%TEMP%</strong></div>
            <div class="status-item"><span>Humidity</span><strong>%HUM%</strong></div>
            <div class="status-item"><span>Outdoor Weather</span><strong>%WEATHER%</strong></div>
            <div class="status-item"><span>Sunrise</span><strong>%SUNRISE%</strong></div>
            <div class="status-item"><span>Sunset</span><strong>%SUNSET%</strong></div>
          </div>
        </section>
      </div>

      <div class="column">
        <section class="card" id="display">
          <div class="card-head"><div><div class="card-title"><span class="ico">▣</span>Display &amp; LED</div><div class="card-sub">Personalize the physical LED clock</div></div><span class="tag">LIVE SETTINGS</span></div>
          <div class="card-sub" style="margin:0 0 8px">LED Color</div>
          <div class="control-row"><input class="color-picker" id="colorPicker" type="color" name="color" value="%COLOR%"><input class="hex" id="hexValue" type="text" value="%COLOR%" maxlength="7" aria-label="Hex colour"><div style="flex:1"></div></div>
          <div class="quick">
            <button class="swatch" type="button" data-color="#FFAA5A" style="background:#FFAA5A" aria-label="Warm amber"></button>
            <button class="swatch" type="button" data-color="#FFFFFF" style="background:#FFFFFF" aria-label="White"></button>
            <button class="swatch" type="button" data-color="#50A0FF" style="background:#50A0FF" aria-label="Blue"></button>
            <button class="swatch" type="button" data-color="#00FF78" style="background:#00FF78" aria-label="Green"></button>
            <button class="swatch" type="button" data-color="#FF3C28" style="background:#FF3C28" aria-label="Red"></button>
            <button class="swatch" type="button" data-color="#00D5C8" style="background:#00D5C8" aria-label="Cyan"></button>
            <button class="swatch" type="button" data-color="#9274FF" style="background:#9274FF" aria-label="Purple"></button>
          </div>
          <div class="setting"><div><strong>LED Brightness</strong><small>Maximum brightness level</small></div><span class="value-pill" id="brightLabel">%BRIGHT_PERCENT%%</span></div>
          <div class="range-line"><span style="color:#54e8b1">☼</span><input class="range" id="brightRange" type="range" name="bright" min="10" max="255" value="%BRIGHT%"><span style="color:var(--muted)">☀</span></div>
          <div class="setting"><div><strong>Automatic Brightness</strong><small>Adjust LEDs using the ambient light sensor (LDR)</small></div><label class="switch"><input type="checkbox" name="auto" value="1" %AUTO_CHECKED%><span class="track"></span></label></div>
          <div class="setting"><div><strong>24-Hour Time Format</strong><small>Use 00:00–23:59 on the clock display</small></div><label class="switch"><input type="checkbox" name="h24" value="1" %H24_CHECKED%><span class="track"></span></label></div>
        </section>

        <section class="card" id="alerts">
          <div class="card-head"><div><div class="card-title"><span class="ico">♧</span>Alerts &amp; Buzzer</div><div class="card-sub">Reminder and hourly chime information</div></div><span class="tag">AUDIO</span></div>
          <div class="alert-row"><div><strong>Prayer Reminder</strong><small>Three short beeps at each scheduled prayer</small></div><span class="alert-state">● ACTIVE</span></div>
          <div class="alert-row"><div><strong>Hourly Chime</strong><small>One short beep at the start of each hour</small></div><span class="alert-state">● ACTIVE</span></div>
          <button class="buzzer-test" id="buzzerTest" type="button">♫ &nbsp; Test Buzzer</button>
          <div class="card-sub" id="buzzerFeedback" aria-live="polite">Test the connected buzzer safely at any time.</div>
        </section>
      </div>
    </div>
    <div class="actions"><button class="btn save" type="submit">▣ &nbsp; Save Settings</button><button class="btn reset" type="button" id="resetBtn">↺ &nbsp; Reset Defaults</button></div>
  </form>
  <footer class="footer"><span>Smart Namaz Clock · ESP32 Local Dashboard</span><span>Settings are stored on the device</span></footer>
</main>
</div>
<script>
(function(){
  const clockEl=document.getElementById('liveClock'),dateEl=document.getElementById('liveDate');
  const timeText=clockEl.textContent.trim(),dateText=dateEl.textContent.trim();
  const dp=dateText.split('-').map(Number),tm=timeText.match(/^(\d{1,2}):(\d{2}):(\d{2})(?:\s*(AM|PM))?$/i);
  if(dp.length!==3||!tm)return;
  let hh=Number(tm[1]);const is12=!!tm[4];if(is12){hh%=12;if(tm[4].toUpperCase()==='PM')hh+=12;}
  let now=new Date(dp[0],dp[1]-1,dp[2],hh,Number(tm[2]),Number(tm[3]));
  const pad=n=>String(n).padStart(2,'0');
  function renderClock(){
    const h=now.getHours(),dh=is12?(h%12||12):h;
    clockEl.innerHTML=pad(dh)+':'+pad(now.getMinutes())+':<span class="seconds">'+pad(now.getSeconds())+'</span>'+(is12?' '+(h>=12?'PM':'AM'):'');
    dateEl.textContent=now.toLocaleDateString('en-US',{weekday:'short',year:'numeric',month:'short',day:'numeric'});
    updateNextPrayer();
  }
  function readPrayerTimes(){
    const keys=['fajr','dhuhr','asr','maghrib','isha'];
    const names=['Fajr','Dhuhr','Asr','Maghrib','Isha'];
    return keys.map((key,i)=>{
      const el=document.querySelector('[name="'+key+'"]');
      const value=el?el.value:'';
      const parts=value.split(':').map(Number);
      return {name:names[i],value,minutes:parts.length===2?parts[0]*60+parts[1]:-1};
    }).filter(p=>p.minutes>=0);
  }
  function fmt12(minutes){
    let h=Math.floor(minutes/60),m=minutes%60,suffix=h>=12?'PM':'AM';h=h%12||12;
    return pad(h)+':'+pad(m)+' '+suffix;
  }
  function updateNextPrayer(){
    const list=readPrayerTimes(),nameEl=document.getElementById('nextPrayerName');
    if(!list.length){nameEl.textContent='Timings unavailable';return;}
    list.forEach((p,i)=>{const out=document.getElementById('display'+p.name);if(out)out.textContent=fmt12(p.minutes);});
    const current=now.getHours()*60+now.getMinutes()+now.getSeconds()/60;
    let nextIndex=list.findIndex(p=>p.minutes>current);
    let nextDate=new Date(now.getTime());
    if(nextIndex<0){nextIndex=0;nextDate.setDate(nextDate.getDate()+1);}
    const next=list[nextIndex];
    let previous=list[(nextIndex+list.length-1)%list.length];
    let nextAt=new Date(nextDate.getFullYear(),nextDate.getMonth(),nextDate.getDate(),Math.floor(next.minutes/60),next.minutes%60,0);
    let diff=Math.max(0,Math.floor((nextAt-now)/1000));
    const hours=Math.floor(diff/3600),mins=Math.floor((diff%3600)/60),secs=diff%60;
    nameEl.textContent=next.name;
    document.getElementById('nextCountdown').textContent='◷ In '+pad(hours)+'h '+pad(mins)+'m '+pad(secs)+'s';
    document.getElementById('currentPrayerLabel').textContent='Previous: '+previous.name+' '+fmt12(previous.minutes);
    document.getElementById('nextPrayerLabel').textContent='Next: '+next.name+' '+fmt12(next.minutes);
    let previousAt=new Date(now.getFullYear(),now.getMonth(),now.getDate(),Math.floor(previous.minutes/60),previous.minutes%60,0);
    if(previous.minutes>current)previousAt.setDate(previousAt.getDate()-1);
    let span=Math.max(1,nextAt-previousAt),elapsed=Math.max(0,now-previousAt);
    document.getElementById('prayerProgress').style.width=Math.min(100,elapsed/span*100)+'%';
  }
  renderClock();setInterval(()=>{now.setSeconds(now.getSeconds()+1);renderClock();},1000);
})();
const picker=document.getElementById('colorPicker'),hex=document.getElementById('hexValue');
const range=document.getElementById('brightRange'),label=document.getElementById('brightLabel');
function syncColor(v){if(/^#[0-9a-fA-F]{6}$/.test(v)){picker.value=v;hex.value=v.toUpperCase();}}
picker.addEventListener('input',()=>hex.value=picker.value.toUpperCase());
hex.addEventListener('change',()=>syncColor(hex.value.trim()));
document.querySelectorAll('.swatch').forEach(b=>b.addEventListener('click',()=>syncColor(b.dataset.color)));
range.addEventListener('input',()=>label.textContent=Math.round(Number(range.value)/255*100)+'%');
const prayerAuto=document.getElementById('prayerAuto'),manualTimes=document.getElementById('manualTimes');
const prayerInputs=document.querySelectorAll('.prayer-time');
function updatePrayerInputs(){prayerInputs.forEach(i=>{i.disabled=prayerAuto.checked;i.required=!prayerAuto.checked;});manualTimes.open=!prayerAuto.checked;}
prayerAuto.addEventListener('change',updatePrayerInputs);updatePrayerInputs();
document.getElementById('resetBtn').addEventListener('click',()=>{
  syncColor('#FFAA5A');range.value=150;label.textContent=Math.round(150/255*100)+'%';
  document.querySelector('input[name="h24"]').checked=false;
  document.querySelector('input[name="auto"]').checked=true;
  prayerAuto.checked=true;updatePrayerInputs();
  document.getElementById('settingsForm').requestSubmit();
});
document.getElementById('buzzerTest').addEventListener('click',async()=>{
  const btn=document.getElementById('buzzerTest'),feedback=document.getElementById('buzzerFeedback');
  btn.disabled=true;feedback.textContent='Sending buzzer test…';
  try{const response=await fetch('/test-buzzer',{method:'GET',cache:'no-store'});if(!response.ok)throw new Error('Request failed');feedback.textContent='Buzzer test command received by ESP32.';}
  catch(e){feedback.textContent='Could not reach the ESP32. Check Wi-Fi connection.';}
  finally{btn.disabled=false;}
});
document.querySelectorAll('.nav a').forEach(a=>a.addEventListener('click',()=>{
  document.querySelectorAll('.nav a').forEach(x=>x.classList.remove('active'));a.classList.add('active');
}));
</script>
</body>
</html>
)rawliteral";

  html.replace("%TIME%", String(timeText));
  html.replace("%DATE%", String(dateText));
  html.replace("%COLOR%", String(colorHex));
  html.replace("%BRIGHT%", String(maxBright));
  html.replace("%BRIGHT_PERCENT%", String((maxBright * 100) / 255));
  html.replace("%H24_CHECKED%", use24h ? "checked" : "");
  html.replace("%AUTO_CHECKED%", autoBright ? "checked" : "");
  html.replace("%PRAYER_AUTO_CHECKED%", prayerAutoMode ? "checked" : "");
  html.replace("%FAJR%", formatPrayerTimeInput(prayerMinutes[0] >= 0 ? prayerMinutes[0] : 300));
  html.replace("%DHUHR%", formatPrayerTimeInput(prayerMinutes[1] >= 0 ? prayerMinutes[1] : 720));
  html.replace("%ASR%", formatPrayerTimeInput(prayerMinutes[2] >= 0 ? prayerMinutes[2] : 900));
  html.replace("%MAGHRIB%", formatPrayerTimeInput(prayerMinutes[3] >= 0 ? prayerMinutes[3] : 1080));
  html.replace("%ISHA%", formatPrayerTimeInput(prayerMinutes[4] >= 0 ? prayerMinutes[4] : 1200));
  html.replace("%PRAYER_STATUS%", !prayerTimesReady ? "Waiting for timings" : (prayerAutoMode ? "Automatic · updated daily" : "Manual · saved on device"));
  html.replace("%PRAYER_MODE_LABEL%", prayerAutoMode ? "AUTOMATIC · DAILY" : "MANUAL TIMETABLE");
  html.replace("%MANUAL_OPEN%", prayerAutoMode ? "" : "open");
  html.replace("%WIFI_STATUS%", WiFi.status() == WL_CONNECTED ? "ONLINE" : "OFFLINE");
  html.replace("%WIFI%", WiFi.status() == WL_CONNECTED ? "Connected" : "Disconnected");
  html.replace("%IP%", WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : "Not available");
  html.replace("%RTC%", rtcReady ? "Available" : "Not available");
  html.replace("%NTP%", ntpTimeValid ? "Synchronized" : "Not synchronized");
  html.replace("%DHT%", dhtReady ? "Working" : "Unavailable");
  html.replace("%TEMP%", dhtReady && !isnan(lastTemp) ? String(lastTemp, 1) + " °C" : "-- °C");
  html.replace("%HUM%", dhtReady && !isnan(lastHum) ? String(lastHum, 0) + " %" : "-- %");
  html.replace("%CITY%", locationReady ? detectedCity : "Not detected");
  html.replace("%WEATHER%", weatherReady && !isnan(outdoorTemp) ? String(outdoorTemp, 1) + " °C" : "Unavailable");
  html.replace("%SUNRISE%", sunriseHHMM >= 0 ? String(sunriseHHMM / 100) + ":" + (sunriseHHMM % 100 < 10 ? "0" : "") + String(sunriseHHMM % 100) : "Unavailable");
  html.replace("%SUNSET%", sunsetHHMM >= 0 ? String(sunsetHHMM / 100) + ":" + (sunsetHHMM % 100 < 10 ? "0" : "") + String(sunsetHHMM % 100) : "Unavailable");

  server.send(200, "text/html", html);
}

// =====================================================
// 31. SAVE WEB SETTINGS
// =====================================================

void handleSettings() {

  if (server.hasArg("color")) {

    String hex = server.arg("color");

    if (hex.length() == 7 && hex.charAt(0) == '#') {

      long value = strtol(hex.substring(1).c_str(), NULL, 16);

      color = CRGB(
        (value >> 16) & 0xFF,
        (value >> 8) & 0xFF,
        value & 0xFF
      );

      presetIndex = -1;
    }
  }

  if (server.hasArg("bright")) {

    maxBright = constrain(
      server.arg("bright").toInt(),
      10,
      255
    );
  }

  use24h = server.hasArg("h24");
  autoBright = server.hasArg("auto");

  prayerAutoMode = server.hasArg("prayerAuto");
  if (!prayerAutoMode) {
    int entered[5];
    bool valid = true;
    for (int i = 0; i < 5; i++) {
      entered[i] = server.hasArg(prayerFormKeys[i])
        ? parseTimeInput(server.arg(prayerFormKeys[i])) : -1;
      if (entered[i] < 0) valid = false;
    }
    if (valid) {
      for (int i = 0; i < 5; i++) prayerMinutes[i] = entered[i];
      prayerTimesReady = true;
      prayerTimesDateKey = makeDateKey(getClockTime());
      Serial.println("Prayer times: manual timetable saved");
    } else {
      // Keep the previous valid schedule if the submitted manual times are incomplete.
      prayerAutoMode = true;
      Serial.println("Prayer times: invalid manual entry; automatic mode restored");
    }
  } else {
    prayerTimesReady = false;
    prayerTimesDateKey = -1;
    if (WiFi.status() == WL_CONNECTED && locationReady) {
      fetchPrayerTimes(getClockTime());
    }
  }

  saveSettings();

  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "Settings saved");
}

// =====================================================
// 32. SETUP
// =====================================================

void setup() {

  Serial.begin(115200);

  delay(1000);

  Serial.println();
  Serial.println("================================");
  Serial.println("     ESP32 SMART DIGITAL CLOCK");
  Serial.println("================================");

  fallbackStartUs = esp_timer_get_time();

  pinMode(BTN_MODE, INPUT_PULLUP);
  pinMode(BTN_COLOR, INPUT_PULLUP);

  // Attach both buzzer pins to LEDC channels 0 and 1 (shared timer).
  bool buzzerAReady = ledcAttachChannel(BUZ_A, 2000, BUZ_RES, CH_A);
  bool buzzerBReady = ledcAttachChannel(BUZ_B, 2000, BUZ_RES, CH_B);
  buzzerTone(0);
  Serial.printf("Buzzer: %s\n", (buzzerAReady && buzzerBReady) ? "Differential driver ready" : "LEDC attach failed");

  if (USE_LDR) {
    analogReadResolution(12);
    pinMode(LDR_PIN, INPUT);
  }

  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, NUM_LEDS);

  FastLED.setBrightness(currentBright);
  FastLED.clear(true);

  // Preferences

  if (prefs.begin("clock", false)) {

    loadSettings();

    prefs.end();

  } else {

    Serial.println("Preferences: initialization failed");
  }

  // I2C / RTC

  Wire.begin(21, 22);

  if (rtc.begin()) {

    rtcReady = true;

    Serial.println("DS3231: Connected");

    if (rtc.lostPower()) {

      Serial.println("RTC: Lost power; waiting for NTP or compile time");

      rtc.adjust(compileTimeBase);
    }

  } else {

    rtcReady = false;

    Serial.println("DS3231: Not detected");
  }

  // DHT22

  if (USE_DHT22) {

    dht.begin();

    Serial.println("DHT22: Initialized");
  }

  // WiFi

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);

  Serial.println("WiFi: Connecting...");

  WiFi.begin(WIFI_NAME, WIFI_PASS);

  unsigned long wifiStart = millis();

  while (WiFi.status() != WL_CONNECTED &&
    millis() - wifiStart < 15000) {

    delay(250);

    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {

    wifiWasConnected = true;

    printWiFiStatus();

    syncNTP();

    updateOnlineData(true);

  } else {

    wifiWasConnected = false;

    Serial.println();
    Serial.println("WiFi: Offline mode");
  }

  // Web server

  server.on("/", HTTP_GET, handleRoot);
  server.on("/set", HTTP_GET, handleSettings);
  server.on("/test-buzzer", HTTP_GET, []() {
    Serial.println("WEB BUZZER TEST: command received");
    buzzerTone(2000);
    delay(200);
    buzzerTone(0);
    Serial.println("WEB BUZZER TEST: completed");
    server.send(200, "text/plain", "Buzzer test completed");
  });

  server.begin();

  Serial.println("Web server started");
  Serial.println("CLOCK READY");
}

// =====================================================
// 33. MAIN LOOP
// =====================================================

void loop() {

  server.handleClient();

  // Check alerts before Wi-Fi/network work so a slow request is less
  // likely to make the clock miss an hourly or prayer reminder.
  DateTime alertNow = getClockTime();
  checkClockAlerts(alertNow);

  static ButtonState modeButton;
  static ButtonState colorButton;


  // Mode button

  if (pressed(BTN_MODE, modeButton)) {

    beepModeButton();

    mode = (mode + 1) % 10;

    saveSettings();

    Serial.print("Display mode: ");
    Serial.println(mode);
  }

  // Color button

  if (pressed(BTN_COLOR, colorButton)) {

    beepModeButton();

    presetIndex++;

    if (presetIndex >= 5) {
      presetIndex = 0;
    }

    color = PRESETS[presetIndex];

    saveSettings();

    Serial.print("Color preset: ");
    Serial.println(presetIndex);
  }

  // WiFi management

  manageWiFi();

  // NTP synchronization

  if (WiFi.status() == WL_CONNECTED) {

    unsigned long interval =
      ntpTimeValid
      ? NTP_SYNC_INTERVAL
      : NTP_RETRY_INTERVAL;

    if (millis() - lastSyncAttempt >= interval) {
      syncNTP();
    }

    updateOnlineData();
  }

  // Sensor updates

  updateSensor();

  // Display updates

  if (millis() - lastShow >= DISPLAY_INTERVAL) {

    lastShow = millis();

    DateTime now = getClockTime();

    int displayMode = mode;

    // Automatic display cycle: 26 seconds

    if (mode == 0) {

      int s = now.second() % 26;

      if (s < 10) {
        displayMode = 1;
      }
      else if (s < 12) {
        displayMode = 2;
      }
      else if (s < 13) {
        displayMode = 5;
      }
      else if (s < 15) {
        displayMode = 3;
      }
      else if (s < 17) {
        displayMode = 4;
      }
      else if (s < 19) {
        displayMode = 6;
      }
      else if (s < 21) {
        displayMode = 7;
      }
      else if (s < 23) {
        displayMode = 8;
      }
      else {
        displayMode = 9;
      }
    }

    // Skip unavailable data modes

    if (displayMode == 3 && !dhtReady) {
      displayMode = 1;
    }

    if (displayMode == 4 && !dhtReady) {
      displayMode = 1;
    }

    if (displayMode == 6 && !locationReady) {
      displayMode = 1;
    }

    if (displayMode == 7 && !weatherReady) {
      displayMode = 1;
    }

    if (displayMode == 8 &&
        (!weatherReady || sunriseHHMM < 0)) {
      displayMode = 1;
    }

    if (displayMode == 9 &&
        (!weatherReady || sunsetHHMM < 0)) {
      displayMode = 1;
    }

    // Clear display

    FastLED.clear();

    // Display selection

    switch (displayMode) {

      case 1:
        showTime(now);
        break;

      case 2:
        showDate(now);
        break;

      case 3:
        showTemp();
        break;

      case 4:
        showHum();
        break;

      case 5:
        showYear(now);
        break;

      case 6:
        showCity();
        break;

      case 7:
        showOutdoorTemp();
        break;

      case 8:
        showOnlineTime(sunriseHHMM);
        break;

      case 9:
        showOnlineTime(sunsetHHMM);
        break;

      default:
        showTime(now);
        break;
    }

    // Weekday indicator

    showDay(now);

    // AM / PM indicator

    if (displayMode == 1 && !use24h) {

      leds[PM_LED] =
        now.hour() < 12
        ? AM_COLOR
        : PM_COLOR;

    } else {

      leds[PM_LED] = CRGB::Black;
    }

    // Brightness

    updateBrightness();

    // Update LEDs

    FastLED.show();
  }
}