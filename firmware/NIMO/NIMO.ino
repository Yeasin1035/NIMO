
// Forward declarations/types must precede Arduino-generated prototypes.
struct Eye;
enum NimoOtaAction : uint8_t { NIMO_OTA_CHECK = 0, NIMO_OTA_INSTALL = 1 };

// ==================================================
// NIMO ULTIMATE - DOIT ESP32 DEVKIT V1
// Rule-based desktop companion: expressive face, continuous shake reaction,
// clock/NTP/offline time, weather, alarms, Pomodoro, diagnostics and web dashboard.
// Board: DOIT ESP32 DEVKIT V1 (classic ESP32-WROOM-32)
// ==================================================

#include <WiFi.h>
#if __has_include(<esp_arduino_version.h>)
  #include <esp_arduino_version.h>
#endif
#include <WebServer.h>
#include <Preferences.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <mbedtls/sha256.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <Arduino_JSON.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "time.h"
#include <math.h>
#include <ctype.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSans9pt7b.h>

#include <MPU6050_tockn.h>
MPU6050 mpu6050(Wire);

// ==================================================
// YOUR CREDENTIALS - EDIT THESE
// ==================================================
// Wi-Fi credentials are entered through NIMO's setup hotspot/web page.
// They are stored in ESP32 NVS and are NOT hard-coded here.
String OPENWEATHER_API_KEY = "";

// Location/time settings are NOT hard-coded. They are configured from
// NIMO's web dashboard after Wi-Fi connects and stored in ESP32 NVS.
String CITY = "";
String COUNTRY_CODE = "";
int TIMEZONE_OFFSET_MINUTES = 0;
bool locationDetected = false;
bool locationConfigured = false;

// ==================================================
// HARDWARE CONFIGURATION
// --------------------------------------------------
// CHANGED FOR DOIT ESP32 DEVKIT V1:
// The original SDA/SCL pins (6, 7) are connected internally
// to the SPI flash chip on classic ESP32 modules and must
// NEVER be used as GPIO on a DEVKIT V1 board (it will not
// boot / will crash). Moved to the standard classic-ESP32
// I2C pins instead: SDA=21, SCL=22.
// TOUCH_PIN=4 is safe and unchanged (also a native touch pin, T0).
// ==================================================
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define SDA_PIN 21
#define SCL_PIN 22
#define TOUCH_PIN 4

// --- Alarm hardware ---
// ALARM_BTN_PIN: dedicated push button, wired to GND (uses internal pullup)
// Buzzer wiring currently tested with this build:
//   ESP32 3V3 -> buzzer +
//   buzzer -  -> GPIO25
// GPIO25 therefore works as an ACTIVE-LOW switch:
//   LOW  = buzzer ON
//   HIGH = buzzer OFF
#define ALARM_BTN_PIN 13
#define BUZZER_PIN 25
#define BUZZER_ON_LEVEL LOW
#define BUZZER_OFF_LEVEL HIGH

void setBuzzerOutput(bool on) {
  digitalWrite(BUZZER_PIN, on ? BUZZER_ON_LEVEL : BUZZER_OFF_LEVEL);
}

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// ==================================================
// MPU6050 MOTION VARIABLES
// ==================================================
#define CALIBRATION_SAMPLES 100
float calibAngleX = 0, calibAngleY = 0, calibAngleZ = 0;
bool isCalibrated = false;

float currentRoll = 0, currentPitch = 0;

float shakeIntensity = 0;
bool isShaking = false;
unsigned long shakeStartTime = 0;
unsigned long lastShakeTime = 0;
unsigned long shakeReleaseTime = 0;
const unsigned long SHAKE_RELEASE_MS = 450;
const float SHAKE_START_THRESHOLD = 20.0f;
const float SHAKE_KEEP_THRESHOLD = 12.0f;

bool isAngry = false;
unsigned long angryEndTime = 0;
const unsigned long ANGRY_DURATION = 2000;

float targetPupilX = 0, targetPupilY = 0;
float currentPupilX = 0, currentPupilY = 0;
const float SMOOTH_FACTOR = 0.4;

float lastAccelX = 0, lastAccelY = 0, lastAccelZ = 0;
float prevRoll = 0, prevPitch = 0;

// ==================================================
// WEATHER ICONS
// ==================================================
const unsigned char bmp_clear[] PROGMEM = {
  0x00,0x00,0x00,0x00,0x00,0x01,0x80,0x00,0x00,0x01,0x80,0x00,0x00,0x01,0x80,0x00,
  0x00,0x00,0x00,0x00,0x01,0x03,0xc0,0x80,0x00,0x0f,0xf0,0x00,0x00,0x3f,0xfc,0x00,
  0x00,0x7f,0xfe,0x00,0x00,0xff,0xff,0x00,0x06,0xff,0xff,0x60,0x06,0xff,0xff,0x60,
  0x06,0xff,0xff,0x60,0x00,0xff,0xff,0x00,0x3e,0xff,0xff,0x7c,0x3e,0xff,0xff,0x7c,
  0x3e,0xff,0xff,0x7c,0x00,0xff,0xff,0x00,0x06,0xff,0xff,0x60,0x06,0xff,0xff,0x60,
  0x06,0xff,0xff,0x60,0x00,0xff,0xff,0x00,0x00,0x7f,0xfe,0x00,0x00,0x3f,0xfc,0x00,
  0x01,0x0f,0xf0,0x80,0x00,0x03,0xc0,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x80,0x00,
  0x00,0x01,0x80,0x00,0x00,0x01,0x80,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00
};
const unsigned char bmp_clouds[] PROGMEM = {
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0xe0,0x00,
  0x00,0x0f,0xf8,0x00,0x00,0x1f,0xfc,0x00,0x00,0x3f,0xfe,0x00,0x00,0x3f,0xff,0x00,
  0x00,0x7f,0xff,0x80,0x00,0xff,0xff,0xc0,0x00,0xff,0xff,0xe0,0x01,0xff,0xff,0xf0,
  0x03,0xff,0xff,0xf8,0x07,0xff,0xff,0xfc,0x07,0xff,0xff,0xfc,0x0f,0xff,0xff,0xfe,
  0x0f,0xff,0xff,0xfe,0x1f,0xff,0xff,0xff,0x1f,0xff,0xff,0xff,0x1f,0xff,0xff,0xff,
  0x1f,0xff,0xff,0xff,0x1f,0xff,0xff,0xff,0x0f,0xff,0xff,0xfe,0x07,0xff,0xff,0xfc,
  0x03,0xff,0xff,0xf8,0x00,0xff,0xff,0xe0,0x00,0x3f,0xff,0x80,0x00,0x0f,0xfe,0x00,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00
};
const unsigned char bmp_rain[] PROGMEM = {
  0x00,0x00,0x00,0x00,0x00,0x03,0xe0,0x00,0x00,0x0f,0xf8,0x00,0x00,0x1f,0xfc,0x00,
  0x00,0x3f,0xfe,0x00,0x00,0x7f,0xff,0x80,0x00,0xff,0xff,0xc0,0x01,0xff,0xff,0xf0,
  0x03,0xff,0xff,0xf8,0x07,0xff,0xff,0xfc,0x0f,0xff,0xff,0xfe,0x1f,0xff,0xff,0xff,
  0x1f,0xff,0xff,0xff,0x1f,0xff,0xff,0xff,0x0f,0xff,0xff,0xfe,0x07,0xff,0xff,0xfc,
  0x03,0xff,0xff,0xf8,0x00,0xff,0xff,0xe0,0x00,0x3f,0xff,0x80,0x00,0x0f,0xfe,0x00,
  0x00,0x00,0x00,0x00,0x00,0x60,0x0c,0x00,0x00,0x60,0x0c,0x00,0x00,0xe0,0x1c,0x00,
  0x00,0xc0,0x18,0x00,0x03,0x80,0x70,0x00,0x03,0x80,0x70,0x00,0x03,0x00,0x60,0x00,
  0x02,0x00,0x40,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00
};
const unsigned char mini_sun[] PROGMEM = {
  0x00,0x00,0x01,0x80,0x00,0x00,0x10,0x08,0x04,0x20,0x03,0xc0,0x27,0xe4,0x07,0xe0,
  0x07,0xe0,0x27,0xe4,0x03,0xc0,0x04,0x20,0x10,0x08,0x00,0x00,0x01,0x80,0x00,0x00
};
const unsigned char mini_cloud[] PROGMEM = {
  0x00,0x00,0x00,0x00,0x01,0xc0,0x07,0xe0,0x0f,0xf0,0x1f,0xf8,0x1f,0xf8,0x3f,0xfc,
  0x3f,0xfc,0x7f,0xfe,0x3f,0xfe,0x1f,0xfc,0x0f,0xf0,0x00,0x00,0x00,0x00,0x00,0x00
};
const unsigned char mini_rain[] PROGMEM = {
  0x00,0x00,0x00,0x00,0x01,0xc0,0x07,0xe0,0x0f,0xf0,0x1f,0xf8,0x1f,0xf8,0x3f,0xfc,
  0x3f,0xfc,0x7f,0xfe,0x3f,0xfe,0x1f,0xfc,0x00,0x00,0x44,0x44,0x22,0x22,0x11,0x11
};
const unsigned char bmp_tiny_drop[] PROGMEM = { 0x10,0x38,0x7c,0xfe,0xfe,0x7c,0x38,0x00 };
const unsigned char bmp_dizzy_stars[] PROGMEM = {
  0x08,0x20,0x14,0x50,0x22,0x88,0x41,0x04,0x82,0x02,0x41,0x04,0x22,0x88,0x14,0x50,
  0x08,0x20,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00
};
const unsigned char bmp_angry_mark[] PROGMEM = {
  0x00,0x00,0x00,0x00,0x08,0x00,0x1c,0x00,0x3e,0x00,0x7f,0x00,0x3e,0x00,0x1c,0x00,
  0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00
};

// ==================================================
// EMOTION PARTICLES
// ==================================================
const unsigned char bmp_heart[] PROGMEM = {
  0x00,0x00,0x0c,0x60,0x1e,0xf0,0x3f,0xf8,0x7f,0xfc,0x7f,0xfc,0x7f,0xfc,0x3f,0xf8,
  0x1f,0xf0,0x0f,0xe0,0x07,0xc0,0x03,0x80,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00
};
const unsigned char bmp_zzz[] PROGMEM = {
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x3c,0x00,0x0c,0x00,0x18,0x00,0x30,0x00,0x7e,
  0x00,0x00,0x3c,0x00,0x0c,0x00,0x18,0x00,0x30,0x00,0x7c,0x00,0x00,0x00,0x00,0x00
};

// ==================================================
// GLOBALS
// ==================================================
int currentPage = 0; // Existing renderer IDs: 0=Motion/Face, 1=Clock, 2=Weather, 3=Alarm, 4=Pomodoro, 5=Timer, 6=System
int subPage = 0;

// NIMO 1.0.1 navigation shell. Existing application engines/renderers remain
// intact; this state machine only controls which screen is currently visible.
enum NimoUiMode : uint8_t { NIMO_UI_MAIN_MENU, NIMO_UI_CLOCK_MENU, NIMO_UI_APP };
NimoUiMode nimoUiMode = NIMO_UI_MAIN_MENU;
uint8_t nimoMainMenuIndex = 0;
uint8_t nimoClockMenuIndex = 0;
bool nimoSetupComplete = false;
bool nimoAppEnabled[4] = { true, true, true, true }; // Clock, Weather, Motion, Settings
bool nimoClockAppEnabled[5] = { true, true, true, true, true };
Preferences nimoUiPrefs;

const char* const NIMO_MAIN_MENU_LABELS[] = { "Clock", "Weather", "Motion", "Settings" };
const uint8_t NIMO_MAIN_MENU_PAGES[] = { 1, 2, 0, 6 };
const char* const NIMO_CLOCK_MENU_LABELS[] = { "Clock & Date", "Timer", "Pomodoro", "Alarm", "Stopwatch" };

// ==================================================
// POMODORO ENGINE
// ==================================================
enum PomodoroState { POMO_IDLE, POMO_FOCUS, POMO_SHORT_BREAK, POMO_LONG_BREAK, POMO_PAUSED };
PomodoroState pomoState = POMO_IDLE;
PomodoroState pomoStateBeforePause = POMO_FOCUS;
unsigned long pomoEndMillis = 0;
unsigned long pomoPausedRemaining = 0;
int pomoFocusMinutes = 25;
int pomoShortMinutes = 5;
int pomoLongMinutes = 15;
int pomoSessionsTarget = 4;
int pomoCompletedSessions = 0;
bool pomoAutoStart = true;
unsigned long pomoLastBeep = 0;
Preferences pomoPrefs;

// ==================================================
// COUNTDOWN + STOPWATCH TIMER
// ==================================================
enum TimerMode { TIMER_COUNTDOWN, TIMER_STOPWATCH };
TimerMode timerMode = TIMER_COUNTDOWN;
enum TimerState { TIMER_IDLE, TIMER_RUNNING, TIMER_PAUSED, TIMER_DONE };
TimerState timerState = TIMER_IDLE;
Preferences timerPrefs;
unsigned long timerDurationMs = 5UL * 60UL * 1000UL;
unsigned long timerEndMs = 0;
unsigned long timerElapsedBeforePause = 0;
unsigned long timerStartedAt = 0;
bool timerEditMode = false;
bool timerButtonSinglePending = false;
unsigned long timerButtonPendingAt = 0;
void saveTimerSettings();
int tapCounter = 0;
unsigned long lastTapTime = 0;
bool lastPinState = false;
unsigned long pressStartTime = 0;
bool isLongPressHandled = false;
const unsigned long LONG_PRESS_TIME = 800;
const unsigned long DOUBLE_TAP_DELAY = 300;
const unsigned long SET_SAVE_TOUCH_TIME = 3000;

// ==================================================
// NIMO UI SETTINGS + MENU HELPERS
// ==================================================
void loadNimoUiSettings() {
  nimoUiPrefs.begin("nimoui", true);
  nimoSetupComplete = nimoUiPrefs.getBool("setup", false);
  nimoAppEnabled[0] = nimoUiPrefs.getBool("appClock", true);
  nimoAppEnabled[1] = nimoUiPrefs.getBool("appWeather", true);
  nimoAppEnabled[2] = nimoUiPrefs.getBool("appMotion", true);
  nimoAppEnabled[3] = nimoUiPrefs.getBool("appSettings", true);
  nimoClockAppEnabled[0] = nimoUiPrefs.getBool("clockDate", true);
  nimoClockAppEnabled[1] = nimoUiPrefs.getBool("clockTimer", true);
  nimoClockAppEnabled[2] = nimoUiPrefs.getBool("clockPomo", true);
  nimoClockAppEnabled[3] = nimoUiPrefs.getBool("clockAlarm", true);
  nimoClockAppEnabled[4] = nimoUiPrefs.getBool("clockStopwatch", true);
  nimoUiPrefs.end();
}

void saveNimoUiSettings() {
  nimoUiPrefs.begin("nimoui", false);
  nimoUiPrefs.putBool("setup", nimoSetupComplete);
  nimoUiPrefs.putBool("appClock", nimoAppEnabled[0]);
  nimoUiPrefs.putBool("appWeather", nimoAppEnabled[1]);
  nimoUiPrefs.putBool("appMotion", nimoAppEnabled[2]);
  nimoUiPrefs.putBool("appSettings", nimoAppEnabled[3]);
  nimoUiPrefs.putBool("clockDate", nimoClockAppEnabled[0]);
  nimoUiPrefs.putBool("clockTimer", nimoClockAppEnabled[1]);
  nimoUiPrefs.putBool("clockPomo", nimoClockAppEnabled[2]);
  nimoUiPrefs.putBool("clockAlarm", nimoClockAppEnabled[3]);
  nimoUiPrefs.putBool("clockStopwatch", nimoClockAppEnabled[4]);
  nimoUiPrefs.end();
}

uint8_t nimoEnabledMainMenuCount() {
  uint8_t count = 0;
  for (uint8_t i = 0; i < 4; ++i) if (nimoAppEnabled[i]) ++count;
  return count;
}

uint8_t nimoEnabledClockMenuCount() {
  uint8_t count = 0;
  for (uint8_t i = 0; i < 5; ++i) if (nimoClockAppEnabled[i]) ++count;
  return count;
}

uint8_t nimoClockMenuIndexToApp(uint8_t visibleIndex) {
  for (uint8_t i = 0; i < 5; ++i) {
    if (!nimoClockAppEnabled[i]) continue;
    if (visibleIndex == 0) return i;
    --visibleIndex;
  }
  return 0;
}

uint8_t nimoMainMenuIndexToApp(uint8_t visibleIndex) {
  for (uint8_t i = 0; i < 4; ++i) {
    if (!nimoAppEnabled[i]) continue;
    if (visibleIndex == 0) return i;
    --visibleIndex;
  }
  return 0;
}

void nimoMoveMenuSelection(int direction) {
  if (nimoUiMode == NIMO_UI_MAIN_MENU) {
    uint8_t count = nimoEnabledMainMenuCount();
    if (count == 0) { nimoMainMenuIndex = 0; return; }
    nimoMainMenuIndex = (uint8_t)((nimoMainMenuIndex + count + direction) % count);
  } else if (nimoUiMode == NIMO_UI_CLOCK_MENU) {
    uint8_t count = nimoEnabledClockMenuCount();
    if (count == 0) { nimoClockMenuIndex = 0; return; }
    nimoClockMenuIndex = (uint8_t)((nimoClockMenuIndex + count + direction) % count);
  }
}

void nimoOpenSelectedMenuItem() {
  if (nimoUiMode == NIMO_UI_MAIN_MENU) {
    if (nimoEnabledMainMenuCount() == 0) return;
    uint8_t app = nimoMainMenuIndexToApp(nimoMainMenuIndex);
    if (app == 0) {
      nimoUiMode = NIMO_UI_CLOCK_MENU;
      nimoClockMenuIndex = 0;
    } else {
      currentPage = NIMO_MAIN_MENU_PAGES[app];
      subPage = 0;
      nimoUiMode = NIMO_UI_APP;
    }
  } else if (nimoUiMode == NIMO_UI_CLOCK_MENU) {
    if (nimoEnabledClockMenuCount() == 0) return;
    uint8_t app = nimoClockMenuIndexToApp(nimoClockMenuIndex);
    switch (app) {
      case 0: currentPage = 1; timerMode = TIMER_COUNTDOWN; break;
      case 1: currentPage = 5; timerMode = TIMER_COUNTDOWN; break;
      case 2: currentPage = 4; break;
      case 3: currentPage = 3; break;
      case 4: currentPage = 5; timerMode = TIMER_STOPWATCH; resetTimer(); break;
    }
    subPage = 0;
    nimoUiMode = NIMO_UI_APP;
  }
  tapCounter = 0;
}

void nimoExitCurrentScreen() {
  if (nimoUiMode == NIMO_UI_APP) {
    if (currentPage == 5 && timerMode == TIMER_STOPWATCH) resetTimer();
    nimoUiMode = (currentPage == 1 || currentPage == 3 || currentPage == 4 || currentPage == 5)
      ? NIMO_UI_CLOCK_MENU : NIMO_UI_MAIN_MENU;
    subPage = 0;
  } else if (nimoUiMode == NIMO_UI_CLOCK_MENU) {
    nimoUiMode = NIMO_UI_MAIN_MENU;
  }
  tapCounter = 0;
}

void drawNimoSetupPrompt() {
  display.setFont(NULL);
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(14, 2); display.print("PLEASE SET ME UP!");
  display.setCursor(0, 16); display.print("WiFi: NIMO-Setup");
  display.setCursor(0, 28); display.print("Pass: nimo1234");
  display.setCursor(0, 40); display.print("Open: 192.168.4.1");
  display.setCursor(0, 55); display.print("Finish in dashboard");
}

void drawNimoMenu(const char* title, const char* const* labels, uint8_t count, uint8_t selected) {
  display.setFont(NULL);
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0); display.print(title);
  display.drawFastHLine(0, 11, 128, SSD1306_WHITE);
  uint8_t first = selected > 2 ? selected - 2 : 0;
  if (first + 4 > count) first = count > 4 ? count - 4 : 0;
  for (uint8_t row = 0; row < 4 && first + row < count; ++row) {
    uint8_t item = first + row;
    int y = 15 + row * 12;
    if (item == selected) {
      display.fillRoundRect(0, y - 1, 128, 11, 2, SSD1306_WHITE);
      display.setTextColor(SSD1306_BLACK);
    } else display.setTextColor(SSD1306_WHITE);
    display.setCursor(5, y); display.print(labels[item]);
  }
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 58); display.print("TOUCH:NEXT  BTN:OPEN");
}



// ==================================================
// ALARM STATE (new)
// ==================================================
int alarmHour = 7;
int alarmMinute = 0;
bool alarmEnabled = false;
bool alarmSetMode = false;
bool alarmSettingHour = true;

// Clock manual-setting mode. The same physical push button is used for
// both Clock and Alarm pages. The value is written into the ESP32 system
// clock, so it can continue running when Wi-Fi is unavailable.
bool clockSetMode = false;
bool clockSettingHour = true;
int manualClockHour = 0;
int manualClockMinute = 0;
unsigned long settingTouchStart = 0;
bool settingTouchHeld = false;
bool settingTouchSaveHandled = false;

// Persistent alarm storage in ESP32 NVS (survives power loss/restart).
Preferences alarmPrefs;

// ==================================================
// WI-FI SETUP PORTAL
// ==================================================
WebServer setupServer(80);
Preferences wifiPrefs;
Preferences weatherPrefs;
unsigned long lastWeatherUpdate = 0;
bool setupPortalActive = false;
bool webServerStarted = false;
bool wifiConnectPending = false;
bool lastWiFiConnected = false;  // FIX: declared before handleWiFiChange() uses it.
unsigned long wifiConnectStartMs = 0;
unsigned long wifiLostSince = 0;
const unsigned long WIFI_CONNECT_TIMEOUT_MS = 15000UL;
const unsigned long WIFI_OFFLINE_GRACE_MS = 10000UL;
String savedWiFiSSID;
String savedWiFiPassword;

// NIMO network modes. Repeater mode uses the ESP32 AP for clients and STA
// for the upstream router. NAPT is available through the Arduino-ESP32 3.x API.
enum NimoWiFiMode { NIMO_WIFI_OFF = 0, NIMO_WIFI_HOTSPOT = 1, NIMO_WIFI_REPEATER = 2 };
NimoWiFiMode nimoWiFiMode = NIMO_WIFI_OFF;
Preferences nimoNetworkPrefs;

// ==================================================
// NIMO AVATAR SYSTEM (independent NVS namespace)
// ==================================================
Preferences avatarPrefs;

// ==================================================
// NIMO OTA UPDATE CONFIGURATION
// ==================================================
// Increment this value for every published firmware release.
#define NIMO_FIRMWARE_VERSION "1.0.1"

const char* NIMO_OTA_MANIFEST_URL =
  "https://raw.githubusercontent.com/Yeasin1035/NIMO/main/firmware/manifest.json";
const char* NIMO_OTA_RELEASE_PREFIX =
  "https://github.com/Yeasin1035/NIMO/releases/download/";

// DigiCert Global Root G2. TLS validation remains enabled; no insecure fallback.
static const char NIMO_OTA_ROOT_CA[] PROGMEM = R"NIMOCA(
-----BEGIN CERTIFICATE-----
MIIDjjCCAnagAwIBAgIQAzrx5qcRqaC7KGSxHQn65TANBgkqhkiG9w0BAQsFADBh
MQswCQYDVQQGEwJVUzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3
d3cuZGlnaWNlcnQuY29tMSAwHgYDVQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBH
MjAeFw0xMzA4MDExMjAwMDBaFw0zODAxMTUxMjAwMDBaMGExCzAJBgNVBAYTAlVT
MRUwEwYDVQQKEwxEaWdpQ2VydCBJbmMxGTAXBgNVBAsTEHd3dy5kaWdpY2VydC5j
b20xIDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IEcyMIIBIjANBgkqhkiG
9w0BAQEFAAOCAQ8AMIIBCgKCAQEAuzfNNNx7a8myaJCtSnX/RrohCgiN9RlUyfuI
2/Ou8jqJkTx65qsGGmvPrC3oXgkkRLpimn7Wo6h+4FR1IAWsULecYxpsMNzaHxmx
1x7e/dfgy5SDN67sH0NO3Xss0r0upS/kqbitOtSZpLYl6ZtrAGCSYP9PIUkY92eQ
q2EGnI/yuum06ZIya7XzV+hdG82MHauVBJVJ8zUtluNJbd134/tJS7SsVQepj5Wz
tCO7TG1F8PapspUwtP1MVYwnSlcUfIKdzXOS0xZKBgyMUNGPHgm+F6HmIcr9g+UQ
vIOlCsRnKPZzFBQ9RnbDhxSJITRNrw9FDKZJobq7nMWxM4MphQIDAQABo0IwQDAP
BgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB/wQEAwIBhjAdBgNVHQ4EFgQUTiJUIBiV
5uNu5g/6+rkS7QYXjzkwDQYJKoZIhvcNAQELBQADggEBAGBnKJRvDkhj6zHd6mcY
1Yl9PMWLSn/pvtsrF9+wX3N3KjITOYFnQoQj8kVnNeyIv/iPsGEMNKSuIEyExtv4
NeF22d+mQrvHRAiGfzZ0JFrabA0UWTW98kndth/Jsw1HKj2ZL7tcu7XUIOGZX1NG
Fdtom/DzMNU+MeKNhJ7jitralj41E6Vf8PlwUHBHQRFXGU7Aj64GxJUTFy8bJZ91
8rGOmaFvE7FBcf6IKshPECBV1/MUReXgRPTqh5Uykw7+U0b6LJ3/iyK5S9kJRaTe
pLiaWN0bfVKfjllDiIGknibVb63dDcY3fe0Dkhvld1927jyNxF1WW6LZZm6zNTfl
MrY=
-----END CERTIFICATE-----
)NIMOCA";

const uint32_t NIMO_OTA_FIRST_CHECK_DELAY_MS = 30000UL;
const uint32_t NIMO_OTA_CHECK_INTERVAL_MS = 6UL * 60UL * 60UL * 1000UL;
const uint32_t NIMO_OTA_DOWNLOAD_TIMEOUT_MS = 30000UL;

struct NimoOtaSnapshot {
  bool busy;
  bool available;
  int progress;
  char status[112];
  char version[32];
  char releaseNotes[256];
  char firmwareUrl[320];
  char sha256[65];
};

void nimoOtaGetSnapshot(NimoOtaSnapshot& out);

static portMUX_TYPE nimoOtaMux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool nimoOtaBusy = false;
static volatile bool nimoOtaAvailable = false;
static volatile int nimoOtaProgress = 0;
static char nimoOtaStatus[112] = "Not checked yet";
static char nimoOtaVersion[32] = "";
static char nimoOtaReleaseNotes[256] = "";
static char nimoOtaFirmwareUrl[320] = "";
static char nimoOtaSha256[65] = "";
static uint32_t nimoOtaNextCheckMs = 0;
static Preferences nimoOtaPrefs;

// Manual dashboard upload shares the same OTA lock and inactive partition.
// The browser-selected image is validated by ESP32 Update before boot selection.
static bool nimoManualUploadActive = false;
static bool nimoManualUploadFailed = false;
// True only after the manual uploader itself acquires the shared OTA lock.
static bool nimoManualUploadOwnsOtaLock = false;
static size_t nimoManualUploadBytes = 0;
static size_t nimoManualUploadLimit = 0;
static volatile bool nimoOtaRestartPending = false;
static uint32_t nimoOtaRestartAtMs = 0;

bool avatarEnabled = true;       // Original expressive face remains as fallback.
uint8_t avatarCharacter = 0;     // 0=Sunny, 1=Kai, 2=Mira
uint8_t avatarHair = 0;          // 0=default, 1=short, 2=long, 3=spiky
uint8_t avatarOutfit = 0;        // 0=casual, 1=hoodie, 2=formal, 3=overall
uint8_t avatarAccessory = 0;     // 0=none, 1=glasses, 2=hair clip
unsigned long avatarLastFrame = 0;
float avatarBob = 0.0f;

void loadAvatarSettings() {
  avatarPrefs.begin("avatar", true);
  avatarEnabled = avatarPrefs.getBool("enabled", true);
  avatarCharacter = avatarPrefs.getUChar("character", 0);
  avatarHair = avatarPrefs.getUChar("hair", 0);
  avatarOutfit = avatarPrefs.getUChar("outfit", 0);
  avatarAccessory = avatarPrefs.getUChar("accessory", 0);
  avatarPrefs.end();
  if (avatarCharacter > 2) avatarCharacter = 0;
  if (avatarHair > 3) avatarHair = 0;
  if (avatarOutfit > 3) avatarOutfit = 0;
  if (avatarAccessory > 2) avatarAccessory = 0;
}

void saveAvatarSettings() {
  avatarPrefs.begin("avatar", false);
  avatarPrefs.putBool("enabled", avatarEnabled);
  avatarPrefs.putUChar("character", avatarCharacter);
  avatarPrefs.putUChar("hair", avatarHair);
  avatarPrefs.putUChar("outfit", avatarOutfit);
  avatarPrefs.putUChar("accessory", avatarAccessory);
  avatarPrefs.end();
}
String nimoAPSSID = "NIMO-Repeater";
String nimoAPPassword = "nimo1234";
bool wifiModeChangePending = false;
bool nimoAPStarted = false;
bool nimoNAPTEnabled = false;
bool nimoRepeaterUnsupported = false;
const IPAddress NIMO_AP_IP(192, 168, 77, 1);
const IPAddress NIMO_AP_MASK(255, 255, 255, 0);
const IPAddress NIMO_AP_LEASE_START(192, 168, 77, 2);
const IPAddress NIMO_AP_DNS(1, 1, 1, 1);

#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  #define NIMO_HAS_NAPT_API 1
#else
  #define NIMO_HAS_NAPT_API 0
#endif

const char* SETUP_AP_NAME = "NIMO-Setup";
const char* SETUP_AP_PASSWORD = "nimo1234";

String htmlEscape(const String& input) {
  String out = input;
  out.replace("&", "&amp;");
  out.replace("<", "&lt;");
  out.replace(">", "&gt;");
  out.replace("\"", "&quot;");
  out.replace("'", "&#39;");
  return out;
}

String setupPage(const String& message) {
  String html = R"HTML(<!doctype html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>NIMO Wi-Fi Setup</title>
<style>body{font-family:Arial,sans-serif;max-width:420px;margin:35px auto;padding:20px;background:#111;color:#fff}input{width:100%;box-sizing:border-box;padding:12px;margin:7px 0 15px;border-radius:8px;border:1px solid #555;background:#222;color:#fff}button{width:100%;padding:13px;border:0;border-radius:8px;font-size:16px;background:#fff;color:#111}h1{margin-bottom:5px}small{color:#bbb}.msg{padding:10px;background:#222;border-radius:8px;margin:12px 0}</style>
</head><body><h1>NIMO Wi-Fi Setup</h1>
<small>Enter the Wi-Fi network NIMO should use for internet time, location and weather.</small>
)HTML";
  if (message.length()) { html += "<div class='msg'>" + htmlEscape(message) + "</div>"; }
  html += R"HTML(<form method="POST" action="/save">
<label>Wi-Fi name (SSID)</label>
<input name="ssid" maxlength="64" required>
<label>Wi-Fi password</label>
<input name="password" type="password" maxlength="64">
<button type="submit">Save & Connect</button></form>
</body></html>)HTML";
  return html;
}

String dashboardPage(const String& message) {
  String html = R"HTML(<!doctype html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>NIMO Dashboard</title>
<style>body{font-family:Arial,sans-serif;max-width:460px;margin:20px auto;padding:18px;background:#111;color:#fff}input,select{width:100%;box-sizing:border-box;padding:11px;margin:6px 0 12px;border-radius:8px;border:1px solid #555;background:#222;color:#fff}button{width:100%;padding:12px;border:0;border-radius:8px;font-size:16px;background:#fff;color:#111;margin-top:6px}h1{margin-bottom:4px}.msg{padding:10px;background:#222;border-radius:8px;margin:12px 0}.muted{color:#aaa;font-size:13px}</style>
</head><body><h1>NIMO</h1>
<div class='muted'>Set the city for weather and choose the UTC offset for the clock. Use +06:00 for Bangladesh. NIMO then gets the exact current time from NTP over Wi-Fi.</div>
)HTML";
  if (message.length()) html += "<div class='msg'>" + htmlEscape(message) + "</div>";
  html += "<form method='POST' action='/save-location'>";
  html += "<label>City</label><input name='city' maxlength='64' value='" + htmlEscape(CITY) + "' required>";
  html += "<label>Country code</label><input name='country' maxlength='2' value='" + htmlEscape(COUNTRY_CODE) + "' required>";
  html += "<label>UTC offset</label><select name='offset' required>";
  for (int m = -720; m <= 840; m += 15) {
    int ah = abs(m) / 60; int am = abs(m) % 60;
    char label[16];
    sprintf(label, "%s%02d:%02d", (m >= 0 ? "+" : "-"), ah, am);
    html += "<option value='" + String(m) + "'" + (m == TIMEZONE_OFFSET_MINUTES ? " selected" : "") + ">" + String(label) + "</option>";
  }
  html += "</select>";
  html += "<label>OpenWeather API key</label><input name='apikey' type='password' maxlength='128' value='" + htmlEscape(OPENWEATHER_API_KEY) + "' required>";
  html += "<button type='submit'>Save Settings & Sync</button></form>";
  html += R"HTML(<form method="POST" action="/sync"><button type="submit">Sync Clock & Weather Now</button></form>
<form method="POST" action="/buzzer-test"><button type="submit">Test Buzzer (2s)</button></form>
<p class='muted'>Wi-Fi network: )HTML";
  html += htmlEscape(WiFi.SSID());
  html += R"HTML(<br>Device IP: )HTML";
  html += WiFi.localIP().toString();
  html += "<br>NIMO AP IP: ";
  html += (nimoAPStarted ? NIMO_AP_IP.toString() : String("OFF"));
  html += "<br>NIMO AP: ";
  html += (nimoAPStarted ? "ON" : "OFF");
  html += "<br>Repeater NAT: ";
  html += (nimoNAPTEnabled ? "ACTIVE" : (nimoRepeaterUnsupported ? "UNAVAILABLE IN THIS CORE" : "INACTIVE"));
  html += R"HTML(</p><hr><h2>Wi-Fi Credentials</h2>
<p class='muted'>Change the network NIMO connects to. Leave the password blank to keep the saved password, or select the checkbox to connect to a network with no password.</p>
<form method='POST' action='/change-wifi'>
<label>Wi-Fi name (SSID)</label>
<input name='ssid' maxlength='32' required value=')HTML";
  html += htmlEscape(WiFi.SSID());
  html += R"HTML('>
<label>New Wi-Fi password</label>
<input name='password' type='password' maxlength='64' placeholder='Leave blank to keep current password'>
<label><input style='width:auto;margin-right:8px' type='checkbox' name='open_network' value='1'>This network has no password</label>
<button type='submit'>Save Wi-Fi & Reconnect</button></form>
<hr><h2>Wi-Fi Operating Mode</h2>
<p class='muted'>Repeater connects to your router and broadcasts a second network. Hotspot creates a local network without internet. Off disables NIMO's extra access point.</p>
<form method='POST' action='/wifi-mode'>
<label>Mode</label><select name='mode'>)HTML";
  html += String("<option value='off'") + (nimoWiFiMode == NIMO_WIFI_OFF ? " selected" : "") + ">Off (normal Wi-Fi client)</option>";
  html += String("<option value='hotspot'") + (nimoWiFiMode == NIMO_WIFI_HOTSPOT ? " selected" : "") + ">Local Hotspot</option>";
  html += String("<option value='repeater'") + (nimoWiFiMode == NIMO_WIFI_REPEATER ? " selected" : "") + ">Wi-Fi Repeater</option>";
  html += R"HTML(</select>
<label>Broadcast network name</label><input name='ap_ssid' maxlength='32' value=')HTML";
  html += htmlEscape(nimoAPSSID);
  html += R"HTML(' required>
<label>Broadcast network password</label><input name='ap_password' type='password' maxlength='63' placeholder='Leave blank to keep current password'>
<button type='submit'>Save & Apply Wi-Fi Mode</button></form>
<p class='muted'>Repeater network address: 192.168.77.1. The ESP32 uses one 2.4 GHz radio, so speed and capacity are limited. Arduino-ESP32 3.x is required for built-in NAPT internet sharing.</p>
<hr><h2>Pomodoro</h2><form method="POST" action="/pomo-save"><label>Focus minutes</label><input name="focus" type="number" min="1" max="99" value=")HTML" + String(pomoFocusMinutes) + R"HTML("><label>Short break</label><input name="short" type="number" min="1" max="60" value=")HTML" + String(pomoShortMinutes) + R"HTML("><label>Long break</label><input name="long" type="number" min="1" max="90" value=")HTML" + String(pomoLongMinutes) + R"HTML("><label>Sessions</label><input name="target" type="number" min="1" max="12" value=")HTML" + String(pomoSessionsTarget) + R"HTML("><button type="submit">Save Pomodoro</button></form><form method="POST" action="/pomo-start"><button>Start Focus</button></form><form method="POST" action="/pomo-stop"><button>Stop Pomodoro</button></form>)HTML";
  // Menu configuration is stored independently from Wi-Fi and application data.
  html += R"HTML(<hr><h2>OLED App Menu</h2><p class='muted'>Choose which main-menu applications appear on NIMO. Clock tools remain inside the Clock submenu.</p><form method='POST' action='/menu-save'>)HTML";
  html += String("<label><input style='width:auto' type='checkbox' name='clock' value='1'") + (nimoAppEnabled[0] ? " checked" : "") + ">Clock (includes Timer, Pomodoro, Alarm & Stopwatch)</label>";
  html += String("<label><input style='width:auto' type='checkbox' name='weather' value='1'") + (nimoAppEnabled[1] ? " checked" : "") + ">Weather</label>";
  html += String("<label><input style='width:auto' type='checkbox' name='motion' value='1'") + (nimoAppEnabled[2] ? " checked" : "") + ">Motion / Face</label>";
  html += String("<label><input style='width:auto' type='checkbox' name='settings' value='1'") + (nimoAppEnabled[3] ? " checked" : "") + ">Settings / System</label>";
  html += "<h3>Clock submenu</h3>";
  const char* clockFieldNames[] = {"clockDate", "clockTimer", "clockPomo", "clockAlarm", "clockStopwatch"};
  const char* clockFieldLabels[] = {"Clock & Date", "Timer", "Pomodoro", "Alarm", "Stopwatch"};
  for (uint8_t i = 0; i < 5; ++i) {
    html += String("<label><input style='width:auto' type='checkbox' name='") + clockFieldNames[i] + "' value='1'" + (nimoClockAppEnabled[i] ? " checked" : "") + ">" + clockFieldLabels[i] + "</label>";
  }
  html += R"HTML(<button type='submit'>Save App Menu</button></form>)HTML";
  html += String("<p class='muted'>Initial setup: ") + (nimoSetupComplete ? "Completed" : "Not completed") + R"HTML(</p><form method='POST' action='/complete-setup'><button type='submit'>Finish NIMO Setup</button></form>)HTML";

  // Firmware updater. Status is refreshed asynchronously without blocking the robot UI.
  NimoOtaSnapshot otaView;
  nimoOtaGetSnapshot(otaView);
  html += R"HTML(<hr><h2>Firmware Updates</h2><p class='muted'>Installed firmware: )HTML";
  html += NIMO_FIRMWARE_VERSION;
  html += R"HTML(</p><p id='nimoOtaStatus' class='msg'>)HTML";
  html += htmlEscape(String(otaView.status));
  html += R"HTML(</p><p id='nimoOtaVersion' class='muted'>)HTML";
  if (otaView.available) html += "Available version: " + htmlEscape(String(otaView.version));
  else html += "No update currently available.";
  html += R"HTML(</p><p id='nimoOtaNotes' class='muted'>)HTML";
  html += htmlEscape(String(otaView.releaseNotes));
  html += R"HTML(</p><p id='nimoOtaProgress' class='muted'>Progress: )HTML";
  html += String(otaView.progress);
  html += R"HTML(%</p><form method='POST' action='/ota-check'><button type='submit'>Check for Updates</button></form>
<form id='nimoOtaInstallForm' method='POST' action='/ota-install' style='display:)HTML";
  html += otaView.available ? "block" : "none";
  html += R"HTML('><button type='submit'>Install Update</button></form>
<script>
async function refreshNimoOtaStatus(){
  try{
    const r=await fetch('/ota-status',{cache:'no-store'});
    if(!r.ok)return;
    const d=await r.json();
    document.getElementById('nimoOtaStatus').textContent=d.status||'Unknown';
    document.getElementById('nimoOtaVersion').textContent=d.available?'Available version: '+d.version:'Installed firmware: '+d.current;
    document.getElementById('nimoOtaNotes').textContent=d.notes||'';
    document.getElementById('nimoOtaProgress').textContent='Progress: '+d.progress+'%';
    document.getElementById('nimoOtaInstallForm').style.display=d.available&&!d.busy?'block':'none';
  }catch(e){}
}
setInterval(refreshNimoOtaStatus,2000);
refreshNimoOtaStatus();
</script>)HTML";
  html += R"HTML(
<div id='nimoManualUpload'>
<h3>Manual firmware upload</h3>
<p class='muted'>Choose a trusted NIMO .bin firmware file. The ESP32 checks the image, size and flash write before selecting it for the next boot. This manual path does not authenticate who built the file; only use firmware from a source you trust.</p>
<form id='nimoManualUploadForm' method='POST' action='/ota-upload' enctype='multipart/form-data'>
<input type='file' name='firmware' accept='.bin,application/octet-stream' required>
<button id='nimoManualUploadButton' type='submit'>Upload & Install Firmware</button>
</form>
<p class='muted'>Keep NIMO powered and connected until the upload finishes. The device restarts only after it has sent the upload result.</p>
</div>
<script>
(function(){
 const f=document.getElementById('nimoManualUploadForm');
 const b=document.getElementById('nimoManualUploadButton');
 f.addEventListener('submit',function(e){
   const file=f.querySelector('input[type=file]').files[0];
   if(!file || !file.name.toLowerCase().endsWith('.bin')){
     e.preventDefault(); alert('Choose a .bin firmware file.'); return;
   }
   if(!confirm('Install this firmware on NIMO? Make sure it is the correct build for your ESP32 board.')){e.preventDefault();return;}
   b.disabled=true; b.textContent='Uploading firmware…';
 });
})();
</script>)HTML";

  // Avatar Studio: compact controls plus a colour preview. The ESP32 stores
  // only the selected part IDs; the OLED renderer draws the matching sprite.
  html += R"HTML(<hr><h2>Avatar Studio</h2>
<p class='muted'>Choose NIMO's character and appearance. Changes are saved in a separate memory area and do not affect Wi-Fi, clock, alarm or timer settings.</p>
<style>
.avatar-card{background:#20202a;border:1px solid #444;border-radius:14px;padding:14px;margin:12px 0;text-align:center}
.avatar-stage{height:190px;display:flex;align-items:center;justify-content:center;background:radial-gradient(circle,#45445c,#171720);border-radius:10px}
.avatar-stage svg{height:180px;width:130px;overflow:visible}
.avatar-stage .skin{fill:#f2c6a0}.avatar-stage .hair{fill:#30233a}.avatar-stage .shirt{fill:#56a8d8}.avatar-stage .pants{fill:#35445f}.avatar-stage .shoe{fill:#222}
.avatar-stage .eye{fill:#24202b}.avatar-stage .mouth{fill:none;stroke:#9b4d52;stroke-width:2.5;stroke-linecap:round}
.avatar-stage[data-character='1'] .skin{fill:#b97850}.avatar-stage[data-character='1'] .hair{fill:#171717}
.avatar-stage[data-character='2'] .skin{fill:#f5d5b8}.avatar-stage[data-character='2'] .hair{fill:#8b4d32}
.avatar-stage[data-hair='1'] .hair-top{transform:translateY(8px) scale(.9)}
.avatar-stage[data-hair='2'] .hair-side{display:block}.avatar-stage[data-hair='3'] .hair-top{transform:translateY(-8px) skewY(-8deg)}
.avatar-stage[data-outfit='1'] .shirt{fill:#8b72c9}.avatar-stage[data-outfit='2'] .shirt{fill:#e5e7eb}.avatar-stage[data-outfit='3'] .shirt{fill:#e3a64b}
.avatar-stage[data-outfit='3'] .pants{fill:#507c5b}
</style>
<div class='avatar-card'><div id='avatarStage' class='avatar-stage' data-character=')HTML";
  html += String(avatarCharacter) + "' data-hair='" + String(avatarHair) + "' data-outfit='" + String(avatarOutfit) + R"HTML('>
<svg viewBox='0 0 128 190' role='img' aria-label='NIMO full body cartoon avatar'>
<ellipse cx='64' cy='181' rx='28' ry='5' fill='#08080d' opacity='.45'/>
<g class='pants'><path d='M45 119 L83 119 L79 161 L65 161 L62 137 L58 161 L44 161Z'/></g>
<g class='shoe'><path d='M43 158 L59 158 L58 169 L35 169 Q34 163 43 158Z'/><path d='M66 158 L81 158 L91 168 Q91 171 85 171 L65 169Z'/></g>
<g class='shirt'><path d='M43 69 Q64 60 85 69 L96 112 Q82 124 64 122 Q46 124 32 112Z'/><path d='M43 73 L27 83 L19 116 L30 120 L45 92Z'/><path d='M85 73 L101 83 L109 116 L98 120 L83 92Z'/></g>
<rect x='57' y='57' width='14' height='17' rx='5' class='skin'/>
<circle cx='64' cy='39' r='25' class='skin'/>
<g class='hair-top'><path class='hair' d='M39 40 Q34 7 63 10 Q93 8 90 42 Q80 25 65 27 Q51 24 39 40Z'/></g>
<path class='hair hair-side' d='M39 35 Q34 55 43 64 L47 45Z' style='display:none'/>
<ellipse cx='55' cy='40' rx='2.3' ry='3' class='eye'/><ellipse cx='73' cy='40' rx='2.3' ry='3' class='eye'/>
<path d='M57 51 Q64 56 71 51' class='mouth'/>
<g id='avatarGlasses' style='display:none' fill='none' stroke='#252535' stroke-width='2'><circle cx='55' cy='40' r='7'/><circle cx='73' cy='40' r='7'/><path d='M62 40H66'/></g>
<path d='M47 88 Q64 96 81 88' stroke='#fff' opacity='.5' fill='none' stroke-width='2'/>
</svg></div><div id='avatarName' style='font-weight:bold;margin-top:8px'>Sunny</div></div>
<form method='POST' action='/avatar-save'>
<label>Character</label><select id='avatarCharacter' name='character' onchange='previewAvatar()'>)HTML";
  html += String("<option value='0'") + (avatarCharacter == 0 ? " selected" : "") + ">Sunny</option>";
  html += String("<option value='1'") + (avatarCharacter == 1 ? " selected" : "") + ">Kai</option>";
  html += String("<option value='2'") + (avatarCharacter == 2 ? " selected" : "") + ">Mira</option>";
  html += R"HTML(</select><label>Hairstyle</label><select id='avatarHair' name='hair' onchange='previewAvatar()'>)HTML";
  const char* hairNames[] = {"Classic", "Short", "Long", "Spiky"};
  for (int i=0;i<4;i++) html += String("<option value='")+i+"'"+(avatarHair==i?" selected":"")+">"+hairNames[i]+"</option>";
  html += R"HTML(</select><label>Clothing</label><select id='avatarOutfit' name='outfit' onchange='previewAvatar()'>)HTML";
  const char* outfitNames[] = {"Casual", "Hoodie", "Formal", "Overall"};
  for (int i=0;i<4;i++) html += String("<option value='")+i+"'"+(avatarOutfit==i?" selected":"")+">"+outfitNames[i]+"</option>";
  html += R"HTML(</select><label>Accessory</label><select id='avatarAccessory' name='accessory' onchange='previewAvatar()'>)HTML";
  html += String("<option value='0'")+(avatarAccessory==0?" selected":"")+">None</option>";
  html += String("<option value='1'")+(avatarAccessory==1?" selected":"")+">Glasses</option>";
  html += String("<option value='2'")+(avatarAccessory==2?" selected":"")+">Hair clip</option>";
  html += String("</select><label><input style='width:auto' type='checkbox' name='enabled' value='1'")+(avatarEnabled?" checked":"")+R"HTML(>Use full-body avatar on OLED</label><button type='submit'>Save Avatar</button></form>
<script>
function previewAvatar(){const c=document.getElementById('avatarCharacter').value,h=document.getElementById('avatarHair').value,o=document.getElementById('avatarOutfit').value,a=document.getElementById('avatarAccessory').value,s=document.getElementById('avatarStage');s.dataset.character=c;s.dataset.hair=h;s.dataset.outfit=o;document.getElementById('avatarName').textContent=['Sunny','Kai','Mira'][c];document.getElementById('avatarGlasses').style.display=a==='1'?'block':'none';}
previewAvatar();
</script>)HTML";
  html += "</body></html>";
  return html;
}

int legacyTimezoneToOffsetMinutes(const String& tzValue) {
  String tz = tzValue;
  tz.trim();

  // Compatibility with the previous firmware that stored an IANA name.
  if (tz == "Asia/Dhaka") return 360;
  if (tz == "UTC") return 0;

  // Also accept old/manual values such as UTC+6, GMT+6, UTC-5.
  if (tz.startsWith("UTC") || tz.startsWith("GMT")) {
    String rest = tz.substring(3);
    rest.trim();
    if (rest.length() > 0) {
      int sign = 1;
      if (rest[0] == '+') { sign = 1; rest.remove(0, 1); }
      else if (rest[0] == '-') { sign = -1; rest.remove(0, 1); }
      int colon = rest.indexOf(':');
      int hours = 0, minutes = 0;
      if (colon >= 0) {
        hours = rest.substring(0, colon).toInt();
        minutes = rest.substring(colon + 1).toInt();
      } else {
        float h = rest.toFloat();
        hours = (int)h;
        minutes = (int)round((h - hours) * 60.0);
      }
      return sign * (hours * 60 + minutes);
    }
  }
  return 0;
}

void loadLocationSettings() {
  Preferences p;
  p.begin("location", true);
  CITY = p.getString("city", "");
  COUNTRY_CODE = p.getString("country", "");

  // "offset" is stored with putInt(), so check it with isKey().
  // getBytesLength() only checks blob data and can falsely report that an
  // integer preference is missing, causing the timezone to reset to UTC.
  if (p.isKey("offset")) {
    TIMEZONE_OFFSET_MINUTES = p.getInt("offset", 0);
  } else {
    // Migrate the previous firmware's saved timezone string when possible.
    String oldTZ = p.getString("tz", "");
    TIMEZONE_OFFSET_MINUTES = legacyTimezoneToOffsetMinutes(oldTZ);
  }
  p.end();

  weatherPrefs.begin("weather", true);
  OPENWEATHER_API_KEY = weatherPrefs.getString("apikey", "");
  weatherPrefs.end();

  locationConfigured = CITY.length() > 0 && COUNTRY_CODE.length() > 0;
  locationDetected = locationConfigured;
}

void saveLocationSettings() {
  Preferences p;
  p.begin("location", false);
  p.putString("city", CITY);
  p.putString("country", COUNTRY_CODE);
  p.putInt("offset", TIMEZONE_OFFSET_MINUTES);
  p.end();

  weatherPrefs.begin("weather", false);
  weatherPrefs.putString("apikey", OPENWEATHER_API_KEY);
  weatherPrefs.end();

  locationConfigured = true;
  locationDetected = true;
}

// Forward declarations for functions defined later in this sketch.
void syncTimeFromNTP();
void getWeatherAndForecast();
bool getNimoLocalTime(struct tm* out);
void setManualClockTime(int desiredHour, int desiredMinute);
void triggerBuzzer();
void triggerBuzzerTest();
void handleSetupSave();
void handleWiFiChange();
void loadNimoWiFiSettings();
void saveNimoWiFiSettings();
void startNimoAccessPoint(bool repeaterMode);
void applyNimoWiFiMode();
void handleNimoWiFiModeChange();
void handleAvatarSave();
void startWiFiDashboard();

void loadNimoWiFiSettings() {
  nimoNetworkPrefs.begin("nimonet", true);
  int storedMode = nimoNetworkPrefs.getInt("mode", NIMO_WIFI_OFF);
  if (storedMode < NIMO_WIFI_OFF || storedMode > NIMO_WIFI_REPEATER) storedMode = NIMO_WIFI_OFF;
  nimoWiFiMode = (NimoWiFiMode)storedMode;
  nimoAPSSID = nimoNetworkPrefs.getString("apssid", "NIMO-Repeater");
  nimoAPPassword = nimoNetworkPrefs.getString("appass", "nimo1234");
  nimoNetworkPrefs.end();
  if (nimoAPSSID.length() == 0) nimoAPSSID = "NIMO-Repeater";
  if (nimoAPPassword.length() < 8 || nimoAPPassword.length() > 63) nimoAPPassword = "nimo1234";
}

void saveNimoWiFiSettings() {
  nimoNetworkPrefs.begin("nimonet", false);
  nimoNetworkPrefs.putInt("mode", (int)nimoWiFiMode);
  nimoNetworkPrefs.putString("apssid", nimoAPSSID);
  nimoNetworkPrefs.putString("appass", nimoAPPassword);
  nimoNetworkPrefs.end();
}

void startNimoAccessPoint(bool repeaterMode) {
  WiFi.mode(repeaterMode ? WIFI_AP_STA : WIFI_AP);
  nimoAPStarted = false;
  nimoNAPTEnabled = false;
  nimoRepeaterUnsupported = false;

#if NIMO_HAS_NAPT_API
  // Arduino-ESP32 3.x AP API lets us advertise a public DNS server to clients.
  WiFi.AP.begin();
  WiFi.AP.config(NIMO_AP_IP, NIMO_AP_IP, NIMO_AP_MASK, NIMO_AP_LEASE_START, NIMO_AP_DNS);
  nimoAPStarted = WiFi.AP.create(nimoAPSSID.c_str(), nimoAPPassword.c_str());
#else
  // Older cores can still provide a local hotspot, but their bundled lwIP
  // may not expose NAPT. Do not claim that internet repeating is active.
  WiFi.softAPConfig(NIMO_AP_IP, NIMO_AP_IP, NIMO_AP_MASK);
  nimoAPStarted = WiFi.softAP(nimoAPSSID.c_str(), nimoAPPassword.c_str());
  if (repeaterMode) nimoRepeaterUnsupported = true;
#endif

  Serial.print("NIMO AP start: ");
  Serial.println(nimoAPStarted ? "OK" : "FAILED");
  Serial.print("NIMO AP address: ");
  Serial.println(NIMO_AP_IP);
}

void applyNimoWiFiMode() {
  wifiModeChangePending = false;
  wifiConnectPending = false;
  wifiLostSince = 0;
  lastWiFiConnected = false;
  setupPortalActive = false;

  if (nimoWiFiMode == NIMO_WIFI_HOTSPOT) {
    WiFi.disconnect(false, false);
    startNimoAccessPoint(false);
    if (!webServerStarted) startWiFiDashboard();
    Serial.println("NIMO mode: LOCAL HOTSPOT (no internet uplink)");
    return;
  }

  if (nimoWiFiMode == NIMO_WIFI_REPEATER) {
    if (savedWiFiSSID.length() == 0) {
      Serial.println("Repeater needs saved upstream Wi-Fi credentials; opening setup portal.");
      startSetupPortal();
      return;
    }
    WiFi.disconnect(false, false);
    startNimoAccessPoint(true);
    if (!webServerStarted) startWiFiDashboard();
    WiFi.setAutoReconnect(true);
    WiFi.begin(savedWiFiSSID.c_str(), savedWiFiPassword.c_str());
    wifiConnectPending = true;
    wifiConnectStartMs = millis();
    Serial.print("NIMO repeater connecting upstream to: ");
    Serial.println(savedWiFiSSID);
    return;
  }

  // OFF means no NIMO-created AP; the ESP32 remains a normal Wi-Fi client.
  WiFi.disconnect(false, false);
  WiFi.mode(WIFI_STA);
  nimoAPStarted = false;
  nimoNAPTEnabled = false;
  if (savedWiFiSSID.length() == 0) {
    startSetupPortal();
    return;
  }
  WiFi.setAutoReconnect(true);
  WiFi.begin(savedWiFiSSID.c_str(), savedWiFiPassword.c_str());
  wifiConnectPending = true;
  wifiConnectStartMs = millis();
  Serial.println("NIMO mode: normal Wi-Fi client (AP off)");
}

void handleNimoWiFiModeChange() {
  String mode = setupServer.arg("mode");
  String apName = setupServer.arg("ap_ssid");
  String apPass = setupServer.arg("ap_password");
  apName.trim();
  if (mode != "off" && mode != "hotspot" && mode != "repeater") {
    setupServer.send(400, "text/html", dashboardPage("Invalid Wi-Fi mode."));
    return;
  }
  if (apName.length() < 1 || apName.length() > 32) {
    setupServer.send(400, "text/html", dashboardPage("Network name must be 1-32 characters."));
    return;
  }
  if (apPass.length() == 0) apPass = nimoAPPassword;
  if (apPass.length() < 8 || apPass.length() > 63) {
    setupServer.send(400, "text/html", dashboardPage("Network password must be 8-63 characters."));
    return;
  }

  nimoAPSSID = apName;
  nimoAPPassword = apPass;
  if (mode == "off") nimoWiFiMode = NIMO_WIFI_OFF;
  else if (mode == "hotspot") nimoWiFiMode = NIMO_WIFI_HOTSPOT;
  else nimoWiFiMode = NIMO_WIFI_REPEATER;
  saveNimoWiFiSettings();

  String msg;
  if (nimoWiFiMode == NIMO_WIFI_REPEATER) msg = "Repeater settings saved. NIMO will connect to your saved router and enable internet sharing when connected.";
  else if (nimoWiFiMode == NIMO_WIFI_HOTSPOT) msg = "Hotspot settings saved. NIMO will create a local network without internet.";
  else msg = "Wi-Fi AP disabled. NIMO will use normal Wi-Fi client mode.";
  setupServer.send(200, "text/html", dashboardPage(msg));
  delay(250);
  wifiModeChangePending = true;
}

// ==================================================
// NIMO OTA UPDATE HELPERS
// ==================================================

void nimoOtaSetStatus(const char* message) {
  portENTER_CRITICAL(&nimoOtaMux);
  snprintf(nimoOtaStatus, sizeof(nimoOtaStatus), "%s", message ? message : "Unknown status");
  portEXIT_CRITICAL(&nimoOtaMux);
}

void nimoOtaSetProgress(int progress) {
  if (progress < 0) progress = 0;
  if (progress > 100) progress = 100;
  portENTER_CRITICAL(&nimoOtaMux);
  nimoOtaProgress = progress;
  portEXIT_CRITICAL(&nimoOtaMux);
}

void nimoOtaGetSnapshot(NimoOtaSnapshot& out) {
  portENTER_CRITICAL(&nimoOtaMux);
  out.busy = nimoOtaBusy;
  out.available = nimoOtaAvailable;
  out.progress = nimoOtaProgress;
  snprintf(out.status, sizeof(out.status), "%s", nimoOtaStatus);
  snprintf(out.version, sizeof(out.version), "%s", nimoOtaVersion);
  snprintf(out.releaseNotes, sizeof(out.releaseNotes), "%s", nimoOtaReleaseNotes);
  snprintf(out.firmwareUrl, sizeof(out.firmwareUrl), "%s", nimoOtaFirmwareUrl);
  snprintf(out.sha256, sizeof(out.sha256), "%s", nimoOtaSha256);
  portEXIT_CRITICAL(&nimoOtaMux);
}

bool nimoOtaIsHexDigest(const String& value) {
  if (value.length() != 64) return false;
  for (size_t i = 0; i < value.length(); ++i) {
    char c = value[i];
    if (!((c >= '0' && c <= '9') ||
          (c >= 'a' && c <= 'f') ||
          (c >= 'A' && c <= 'F'))) return false;
  }
  return true;
}

bool nimoOtaVersionIsNewer(const String& candidate, const String& current) {
  int cMaj = -1, cMin = -1, cPat = -1;
  int nMaj = -1, nMin = -1, nPat = -1;
  if (sscanf(candidate.c_str(), "%d.%d.%d", &nMaj, &nMin, &nPat) != 3) return false;
  if (sscanf(current.c_str(), "%d.%d.%d", &cMaj, &cMin, &cPat) != 3) return false;
  if (nMaj != cMaj) return nMaj > cMaj;
  if (nMin != cMin) return nMin > cMin;
  return nPat > cPat;
}

bool nimoOtaClockIsValid() {
  time_t now = 0;
  time(&now);
  return now > 1700000000;
}

bool nimoOtaEnsureClock() {
  if (nimoOtaClockIsValid()) return true;
  if (WiFi.status() != WL_CONNECTED) return false;

  // Certificate validity checks need a real system clock. Synchronize here
  // in the OTA worker so this does not stall NIMO's animation/input loop.
  configTime(0, 0, "pool.ntp.org", "time.nist.gov", "time.google.com");
  uint32_t started = millis();
  while (millis() - started < 12000UL) {
    if (nimoOtaClockIsValid()) return true;
    vTaskDelay(pdMS_TO_TICKS(250));
  }
  return nimoOtaClockIsValid();
}

bool nimoOtaFetchManifest() {
  if (WiFi.status() != WL_CONNECTED) {
    nimoOtaSetStatus("Connect NIMO to internet first");
    return false;
  }
  if (!nimoOtaEnsureClock()) {
    nimoOtaSetStatus("NTP time unavailable; secure check cancelled");
    return false;
  }

  nimoOtaSetStatus("Checking GitHub for updates...");
  
  // OTA NETWORK DIAGNOSTICS
  Serial.println("\n[OTA DIAG] Starting connection tests");

  IPAddress manifestIP;
  int dnsResult = WiFi.hostByName(
    "raw.githubusercontent.com", manifestIP
  );

  if (dnsResult != 1) {
    Serial.println("[OTA DIAG] DNS FAILED");
    nimoOtaSetStatus("GitHub DNS resolution failed");
    return false;
  }

  Serial.printf("[OTA DIAG] DNS OK: %s\n",
                manifestIP.toString().c_str());

  WiFiClient tcpProbe;
  if (!tcpProbe.connect(manifestIP, 443)) {
    Serial.println("[OTA DIAG] TCP PORT 443 FAILED");
    nimoOtaSetStatus("GitHub TCP connection failed");
    tcpProbe.stop();
    return false;
  }

  Serial.println("[OTA DIAG] TCP CONNECTION OK");
  tcpProbe.stop();

  WiFiClientSecure tlsProbe;
  tlsProbe.setCACert(NIMO_OTA_ROOT_CA);

  if (!tlsProbe.connect("raw.githubusercontent.com", 443)) {
  char tlsError[160] = {0};
  int tlsCode = tlsProbe.lastError(tlsError, sizeof(tlsError));

  Serial.printf("[OTA DIAG] TLS FAILED: %d\n", tlsCode);
  Serial.printf("[OTA DIAG] TLS DETAILS: %s\n", tlsError);

  nimoOtaSetStatus("GitHub TLS handshake failed");
  tlsProbe.stop();
  return false;
}

  Serial.println("[OTA DIAG] TLS HANDSHAKE OK");
  tlsProbe.stop();

  Serial.println("[OTA DIAG] Starting HTTP request");

  WiFiClientSecure secureClient;
  secureClient.setCACert(NIMO_OTA_ROOT_CA);
  HTTPClient http;
  http.setConnectTimeout(12000);
  http.setTimeout(15000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setRedirectLimit(5);

  if (!http.begin(secureClient, String(NIMO_OTA_MANIFEST_URL))) {
    nimoOtaSetStatus("Could not start secure manifest request");
    return false;
  }

  int code = http.GET();

  if (code != HTTP_CODE_OK) {
    Serial.printf("[OTA] Manifest HTTP error: %d\n", code);
    Serial.printf("[OTA] Error details: %s\n",
                  HTTPClient::errorToString(code).c_str());

    char errorStatus[64];
    snprintf(errorStatus, sizeof(errorStatus),
             "Manifest HTTP error: %d", code);
    nimoOtaSetStatus(errorStatus);

    http.end();
    return false;
  }
  int contentLength = http.getSize();
  if (contentLength <= 0 || contentLength > 4096) {
    http.end();
    nimoOtaSetStatus("Manifest size is invalid");
    return false;
  }

  String payload = http.getString();
  http.end();
  if (payload.length() == 0 || payload.length() > 4096) {
    nimoOtaSetStatus("Manifest is empty or too large");
    return false;
  }

  JSONVar manifest = JSON.parse(payload);
  if (JSON.typeof(manifest) != "object" ||
      JSON.typeof(manifest["version"]) != "string" ||
      JSON.typeof(manifest["firmware_url"]) != "string" ||
      JSON.typeof(manifest["sha256"]) != "string" ||
      JSON.typeof(manifest["release_notes"]) != "string") {
    nimoOtaSetStatus("Manifest fields are missing or invalid");
    return false;
  }

  String version = String((const char*)manifest["version"]);
  String firmwareUrl = String((const char*)manifest["firmware_url"]);
  String digest = String((const char*)manifest["sha256"]);
  String notes = String((const char*)manifest["release_notes"]);
  version.trim(); firmwareUrl.trim(); digest.trim();

  if (version.length() >= sizeof(nimoOtaVersion) ||
      firmwareUrl.length() >= sizeof(nimoOtaFirmwareUrl) ||
      notes.length() >= sizeof(nimoOtaReleaseNotes) ||
      !nimoOtaIsHexDigest(digest)) {
    nimoOtaSetStatus("Manifest values exceed limits or hash is invalid");
    return false;
  }

  // Only accept release assets from this exact NIMO GitHub repository.
  if (!firmwareUrl.startsWith(NIMO_OTA_RELEASE_PREFIX)) {
    nimoOtaSetStatus("Firmware host rejected");
    return false;
  }

  if (!nimoOtaVersionIsNewer(version, String(NIMO_FIRMWARE_VERSION))) {
    portENTER_CRITICAL(&nimoOtaMux);
    nimoOtaAvailable = false;
    nimoOtaVersion[0] = '\0';
    nimoOtaReleaseNotes[0] = '\0';
    nimoOtaFirmwareUrl[0] = '\0';
    nimoOtaSha256[0] = '\0';
    nimoOtaProgress = 0;
    snprintf(nimoOtaStatus, sizeof(nimoOtaStatus), "NIMO is up to date");
    portEXIT_CRITICAL(&nimoOtaMux);
    return true;
  }

  portENTER_CRITICAL(&nimoOtaMux);
  snprintf(nimoOtaVersion, sizeof(nimoOtaVersion), "%s", version.c_str());
  snprintf(nimoOtaReleaseNotes, sizeof(nimoOtaReleaseNotes), "%s", notes.c_str());
  snprintf(nimoOtaFirmwareUrl, sizeof(nimoOtaFirmwareUrl), "%s", firmwareUrl.c_str());
  snprintf(nimoOtaSha256, sizeof(nimoOtaSha256), "%s", digest.c_str());
  nimoOtaAvailable = true;
  nimoOtaProgress = 0;
  snprintf(nimoOtaStatus, sizeof(nimoOtaStatus), "Update available");
  portEXIT_CRITICAL(&nimoOtaMux);
  return true;
}

bool nimoOtaInstallFirmware() {
  NimoOtaSnapshot snapshot;
  nimoOtaGetSnapshot(snapshot);

  if (!snapshot.available || snapshot.firmwareUrl[0] == '\0') {
    nimoOtaSetStatus("No update is available to install");
    return false;
  }
  if (WiFi.status() != WL_CONNECTED) {
    nimoOtaSetStatus("Internet connection was lost");
    return false;
  }
  if (!nimoOtaEnsureClock()) {
    nimoOtaSetStatus("NTP time unavailable; secure download cancelled");
    return false;
  }

  const esp_partition_t* target = esp_ota_get_next_update_partition(nullptr);
  if (target == nullptr) {
    nimoOtaSetStatus("No alternate OTA partition found");
    return false;
  }

  nimoOtaSetStatus("Connecting securely to firmware release...");
  WiFiClientSecure secureClient;
  secureClient.setCACert(NIMO_OTA_ROOT_CA);
  HTTPClient http;
  http.setConnectTimeout(15000);
  http.setTimeout(15000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setRedirectLimit(5);

  if (!http.begin(secureClient, String(snapshot.firmwareUrl))) {
    nimoOtaSetStatus("Could not start secure firmware request");
    return false;
  }

  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    http.end();
    nimoOtaSetStatus("Firmware download request failed");
    return false;
  }

  int firmwareSize = http.getSize();
  if (firmwareSize <= 0 || (size_t)firmwareSize > target->size) {
    http.end();
    nimoOtaSetStatus("Firmware size is invalid or exceeds OTA slot");
    return false;
  }

  if (!Update.begin((size_t)firmwareSize, U_FLASH)) {
    http.end();
    nimoOtaSetStatus("Could not prepare alternate firmware slot");
    return false;
  }

  // Core 2.0.17 has no Update.setSHA256(); hash the streamed bytes ourselves.
  mbedtls_sha256_context sha256Context;
  mbedtls_sha256_init(&sha256Context);
  if (mbedtls_sha256_starts_ret(&sha256Context, 0) != 0) {
    mbedtls_sha256_free(&sha256Context);
    Update.abort();
    http.end();
    nimoOtaSetStatus("Could not initialize SHA-256 verification");
    return false;
  }

  nimoOtaSetStatus("Downloading firmware...");
  Stream* stream = http.getStreamPtr();
  uint8_t buffer[1024];
  size_t totalWritten = 0;
  uint32_t lastDataMs = millis();

  while (totalWritten < (size_t)firmwareSize) {
    int availableBytes = stream->available();
    if (availableBytes > 0) {
      size_t toRead = (size_t)availableBytes;
      if (toRead > sizeof(buffer)) toRead = sizeof(buffer);
      size_t remaining = (size_t)firmwareSize - totalWritten;
      if (toRead > remaining) toRead = remaining;

      int bytesRead = stream->readBytes(buffer, toRead);
      if (bytesRead <= 0) break;

      size_t written = Update.write(buffer, (size_t)bytesRead);
      if (written != (size_t)bytesRead) {
        mbedtls_sha256_free(&sha256Context);
        Update.abort();
        http.end();
        nimoOtaSetStatus("Flash write failed; old firmware retained");
        return false;
      }
      if (mbedtls_sha256_update_ret(&sha256Context, buffer, (size_t)bytesRead) != 0) {
        mbedtls_sha256_free(&sha256Context);
        Update.abort();
        http.end();
        nimoOtaSetStatus("SHA-256 calculation failed");
        return false;
      }
      totalWritten += written;
      lastDataMs = millis();
      nimoOtaSetProgress((int)((totalWritten * 100ULL) / (size_t)firmwareSize));
    } else {
      if (!http.connected() && totalWritten < (size_t)firmwareSize) break;
      if (millis() - lastDataMs > NIMO_OTA_DOWNLOAD_TIMEOUT_MS) {
        mbedtls_sha256_free(&sha256Context);
        Update.abort();
        http.end();
        nimoOtaSetStatus("Firmware download timed out");
        return false;
      }
      vTaskDelay(pdMS_TO_TICKS(10));
    }
  }

  http.end();
  if (totalWritten != (size_t)firmwareSize) {
    mbedtls_sha256_free(&sha256Context);
    Update.abort();
    nimoOtaSetStatus("Download incomplete; old firmware retained");
    return false;
  }

  uint8_t actualDigest[32];
  if (mbedtls_sha256_finish_ret(&sha256Context, actualDigest) != 0) {
    mbedtls_sha256_free(&sha256Context);
    Update.abort();
    nimoOtaSetStatus("Could not finish SHA-256 verification");
    return false;
  }
  mbedtls_sha256_free(&sha256Context);

  static const char hexDigits[] = "0123456789abcdef";
  char actualHex[65];
  for (size_t i = 0; i < sizeof(actualDigest); ++i) {
    actualHex[i * 2] = hexDigits[(actualDigest[i] >> 4) & 0x0F];
    actualHex[i * 2 + 1] = hexDigits[actualDigest[i] & 0x0F];
  }
  actualHex[64] = '\0';

  bool digestMatches = true;
  for (size_t i = 0; i < 64; ++i) {
    if (tolower((unsigned char)actualHex[i]) !=
        tolower((unsigned char)snapshot.sha256[i])) {
      digestMatches = false;
      break;
    }
  }
  if (!digestMatches) {
    Update.abort();
    nimoOtaSetStatus("SHA-256 mismatch; update rejected");
    return false;
  }

  nimoOtaSetStatus("SHA-256 verified; finalizing firmware...");
  if (!Update.end() || !Update.isFinished()) {
    const char* reason = Update.errorString();
    char message[112];
    snprintf(message, sizeof(message), "Update rejected: %.80s", reason ? reason : "verification failed");
    nimoOtaSetStatus(message);
    return false;
  }

  nimoOtaPrefs.begin("nimo_ota", false);
  nimoOtaPrefs.putString("version", snapshot.version);
  nimoOtaPrefs.end();

  nimoOtaSetProgress(100);
  nimoOtaSetStatus("Verified and installed. Restarting NIMO...");
  vTaskDelay(pdMS_TO_TICKS(1500));
  ESP.restart();
  return true;
}

void nimoOtaWorker(void* parameter) {
  NimoOtaAction action = (NimoOtaAction)(uintptr_t)parameter;
  if (action == NIMO_OTA_CHECK) nimoOtaFetchManifest();
  else if (action == NIMO_OTA_INSTALL) nimoOtaInstallFirmware();

  portENTER_CRITICAL(&nimoOtaMux);
  nimoOtaBusy = false;
  portEXIT_CRITICAL(&nimoOtaMux);
  vTaskDelete(nullptr);
}

bool nimoOtaStartWorker(uint8_t action) {
  if (WiFi.status() != WL_CONNECTED) {
    nimoOtaSetStatus("NIMO needs an internet connection");
    return false;
  }

  portENTER_CRITICAL(&nimoOtaMux);
  if (nimoOtaBusy) {
    portEXIT_CRITICAL(&nimoOtaMux);
    return false;
  }
  if (action == NIMO_OTA_INSTALL && !nimoOtaAvailable) {
    portEXIT_CRITICAL(&nimoOtaMux);
    nimoOtaSetStatus("No update is available to install");
    return false;
  }
  nimoOtaBusy = true;
  if (action == NIMO_OTA_CHECK) {
    snprintf(nimoOtaStatus, sizeof(nimoOtaStatus), "Starting update check...");
    nimoOtaProgress = 0;
  } else {
    snprintf(nimoOtaStatus, sizeof(nimoOtaStatus), "Installation approved...");
    nimoOtaProgress = 0;
  }
  portEXIT_CRITICAL(&nimoOtaMux);

  BaseType_t result = xTaskCreatePinnedToCore(
    nimoOtaWorker, "NIMO_OTA", 10240,
    (void*)(uintptr_t)action, 1, nullptr, 0
  );

  if (result != pdPASS) {
    portENTER_CRITICAL(&nimoOtaMux);
    nimoOtaBusy = false;
    snprintf(nimoOtaStatus, sizeof(nimoOtaStatus), "Could not start OTA background task");
    portEXIT_CRITICAL(&nimoOtaMux);
    return false;
  }
  return true;
}

void nimoOtaConfirmBoot() {
  const esp_partition_t* running = esp_ota_get_running_partition();
  if (running == nullptr) return;

  esp_ota_img_states_t state;
  if (esp_ota_get_state_partition(running, &state) == ESP_OK &&
      state == ESP_OTA_IMG_PENDING_VERIFY) {
    // Reaching this point means setup() completed its peripheral and settings
    // initialization. This confirms the new image when rollback is enabled.
    esp_err_t result = esp_ota_mark_app_valid_cancel_rollback();
    Serial.println(result == ESP_OK
      ? "OTA: new firmware boot confirmed"
      : "OTA: could not confirm new firmware boot");
  }
}

void nimoManualUploadReset(bool releaseLock) {
  nimoManualUploadActive = false;
  nimoManualUploadBytes = 0;
  nimoManualUploadLimit = 0;
  // Never release a lock owned by the GitHub OTA worker.
  if (releaseLock && nimoManualUploadOwnsOtaLock) {
    portENTER_CRITICAL(&nimoOtaMux);
    nimoOtaBusy = false;
    portEXIT_CRITICAL(&nimoOtaMux);
  }
  nimoManualUploadOwnsOtaLock = false;
}

void nimoManualUploadFail(const char* message) {
  // Update.abort() is safe only when this upload acquired the OTA lock.
  if (nimoManualUploadOwnsOtaLock) {
    Update.abort();
  }
  nimoManualUploadFailed = true;
  nimoOtaSetStatus(message ? message : "Manual firmware upload failed");
  nimoManualUploadReset(true);
}

void nimoManualUploadHandler() {
  HTTPUpload& upload = setupServer.upload();

  if (upload.status == UPLOAD_FILE_START) {
    portENTER_CRITICAL(&nimoOtaMux);
    if (nimoOtaBusy) {
      portEXIT_CRITICAL(&nimoOtaMux);
      nimoManualUploadFailed = true;
      nimoOtaSetStatus("Another firmware operation is already running");
      return;
    }
    nimoOtaBusy = true;
    nimoManualUploadOwnsOtaLock = true;
    nimoOtaProgress = 0;
    snprintf(nimoOtaStatus, sizeof(nimoOtaStatus), "Preparing manual firmware upload...");
    portEXIT_CRITICAL(&nimoOtaMux);

    nimoManualUploadActive = true;
    nimoManualUploadFailed = false;
    nimoManualUploadBytes = 0;
    nimoManualUploadLimit = 0;

    String filename = upload.filename;
    filename.toLowerCase();
    if (!filename.endsWith(".bin")) {
      nimoManualUploadFail("Rejected: choose a .bin firmware file");
      return;
    }

    const esp_partition_t* target = esp_ota_get_next_update_partition(nullptr);
    if (target == nullptr || target->size == 0) {
      nimoManualUploadFail("No alternate OTA partition is available");
      return;
    }
    nimoManualUploadLimit = target->size;

    if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
      nimoManualUploadFail("Could not prepare the inactive firmware slot");
      return;
    }
    nimoOtaSetStatus("Uploading manual firmware...");
  }
  else if (upload.status == UPLOAD_FILE_WRITE) {
    if (!nimoManualUploadActive || nimoManualUploadFailed) return;

    if (upload.currentSize == 0 ||
        nimoManualUploadBytes + upload.currentSize > nimoManualUploadLimit) {
      nimoManualUploadFail("Rejected: firmware exceeds inactive OTA slot capacity");
      return;
    }

    if (nimoManualUploadBytes == 0 && upload.buf[0] != 0xE9) {
      nimoManualUploadFail("Rejected: file is not a valid ESP32 app image");
      return;
    }

    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      nimoManualUploadFail("Flash write failed; previous firmware remains selected");
      return;
    }
    nimoManualUploadBytes += upload.currentSize;
    // The multipart stream does not provide a trustworthy total size up front.
    // Show activity without pretending this is a percentage of the full file.
    nimoOtaSetProgress(0);
    char status[112];
    snprintf(status, sizeof(status), "Uploading manual firmware: %u bytes",
             (unsigned int)nimoManualUploadBytes);
    nimoOtaSetStatus(status);
  }
  else if (upload.status == UPLOAD_FILE_END) {
    if (!nimoManualUploadActive || nimoManualUploadFailed) return;
    if (nimoManualUploadBytes < 1024) {
      nimoManualUploadFail("Rejected: firmware file is empty or incomplete");
      return;
    }

    if (!Update.end() || !Update.isFinished()) {
      const char* reason = Update.errorString();
      char message[112];
      snprintf(message, sizeof(message), "Firmware image rejected: %.76s",
               reason ? reason : "validation failed");
      nimoManualUploadFail(message);
      return;
    }

    nimoManualUploadActive = false;
    nimoOtaSetProgress(100);
    nimoOtaSetStatus("Manual firmware validated and written. Restarting NIMO...");
    portENTER_CRITICAL(&nimoOtaMux);
    nimoOtaBusy = false;
    portEXIT_CRITICAL(&nimoOtaMux);
    nimoManualUploadOwnsOtaLock = false;
    nimoOtaRestartAtMs = millis() + 2500UL;
    nimoOtaRestartPending = true;
  }
  else if (upload.status == UPLOAD_FILE_ABORTED) {
    nimoManualUploadFail("Manual firmware upload was cancelled");
  }
}

void nimoManualUploadResponse() {
  if (nimoManualUploadFailed) {
    nimoManualUploadReset(true);
    setupServer.send(400, "text/html",
      dashboardPage("Manual upload failed. The previous firmware remains selected; check the status and try again."));
    return;
  }
  if (nimoOtaRestartPending) {
    setupServer.send(200, "text/html",
      dashboardPage("Firmware image validated and written. NIMO will restart shortly; keep it powered."));
    return;
  }
  nimoManualUploadReset(true);
  setupServer.send(400, "text/html",
    dashboardPage("No complete firmware image was received. The existing firmware remains selected."));
}

void registerNimoOtaRoutes() {
  setupServer.on("/ota-check", HTTP_POST, []() {
    if (nimoOtaStartWorker(NIMO_OTA_CHECK)) {
      setupServer.send(200, "text/html", dashboardPage("Checking for firmware updates..."));
    } else {
      setupServer.send(200, "text/html", dashboardPage("Update check could not start."));
    }
  });

  setupServer.on("/ota-install", HTTP_POST, []() {
    // Installation starts only after the user explicitly presses this button.
    if (nimoOtaStartWorker(NIMO_OTA_INSTALL)) {
      setupServer.send(200, "text/html", dashboardPage("Update approved. Download starting..."));
    } else {
      setupServer.send(400, "text/html", dashboardPage("Update could not start. Check status and internet connection."));
    }
  });

  setupServer.on("/ota-upload", HTTP_POST,
    nimoManualUploadResponse,
    nimoManualUploadHandler
  );

  setupServer.on("/ota-status", HTTP_GET, []() {
    NimoOtaSnapshot snapshot;
    nimoOtaGetSnapshot(snapshot);
    JSONVar status;
    status["busy"] = snapshot.busy;
    status["available"] = snapshot.available;
    status["progress"] = snapshot.progress;
    status["status"] = snapshot.status;
    status["version"] = snapshot.version;
    status["current"] = NIMO_FIRMWARE_VERSION;
    status["notes"] = snapshot.releaseNotes;
    setupServer.send(200, "application/json", JSON.stringify(status));
  });
}

void startWiFiDashboard() {
  if (setupPortalActive || webServerStarted) return;
  setupServer.on("/", HTTP_GET, [](){
    if (setupPortalActive || (WiFi.status() != WL_CONNECTED && nimoWiFiMode != NIMO_WIFI_HOTSPOT)) setupServer.send(200, "text/html", setupPage(""));
    else setupServer.send(200, "text/html", dashboardPage(""));
  });
  setupServer.on("/save", HTTP_POST, handleSetupSave);
  setupServer.on("/change-wifi", HTTP_POST, handleWiFiChange);
  setupServer.on("/wifi-mode", HTTP_POST, handleNimoWiFiModeChange);
  setupServer.on("/avatar-save", HTTP_POST, handleAvatarSave);
  setupServer.on("/menu-save", HTTP_POST, []() {
    nimoAppEnabled[0] = setupServer.hasArg("clock");
    nimoAppEnabled[1] = setupServer.hasArg("weather");
    nimoAppEnabled[2] = setupServer.hasArg("motion");
    nimoAppEnabled[3] = setupServer.hasArg("settings");
    nimoClockAppEnabled[0] = setupServer.hasArg("clockDate");
    nimoClockAppEnabled[1] = setupServer.hasArg("clockTimer");
    nimoClockAppEnabled[2] = setupServer.hasArg("clockPomo");
    nimoClockAppEnabled[3] = setupServer.hasArg("clockAlarm");
    nimoClockAppEnabled[4] = setupServer.hasArg("clockStopwatch");
    if (nimoEnabledClockMenuCount() == 0) nimoClockAppEnabled[0] = true;
    if (nimoEnabledMainMenuCount() == 0) {
      nimoAppEnabled[0] = true;
      setupServer.send(400, "text/html", dashboardPage("At least one main-menu app must remain enabled. Clock was restored."));
      saveNimoUiSettings();
      return;
    }
    saveNimoUiSettings();
    nimoMainMenuIndex = 0;
    setupServer.send(200, "text/html", dashboardPage("App menu preferences saved."));
  });
  setupServer.on("/complete-setup", HTTP_POST, []() {
    if (savedWiFiSSID.length() == 0 || CITY.length() == 0 || COUNTRY_CODE.length() == 0) {
      setupServer.send(400, "text/html", dashboardPage("Finish Wi-Fi and location settings before completing setup."));
      return;
    }
    nimoSetupComplete = true;
    saveNimoUiSettings();
    setupServer.send(200, "text/html", dashboardPage("NIMO setup completed. The OLED will now open the app menu."));
  });
  registerNimoOtaRoutes();
  setupServer.on("/buzzer-test", HTTP_POST, [](){ triggerBuzzerTest(); setupServer.send(200, "text/html", dashboardPage("Buzzer test started for 2 seconds.")); });
  setupServer.on("/pomo-start", HTTP_POST, [](){ startPomodoroFocus(); setupServer.send(200, "text/html", dashboardPage("Pomodoro started.")); });
  setupServer.on("/pomo-stop", HTTP_POST, [](){ stopPomodoro(); setupServer.send(200, "text/html", dashboardPage("Pomodoro stopped.")); });
  setupServer.on("/pomo-save", HTTP_POST, [](){
    int f=setupServer.arg("focus").toInt(); int sh=setupServer.arg("short").toInt(); int lo=setupServer.arg("long").toInt(); int tg=setupServer.arg("target").toInt();
    if(f<1||f>99||sh<1||sh>60||lo<1||lo>90||tg<1||tg>12){ setupServer.send(400,"text/html",dashboardPage("Invalid Pomodoro settings.")); return; }
    pomoFocusMinutes=f; pomoShortMinutes=sh; pomoLongMinutes=lo; pomoSessionsTarget=tg; savePomodoroSettings();
    setupServer.send(200,"text/html",dashboardPage("Pomodoro settings saved."));
  });
  setupServer.on("/save-location", HTTP_POST, [](){
    String city = setupServer.arg("city"); city.trim();
    String country = setupServer.arg("country"); country.trim(); country.toUpperCase();
    String offset = setupServer.arg("offset"); offset.trim();
    String apiKey = setupServer.arg("apikey"); apiKey.trim();
    int offsetMinutes = offset.toInt();

    if (city.length() == 0 || country.length() == 0 || country.length() > 2 || apiKey.length() == 0 || offsetMinutes < -720 || offsetMinutes > 840) {
      setupServer.send(400, "text/html", dashboardPage("Invalid location, UTC offset, or API key."));
      return;
    }

    CITY = city;
    COUNTRY_CODE = country;
    TIMEZONE_OFFSET_MINUTES = offsetMinutes;
    OPENWEATHER_API_KEY = apiKey;
    saveLocationSettings();
    syncTimeFromNTP();
    getWeatherAndForecast();
    lastWeatherUpdate = millis();
    setupServer.send(200, "text/html", dashboardPage("Settings saved. Clock and weather synchronized."));
  });
  setupServer.on("/sync", HTTP_POST, [](){
    if (!locationConfigured) {
      setupServer.send(400, "text/html", dashboardPage("Set your location and timezone first."));
      return;
    }
    syncTimeFromNTP();
    getWeatherAndForecast();
    lastWeatherUpdate = millis();
    setupServer.send(200, "text/html", dashboardPage("Clock and weather synchronized."));
  });
  setupServer.onNotFound([](){
    if (setupPortalActive || WiFi.status() != WL_CONNECTED) setupServer.send(404, "text/html", setupPage("Page not found."));
    else setupServer.send(404, "text/html", dashboardPage("Page not found."));
  });
  setupServer.begin();
  webServerStarted = true;
}

void handleAvatarSave() {
  int character = setupServer.arg("character").toInt();
  int hair = setupServer.arg("hair").toInt();
  int outfit = setupServer.arg("outfit").toInt();
  int accessory = setupServer.arg("accessory").toInt();
  if (character < 0 || character > 2 || hair < 0 || hair > 3 ||
      outfit < 0 || outfit > 3 || accessory < 0 || accessory > 2) {
    setupServer.send(400, "text/html", dashboardPage("Invalid avatar selection."));
    return;
  }
  avatarCharacter = (uint8_t)character;
  avatarHair = (uint8_t)hair;
  avatarOutfit = (uint8_t)outfit;
  avatarAccessory = (uint8_t)accessory;
  avatarEnabled = setupServer.hasArg("enabled");
  saveAvatarSettings();
  setupServer.send(200, "text/html", dashboardPage("Avatar saved to NIMO."));
}

void handleSetupRoot() {
  setupServer.send(200, "text/html", setupPage(""));
}

void handleSetupSave() {
  String ssid = setupServer.arg("ssid");
  String password = setupServer.arg("password");
  ssid.trim();

  if (ssid.length() == 0) {
    setupServer.send(400, "text/html", setupPage("Please enter a Wi-Fi name."));
    return;
  }

  wifiPrefs.begin("wifi", false);
  wifiPrefs.putString("ssid", ssid);
  wifiPrefs.putString("pass", password);
  wifiPrefs.end();

  setupServer.send(200, "text/html", R"HTML(<!doctype html><html><head><meta name="viewport" content="width=device-width,initial-scale=1"><title>NIMO</title></head><body style="font-family:Arial;text-align:center;padding:35px"><h2>Wi-Fi saved</h2><p>NIMO will restart and connect automatically.</p></body></html>)HTML");
  delay(1200);
  ESP.restart();
}


void handleWiFiChange() {
  String ssid = setupServer.arg("ssid");
  ssid.trim();
  String password = setupServer.arg("password"); // Do not trim: spaces can be part of a Wi-Fi password.
  bool openNetwork = setupServer.hasArg("open_network");

  if (ssid.length() == 0 || ssid.length() > 32) {
    setupServer.send(400, "text/html", dashboardPage("Please enter a valid Wi-Fi name (1-32 characters)."));
    return;
  }

  if (openNetwork) {
    password = "";
  } else if (password.length() == 0) {
    // A blank password field means keep the currently saved password.
    wifiPrefs.begin("wifi", true);
    password = wifiPrefs.getString("pass", "");
    wifiPrefs.end();
    if (password.length() == 0) {
      setupServer.send(400, "text/html", dashboardPage("Enter the Wi-Fi password, or select the checkbox if this is an open network."));
      return;
    }
  }

  if (password.length() > 0 && password.length() < 8) {
    setupServer.send(400, "text/html", dashboardPage("Wi-Fi passwords normally need at least 8 characters. Check the password and try again."));
    return;
  }
  if (password.length() > 64) {
    setupServer.send(400, "text/html", dashboardPage("The Wi-Fi password is too long."));
    return;
  }

  wifiPrefs.begin("wifi", false);
  wifiPrefs.putString("ssid", ssid);
  wifiPrefs.putString("pass", password);
  wifiPrefs.end();

  // Send the response before changing Wi-Fi; switching networks can close this browser connection.
  String response = R"HTML(<!doctype html><html><head><meta name="viewport" content="width=device-width,initial-scale=1"><title>NIMO Wi-Fi</title><style>body{font-family:Arial;max-width:460px;margin:35px auto;padding:20px;background:#111;color:#fff}p{color:#bbb}</style></head><body><h2>Wi-Fi credentials saved</h2><p>NIMO is now connecting to: )HTML";
  response += htmlEscape(ssid);
  response += R"HTML(</p><p>If it connects, open the dashboard using NIMO's new IP address. If it cannot connect, NIMO will enable the NIMO-Setup hotspot again.</p></body></html>)HTML";
  setupServer.send(200, "text/html", response);
  delay(300);

  savedWiFiSSID = ssid;
  savedWiFiPassword = password;
  wifiModeChangePending = true;
  wifiLostSince = 0;
  lastWiFiConnected = false;
  setupPortalActive = false;

  Serial.print("Wi-Fi credentials changed from dashboard. New network: ");
  Serial.println(savedWiFiSSID);
}

void startSetupPortal() {
  if (setupPortalActive) return;
  setupPortalActive = true;
  nimoAPStarted = false;
  nimoNAPTEnabled = false;

  // AP-only mode makes the setup hotspot reliably available while offline.
  // The OLED displays the first-run dashboard instructions while setup is incomplete.
  WiFi.disconnect(false, false);
  WiFi.mode(WIFI_AP);
  WiFi.softAP(SETUP_AP_NAME, SETUP_AP_PASSWORD);

  if (!webServerStarted) {
    setupServer.on("/", HTTP_GET, [](){
      if (setupPortalActive || (WiFi.status() != WL_CONNECTED && nimoWiFiMode != NIMO_WIFI_HOTSPOT)) setupServer.send(200, "text/html", setupPage(""));
      else setupServer.send(200, "text/html", dashboardPage(""));
    });
    setupServer.on("/save", HTTP_POST, handleSetupSave);
    setupServer.on("/change-wifi", HTTP_POST, handleWiFiChange);
    setupServer.on("/wifi-mode", HTTP_POST, handleNimoWiFiModeChange);
    setupServer.on("/avatar-save", HTTP_POST, handleAvatarSave);
    setupServer.on("/menu-save", HTTP_POST, []() {
      nimoAppEnabled[0] = setupServer.hasArg("clock");
      nimoAppEnabled[1] = setupServer.hasArg("weather");
      nimoAppEnabled[2] = setupServer.hasArg("motion");
      nimoAppEnabled[3] = setupServer.hasArg("settings");
      nimoClockAppEnabled[0] = setupServer.hasArg("clockDate");
      nimoClockAppEnabled[1] = setupServer.hasArg("clockTimer");
      nimoClockAppEnabled[2] = setupServer.hasArg("clockPomo");
      nimoClockAppEnabled[3] = setupServer.hasArg("clockAlarm");
      nimoClockAppEnabled[4] = setupServer.hasArg("clockStopwatch");
      if (nimoEnabledClockMenuCount() == 0) nimoClockAppEnabled[0] = true;
      if (nimoEnabledMainMenuCount() == 0) nimoAppEnabled[0] = true;
      saveNimoUiSettings();
      setupServer.send(200, "text/html", dashboardPage("App menu preferences saved."));
    });
    setupServer.on("/complete-setup", HTTP_POST, []() {
      if (savedWiFiSSID.length() == 0 || CITY.length() == 0 || COUNTRY_CODE.length() == 0) {
        setupServer.send(400, "text/html", dashboardPage("Finish Wi-Fi and location settings before completing setup."));
        return;
      }
      nimoSetupComplete = true;
      saveNimoUiSettings();
      setupServer.send(200, "text/html", dashboardPage("NIMO setup completed. The OLED will now open the app menu."));
    });
    registerNimoOtaRoutes();
    setupServer.onNotFound([](){
      if (setupPortalActive || (WiFi.status() != WL_CONNECTED && nimoWiFiMode != NIMO_WIFI_HOTSPOT)) setupServer.send(404, "text/html", setupPage("Page not found."));
      else setupServer.send(404, "text/html", dashboardPage("Page not found."));
    });
    setupServer.begin();
    webServerStarted = true;
  }

  Serial.println("=== NIMO WI-FI SETUP AVAILABLE (OFFLINE) ===");
  Serial.print("Connect to Wi-Fi: ");
  Serial.println(SETUP_AP_NAME);
  Serial.print("Password: ");
  Serial.println(SETUP_AP_PASSWORD);
  Serial.print("Open: http://");
  Serial.println(WiFi.softAPIP());
}

bool loadWiFiCredentials() {
  wifiPrefs.begin("wifi", true);
  savedWiFiSSID = wifiPrefs.getString("ssid", "");
  savedWiFiPassword = wifiPrefs.getString("pass", "");
  wifiPrefs.end();
  return savedWiFiSSID.length() > 0;
}

bool connectSavedWiFi(unsigned long timeoutMs) {
  if (savedWiFiSSID.length() == 0) return false;

  WiFi.mode(WIFI_STA);
  WiFi.begin(savedWiFiSSID.c_str(), savedWiFiPassword.c_str());

  Serial.print("Connecting to saved Wi-Fi: ");
  Serial.println(savedWiFiSSID);

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
    delay(300);
    Serial.print(".");
  }
  Serial.println();
  return WiFi.status() == WL_CONNECTED;
}

void runSetupPortalUntilSaved() {
  startSetupPortal();
  while (setupPortalActive) {
    setupServer.handleClient();
    delay(2);
  }
}

// Physical push-button input (GPIO13 -> GND).
// INPUT_PULLUP means: released = HIGH, pressed = LOW.
// On the Pomodoro page only: single click = start/pause, double click = skip,
// and holding for 3 seconds = reset. Single clicks are delayed briefly so a
// double click cannot accidentally trigger a start/pause first.
bool lastAlarmBtnState = false;
bool alarmBtnRawState = false;
unsigned long alarmBtnPressStart = 0;
unsigned long alarmBtnDebounceStart = 0;
bool alarmBtnLongHandled = false;
int alarmBtnPageAtPress = 0;
bool pomoButtonSinglePending = false;
unsigned long pomoButtonPendingAt = 0;
const unsigned long ALARM_LONG_PRESS_TIME = 3000;   // hold 3s
const unsigned long ALARM_BTN_DEBOUNCE_MS = 40;

bool buzzerActive = false;
unsigned long buzzerStartTime = 0;
unsigned long buzzerTestEndTime = 0;
bool buzzerTestMode = false;
unsigned long lastBuzzToggle = 0;
bool buzzerPinState = false;
const unsigned long BUZZ_ON_MS = 200;
const unsigned long BUZZ_OFF_MS = 200;
const unsigned long BUZZ_MAX_MS = 60000;       // auto stop after 60s if not dismissed

int lastCheckedMinute = -1;                    // so the alarm fires once per minute

#define MOOD_NORMAL     0
#define MOOD_HAPPY      1
#define MOOD_SURPRISED  2
#define MOOD_SLEEPY     3
#define MOOD_ANGRY      4
#define MOOD_SAD        5
#define MOOD_EXCITED    6
#define MOOD_LOVE       7
#define MOOD_SUSPICIOUS 8
#define MOOD_DIZZY      9

int currentMood = MOOD_HAPPY;
int weatherMood = MOOD_HAPPY;

float temperature = 0.0;
float feelsLike = 0.0;
int humidity = 0;
String weatherMain = "Clear";
String weatherDesc = "Sunny";

// ==================================================
// WIFI TIME RESYNC
// Re-sync the clock from NTP every time Wi-Fi reconnects.
// This intentionally overwrites the current clock time even
// when the existing/manual time already looks correct.
// ==================================================

struct ForecastDay {
  String dayName;
  int temp;
  String iconType;
};
ForecastDay fcast[3];

// ==================================================
// EYE PHYSICS ENGINE
// ==================================================
struct Eye {
  float x, y, w, h;
  float targetX, targetY, targetW, targetH;
  float pupilX, pupilY, targetPupilX, targetPupilY;
  float velX, velY, velW, velH, pVelX, pVelY;
  float k = 0.15, d = 0.65, pk = 0.2, pd = 0.6;
  bool blinking;
  unsigned long lastBlink, nextBlinkTime;

  void init(float _x, float _y, float _w, float _h) {
    x = targetX = _x; y = targetY = _y;
    w = targetW = _w; h = targetH = _h;
    pupilX = targetPupilX = 0; pupilY = targetPupilY = 0;
    nextBlinkTime = millis() + random(1000, 4000);
  }
  void update() {
    float ax = (targetX - x) * k; float ay = (targetY - y) * k;
    float aw = (targetW - w) * k; float ah = (targetH - h) * k;
    velX = (velX + ax) * d; velY = (velY + ay) * d;
    velW = (velW + aw) * d; velH = (velH + ah) * d;
    x += velX; y += velY; w += velW; h += velH;
    float pax = (targetPupilX - pupilX) * pk;
    float pay = (targetPupilY - pupilY) * pk;
    pVelX = (pVelX + pax) * pd; pVelY = (pVelY + pay) * pd;
    pupilX += pVelX; pupilY += pVelY;
  }
};

Eye leftEye, rightEye;
unsigned long lastSaccade = 0;
unsigned long saccadeInterval = 3000;
float breathVal = 0;

// EMO-inspired idle personality (local rules only; no AI/network needed).
// Gaze offsets are transient and never overwrite the user's selected mood.
float idleGazeX = 0.0f, idleGazeY = 0.0f;
float idleGazeTargetX = 0.0f, idleGazeTargetY = 0.0f;
unsigned long nextIdleLookAt = 0;
unsigned long idleLookReturnAt = 0;
bool idleLookActive = false;
unsigned long nextCuriosityAt = 0;

// Temporary touch reactions: a double tap on NIMO's face gives a clear
// visual response without changing page navigation or weather mood settings.
bool touchReactionActive = false;
unsigned long touchReactionEndAt = 0;
int moodBeforeTouchReaction = MOOD_HAPPY;

// ==================================================
// MPU6050 FUNCTIONS
// ==================================================
void calibrateMPU6050() {
  display.clearDisplay();
  display.setFont(NULL);
  display.setCursor(20, 20);
  display.print("Calibrating...");
  display.setCursor(10, 35);
  display.print("Keep device STILL");
  display.display();

  float sumX = 0, sumY = 0, sumZ = 0;
  for (int i = 0; i < CALIBRATION_SAMPLES; i++) {
    mpu6050.update();
    sumX += mpu6050.getAngleX();
    sumY += mpu6050.getAngleY();
    sumZ += mpu6050.getAngleZ();
    delay(10);
  }
  calibAngleX = sumX / CALIBRATION_SAMPLES;
  calibAngleY = sumY / CALIBRATION_SAMPLES;
  calibAngleZ = sumZ / CALIBRATION_SAMPLES;
  isCalibrated = true;

  display.clearDisplay();
  display.setCursor(25, 30);
  display.print("Calibrated!");
  display.display();
  delay(1000);
}

void updateMotion() {
  if (!isCalibrated) return;
  mpu6050.update();

  currentRoll  = mpu6050.getAngleX() - calibAngleX;
  currentPitch = mpu6050.getAngleY() - calibAngleY;

  float accelX = mpu6050.getAccX();
  float accelY = mpu6050.getAccY();
  float accelZ = mpu6050.getAccZ();

  float deltaX = fabs(accelX - lastAccelX);
  float deltaY = fabs(accelY - lastAccelY);
  float deltaZ = fabs(accelZ - lastAccelZ);
  shakeIntensity = (deltaX + deltaY + deltaZ) * 10.0f;
  unsigned long now = millis();

  // Continuous shake mode: NIMO remains dizzy for as long as real shaking
  // continues. A brief sensor quiet period is required before recovery.
  if (nimoUiMode == NIMO_UI_APP && currentPage == 0 && !isAngry) {
    if (!isShaking && shakeIntensity >= SHAKE_START_THRESHOLD) {
      isShaking = true;
      shakeStartTime = now;
      lastShakeTime = now;
      shakeReleaseTime = 0;
      currentMood = MOOD_DIZZY;
      Serial.println("NIMO: SHAKE START");
    } else if (isShaking) {
      if (shakeIntensity >= SHAKE_KEEP_THRESHOLD) {
        lastShakeTime = now;
      }
      if (now - lastShakeTime >= SHAKE_RELEASE_MS) {
        isShaking = false;
        shakeReleaseTime = now;
        isAngry = true;
        angryEndTime = now + ANGRY_DURATION;
        currentMood = MOOD_ANGRY;
        Serial.println("NIMO: SHAKE STOP -> ANGRY RECOVERY");
      }
    }
  }

  if (isAngry && now >= angryEndTime) {
    isAngry = false;
    currentMood = weatherMood;
  }

  if (isShaking) {
    // Strong random-looking eye movement while physically shaking.
    targetPupilX = constrain(currentRoll / 3.0f + random(-5, 6), -12, 12);
    targetPupilY = constrain(currentPitch / 3.0f + random(-4, 5), -10, 10);
    leftEye.targetPupilX = rightEye.targetPupilX = targetPupilX;
    leftEye.targetPupilY = rightEye.targetPupilY = targetPupilY;
  } else if (nimoUiMode == NIMO_UI_APP && !isAngry && currentPage == 0) {
    float rawX = currentRoll / 5.0f;
    float rawY = currentPitch / 5.0f;
    targetPupilX = constrain(rawX, -12, 12);
    targetPupilY = constrain(rawY, -10, 10);
    currentPupilX = currentPupilX * 0.6f + targetPupilX * 0.4f;
    currentPupilY = currentPupilY * 0.6f + targetPupilY * 0.4f;
    leftEye.targetPupilX = rightEye.targetPupilX = currentPupilX;
    leftEye.targetPupilY = rightEye.targetPupilY = currentPupilY;
    leftEye.targetX = 28 + (currentRoll / 15);
    leftEye.targetY = 18 + (currentPitch / 15);
    rightEye.targetX = 80 + (currentRoll / 15);
    rightEye.targetY = 18 + (currentPitch / 15);
  }

  lastAccelX = accelX; lastAccelY = accelY; lastAccelZ = accelZ;
  prevRoll = currentRoll; prevPitch = currentPitch;
}


// ==================================================
// IDLE PERSONALITY ENGINE
// Adds small deliberate glances and curious looks while NIMO is on its face
// page. It is non-blocking and uses millis(), so clock/alarm/Pomodoro keep running.
// ==================================================
void updateIdlePersonality() {
  const unsigned long now = millis();

  // Let the touch expression finish naturally, then restore the current
  // weather mood. Signed subtraction keeps the deadline safe across rollover.
  if (touchReactionActive && (long)(now - touchReactionEndAt) >= 0) {
    touchReactionActive = false;
    if (!isShaking && !isAngry) currentMood = weatherMood;
    Serial.println("TOUCH: reaction finished");
  }

  const bool faceAvailable = (nimoUiMode == NIMO_UI_APP && currentPage == 0 && !isShaking && !isAngry &&
                              !buzzerActive && !clockSetMode && !alarmSetMode);
  if (!faceAvailable) {
    idleGazeTargetX = 0;
    idleGazeTargetY = 0;
    idleLookActive = false;
    return;
  }

  if (nextIdleLookAt == 0) {
    nextIdleLookAt = now + (unsigned long)random(1800, 4200);
    nextCuriosityAt = now + (unsigned long)random(12000, 26000);
  }

  if (!idleLookActive && (long)(now - nextIdleLookAt) >= 0) {
    // Most glances are short; occasional upward looks feel curious.
    idleGazeTargetX = random(-1, 2) * (float)random(5, 10);
    idleGazeTargetY = random(-1, 2) * (float)random(2, 5);
    idleLookActive = true;
    idleLookReturnAt = now + (unsigned long)random(450, 1050);
    nextIdleLookAt = idleLookReturnAt + (unsigned long)random(1700, 4300);
  }
  if (idleLookActive && (long)(now - idleLookReturnAt) >= 0) {
    idleGazeTargetX = 0;
    idleGazeTargetY = 0;
    idleLookActive = false;
  }

  // Critically damped-looking interpolation prevents sudden gaze jumps.
  idleGazeX += (idleGazeTargetX - idleGazeX) * 0.16f;
  idleGazeY += (idleGazeTargetY - idleGazeY) * 0.16f;

  // Combine physical tilt tracking with idle glances. Keep the pupils inside
  // their eye shapes; drawNormalEye() performs the final clipping as well.
  const float tiltX = constrain(currentRoll / 5.0f, -8.0f, 8.0f);
  const float tiltY = constrain(currentPitch / 5.0f, -6.0f, 6.0f);
  leftEye.targetX = 28 + constrain(currentRoll / 15.0f, -2.0f, 2.0f);
  rightEye.targetX = 80 + constrain(currentRoll / 15.0f, -2.0f, 2.0f);
  leftEye.targetY = rightEye.targetY = 18 + constrain(currentPitch / 15.0f, -2.0f, 2.0f);
  leftEye.targetPupilX = rightEye.targetPupilX = constrain(tiltX + idleGazeX, -12.0f, 12.0f);
  leftEye.targetPupilY = rightEye.targetPupilY = constrain(tiltY + idleGazeY, -9.0f, 9.0f);
}

// ==================================================
// WEATHER FUNCTIONS
// ==================================================
const unsigned char* getBigIcon(String w) {
  if (w == "Clear")                      return bmp_clear;
  if (w == "Clouds")                     return bmp_clouds;
  if (w == "Rain" || w == "Drizzle")     return bmp_rain;
  return bmp_clouds;
}

const unsigned char* getMiniIcon(String w) {
  if (w == "Clear")                                        return mini_sun;
  if (w == "Rain" || w == "Drizzle" || w == "Thunderstorm") return mini_rain;
  return mini_cloud;
}

void updateWeatherMood() {
  if (weatherMain == "Thunderstorm")                    weatherMood = MOOD_SURPRISED;
  else if (weatherMain == "Rain" || weatherMain == "Drizzle") weatherMood = MOOD_SAD;
  else if (temperature > 35.0f)                         weatherMood = MOOD_ANGRY;
  else if (temperature < 10.0f)                         weatherMood = MOOD_SLEEPY;
  else if (weatherMain == "Clear")                     weatherMood = MOOD_HAPPY;
  else                                                  weatherMood = MOOD_NORMAL;

  if (!isShaking && !isAngry && !touchReactionActive) currentMood = weatherMood;
}

void getWeatherAndForecast() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (OPENWEATHER_API_KEY.length() == 0 || !locationConfigured) return;

  HTTPClient http;
  String url = "http://api.openweathermap.org/data/2.5/weather?q="
    + CITY + "," + COUNTRY_CODE
    + "&appid=" + OPENWEATHER_API_KEY + "&units=metric";
  http.setTimeout(5000);
  http.begin(url);
  int httpCode = http.GET();
  if (httpCode == 200) {
    String payload = http.getString();
    JSONVar myObject = JSON.parse(payload);
    if (JSON.typeof(myObject) != "undefined") {
      temperature = double(myObject["main"]["temp"]);
      feelsLike   = double(myObject["main"]["feels_like"]);
      humidity    = int(myObject["main"]["humidity"]);
      weatherMain = (const char*)myObject["weather"][0]["main"];
      weatherDesc = (const char*)myObject["weather"][0]["description"];
      if (weatherDesc.length() > 0) weatherDesc[0] = toupper(weatherDesc[0]);
      updateWeatherMood();
    }
  }
  http.end();

  url = "http://api.openweathermap.org/data/2.5/forecast?q="
    + CITY + "," + COUNTRY_CODE
    + "&appid=" + OPENWEATHER_API_KEY + "&units=metric";
  http.setTimeout(5000);
  http.begin(url);
  httpCode = http.GET();
  if (httpCode == 200) {
    String payload = http.getString();
    JSONVar fo = JSON.parse(payload);
    if (JSON.typeof(fo) != "undefined" && JSON.typeof(fo["list"]) != "undefined") {
      struct tm t;
      if (!getNimoLocalTime(&t)) {
        http.end();
        return;
      }
      int today = t.tm_wday;
      const char* days[] = { "SUN","MON","TUE","WED","THU","FRI","SAT" };
      int indices[3] = { 7, 15, 23 };
      int listCount = (int)fo["cnt"];
      if (listCount <= 0) listCount = 40;
      for (int i = 0; i < 3; i++) {
        int idx = indices[i];
        if (idx >= listCount) {
          fcast[i].dayName = "WAIT";
          continue;
        }
        fcast[i].temp     = (int)double(fo["list"][idx]["main"]["temp"]);
        fcast[i].iconType = (const char*)fo["list"][idx]["weather"][0]["main"];
        int nextDayIndex  = (today + i + 1) % 7;
        fcast[i].dayName  = days[nextDayIndex];
      }
    }
  }
  http.end();
}

// ==================================================
// CLOCK TIME HELPERS
// ==================================================
// NIMO stores/receives absolute Unix time from NTP. These helpers apply the
// configured fixed UTC offset explicitly, so the displayed clock is correct
// even when no Wi-Fi is available and without relying on POSIX TZ parsing.
bool getNimoLocalTime(struct tm* out) {
  if (!out) return false;
  time_t utcNow;
  time(&utcNow);
  if (utcNow < 1700000000) return false;

  time_t localEpoch = utcNow + (time_t)TIMEZONE_OFFSET_MINUTES * 60;
  return gmtime_r(&localEpoch, out) != nullptr;
}

void setManualClockTime(int desiredHour, int desiredMinute) {
  time_t utcNow;
  time(&utcNow);

  // When a valid clock already exists, preserve the current date and adjust
  // only the time-of-day. Normalize across midnight when appropriate.
  if (utcNow >= 1700000000) {
    struct tm localTm;
    if (getNimoLocalTime(&localTm)) {
      int currentSec = localTm.tm_hour * 3600 + localTm.tm_min * 60 + localTm.tm_sec;
      int desiredSec = desiredHour * 3600 + desiredMinute * 60;
      long delta = (long)desiredSec - currentSec;
      if (delta > 43200) delta -= 86400;
      if (delta < -43200) delta += 86400;
      time_t newUtc = utcNow + delta;
      struct timeval tv = { .tv_sec = newUtc, .tv_usec = 0 };
      settimeofday(&tv, nullptr);
      return;
    }
  }

  // Fallback for a completely unset/offline clock: use 2026-01-01 as a
  // known base date and apply the configured UTC offset.
  const time_t baseUtc = 1767225600; // 2026-01-01 00:00:00 UTC
  time_t newUtc = baseUtc - (time_t)TIMEZONE_OFFSET_MINUTES * 60
                + (time_t)desiredHour * 3600
                + (time_t)desiredMinute * 60;
  struct timeval tv = { .tv_sec = newUtc, .tv_usec = 0 };
  settimeofday(&tv, nullptr);
}

// ==================================================
// TOUCH HANDLER
// ==================================================
void handleTouch() {
  bool currentPinState = digitalRead(TOUCH_PIN);
  unsigned long now = millis();

  // Setting modes have absolute priority. In setting mode the TTP223 uses
  // ONLY 3-second holds:
  //   1st 3-second hold = switch HOUR -> MINUTE
  //   2nd 3-second hold = SAVE and EXIT
  // A short touch does nothing here, so the user gets a full chance to hold.
  if (clockSetMode || alarmSetMode) {
    if (currentPinState && !lastPinState) {
      settingTouchStart = now;
      settingTouchHeld = true;
      settingTouchSaveHandled = false;
    } else if (currentPinState && lastPinState && settingTouchHeld) {
      if (!settingTouchSaveHandled && now - settingTouchStart >= SET_SAVE_TOUCH_TIME) {
        if (clockSetMode) {
          if (clockSettingHour) {
            // First long hold: move from hour editing to minute editing.
            clockSettingHour = false;
            settingTouchSaveHandled = true;
            Serial.println("CLOCK: 3s hold -> MINUTE");
          } else {
            // Second long hold: save the edited time.
            setManualClockTime(manualClockHour, manualClockMinute);
            lastCheckedMinute = -1;
            clockSetMode = false;
            settingTouchSaveHandled = true;
            Serial.println("CLOCK: saved by second 3s TTP223 hold");
          }
        } else {
          if (alarmSettingHour) {
            // First long hold: move from hour editing to minute editing.
            alarmSettingHour = false;
            settingTouchSaveHandled = true;
            Serial.println("ALARM: 3s hold -> MINUTE");
          } else {
            // Second long hold: save and enable the alarm.
            alarmSetMode = false;
            alarmEnabled = true;
            saveAlarmSettings();
            settingTouchSaveHandled = true;
            Serial.println("ALARM: saved/enabled by second 3s TTP223 hold");
          }
        }
      }
    } else if (!currentPinState && lastPinState) {
      // Short release intentionally has NO action while setting time/alarm.
      settingTouchHeld = false;
    }
    lastPinState = currentPinState;
    return;
  }

  if (!nimoSetupComplete) {
    lastPinState = currentPinState;
    return;
  }

  if (currentPinState && !lastPinState) {
    pressStartTime = now;
    isLongPressHandled = false;
    Serial.println("TOUCH: sensor activated");
  } else if (currentPinState && lastPinState) {
    if (now - pressStartTime >= LONG_PRESS_TIME && !isLongPressHandled) {
      // A touch hold is the universal BACK/EXIT gesture outside setting modes.
      if (nimoUiMode != NIMO_UI_MAIN_MENU) {
        nimoExitCurrentScreen();
        Serial.println("TOUCH: hold -> BACK");
      }
      isLongPressHandled = true;
    }
  } else if (!currentPinState && lastPinState) {
    if (now - pressStartTime < LONG_PRESS_TIME && !isLongPressHandled) {
      if (nimoUiMode == NIMO_UI_MAIN_MENU || nimoUiMode == NIMO_UI_CLOCK_MENU) {
        nimoMoveMenuSelection(1);
      } else {
        tapCounter++;
        lastTapTime = now;
      }
    }
  }
  lastPinState = currentPinState;

  // Preserve the legacy double-touch shortcuts inside applications only.
  if (nimoUiMode == NIMO_UI_APP && tapCounter > 0 && now - lastTapTime > DOUBLE_TAP_DELAY) {
    if (tapCounter >= 2) {
      if (currentPage == 0) {
        if (!isShaking && !isAngry && !buzzerActive) {
          currentMood = MOOD_LOVE;
          touchReactionActive = true;
          touchReactionEndAt = now + 2800UL;
          Serial.println("TOUCH: double-tap -> LOVE reaction");
        }
      } else if (currentPage == 4) {
        skipPomodoroPhase();
      } else if (currentPage == 1) {
        subPage = (subPage == 1) ? 0 : 1;
      } else if (currentPage == 2) {
        subPage = (subPage == 2) ? 0 : 2;
      }
    }
    tapCounter = 0;
  }

}


// ==================================================
// ALARM BUTTON, ALARM CHECK, BUZZER (new)
// ==================================================
void saveAlarmSettings() {
  alarmPrefs.begin("alarm", false);
  alarmPrefs.putInt("hour", alarmHour);
  alarmPrefs.putInt("minute", alarmMinute);
  alarmPrefs.putBool("enabled", alarmEnabled);
  alarmPrefs.end();
}

void loadAlarmSettings() {
  alarmPrefs.begin("alarm", true);

  alarmHour = alarmPrefs.getInt("hour", 7);
  alarmMinute = alarmPrefs.getInt("minute", 0);
  alarmEnabled = alarmPrefs.getBool("enabled", false);

  // Keep stored values inside valid ranges.
  if (alarmHour < 0 || alarmHour > 23) alarmHour = 7;
  if (alarmMinute < 0 || alarmMinute > 59) alarmMinute = 0;
  alarmPrefs.end();
}

void handleAlarmButton() {
  // Read the physical button and debounce it.
  // Wiring: GPIO13 -> push button -> GND.
  bool rawPressed = (digitalRead(ALARM_BTN_PIN) == LOW);
  unsigned long now = millis();

  if (rawPressed != alarmBtnRawState) {
    alarmBtnRawState = rawPressed;
    alarmBtnDebounceStart = now;
  }

  // Ignore electrical bounce until the raw state has been stable.
  if (now - alarmBtnDebounceStart < ALARM_BTN_DEBOUNCE_MS) {
    return;
  }

  bool pressed = alarmBtnRawState;

  // During an alarm, the physical button has exactly one job: stop it.
  if (buzzerActive) {
    if (pressed && !lastAlarmBtnState) {
      buzzerActive = false;
      setBuzzerOutput(false);
      buzzerPinState = false;
      currentMood = weatherMood;
      Serial.println("BUTTON: alarm stopped");
    }
    lastAlarmBtnState = pressed;
    return;
  }

  // New press starts the 3-second timer.
  if (pressed && !lastAlarmBtnState) {
    alarmBtnPressStart = now;
    alarmBtnLongHandled = false;
    alarmBtnPageAtPress = currentPage;
    Serial.print("BUTTON: DOWN on page ");
    Serial.print(currentPage);
    Serial.print(" subpage ");
    Serial.println(subPage);
  }

  // Hold detection. This is independent of touch handling.
  if (pressed && lastAlarmBtnState && !alarmBtnLongHandled) {
    if (now - alarmBtnPressStart >= ALARM_LONG_PRESS_TIME) {
      if (nimoUiMode == NIMO_UI_APP && alarmBtnPageAtPress == 5 && currentPage == 5) {
        if (timerMode == TIMER_COUNTDOWN) { timerEditMode = !timerEditMode; timerState = TIMER_IDLE; timerElapsedBeforePause = 0; timerEndMs = 0; }
        else resetTimer();
        timerButtonSinglePending = false;
        Serial.println("BUTTON: 3s hold -> TIMER EDIT/CLEAR");
      } else if (nimoUiMode == NIMO_UI_APP && alarmBtnPageAtPress == 4) {
        // On the Pomodoro page, a 3-second hold resets the whole session.
        stopPomodoro();
        pomoButtonSinglePending = false;
        Serial.println("BUTTON: 3s hold -> POMODORO RESET");
      } else if (nimoUiMode == NIMO_UI_APP && currentPage == 1 && !clockSetMode && !alarmSetMode) {
        // Enter clock setting. Works from either clock subpage.
        struct tm t;
        if (getNimoLocalTime(&t)) {
          manualClockHour = t.tm_hour;
          manualClockMinute = t.tm_min;
        } else {
          manualClockHour = 0;
          manualClockMinute = 0;
        }
        clockSetMode = true;
        clockSettingHour = true;
        settingTouchHeld = false;
        settingTouchSaveHandled = false;
        tapCounter = 0;
        Serial.println("BUTTON: 3s -> CLOCK SETTING");
      } else if (nimoUiMode == NIMO_UI_APP && currentPage == 3 && !alarmSetMode && !clockSetMode) {
        // Enter alarm setting.
        alarmSetMode = true;
        alarmSettingHour = true;
        settingTouchHeld = false;
        settingTouchSaveHandled = false;
        tapCounter = 0;
        Serial.println("BUTTON: 3s -> ALARM SETTING");
      } else {
        Serial.println("BUTTON: 3s ignored (go to Clock or Alarm page first)");
      }
      alarmBtnLongHandled = true;
    }
  }

  // Release: a short press increments the currently selected field only
  // while already inside a setting screen.
  if (!pressed && lastAlarmBtnState) {
    unsigned long held = now - alarmBtnPressStart;
    if (!alarmBtnLongHandled && held < ALARM_LONG_PRESS_TIME) {
      if (!nimoSetupComplete) {
        Serial.println("BUTTON: ignored until setup is completed");
      } else if (nimoUiMode == NIMO_UI_MAIN_MENU || nimoUiMode == NIMO_UI_CLOCK_MENU) {
        nimoOpenSelectedMenuItem();
        Serial.println("BUTTON: menu item opened");
      } else if (nimoUiMode == NIMO_UI_APP && alarmBtnPageAtPress == 4 && currentPage == 4 && !clockSetMode && !alarmSetMode) {
        // A release is a candidate click. Wait briefly to distinguish a
        // single click from a double click.
        if (pomoButtonSinglePending) {
          unsigned long gapFromFirstClick = alarmBtnPressStart - pomoButtonPendingAt;
          if (gapFromFirstClick <= DOUBLE_TAP_DELAY) {
            pomoButtonSinglePending = false;
            skipPomodoroPhase();
            Serial.println("BUTTON: double click -> POMODORO SKIP");
          } else {
            // The first click was single; this release begins a new candidate.
            togglePomodoro();
            Serial.println("BUTTON: single click -> POMODORO START/PAUSE");
            pomoButtonPendingAt = now;
            pomoButtonSinglePending = true;
          }
        } else {
          pomoButtonPendingAt = now;
          pomoButtonSinglePending = true;
        }
      } else if (nimoUiMode == NIMO_UI_APP && alarmBtnPageAtPress == 5 && currentPage == 5 && !clockSetMode && !alarmSetMode) {
        handleTimerButtonClick();
      } else if (clockSetMode) {
        if (clockSettingHour) {
          manualClockHour = (manualClockHour + 1) % 24;
          Serial.println("BUTTON: clock hour +1");
        } else {
          manualClockMinute = (manualClockMinute + 1) % 60;
          Serial.println("BUTTON: clock minute +1");
        }
      } else if (alarmSetMode) {
        if (alarmSettingHour) {
          alarmHour = (alarmHour + 1) % 24;
          Serial.println("BUTTON: alarm hour +1");
        } else {
          alarmMinute = (alarmMinute + 1) % 60;
          Serial.println("BUTTON: alarm minute +1");
        }
      }
    }
    Serial.println("BUTTON: UP");
  }

  lastAlarmBtnState = pressed;

  if (!pressed && timerButtonSinglePending && now - timerButtonPendingAt > DOUBLE_TAP_DELAY) {
    timerButtonSinglePending = false;
    if (nimoUiMode == NIMO_UI_APP && currentPage == 5 && !clockSetMode && !alarmSetMode) {
      if (timerEditMode) { timerDurationMs += 60000UL; if (timerDurationMs > 99UL * 60UL * 1000UL) timerDurationMs = 60000UL; saveTimerSettings(); }
      else toggleTimer();
      Serial.println("BUTTON: single click -> TIMER START/PAUSE");
    }
  }

  // Complete a lone Pomodoro click only after the double-click window closes.
  // Do not fire while the button is being held; a hold must remain a reset.
  if (!pressed && pomoButtonSinglePending && now - pomoButtonPendingAt > DOUBLE_TAP_DELAY) {
    pomoButtonSinglePending = false;
    if (nimoUiMode == NIMO_UI_APP && currentPage == 4 && !clockSetMode && !alarmSetMode) {
      togglePomodoro();
      Serial.println("BUTTON: single click -> POMODORO START/PAUSE");
    }
  }
}

void triggerBuzzer() {
  buzzerActive = true;
  buzzerTestMode = false;
  buzzerStartTime = millis();
  lastBuzzToggle = buzzerStartTime;
  buzzerPinState = true;
  // Active-low hardware: LOW turns the buzzer ON.
  setBuzzerOutput(true);
}

void triggerBuzzerTest() {
  buzzerActive = true;
  buzzerStartTime = millis();
  lastBuzzToggle = buzzerStartTime;
  buzzerPinState = true;
  buzzerTestMode = true;
  buzzerTestEndTime = buzzerStartTime + 2000UL;
  setBuzzerOutput(true);
  Serial.println("BUZZER TEST: ON for 2 seconds");
}

void checkAlarm() {
  if (!alarmEnabled || alarmSetMode || buzzerActive) return;

  struct tm t;
  if (!getNimoLocalTime(&t)) return;

  if (t.tm_min == lastCheckedMinute) return;
  lastCheckedMinute = t.tm_min;

  Serial.printf("ALARM CHECK: %02d:%02d:%02d | alarm %02d:%02d %s\n",
                t.tm_hour, t.tm_min, t.tm_sec,
                alarmHour, alarmMinute, alarmEnabled ? "ON" : "OFF");

  if (t.tm_hour == alarmHour && t.tm_min == alarmMinute) {
    triggerBuzzer();
    Serial.println("ALARM: TRIGGERED -> BUZZER ON");
  }
}

void updateBuzzer() {
  if (!buzzerActive) {
    setBuzzerOutput(false);
    return;
  }

  unsigned long now = millis();
  if ((buzzerTestMode && (long)(now - buzzerTestEndTime) >= 0) ||
      (!buzzerTestMode && now - buzzerStartTime >= BUZZ_MAX_MS)) {
    buzzerActive = false;
    buzzerTestMode = false;
    buzzerPinState = false;
    setBuzzerOutput(false);
    currentMood = weatherMood;
    Serial.println("BUZZER: stopped");
    return;
  }

  unsigned long interval = buzzerPinState ? BUZZ_ON_MS : BUZZ_OFF_MS;
  if (now - lastBuzzToggle >= interval) {
    buzzerPinState = !buzzerPinState;
    setBuzzerOutput(buzzerPinState);
    lastBuzzToggle = now;
  }
}

// ==================================================
// DRAW FUNCTIONS
// ==================================================
void drawDizzyEye(Eye& e, bool isLeft) {
  int ix = (int)e.x, iy = (int)e.y, iw = (int)e.w, ih = (int)e.h;
  int cx = ix + iw / 2, cy = iy + ih / 2;

  display.fillCircle(cx, cy, iw / 2, SSD1306_WHITE);

  unsigned long now = millis();
  float angle = (now - shakeStartTime) * 0.025;
  int radius = iw / 3;
  int pupilX = cx + cos(angle) * radius;
  int pupilY = cy + sin(angle) * radius;
  display.fillCircle(pupilX, pupilY, 4, SSD1306_BLACK);
  display.fillCircle(pupilX + 2, pupilY - 2, 1, SSD1306_WHITE);

  int pupilX2 = cx - cos(angle) * radius;
  int pupilY2 = cy - sin(angle) * radius;
  display.fillCircle(pupilX2, pupilY2, 3, SSD1306_BLACK);

  int starOffset = (now / 80) % 4;
  display.drawBitmap(6 - starOffset, 0, bmp_dizzy_stars, 16, 16, SSD1306_WHITE);
  display.drawBitmap(106 + starOffset, 0, bmp_dizzy_stars, 16, 16, SSD1306_WHITE);
}

void drawAngryEye(Eye& e, bool isLeft) {
  int ix = (int)e.x, iy = (int)e.y, iw = (int)e.w, ih = (int)e.h;

  display.fillRoundRect(ix, iy, iw, ih, 8, SSD1306_WHITE);
  int cx = ix + iw / 2, cy = iy + ih / 2;
  int pupilSize = iw / 2.5;
  int px = cx - 2, py = cy;
  display.fillRoundRect(px - pupilSize/2, py - pupilSize/2, pupilSize, pupilSize, pupilSize/2, SSD1306_BLACK);

  if (isLeft) {
    for (int i = 0; i < 8; i++) display.drawLine(ix-2, iy-2+i, ix+iw+2, iy+6+i, SSD1306_BLACK);
    display.drawBitmap(ix - 12, iy - 6, bmp_angry_mark, 16, 16, SSD1306_WHITE);
  } else {
    for (int i = 0; i < 8; i++) display.drawLine(ix-2, iy+6+i, ix+iw+2, iy-2+i, SSD1306_BLACK);
    display.drawBitmap(ix + iw - 4, iy - 6, bmp_angry_mark, 16, 16, SSD1306_WHITE);
  }
  for (int i = 0; i < 3; i++) display.drawLine(ix+2+i*4, iy+ih-2, ix+6+i*4, iy+ih-6, SSD1306_WHITE);
}

void drawNormalEye(Eye& e, bool isLeft) {
  int ix = (int)e.x, iy = (int)e.y, iw = (int)e.w, ih = (int)e.h;
  int r = (iw < 20) ? 3 : 8;
  display.fillRoundRect(ix, iy, iw, ih, r, SSD1306_WHITE);

  int cx = ix + iw / 2, cy = iy + ih / 2;
  int pw = iw / 2.2, ph = ih / 2.2;
  int px = cx + (int)e.pupilX - pw / 2;
  int py = cy + (int)e.pupilY - ph / 2;
  if (px < ix) px = ix;
  if (px + pw > ix + iw) px = ix + iw - pw;
  if (py < iy) py = iy;
  if (py + ph > iy + ih) py = iy + ih - ph;
  display.fillRoundRect(px, py, pw, ph, r / 2, SSD1306_BLACK);
  if (iw > 15 && ih > 15) display.fillCircle(px + pw - 4, py + 4, 2, SSD1306_WHITE);

  if (currentMood == MOOD_HAPPY || currentMood == MOOD_LOVE)
    display.fillRect(ix, iy + ih - 10, iw, 12, SSD1306_BLACK);
  else if (currentMood == MOOD_SLEEPY)
    display.fillRect(ix, iy, iw, ih / 2, SSD1306_BLACK);
  else if (currentMood == MOOD_SAD) {
    if (isLeft)
      for (int i = 0; i < 8; i++) display.drawLine(ix, iy+i, ix+iw, iy+4+i, SSD1306_BLACK);
    else
      for (int i = 0; i < 8; i++) display.drawLine(ix, iy+4+i, ix+iw, iy+i, SSD1306_BLACK);
  } else if (currentMood == MOOD_SUSPICIOUS) {
    // One raised, one lowered brow gives a questioning look.
    if (isLeft) display.drawLine(ix + 2, iy + 2, ix + iw - 2, iy + 6, SSD1306_BLACK);
    else display.drawLine(ix + 2, iy + 6, ix + iw - 2, iy + 2, SSD1306_BLACK);
  } else if (currentMood == MOOD_EXCITED) {
    // Bright, star-like highlights for an excited expression.
    display.drawPixel(px + 3, py + 3, SSD1306_WHITE);
    display.drawPixel(px + pw - 3, py + ph - 3, SSD1306_WHITE);
  }
}

void drawMouth() {
  int mx = 64, my = 54;

  if (currentMood == MOOD_DIZZY && isShaking) {
    unsigned long now = millis();
    for (int i = -8; i <= 8; i++) {
      int y = my + sin(i * 0.8 + now * 0.03) * 4;
      display.drawPixel(mx + i, y, SSD1306_WHITE);
    }
    return;
  }
  if (currentMood == MOOD_ANGRY && isAngry) {
    display.fillRect(mx - 8, my - 2, 16, 5, SSD1306_BLACK);
    for (int i = -5; i <= 5; i += 3) display.drawLine(mx+i, my-2, mx+i, my+2, SSD1306_WHITE);
    return;
  }

  switch (currentMood) {
    case MOOD_HAPPY:
      for (int i = -6; i <= 6; i++) {
        int y = my - (i * i / 16);
        if (y < my + 2) display.drawPixel(mx + i, y, SSD1306_WHITE);
      }
      break;
    case MOOD_SAD:
      for (int i = -6; i <= 6; i++) {
        int y = my + 2 + (i * i / 16);
        display.drawPixel(mx + i, y, SSD1306_WHITE);
      }
      break;
    case MOOD_SURPRISED:
      display.fillCircle(mx, my + 1, 3, SSD1306_BLACK);
      display.drawCircle(mx, my + 1, 3, SSD1306_WHITE);
      break;
    case MOOD_SLEEPY:
      display.drawLine(mx - 4, my, mx + 4, my, SSD1306_WHITE);
      break;
    case MOOD_LOVE:
      display.drawBitmap(mx - 6, my - 2, bmp_heart, 12, 12, SSD1306_WHITE);
      break;
    case MOOD_EXCITED:
      display.drawLine(mx - 7, my + 1, mx - 3, my - 2, SSD1306_WHITE);
      display.drawLine(mx - 3, my - 2, mx + 2, my - 3, SSD1306_WHITE);
      display.drawLine(mx + 2, my - 3, mx + 7, my, SSD1306_WHITE);
      display.drawPixel(mx - 9, my - 5, SSD1306_WHITE);
      display.drawPixel(mx + 9, my - 5, SSD1306_WHITE);
      break;
    case MOOD_SUSPICIOUS:
      display.drawLine(mx - 6, my + 1, mx - 1, my - 1, SSD1306_WHITE);
      display.drawLine(mx - 1, my - 1, mx + 6, my + 2, SSD1306_WHITE);
      break;
    default:
      display.drawLine(mx - 4, my, mx + 4, my, SSD1306_WHITE);
      break;
  }
}

void updateEyePhysics() {
  unsigned long now = millis();
  breathVal = sin(now / 800.0) * 1.5;

  int blinkDelay = (isShaking || isAngry) ? 60 : 120;
  int blinkMin   = (isShaking || isAngry) ? 300 : 2000;
  int blinkMax   = (isShaking || isAngry) ? 800 : 6000;

  if (now > leftEye.nextBlinkTime) {
    leftEye.blinking = rightEye.blinking = true;
    leftEye.lastBlink = now;
    leftEye.nextBlinkTime = now + random(blinkMin, blinkMax);
  }
  if (leftEye.blinking) {
    leftEye.targetH = rightEye.targetH = 2;
    if (now - leftEye.lastBlink > blinkDelay) {
      leftEye.blinking = rightEye.blinking = false;
      leftEye.targetH  = rightEye.targetH  = 32;
    }
  }
  leftEye.update();
  rightEye.update();
}

// Full-body 1-bit avatar renderer. All animation is time-based and nonblocking.
void drawAvatarPage() {
  const unsigned long now = millis();
  if (now - avatarLastFrame >= 20) {
    avatarLastFrame = now;
    avatarBob = sinf((float)now / 430.0f) * 1.5f;
  }
  int bob = (int)roundf(avatarBob);
  int cx = 64;
  // Keep the whole character inside the 128x64 panel.
  int headY = 5 + bob;
  int torsoTop = 24 + bob;
  int legBottom = 62 + bob;

  // Character-specific silhouette and hair.
  display.fillCircle(cx, headY + 7, 7, SSD1306_WHITE);
  if (avatarCharacter == 1) {
    display.fillRoundRect(cx - 8, headY - 1, 16, 5, 2, SSD1306_WHITE);
  } else if (avatarCharacter == 2) {
    display.fillCircle(cx - 6, headY + 1, 4, SSD1306_WHITE);
    display.fillCircle(cx + 6, headY + 1, 4, SSD1306_WHITE);
  } else {
    display.fillRoundRect(cx - 7, headY - 2, 14, 5, 3, SSD1306_WHITE);
  }
  if (avatarHair == 1) display.fillRect(cx - 7, headY - 1, 14, 3, SSD1306_WHITE);
  else if (avatarHair == 2) {
    display.fillRoundRect(cx - 10, headY + 2, 4, 13, 2, SSD1306_WHITE);
    display.fillRoundRect(cx + 6, headY + 2, 4, 13, 2, SSD1306_WHITE);
  } else if (avatarHair == 3) {
    display.fillTriangle(cx - 7, headY + 1, cx - 2, headY - 5, cx + 1, headY + 2, SSD1306_WHITE);
    display.fillTriangle(cx - 1, headY + 1, cx + 4, headY - 6, cx + 7, headY + 2, SSD1306_WHITE);
  }

  // Face expression follows NIMO's existing mood engine.
  bool eyesClosed = (currentMood == MOOD_SLEEPY);
  if (eyesClosed) {
    display.drawLine(cx - 4, headY + 7, cx - 1, headY + 7, SSD1306_BLACK);
    display.drawLine(cx + 1, headY + 7, cx + 4, headY + 7, SSD1306_BLACK);
  } else {
    display.drawPixel(cx - 3, headY + 6, SSD1306_BLACK);
    display.drawPixel(cx + 3, headY + 6, SSD1306_BLACK);
  }
  if (avatarAccessory == 1) {
    display.drawRect(cx - 6, headY + 4, 5, 5, SSD1306_BLACK);
    display.drawRect(cx + 1, headY + 4, 5, 5, SSD1306_BLACK);
    display.drawLine(cx - 1, headY + 6, cx + 1, headY + 6, SSD1306_BLACK);
  } else if (avatarAccessory == 2) {
    display.drawCircle(cx + 7, headY + 1, 2, SSD1306_BLACK);
  }
  if (currentMood == MOOD_HAPPY || currentMood == MOOD_LOVE || currentMood == MOOD_EXCITED)
    display.drawPixel(cx, headY + 10, SSD1306_BLACK);
  else if (currentMood == MOOD_SURPRISED)
    display.drawCircle(cx, headY + 10, 1, SSD1306_BLACK);
  else
    display.drawLine(cx - 2, headY + 10, cx + 2, headY + 10, SSD1306_BLACK);

  // Neck, torso and arms.
  display.fillRect(cx - 2, torsoTop - 2, 4, 4, SSD1306_WHITE);
  if (avatarOutfit == 1) {
    display.drawRoundRect(cx - 9, torsoTop, 18, 17, 4, SSD1306_WHITE);
    display.drawLine(cx - 3, torsoTop + 2, cx, torsoTop + 6, SSD1306_WHITE);
    display.drawLine(cx + 3, torsoTop + 2, cx, torsoTop + 6, SSD1306_WHITE);
  } else if (avatarOutfit == 2) {
    display.fillTriangle(cx - 8, torsoTop, cx + 8, torsoTop, cx, torsoTop + 17, SSD1306_WHITE);
    display.drawLine(cx, torsoTop + 2, cx, torsoTop + 14, SSD1306_BLACK);
  } else if (avatarOutfit == 3) {
    display.fillRoundRect(cx - 8, torsoTop, 16, 17, 3, SSD1306_WHITE);
    display.drawLine(cx - 5, torsoTop + 1, cx - 5, torsoTop + 8, SSD1306_BLACK);
    display.drawLine(cx + 5, torsoTop + 1, cx + 5, torsoTop + 8, SSD1306_BLACK);
  } else {
    display.fillRoundRect(cx - 8, torsoTop, 16, 17, 3, SSD1306_WHITE);
  }
  display.drawLine(cx - 8, torsoTop + 3, cx - 13, torsoTop + 12, SSD1306_WHITE);
  display.drawLine(cx + 8, torsoTop + 3, cx + 13, torsoTop + 12, SSD1306_WHITE);
  display.fillCircle(cx - 13, torsoTop + 13, 2, SSD1306_WHITE);
  display.fillCircle(cx + 13, torsoTop + 13, 2, SSD1306_WHITE);

  // Legs and shoes: the full-body silhouette is always visible.
  display.drawLine(cx - 4, torsoTop + 16, cx - 5, legBottom - 5, SSD1306_WHITE);
  display.drawLine(cx + 4, torsoTop + 16, cx + 5, legBottom - 5, SSD1306_WHITE);
  display.drawLine(cx - 5, legBottom - 5, cx - 10, legBottom - 5, SSD1306_WHITE);
  display.drawLine(cx + 5, legBottom - 5, cx + 10, legBottom - 5, SSD1306_WHITE);
  if (currentMood == MOOD_LOVE) display.drawBitmap(8, 2, bmp_heart, 16, 16, SSD1306_WHITE);
  else if (currentMood == MOOD_SLEEPY) display.drawBitmap(105, 2, bmp_zzz, 16, 16, SSD1306_WHITE);
  else if (isShaking) display.drawBitmap(8, 2, bmp_dizzy_stars, 16, 16, SSD1306_WHITE);
}

void drawEmoPage() {
  updateEyePhysics();
  if (currentMood == MOOD_DIZZY && isShaking) {
    drawDizzyEye(leftEye, true);
    drawDizzyEye(rightEye, false);
  } else if (currentMood == MOOD_ANGRY && isAngry) {
    drawAngryEye(leftEye, true);
    drawAngryEye(rightEye, false);
  } else {
    drawNormalEye(leftEye, true);
    drawNormalEye(rightEye, false);
  }
  drawMouth();

  if (!isShaking && !isAngry) {
    if (currentMood == MOOD_LOVE)
      display.drawBitmap(56, 0, bmp_heart, 16, 16, SSD1306_WHITE);
    else if (currentMood == MOOD_SLEEPY)
      display.drawBitmap(110, 0, bmp_zzz, 16, 16, SSD1306_WHITE);
  }
}

void drawAlarmPage() {
  display.setTextColor(SSD1306_WHITE);
  display.setFont(NULL);
  display.setCursor(35, 4);
  display.print("ALARM");

  char aStr[6];
  sprintf(aStr, "%02d:%02d", alarmHour, alarmMinute);
  display.setFont(&FreeSansBold18pt7b);
  int16_t x1, y1; uint16_t w, h;
  display.getTextBounds(aStr, 0, 0, &x1, &y1, &w, &h);
  display.setCursor((SCREEN_WIDTH - w) / 2, 38);
  display.print(aStr);

  display.setFont(NULL);
  display.setCursor(43, 51);
  display.print(alarmEnabled ? "ON" : "OFF");
  display.setCursor(18, 62);
  display.print("Hold button 3s: SET");
}

void drawAlarmSetPage() {
  display.setTextColor(SSD1306_WHITE);
  display.setFont(NULL);
  display.setCursor(28, 4);
  display.print("SET ALARM");

  char aStr[6];
  sprintf(aStr, "%02d:%02d", alarmHour, alarmMinute);
  display.setFont(&FreeSansBold18pt7b);
  int16_t x1, y1; uint16_t w, h;
  display.getTextBounds(aStr, 0, 0, &x1, &y1, &w, &h);
  display.setCursor((SCREEN_WIDTH - w) / 2, 42);
  display.print(aStr);

  // Underline the field currently being edited.
  display.drawLine(alarmSettingHour ? 32 : 68, 45,
                   alarmSettingHour ? 57 : 93, 45, SSD1306_WHITE);

  display.setFont(NULL);
  display.setCursor(2, 56);
  if (alarmSettingHour)
    display.print("Button:+1h  Hold 3s -> MIN");
  else
    display.print("Button:+1m  Hold 3s SAVE");
}

void drawAlarmBanner() {
  // Small "ALARM" bell indicator drawn on top of whatever page is active
  if (!alarmEnabled) return;
  display.setFont(NULL);
  display.setCursor(0, 0);
  display.print("A");
  display.drawCircle(4, 2, 3, SSD1306_WHITE);
}

void drawAlarmRinging() {
  display.setFont(NULL);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(18, 4);
  display.print("ALARM!");
  char aStr[6];
  sprintf(aStr, "%02d:%02d", alarmHour, alarmMinute);
  display.setFont(&FreeSansBold18pt7b);
  int16_t x1, y1; uint16_t w, h;
  display.getTextBounds(aStr, 0, 0, &x1, &y1, &w, &h);
  display.setCursor((SCREEN_WIDTH - w) / 2, 42);
  display.print(aStr);
  display.setFont(NULL);
  display.setCursor(6, 56);
  display.print("Press button to stop");
}

void drawClockPage() {
  struct tm t;
  if (!getNimoLocalTime(&t)) {
    display.setFont(NULL);
    display.setCursor(30, 30);
    display.print("Syncing...");
    return;
  }
  String ampm = (t.tm_hour >= 12) ? "PM" : "AM";
  int h12 = t.tm_hour % 12;
  if (h12 == 0) h12 = 12;

  display.setTextColor(SSD1306_WHITE);
  display.setFont(NULL);
  display.setCursor(114, 0);
  display.print(ampm);

    display.setFont(&FreeSansBold18pt7b);
  int safeHour = (h12 >= 1 && h12 <= 12) ? h12 : 12;
  int safeMinute = (t.tm_min >= 0 && t.tm_min <= 59) ? t.tm_min : 0;

  char timeStr[6] = {
    char('0' + (safeHour / 10)),
    char('0' + (safeHour % 10)),
    ':',
    char('0' + (safeMinute / 10)),
    char('0' + (safeMinute % 10)),
    '\0'
  };

  int16_t x1, y1;
  uint16_t w, h;

  display.getTextBounds(timeStr, 0, 0, &x1, &y1, &w, &h);
  display.setCursor((SCREEN_WIDTH - w) / 2, 42);
  display.print(timeStr);

  display.setFont(&FreeSans9pt7b);
  char dateStr[20];
  strftime(dateStr, sizeof(dateStr), "%a, %b %d", &t);
  display.getTextBounds(dateStr, 0, 0, &x1, &y1, &w, &h);
  display.setCursor((SCREEN_WIDTH - w) / 2, 60);
  display.print(dateStr);
}
void drawClockSetPage() {
  display.setTextColor(SSD1306_WHITE);
  display.setFont(NULL);
  display.setCursor(28, 4);
  display.print("SET CLOCK");

  char tStr[6];
  sprintf(tStr, "%02d:%02d", manualClockHour, manualClockMinute);
  display.setFont(&FreeSansBold18pt7b);
  int16_t x1, y1; uint16_t w, h;
  display.getTextBounds(tStr, 0, 0, &x1, &y1, &w, &h);
  display.setCursor((SCREEN_WIDTH - w) / 2, 42);
  display.print(tStr);

  display.drawLine(clockSettingHour ? 32 : 68, 45,
                   clockSettingHour ? 57 : 93, 45, SSD1306_WHITE);

  display.setFont(NULL);
  display.setCursor(2, 56);
  if (clockSettingHour)
    display.print("Button:+1h  Hold 3s -> MIN");
  else
    display.print("Button:+1m  Hold 3s SAVE");
}

void drawWorldClockPage() {
  struct tm t;
  if (!getNimoLocalTime(&t)) return;
  time_t now; time(&now);
  time_t londonEpoch   = now;
  time_t newyorkEpoch  = now - (4 * 3600);
  struct tm localtm = t;
  struct tm londonTm = *gmtime(&londonEpoch);
  struct tm newyorkTm = *gmtime(&newyorkEpoch);

  display.fillRect(0, 0, 128, 14, SSD1306_WHITE);
  display.setFont(NULL);
  display.setTextColor(SSD1306_BLACK);
  String title = "WORLD CLOCK";
  int16_t x1, y1; uint16_t w, h;
  display.getTextBounds(title, 0, 0, &x1, &y1, &w, &h);
  display.setCursor((SCREEN_WIDTH - w) / 2, 4);
  display.print(title);
  display.setTextColor(SSD1306_WHITE);

  display.drawLine(42, 16, 42, 63, SSD1306_WHITE);
  display.drawLine(85, 16, 85, 63, SSD1306_WHITE);
  display.setFont(NULL);
  display.setCursor(10, 18); display.print("LOCAL");
  display.setCursor(52, 18); display.print("LDN");
  display.setCursor(94, 18); display.print("NYC");

  char jStr[10]; sprintf(jStr, "%02d:%02d", localtm.tm_hour, localtm.tm_min);
  display.getTextBounds(jStr, 0, 0, &x1, &y1, &w, &h);
  display.setCursor(21 - w/2, 48); display.print(jStr);

  char lStr[10]; sprintf(lStr, "%02d:%02d", londonTm.tm_hour, londonTm.tm_min);
  display.getTextBounds(lStr, 0, 0, &x1, &y1, &w, &h);
  display.setCursor(64 - w/2, 48); display.print(lStr);

  char nStr[10]; sprintf(nStr, "%02d:%02d", newyorkTm.tm_hour, newyorkTm.tm_min);
  display.getTextBounds(nStr, 0, 0, &x1, &y1, &w, &h);
  display.setCursor(106 - w/2, 48); display.print(nStr);
}

void drawWeatherPage() {
  if (!locationConfigured) {
    display.setFont(NULL); display.setCursor(0, 20); display.print("Set location in web");
    return;
  }
  if (WiFi.status() != WL_CONNECTED) {
    display.setFont(NULL); display.setCursor(0, 0); display.print("No WiFi");
    return;
  }
  display.drawBitmap(96, 0, getBigIcon(weatherMain), 32, 32, SSD1306_WHITE);
  display.setFont(&FreeSansBold9pt7b);
  String c = CITY; c.toUpperCase();
  display.setCursor(0, 14);
  if (c.length() > 9) c = c.substring(0, 8) + ".";
  display.print(c);

  display.setFont(&FreeSansBold18pt7b);
  int tempInt = (int)temperature;
  display.setCursor(0, 48);
  display.print(tempInt);

  int16_t x1, y1; uint16_t w, h;
  display.getTextBounds(String(tempInt).c_str(), 0, 48, &x1, &y1, &w, &h);
  display.fillCircle(x1 + w + 5, 26, 4, SSD1306_WHITE);

  display.setFont(NULL);
  display.drawBitmap(88, 32, bmp_tiny_drop, 8, 8, SSD1306_WHITE);
  display.setCursor(100, 32); display.print(humidity); display.print("%");
  display.setCursor(88, 45); display.print("~"); display.print((int)feelsLike);
  display.drawLine(0, 52, 128, 52, SSD1306_WHITE);
  display.setCursor(0, 55);
  String shortDesc = weatherDesc;
  if (shortDesc.length() > 15) shortDesc = shortDesc.substring(0, 13) + "..";
  display.print(shortDesc);
}

void drawForecastPage() {
  display.fillRect(0, 0, 128, 14, SSD1306_WHITE);
  display.setFont(NULL);
  display.setTextColor(SSD1306_BLACK);
  String title = "3-DAY FORECAST";
  int16_t x1, y1; uint16_t w, h;
  display.getTextBounds(title, 0, 0, &x1, &y1, &w, &h);
  display.setCursor((SCREEN_WIDTH - w) / 2, 4);
  display.print(title);
  display.setTextColor(SSD1306_WHITE);

  display.drawLine(42, 16, 42, 63, SSD1306_WHITE);
  display.drawLine(85, 16, 85, 63, SSD1306_WHITE);

  for (int i = 0; i < 3; i++) {
    int xStart = i * 43, centerX = xStart + 21;
    display.setFont(NULL);
    String d = fcast[i].dayName;
    if (d == "") d = "WAIT";
    display.setCursor(centerX - (d.length() * 3), 18);
    display.print(d);
    display.drawBitmap(centerX - 8, 26, getMiniIcon(fcast[i].iconType), 16, 16, SSD1306_WHITE);
    display.setFont(&FreeSansBold9pt7b);
    display.getTextBounds(String(fcast[i].temp).c_str(), 0, 0, &x1, &y1, &w, &h);
    display.setCursor(centerX - w/2 - 2, 58);
    display.print(fcast[i].temp);
    display.fillCircle(centerX + w/2 + 1, 50, 2, SSD1306_WHITE);
  }
}

// ==================================================
// POMODORO
// ==================================================
const char* pomoStateName() {
  switch (pomoState) {
    case POMO_FOCUS: return "FOCUS";
    case POMO_SHORT_BREAK: return "SHORT BREAK";
    case POMO_LONG_BREAK: return "LONG BREAK";
    case POMO_PAUSED: return "PAUSED";
    default: return "READY";
  }
}

unsigned long pomoDurationMs(int s) {
  if (s == POMO_FOCUS) return (unsigned long)pomoFocusMinutes * 60000UL;
  if (s == POMO_SHORT_BREAK) return (unsigned long)pomoShortMinutes * 60000UL;
  if (s == POMO_LONG_BREAK) return (unsigned long)pomoLongMinutes * 60000UL;
  return 0;
}

void savePomodoroSettings() {
  pomoPrefs.begin("pomo", false);
  pomoPrefs.putInt("focus", pomoFocusMinutes);
  pomoPrefs.putInt("short", pomoShortMinutes);
  pomoPrefs.putInt("long", pomoLongMinutes);
  pomoPrefs.putInt("target", pomoSessionsTarget);
  pomoPrefs.putBool("auto", pomoAutoStart);
  pomoPrefs.end();
}

void loadPomodoroSettings() {
  pomoPrefs.begin("pomo", true);
  pomoFocusMinutes = pomoPrefs.getInt("focus", 25);
  pomoShortMinutes = pomoPrefs.getInt("short", 5);
  pomoLongMinutes = pomoPrefs.getInt("long", 15);
  pomoSessionsTarget = pomoPrefs.getInt("target", 4);
  pomoAutoStart = pomoPrefs.getBool("auto", true);
  pomoPrefs.end();
  pomoFocusMinutes = constrain(pomoFocusMinutes, 1, 99);
  pomoShortMinutes = constrain(pomoShortMinutes, 1, 60);
  pomoLongMinutes = constrain(pomoLongMinutes, 1, 90);
  pomoSessionsTarget = constrain(pomoSessionsTarget, 1, 12);
}

void startPomodoroFocus() {
  pomoState = POMO_FOCUS;
  pomoEndMillis = millis() + pomoDurationMs(POMO_FOCUS);
  currentMood = MOOD_EXCITED;
}

void stopPomodoro() {
  pomoState = POMO_IDLE;
  pomoStateBeforePause = POMO_FOCUS;
  pomoPausedRemaining = 0;
  pomoEndMillis = 0;
  pomoCompletedSessions = 0;
  currentMood = weatherMood;
}

void togglePomodoro() {
  if (pomoState == POMO_IDLE) {
    pomoCompletedSessions = 0;
    startPomodoroFocus();
  } else if (pomoState == POMO_PAUSED) {
    // Resume the phase that was actually paused (focus or break).
    pomoState = pomoStateBeforePause;
    if (pomoPausedRemaining == 0) pomoPausedRemaining = pomoDurationMs(pomoState);
    pomoEndMillis = millis() + pomoPausedRemaining;
  } else {
    pomoStateBeforePause = pomoState;
    pomoPausedRemaining = (pomoEndMillis > millis()) ? pomoEndMillis - millis() : 0;
    pomoState = POMO_PAUSED;
  }
}

void skipPomodoroPhase() {
  // Skipping while ready has no active phase to skip.
  if (pomoState == POMO_IDLE) {
    Serial.println("POMODORO: nothing to skip; press once to start");
    return;
  }

  // If paused, use the saved phase to determine what is being skipped.
  PomodoroState phaseToSkip = (pomoState == POMO_PAUSED) ? pomoStateBeforePause : pomoState;
  pomoPausedRemaining = 0;

  if (phaseToSkip == POMO_FOCUS) {
    // Match the existing touch-skip behavior: advancing from focus counts
    // that focus session, then starts the appropriate break.
    pomoCompletedSessions++;
    pomoState = (pomoCompletedSessions >= pomoSessionsTarget) ? POMO_LONG_BREAK : POMO_SHORT_BREAK;
    pomoStateBeforePause = pomoState;
    pomoEndMillis = millis() + pomoDurationMs(pomoState);
  } else if (phaseToSkip == POMO_SHORT_BREAK || phaseToSkip == POMO_LONG_BREAK) {
    startPomodoroFocus();
  }
}

void updatePomodoro() {
  if (pomoState == POMO_IDLE || pomoState == POMO_PAUSED) return;
  if (millis() < pomoEndMillis) return;

  if (pomoState == POMO_FOCUS) {
    pomoCompletedSessions++;
    currentMood = MOOD_HAPPY;
    if (pomoCompletedSessions >= pomoSessionsTarget) {
      pomoState = POMO_LONG_BREAK;
      pomoEndMillis = millis() + pomoDurationMs(POMO_LONG_BREAK);
    } else {
      pomoState = POMO_SHORT_BREAK;
      pomoEndMillis = millis() + pomoDurationMs(POMO_SHORT_BREAK);
    }
  } else {
    if (pomoAutoStart) {
      startPomodoroFocus();
    } else {
      pomoState = POMO_IDLE;
      currentMood = weatherMood;
    }
  }
}

void saveTimerSettings() {
  timerPrefs.begin("timer", false);
  timerPrefs.putUInt("duration", (uint32_t)timerDurationMs);
  timerPrefs.putUChar("mode", (uint8_t)timerMode);
  timerPrefs.end();
}

void loadTimerSettings() {
  timerPrefs.begin("timer", true);
  timerDurationMs = timerPrefs.getUInt("duration", 300000UL);
  uint8_t mode = timerPrefs.getUChar("mode", 0);
  timerPrefs.end();
  timerMode = (mode == 1) ? TIMER_STOPWATCH : TIMER_COUNTDOWN;
  timerDurationMs = constrain(timerDurationMs, 60000UL, 99UL * 60UL * 1000UL);
}

unsigned long timerElapsed() {
  if (timerState == TIMER_RUNNING) return timerElapsedBeforePause + (millis() - timerStartedAt);
  return timerElapsedBeforePause;
}

void toggleTimer() {
  if (timerEditMode) { timerEditMode = false; saveTimerSettings(); return; }
  if (timerState == TIMER_RUNNING) {
    if (timerMode == TIMER_COUNTDOWN) timerElapsedBeforePause = (timerEndMs > millis()) ? timerDurationMs - (timerEndMs - millis()) : timerDurationMs;
    else timerElapsedBeforePause = timerElapsed();
    timerState = TIMER_PAUSED;
  } else {
    if (timerState == TIMER_DONE) { timerState = TIMER_IDLE; timerElapsedBeforePause = 0; }
    timerStartedAt = millis();
    if (timerMode == TIMER_COUNTDOWN) timerEndMs = millis() + (timerDurationMs > timerElapsedBeforePause ? timerDurationMs - timerElapsedBeforePause : 0);
    timerState = TIMER_RUNNING;
  }
}

void resetTimer() {
  timerState = TIMER_IDLE; timerEndMs = 0; timerElapsedBeforePause = 0; timerStartedAt = 0;
  timerEditMode = false;
}

void updateTimer() {
  if (timerState != TIMER_RUNNING) return;
  if (timerMode == TIMER_COUNTDOWN && (long)(millis() - timerEndMs) >= 0) {
    timerState = TIMER_DONE; timerElapsedBeforePause = timerDurationMs;
    timerEndMs = 0; triggerBuzzer();
    Serial.println("TIMER: countdown complete");
  }
}

void handleTimerButtonClick() {
  if (timerEditMode) {
    timerDurationMs += 60000UL;
    if (timerDurationMs > 99UL * 60UL * 1000UL) timerDurationMs = 60000UL;
    saveTimerSettings();
    return;
  }
  if (timerButtonSinglePending) {
    timerButtonSinglePending = false;
    resetTimer();
    Serial.println("TIMER: double click -> reset");
  } else {
    timerButtonSinglePending = true;
    timerButtonPendingAt = millis();
  }
}

void drawTimerPage() {
  display.setFont(NULL); display.setTextColor(SSD1306_WHITE);
  display.setCursor(42, 2); display.print("TIMER");
  display.setCursor(2, 13); display.print(timerMode == TIMER_COUNTDOWN ? "COUNTDOWN" : "STOPWATCH");
  unsigned long shown = 0;
  if (timerMode == TIMER_COUNTDOWN) {
    if (timerState == TIMER_RUNNING) shown = (timerEndMs > millis()) ? timerEndMs - millis() : 0;
    else if (timerState == TIMER_PAUSED) shown = timerDurationMs > timerElapsedBeforePause ? timerDurationMs - timerElapsedBeforePause : 0;
    else if (timerState == TIMER_DONE) shown = 0;
    else shown = timerDurationMs;
  } else shown = timerElapsed();
  unsigned long sec = shown / 1000UL;
  char buf[16]; snprintf(buf, sizeof(buf), "%02lu:%02lu", sec / 60UL, sec % 60UL);
  display.setFont(&FreeSansBold18pt7b); int16_t x1,y1; uint16_t w,h;
  display.getTextBounds(buf,0,0,&x1,&y1,&w,&h);
  display.setCursor((128-w)/2, 42); display.print(buf);
  display.setFont(NULL); display.setCursor(2, 51);
  if (timerEditMode) display.print("EDIT: click +1 min");
  else if (timerState == TIMER_RUNNING) display.print("RUNNING");
  else if (timerState == TIMER_PAUSED) display.print("PAUSED");
  else if (timerState == TIMER_DONE) display.print("DONE!");
  else display.print("READY");
  display.setCursor(2, 61); display.print("1x Start  2x Reset  3s Edit");
}

void drawPomodoroPage() {
  display.setFont(NULL);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(35, 2); display.print("POMODORO");

  unsigned long remain = 0;
  if (pomoState == POMO_PAUSED) remain = pomoPausedRemaining;
  else if (pomoState != POMO_IDLE && pomoEndMillis > millis()) remain = pomoEndMillis - millis();
  unsigned long totalSec = remain / 1000UL;
  int mm = totalSec / 60;
  int ss = totalSec % 60;

  char buf[12];
  sprintf(buf, "%02d:%02d", mm, ss);
  display.setFont(&FreeSansBold18pt7b);
  int16_t x1,y1; uint16_t w,h;
  display.getTextBounds(buf,0,0,&x1,&y1,&w,&h);
  display.setCursor((128-w)/2, 39); display.print(buf);

  display.setFont(NULL);
  display.setCursor(2, 50); display.print(pomoStateName());
  display.setCursor(2, 60); display.print("Sessions: "); display.print(pomoCompletedSessions); display.print("/"); display.print(pomoSessionsTarget);
  display.setCursor(94, 60); display.print("BTN");
}

void drawSystemPage() {
  display.setFont(NULL);
  display.setCursor(35, 2); display.print("SYSTEM");

  if (WiFi.status() != WL_CONNECTED) {
    // Do not display setup credentials until the AP actually exists.
    if (!setupPortalActive && (wifiConnectPending || wifiLostSince != 0)) {
      display.setCursor(0, 16); display.print(wifiConnectPending ? "WiFi: CONNECTING" : "WiFi: RECONNECT");
      display.setCursor(0, 29); display.print("Trying saved network");
      display.setCursor(0, 42); display.print("NIMO stays active");
      display.setCursor(0, 55); display.print("Check again shortly");
      return;
    }
    display.setCursor(0, 16); display.print("WiFi: OFFLINE");
    display.setCursor(0, 27); display.print("Join: "); display.print(SETUP_AP_NAME);
    display.setCursor(0, 38); display.print("Pass: "); display.print(SETUP_AP_PASSWORD);
    display.setCursor(0, 49); display.print("Open 192.168.4.1");
    display.setCursor(0, 60); display.print("Enter home WiFi");
    return;
  }

  display.setCursor(0, 16); display.print("WiFi: OK");
  display.setCursor(0, 27); display.print("IP: "); display.print(WiFi.localIP());
  display.setCursor(0, 38); display.print("RSSI: "); display.print(WiFi.RSSI()); display.print(" dBm");
  display.setCursor(0, 49); display.print("RAM: "); display.print(ESP.getFreeHeap());
  display.setCursor(0, 60); display.print("MPU: "); display.print(isCalibrated ? "OK" : "ERR");
}

void playBootAnimation() {
  display.setTextColor(SSD1306_WHITE);
  int cx = 64, cy = 32;
  for (int r = 0; r < 80; r += 4) {
    display.clearDisplay(); display.fillCircle(cx, cy, r, SSD1306_WHITE); display.display(); delay(8);
  }
  for (int r = 0; r < 80; r += 4) {
    display.clearDisplay();
    display.fillCircle(cx, cy, 80, SSD1306_WHITE);
    display.fillCircle(cx, cy, r, SSD1306_BLACK);
    display.display(); delay(8);
  }
  display.setFont(&FreeSansBold9pt7b);
  String bootText = "N I M O";
  int16_t x1, y1; uint16_t w, h;
  display.getTextBounds(bootText, 0, 0, &x1, &y1, &w, &h);
  display.clearDisplay();
  display.setCursor((SCREEN_WIDTH - w) / 2, 36);
  display.print(bootText);
  display.display();
  delay(2000);
}

// ==================================================
// WIFI / NTP TIME SYNC + WEB DASHBOARD
// ==================================================
String timezonePOSIX;

String buildPOSIXTimezone(int offsetMinutes) {
  // POSIX TZ signs are opposite to the usual UTC offset notation.
  // Example: UTC+06:00 becomes "UTC-6" in POSIX format.
  int total = abs(offsetMinutes);
  int h = total / 60;
  int m = total % 60;
  String sign = (offsetMinutes >= 0) ? "-" : "+";
  String tz = "UTC" + sign + String(h);
  if (m != 0) {
    tz += ":" + String(m);
  }
  return tz;
}

void syncTimeFromNTP() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("NTP: Wi-Fi not connected");
    return;
  }

  // Use the user's configured UTC offset directly. This avoids depending on
  // POSIX TZ sign handling for the displayed clock. The ESP32 keeps the NTP
  // clock as UTC and we apply TIMEZONE_OFFSET_MINUTES when displaying/using it.
  // Keep the ESP32 system clock as raw UTC. The display/alarm helper
  // applies TIMEZONE_OFFSET_MINUTES exactly once.
  configTime(0, 0, "pool.ntp.org", "time.nist.gov", "time.google.com");

  Serial.print("NTP: synchronizing; local UTC offset = ");
  Serial.println(TIMEZONE_OFFSET_MINUTES);

  unsigned long start = millis();
  time_t nowUtc = 0;
  while (millis() - start < 10000UL) {
    time(&nowUtc);
    if (nowUtc > 1700000000) break; // valid modern Unix time
    delay(200);
  }

  if (nowUtc > 1700000000) {
    struct tm localTm;
    if (getNimoLocalTime(&localTm)) {
      char buf[32];
      strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &localTm);
      Serial.print("NTP: synchronized local time = ");
      Serial.println(buf);
    }
    lastCheckedMinute = -1;
  } else {
    Serial.println("NTP: synchronization failed; keeping current/offline clock");
  }
}


void handleWiFiTimeSync() {
  if (wifiModeChangePending) applyNimoWiFiMode();

  bool connected = (WiFi.status() == WL_CONNECTED);

  // NAPT is what turns AP+STA into a real internet-sharing repeater.
  // The Arduino-ESP32 3.x WiFi AP API exposes this directly.
  if (nimoWiFiMode == NIMO_WIFI_REPEATER && connected && nimoAPStarted && !nimoNAPTEnabled) {
#if NIMO_HAS_NAPT_API
    nimoNAPTEnabled = WiFi.AP.enableNAPT(true);
    Serial.println(nimoNAPTEnabled ? "NIMO NAPT: ENABLED" : "NIMO NAPT: FAILED");
#else
    nimoRepeaterUnsupported = true;
    Serial.println("NIMO NAPT unavailable: use Arduino-ESP32 core 3.x for true repeater mode.");
#endif
  }
  if ((!connected || nimoWiFiMode != NIMO_WIFI_REPEATER) && nimoNAPTEnabled) {
#if NIMO_HAS_NAPT_API
    WiFi.AP.enableNAPT(false);
#endif
    nimoNAPTEnabled = false;
  }

  // Let the robot's normal UI start immediately while the saved network connects.
  if (wifiConnectPending) {
    if (connected) {
      wifiConnectPending = false;
      Serial.print("Wi-Fi connected. Device IP: ");
      Serial.println(WiFi.localIP());
    } else if (millis() - wifiConnectStartMs >= WIFI_CONNECT_TIMEOUT_MS) {
      wifiConnectPending = false;
      Serial.println("Wi-Fi connection timed out; enabling setup hotspot.");
      startSetupPortal();
      connected = false;
    }
  }

  // If Wi-Fi drops while running, allow a brief reconnect window before
  // opening the setup hotspot. The screen and animations keep running.
  if (connected) {
    wifiLostSince = 0;
    if (!lastWiFiConnected) {
      if (!setupPortalActive) startWiFiDashboard();
      if (locationConfigured) {
        syncTimeFromNTP();
        lastWeatherUpdate = 0;
        getWeatherAndForecast();
        lastWeatherUpdate = millis();
      }
    }
  } else {
    if (lastWiFiConnected && wifiLostSince == 0) {
      wifiLostSince = millis();
      WiFi.reconnect();
    }
    if (!setupPortalActive && !wifiConnectPending && wifiLostSince != 0 &&
        millis() - wifiLostSince >= WIFI_OFFLINE_GRACE_MS) {
      Serial.println("Wi-Fi remains offline; enabling setup hotspot.");
      startSetupPortal();
      wifiLostSince = 0;
    }
  }

  lastWiFiConnected = connected;
  if (connected || setupPortalActive || nimoWiFiMode == NIMO_WIFI_HOTSPOT || nimoWiFiMode == NIMO_WIFI_REPEATER) setupServer.handleClient();
}

// ==================================================
// SETUP
// ==================================================
void setup() {
  Serial.begin(115200);
  delay(500);

  Wire.begin(SDA_PIN, SCL_PIN);
  pinMode(TOUCH_PIN, INPUT_PULLUP);
  pinMode(ALARM_BTN_PIN, INPUT_PULLUP);
  // Initialize the button state from the real pin level so a button
  // held during boot cannot create a false edge.
  alarmBtnRawState = (digitalRead(ALARM_BTN_PIN) == LOW);
  lastAlarmBtnState = alarmBtnRawState;
  alarmBtnDebounceStart = millis();

  pinMode(BUZZER_PIN, OUTPUT);
  setBuzzerOutput(false);
  Serial.println("BUZZER: active-low, 3V3 -> +, GPIO25 -> -");

  // Restore the last alarm time and ON/OFF state from ESP32 NVS.
  loadAlarmSettings();
  loadPomodoroSettings();
  loadTimerSettings();
  loadAvatarSettings();
  loadNimoUiSettings();

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED: initialization FAILED (check wiring/address)");
  } else {
    Serial.println("OLED: initialized");
  }
  // Rotate the entire OLED output 180 degrees for upside-down mounting.
  display.setRotation(2);
  display.setTextColor(SSD1306_WHITE);
  display.clearDisplay();

  mpu6050.begin();
  calibrateMPU6050();

  leftEye.init(28, 18, 32, 32);
  rightEye.init(80, 18, 32, 32);

  playBootAnimation();

  
  // Always boot into NIMO's normal face/pages. Wi-Fi connects in the
  // background. If there are no saved credentials or Wi-Fi stays offline,
  // the setup hotspot is enabled and its details appear on the System page.

  loadLocationSettings();
  loadNimoWiFiSettings();
  bool hasSavedWiFi = loadWiFiCredentials();

  // Wi-Fi diagnostic handler: register BEFORE any WiFi.begin() call.
  WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
    if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
      Serial.printf(
        "[WIFI DIAG] Disconnect reason: %d\n",
        info.wifi_sta_disconnected.reason
      );
    }
  });

  if (nimoWiFiMode == NIMO_WIFI_HOTSPOT) {

    // A local hotspot does not require saved upstream router credentials.
    startNimoAccessPoint(false);
    startWiFiDashboard();

    Serial.println("Booting NIMO in local hotspot mode...");

  } else if (nimoWiFiMode == NIMO_WIFI_REPEATER) {

    if (hasSavedWiFi) {

      startNimoAccessPoint(true);
      WiFi.setAutoReconnect(true);

      WiFi.begin(
        savedWiFiSSID.c_str(),
        savedWiFiPassword.c_str()
      );

      wifiConnectPending = true;
      wifiConnectStartMs = millis();

      Serial.println("Booting NIMO in Wi-Fi repeater mode...");

    } else {

      Serial.println(
        "Repeater mode needs upstream credentials; opening setup portal."
      );

      startSetupPortal();
    }

  } else if (hasSavedWiFi) {

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);

    WiFi.begin(
      savedWiFiSSID.c_str(),
      savedWiFiPassword.c_str()
    );

    wifiConnectPending = true;
    wifiConnectStartMs = millis();

    Serial.print("Connecting to saved Wi-Fi in background: ");
    Serial.println(savedWiFiSSID);

  } else {

    startSetupPortal();
  }

  nimoOtaConfirmBoot();


// ==================================================
// LOOP
// ==================================================
void loop() {
  if (nimoOtaRestartPending && (int32_t)(millis() - nimoOtaRestartAtMs) >= 0) {
    nimoOtaRestartPending = false;
    ESP.restart();
  }

  handleWiFiTimeSync();

  // Periodic check only: finding an update never installs it automatically.
  if (WiFi.status() == WL_CONNECTED) {
    uint32_t nowMs = millis();
    if (nimoOtaNextCheckMs == 0) {
      nimoOtaNextCheckMs = nowMs + NIMO_OTA_FIRST_CHECK_DELAY_MS;
    } else if ((int32_t)(nowMs - nimoOtaNextCheckMs) >= 0) {
      nimoOtaNextCheckMs = nowMs + NIMO_OTA_CHECK_INTERVAL_MS;
      nimoOtaStartWorker(NIMO_OTA_CHECK);
    }
  } else {
    nimoOtaNextCheckMs = 0;
  }
  handleAlarmButton();
  handleTouch();
  updateMotion();
  updateIdlePersonality();
  updatePomodoro();
  updateTimer();
  checkAlarm();
  updateBuzzer();

  if (buzzerActive) {
    display.clearDisplay();
    drawAlarmRinging();
    display.display();
    delay(20);
    return;
  }

  // Setting pages must render after input handling so TTP223 can save.
  if (alarmSetMode) {
    display.clearDisplay();
    drawAlarmSetPage();
    display.display();
    delay(20);
    return;
  }
  if (clockSetMode) {
    display.clearDisplay();
    drawClockSetPage();
    display.display();
    delay(20);
    return;
  }

  if (millis() - lastWeatherUpdate > 600000UL && WiFi.status() == WL_CONNECTED) {
    getWeatherAndForecast();
    lastWeatherUpdate = millis();
  }

  display.clearDisplay();
  if (!nimoSetupComplete) {
    drawNimoSetupPrompt();
  } else if (nimoUiMode == NIMO_UI_MAIN_MENU) {
    const char* visibleLabels[4]; uint8_t visibleCount = 0;
    for (uint8_t i = 0; i < 4; ++i) if (nimoAppEnabled[i]) visibleLabels[visibleCount++] = NIMO_MAIN_MENU_LABELS[i];
    if (visibleCount == 0) { display.setCursor(8, 26); display.print("No apps enabled"); }
    else {
      if (nimoMainMenuIndex >= visibleCount) nimoMainMenuIndex = 0;
      drawNimoMenu("NIMO MENU", visibleLabels, visibleCount, nimoMainMenuIndex);
    }
  } else if (nimoUiMode == NIMO_UI_CLOCK_MENU) {
    const char* visibleClockLabels[5]; uint8_t visibleClockCount = 0;
    for (uint8_t i = 0; i < 5; ++i) if (nimoClockAppEnabled[i]) visibleClockLabels[visibleClockCount++] = NIMO_CLOCK_MENU_LABELS[i];
    if (visibleClockCount == 0) { display.setCursor(8, 26); display.print("No clock apps enabled"); }
    else {
      if (nimoClockMenuIndex >= visibleClockCount) nimoClockMenuIndex = 0;
      drawNimoMenu("CLOCK", visibleClockLabels, visibleClockCount, nimoClockMenuIndex);
    }
  } else {
    if (currentPage == 0) { if (avatarEnabled) drawAvatarPage(); else drawEmoPage(); }
    else if (currentPage == 1) { if (subPage == 1) drawWorldClockPage(); else drawClockPage(); }
    else if (currentPage == 2) { if (subPage == 2) drawForecastPage(); else drawWeatherPage(); }
    else if (currentPage == 3) drawAlarmPage();
    else if (currentPage == 4) drawPomodoroPage();
    else if (currentPage == 5) drawTimerPage();
    else if (currentPage == 6) drawSystemPage();
    if (currentPage != 3) drawAlarmBanner();
  }
  display.display();
  delay(20);
}
