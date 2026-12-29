// XTEINK-Tag — turn a Xteink X3 e-reader into an open-source photo tag with
// offline-finding broadcasts (OpenHaystack + experimental Google FMDN).
//
// Design: bursty wake cycles. The e-ink panel holds its image with zero
// power, so the ESP32-C3 deep-sleeps between BLE advertising bursts and
// only refreshes the panel when the photo/card actually changes.
// State that must survive deep sleep lives in RTC memory.
//
// SD card layout (produced by the web configurator in docs/):
//   /xteink-tag/config.json
//   /xteink-tag/albums/<album>/*.bin     528x792 1-bit frames (52272 bytes)
//   /xteink-tag/schedule/MM-DD.bin       date-specific photo
//   /xteink-tag/lost.bin                 lost-contact card frame
//   /xteink-tag/cards/*.bin              info cards (clock/countdown/todo)
#include <Arduino.h>
#include <ArduinoJson.h>
#include <NimBLEDevice.h>
#include <SD.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <esp_sleep.h>
#include <vector>
#include "board.h"
#ifdef XTEINK_TAG_X4
#include "display_ssd1677.h"
using DisplayDriver = DisplaySSD1677;
#else
#include "display_uc.h"
using DisplayDriver = DisplayUC;
#endif

using board::Button;

// ---------------- config ----------------
struct Config {
  String deviceName = "XTEINK-Tag";
  String ownerName, ownerPhone, ownerEmail, ownerMessage, ownerUrl;
  String album = "default";
  bool shuffle = false;
  int autoRotateMinutes = 0;
  struct Sched { String date; String file; String label; };
  std::vector<Sched> schedule;
  bool trackingEnabled = true;
  std::vector<std::array<uint8_t, 28>> publicKeys;  // P-224, OpenHaystack
  int rotateMinutes = 15;
  int advertiseSeconds = 10;
  int sleepSeconds = 50;
  String fmdnEidHex;  // 20-byte EID hex from GoogleFindMyTools (experimental)
  bool doubleClickNext = true, longPressLostCard = true, shakeNext = true;
  bool fivePressToggleTracking = true;
  bool showBattery = true, showClock = false, invert = false, startWithLostCard = false;
  String countdownStartDate; int countdownDays = 0;
  String nearFindName = "XTEINK-Tag";
  String powerMode = "deep";  // "deep" | "responsive"
};
static Config cfg;

// ---------------- persistent (RTC) state ----------------
RTC_DATA_ATTR static int rtcPhotoIndex = 0;
RTC_DATA_ATTR static int rtcKeyIndex = 0;
RTC_DATA_ATTR static bool rtcTrackingPaused = false;
RTC_DATA_ATTR static bool rtcShowingLost = false;
RTC_DATA_ATTR static int rtcLastDayKey = -1;      // YYYYMMDD of last schedule check
RTC_DATA_ATTR static uint32_t rtcSleepCycles = 0;
RTC_DATA_ATTR static uint32_t rtcSecondsSinceRotate = 0;
RTC_DATA_ATTR static uint32_t rtcBootCount = 0;
RTC_DATA_ATTR static int rtcCountdownIndex = -1;
RTC_DATA_ATTR static uint32_t rtcSecondsSinceDayTick = 0;

static DisplayDriver display;
static GFXcanvas1 canvas(board::PANEL_W, board::PANEL_H);
static bool sdOk = false;
static std::vector<String> photoFiles;
static volatile bool blinkRequested = false;

// Near-find GATT service: write 0x01 to the characteristic to flash the
// screen black/white (our substitute for a buzzer — the X3 has no speaker).
static const char* kBlinkServiceUuid = "9e5f0001-1c2a-4b3d-8e4f-000000000001";
static const char* kBlinkCharUuid    = "9e5f0002-1c2a-4b3d-8e4f-000000000001";

static bool hexToBytes(const String& hex, uint8_t* out, size_t n) {
  if (hex.length() != n * 2) return false;
  for (size_t i = 0; i < n; i++) {
    char buf[3] = {hex[2 * i], hex[2 * i + 1], 0};
    char* end = nullptr;
    long v = strtol(buf, &end, 16);
    if (end != buf + 2) return false;
    out[i] = (uint8_t)v;
  }
  return true;
}

// ---------------- I2C peripherals ----------------
static bool i2cRead(uint8_t addr, uint8_t reg, uint8_t* buf, size_t n) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)addr, (int)n) != (int)n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}
static bool i2cWrite(uint8_t addr, uint8_t reg, uint8_t val) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}
static int bcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }

struct DateTime { int year, month, day, hour, minute, second; bool valid; };
static DateTime readRtc() {
  uint8_t r[7];
  if (!board::HAS_RTC) return DateTime{2026, 1, 1, 0, 0, 0, false};
  DateTime dt{2026, 1, 1, 0, 0, 0, false};
  if (!i2cRead(board::ADDR_DS3231, 0x00, r, 7)) return dt;
  dt.second = bcd(r[0] & 0x7F);
  dt.minute = bcd(r[1] & 0x7F);
  dt.hour = bcd(r[2] & 0x3F);
  dt.day = bcd(r[4] & 0x3F);
  dt.month = bcd(r[5] & 0x1F);
  dt.year = 2000 + bcd(r[6]);
  dt.valid = dt.month >= 1 && dt.month <= 12 && dt.day >= 1 && dt.day <= 31;
  return dt;
}

static int readBatteryPercent() {
  if (!board::HAS_GAUGE) {
    // X4: battery voltage via divider on GPIO0. Divider ratio is not publicly
    // documented; assume 2:1 and map 3.3V..4.2V to 0..100% (approximate,
    // calibrate on real hardware — see docs/HARDWARE.md).
    int mv = analogReadMilliVolts(board::X4_BATTERY_ADC) * 2;
    int pct = (mv - 3300) * 100 / (4200 - 3300);
    return max(0, min(100, pct));
  }
  uint8_t r[2];
  if (!i2cRead(board::ADDR_BQ27220, 0x2C, r, 2)) return -1;  // StateOfCharge %
  int soc = r[0] | (r[1] << 8);
  return (soc >= 0 && soc <= 100) ? soc : -1;
}
static int readBatteryCurrentMa() {
  if (!board::HAS_GAUGE) return 0;
  uint8_t r[2];
  if (!i2cRead(board::ADDR_BQ27220, 0x0C, r, 2)) return 0;
  return (int16_t)(r[0] | (r[1] << 8));
}

static uint8_t imuAddr = 0;
static bool imuInit() {
  if (!board::HAS_IMU) return false;
  for (uint8_t addr : {board::ADDR_QMI8658, board::ADDR_QMI8658_ALT}) {
    uint8_t who = 0;
    if (i2cRead(addr, 0x00, &who, 1) && who == 0x05) {  // WHO_AM_I
      imuAddr = addr;
      i2cWrite(addr, 0x02, 0x40);  // CTRL1: address auto-increment
      i2cWrite(addr, 0x03, 0x23);  // CTRL2: accel ±4g, 125 Hz ODR class
      i2cWrite(addr, 0x08, 0x03);  // CTRL7: accel + gyro enable
      return true;
    }
  }
  return false;
}
// Returns acceleration magnitude in g, or -1 if unavailable.
static float imuAccelMagnitude() {
  if (!imuAddr) return -1;
  uint8_t r[6];
  if (!i2cRead(imuAddr, 0x35, r, 6)) return -1;  // AX_L..AZ_H
  float ax = (int16_t)(r[0] | r[1] << 8) / 8192.0f;  // ±4g => 8192 LSB/g
  float ay = (int16_t)(r[2] | r[3] << 8) / 8192.0f;
  float az = (int16_t)(r[4] | r[5] << 8) / 8192.0f;
  return sqrtf(ax * ax + ay * ay + az * az);
}

// ---------------- SD / config ----------------
static bool loadConfig() {
  File f = SD.open("/xteink-tag/config.json");
  if (!f) { Serial.println("[cfg] no /xteink-tag/config.json, using defaults"); return false; }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) { Serial.printf("[cfg] parse error: %s\n", err.c_str()); return false; }
  cfg.deviceName = doc["deviceName"] | cfg.deviceName;
  {
    String cfgDevice = doc["device"] | "";
    String fwDevice = board::DEVICE_NAME; fwDevice.toLowerCase();
    if (cfgDevice.length() && cfgDevice != fwDevice) {
      Serial.printf("[cfg] WARNING: config device=%s but firmware is %s; photo size may mismatch. Regenerate SD pack for this device.\n",
                    cfgDevice.c_str(), board::DEVICE_NAME);
    }
  }
  JsonObject owner = doc["owner"];
  cfg.ownerName = owner["name"] | "";
  cfg.ownerPhone = owner["phone"] | "";
  cfg.ownerEmail = owner["email"] | "";
  cfg.ownerMessage = owner["message"] | "";
  cfg.ownerUrl = owner["url"] | "";
  cfg.album = doc["photos"]["album"] | cfg.album;
  cfg.shuffle = doc["photos"]["shuffle"] | false;
  cfg.autoRotateMinutes = doc["photos"]["autoRotateMinutes"] | 0;
  for (JsonObject s : doc["schedule"].as<JsonArray>()) {
    cfg.schedule.push_back({s["date"] | "", s["file"] | "", s["label"] | ""});
  }
  JsonObject tr = doc["tracking"];
  cfg.trackingEnabled = tr["enabled"] | true;
  for (JsonVariant k : tr["publicKeysHex"].as<JsonArray>()) {
    std::array<uint8_t, 28> key;
    if (hexToBytes(k.as<String>(), key.data(), 28)) cfg.publicKeys.push_back(key);
    else Serial.println("[cfg] skipping invalid public key (need 56 hex chars)");
  }
  cfg.rotateMinutes = tr["rotateMinutes"] | 15;
  cfg.advertiseSeconds = tr["advertiseSeconds"] | 10;
  cfg.sleepSeconds = tr["sleepSeconds"] | 50;
  cfg.fmdnEidHex = tr["fmdnEidHex"] | "";
  JsonObject g = doc["gestures"];
  cfg.doubleClickNext = g["doubleClickNext"] | true;
  cfg.longPressLostCard = g["longPressLostCard"] | true;
  cfg.shakeNext = g["shakeNext"] | true;
  cfg.fivePressToggleTracking = g["fivePressToggleTracking"] | true;
  JsonObject d = doc["display"];
  cfg.showBattery = d["showBattery"] | true;
  cfg.showClock = d["showClock"] | false;
  cfg.invert = d["invert"] | false;
  cfg.startWithLostCard = d["startWithLostCard"] | false;
  cfg.countdownStartDate = doc["countdown"]["startDate"] | "";
  cfg.countdownDays = doc["countdown"]["days"] | 0;
  cfg.nearFindName = doc["ble"]["nearFindName"] | cfg.nearFindName;
  cfg.powerMode = doc["powerMode"] | cfg.powerMode;
  Serial.printf("[cfg] loaded: %u haystack keys, fmdn=%s, album=%s\n",
                (unsigned)cfg.publicKeys.size(),
                cfg.fmdnEidHex.length() == 40 ? "on" : "off", cfg.album.c_str());
  return true;
}

static void scanPhotos() {
  photoFiles.clear();
  String dirPath = "/xteink-tag/albums/" + cfg.album;
  File dir = SD.open(dirPath);
  if (!dir || !dir.isDirectory()) {
    Serial.printf("[sd] album dir missing: %s\n", dirPath.c_str());
    return;
  }
  for (File e = dir.openNextFile(); e; e = dir.openNextFile()) {
    String name = e.name();
    if (!e.isDirectory() && name.endsWith(".bin") && e.size() == board::FRAME_BYTES) {
      photoFiles.push_back(dirPath + "/" + name);
    }
    e.close();
  }
  dir.close();
  std::sort(photoFiles.begin(), photoFiles.end());
  Serial.printf("[sd] %u photos in %s\n", (unsigned)photoFiles.size(), dirPath.c_str());
}

// ---------------- rendering ----------------
static void drawStatusBar() {
  if (!cfg.showBattery && !cfg.showClock) return;
  const int barH = 44;
  canvas.fillRect(0, board::PANEL_H - barH, board::PANEL_W, barH, 1);
  canvas.drawFastHLine(0, board::PANEL_H - barH, board::PANEL_W, 0);
  canvas.setTextColor(0);
  canvas.setTextSize(3);
  int x = 14;
  int pct = readBatteryPercent();
  if (cfg.showBattery && pct >= 0) {
    canvas.setCursor(x, board::PANEL_H - barH + 12);
    canvas.printf("%d%%", pct);
    x += 110;
    if (readBatteryCurrentMa() > 20) { canvas.setCursor(x, board::PANEL_H - barH + 12); canvas.print("+"); x += 30; }
  }
  if (rtcTrackingPaused || !cfg.trackingEnabled) {
    canvas.setCursor(x, board::PANEL_H - barH + 12);
    canvas.print("LOC OFF");
    x += 150;
  }
  if (cfg.showClock) {
    DateTime dt = readRtc();
    if (dt.valid) {
      canvas.setCursor(board::PANEL_W - 150, board::PANEL_H - barH + 12);
      canvas.printf("%02d:%02d", dt.hour, dt.minute);
    }
  }
}

static bool loadFrameFile(const String& path) {
  File f = SD.open(path);
  if (!f) { Serial.printf("[sd] cannot open %s\n", path.c_str()); return false; }
  size_t n = f.read(canvas.getBuffer(), board::FRAME_BYTES);
  f.close();
  if (n != board::FRAME_BYTES) { Serial.printf("[sd] short frame %s (%u)\n", path.c_str(), (unsigned)n); return false; }
  return true;
}

static void showCanvas() {
  drawStatusBar();
  display.showFrame(canvas.getBuffer(), cfg.invert);
}

static void drawFallbackCard(const char* title) {
  // ASCII-only fallback when no pre-rendered frame exists on SD.
  // (Chinese text is rendered by the web configurator into .bin frames.)
  canvas.fillScreen(1);
  canvas.drawRect(10, 10, board::PANEL_W - 20, board::PANEL_H - 20, 0);
  canvas.setTextColor(0);
  canvas.setTextSize(4);
  canvas.setCursor(40, 60);
  canvas.print(title);
  canvas.setTextSize(3);
  int y = 160;
  auto line = [&](const String& s) {
    if (s.length()) { canvas.setCursor(40, y); canvas.print(s); y += 56; }
  };
  line(cfg.ownerName);
  line(cfg.ownerPhone);
  line(cfg.ownerEmail);
  line(cfg.ownerUrl);
  canvas.setTextSize(2);
  canvas.setCursor(40, board::PANEL_H - 120);
  canvas.print("XTEINK-Tag - open source photo tag");
  showCanvas();
}

static void showPhoto(int index) {
  if (photoFiles.empty()) { drawFallbackCard("NO PHOTOS"); return; }
  index = ((index % (int)photoFiles.size()) + photoFiles.size()) % photoFiles.size();
  rtcPhotoIndex = index;
  rtcShowingLost = false;
  if (loadFrameFile(photoFiles[index])) showCanvas();
  else drawFallbackCard("PHOTO ERROR");
}

static void showLostCard() {
  rtcShowingLost = true;
  if (loadFrameFile("/xteink-tag/lost.bin")) showCanvas();
  else drawFallbackCard("LOST? CALL ME");
}

// Date-scheduled photo wins over the album for that day (birthday etc.).
static bool maybeShowScheduled(const DateTime& dt) {
  if (!dt.valid) return false;
  char today[6];
  snprintf(today, sizeof(today), "%02d-%02d", dt.month, dt.day);
  for (auto& s : cfg.schedule) {
    if (s.date == today && loadFrameFile("/xteink-tag/" + s.file)) {
      rtcShowingLost = false;
      showCanvas();
      Serial.printf("[sched] showing %s (%s)\n", s.file.c_str(), s.label.c_str());
      return true;
    }
  }
  return false;
}

// Countdown: web pre-renders 90 daily frames. X3 picks by RTC date;
// X4 (no RTC) advances one frame per ~24h of sleep cycles (approximate).
static bool maybeShowCountdown(const DateTime& dt) {
  if (cfg.countdownDays <= 0 || cfg.countdownStartDate.length() != 10) return false;
  int idx = rtcCountdownIndex;
  if (dt.valid) {
    int sy = cfg.countdownStartDate.substring(0, 4).toInt();
    int sm = cfg.countdownStartDate.substring(5, 7).toInt();
    int sd = cfg.countdownStartDate.substring(8, 10).toInt();
    // days-from-civil (Howard Hinnant algorithm)
    auto days = [](int y, int mo, int d) {
      y -= mo <= 2;
      int era = (y >= 0 ? y : y - 399) / 400;
      unsigned yoe = (unsigned)(y - era * 400);
      unsigned doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
      unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
      return era * 146097 + (int)doe;
    };
    idx = days(dt.year, dt.month, dt.day) - days(sy, sm, sd);
  } else if (idx < 0) {
    idx = 0;
  }
  idx = max(0, min(idx, cfg.countdownDays - 1));
  char path[48];
  snprintf(path, sizeof(path), "/xteink-tag/countdown/%03d.bin", idx);
  if (!loadFrameFile(path)) return false;
  rtcCountdownIndex = idx;
  rtcShowingLost = false;
  showCanvas();
  Serial.printf("[countdown] frame %d/%d\n", idx, cfg.countdownDays);
  return true;
}

static void flashScreen() {
  // Buzzer substitute: invert the whole panel twice. E-ink full refresh is
  // slow (seconds), so this is a "look at me" blink, not a strobe.
  for (int i = 0; i < 2; i++) {
    display.showFrame(canvas.getBuffer(), !cfg.invert);
    display.showFrame(canvas.getBuffer(), cfg.invert);
  }
}

// ---------------- BLE tracking ----------------
// OpenHaystack advertisement (Apple offline finding), byte layout verified
// against seemoo-lab/openhaystack + timbeh/esp32c3-openhaystack:
//   address = key[0..5] with key[0] |= 0xC0 (static random)
//   manufacturer data = 4C 00 12 19 <status> key[6..27] <key[0]>>6> 00
static void advertiseHaystack(const std::array<uint8_t, 28>& key, uint32_t seconds) {
  uint8_t addr[6];
  memcpy(addr, key.data(), 6);
  addr[0] |= 0xC0;
  NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM);
  // NimBLE expects the address in little-endian display order internally via
  // ble_hs_id_set_rnd; setOwnAddress takes the human-order bytes.
  NimBLEDevice::setOwnAddr(addr);

  uint8_t md[29];
  md[0] = 0x4C; md[1] = 0x00; md[2] = 0x12; md[3] = 0x19; md[4] = 0x00;
  memcpy(md + 5, key.data() + 6, 22);
  md[27] = key[0] >> 6;
  md[28] = 0x00;

  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData data;
  data.setManufacturerData(std::string((const char*)md, sizeof(md)));
  adv->setAdvertisementData(data);
  adv->setConnectableMode(BLE_GAP_CONN_MODE_NON);
  adv->setMinInterval(0x20);  // 20 ms units of 0.625ms -> 32 = 20ms... (0x20*0.625=20ms)
  adv->setMaxInterval(0x40);
  adv->start();
  delay(seconds * 1000);
  adv->stop();
}

// Google Find My Device network (FMDN) advertisement, experimental:
//   02 01 06 | 19 16 AA FE 41 <20-byte EID> 00
// Frame format per Google FMDN spec + leonboe1/GoogleFindMyTools ESP32
// firmware. The EID must be registered to the user's Google account with
// that external tool; locations are NOT visible in the Google Find app.
// No EID rotation / MAC rotation (same limitation as the reference impl).
static bool advertiseFmdn(uint32_t seconds) {
  uint8_t eid[20];
  if (!hexToBytes(cfg.fmdnEidHex, eid, 20)) return false;
  uint8_t frame[31] = {0x02, 0x01, 0x06, 0x19, 0x16, 0xAA, 0xFE, 0x41};
  memcpy(frame + 8, eid, 20);
  frame[28] = 0x00;  // hashed flags
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData data;
  data.addData(frame, 29);
  adv->setAdvertisementData(data);
  adv->setConnectableMode(BLE_GAP_CONN_MODE_NON);
  adv->start();
  delay(seconds * 1000);
  adv->stop();
  return true;
}

class BlinkCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& info) override {
    std::string v = c->getValue();
    if (!v.empty() && v[0] == 0x01) blinkRequested = true;
  }
};

// Connectable near-find advertisement: the web page scans for this name,
// shows an RSSI bar (closer = stronger), and can trigger the screen flash.
static void advertiseNearFind(uint32_t seconds) {
  NimBLEServer* server = NimBLEDevice::getServer();
  if (!server) server = NimBLEDevice::createServer();
  NimBLEService* svc = server->getServiceByUUID(kBlinkServiceUuid);
  if (!svc) {
    svc = server->createService(kBlinkServiceUuid);
    NimBLECharacteristic* ch = svc->createCharacteristic(
        kBlinkCharUuid, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::READ);
    ch->setCallbacks(new BlinkCallbacks());
    svc->start();
  }
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData data;
  data.setName(cfg.nearFindName.c_str());
  data.setCompleteServices(NimBLEUUID(kBlinkServiceUuid));
  adv->setAdvertisementData(data);
  adv->setConnectableMode(BLE_GAP_CONN_MODE_UND);
  adv->start();
  uint32_t end = millis() + seconds * 1000;
  while (millis() < end) {
    if (blinkRequested) {
      blinkRequested = false;
      adv->stop();
      flashScreen();
      adv->start();
    }
    delay(50);
  }
  adv->stop();
}

static void trackingBurst() {
  if (!cfg.trackingEnabled || rtcTrackingPaused) {
    Serial.println("[ble] tracking paused/off; near-find only");
    advertiseNearFind(3);
    return;
  }
  int total = max(3, cfg.advertiseSeconds);
  if (!cfg.publicKeys.empty()) {
    int idx = ((rtcKeyIndex % (int)cfg.publicKeys.size()) + cfg.publicKeys.size()) % cfg.publicKeys.size();
    Serial.printf("[ble] haystack key %d/%u\n", idx + 1, (unsigned)cfg.publicKeys.size());
    advertiseHaystack(cfg.publicKeys[idx], max(2, total * 2 / 3));
  }
  if (cfg.fmdnEidHex.length() == 40) {
    Serial.println("[ble] fmdn eid broadcast");
    advertiseFmdn(max(2, total / 3));
  }
  advertiseNearFind(2);
}

// ---------------- buttons / gestures ----------------
static Button readButton() {
  if (digitalRead(board::BTN_POWER) == LOW) return Button::Power;
  Button a = board::decodeAdc1(analogRead(board::BTN_ADC1));
  if (a != Button::None) return a;
  return board::decodeAdc2(analogRead(board::BTN_ADC2));
}

// Poll gestures for `windowMs`. Returns true if the user interacted
// (caller extends the awake window).
static bool pollGestures(uint32_t windowMs) {
  uint32_t end = millis() + windowMs;
  int pressCount = 0;
  uint32_t firstPressAt = 0, lastReleaseAt = 0;
  bool wasDown = false;
  uint32_t downAt = 0;
  bool longHandled = false;
  float shakeBaseline = imuAccelMagnitude();
  uint32_t lastShakeAt = 0;
  bool interacted = false;

  while (millis() < end) {
    Button b = readButton();
    bool down = (b != Button::None);
    uint32_t now = millis();
    if (down && !wasDown) {
      downAt = now;
      longHandled = false;
      if (pressCount == 0) firstPressAt = now;
      interacted = true;
    }
    if (down && !longHandled && now - downAt > 1200) {
      longHandled = true;
      pressCount = 0;
      if (cfg.longPressLostCard) {
        Serial.println("[gesture] long press -> lost card");
        if (rtcShowingLost) showPhoto(rtcPhotoIndex);
        else showLostCard();
      }
      end = now + 15000;
    }
    if (!down && wasDown && !longHandled) {
      pressCount++;
      lastReleaseAt = now;
      if (cfg.fivePressToggleTracking && pressCount >= 5) {
        rtcTrackingPaused = !rtcTrackingPaused;
        Serial.printf("[gesture] five presses -> tracking %s\n", rtcTrackingPaused ? "PAUSED" : "RESUMED");
        pressCount = 0;
        showPhoto(rtcPhotoIndex);  // redraw status bar (LOC OFF indicator)
        end = now + 15000;
      }
    }
    // Double-click resolved after a short gap with exactly 2 presses,
    // single click = next photo too (forgiving), triple+ waits for five.
    if (!down && pressCount > 0 && pressCount < 5 && now - lastReleaseAt > 450) {
      if (cfg.doubleClickNext) {
        Serial.printf("[gesture] %d press(es) -> next photo\n", pressCount);
        int next = cfg.shuffle && photoFiles.size() > 1
                       ? (int)random(photoFiles.size())
                       : rtcPhotoIndex + 1;
        showPhoto(next);
        end = now + 15000;
      }
      pressCount = 0;
    }
    if (pressCount > 0 && now - firstPressAt > 4000) pressCount = 0;  // stale sequence
    wasDown = down;

    if (cfg.shakeNext && imuAddr && now - lastShakeAt > 1500) {
      float mag = imuAccelMagnitude();
      if (mag > 0 && shakeBaseline > 0 && fabsf(mag - shakeBaseline) > 1.6f) {
        Serial.println("[gesture] shake -> next photo");
        lastShakeAt = now;
        interacted = true;
        showPhoto(rtcPhotoIndex + 1);
        end = now + 15000;
      }
      if (mag > 0) shakeBaseline = shakeBaseline * 0.9f + mag * 0.1f;
    }
    delay(20);
  }
  return interacted;
}

// ---------------- sleep ----------------
static void enterDeepSleep(int seconds) {
  display.sleep();
  NimBLEDevice::deinit(true);
  // Wake on timer, or on power key (GPIO3, active low). ADC ladder pins
  // 1/2 are also armed low: Right/Down pull them near 0V and can wake;
  // other ladder buttons may not reach the digital threshold (documented).
  esp_deep_sleep_enable_gpio_wakeup((1ULL << board::BTN_POWER) | (1ULL << board::BTN_ADC1) |
                                        (1ULL << board::BTN_ADC2),
                                    ESP_GPIO_WAKEUP_GPIO_LOW);
  esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
  Serial.printf("[sleep] deep sleep %ds\n", seconds);
  Serial.flush();
  esp_deep_sleep_start();
}

// ---------------- main ----------------
void setup() {
  Serial.begin(115200);
  delay(300);
  rtcBootCount++;
  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  Serial.printf("\nXTEINK-Tag %s (%s) boot #%u wake=%d\n", XTEINK_TAG_VERSION, board::DEVICE_NAME,
                (unsigned)rtcBootCount, (int)cause);

  pinMode(board::BTN_POWER, INPUT_PULLUP);
  analogReadResolution(12);
  analogSetPinAttenuation(board::BTN_ADC1, ADC_11db);
  analogSetPinAttenuation(board::BTN_ADC2, ADC_11db);
  Serial.printf("[btn] adc1=%d adc2=%d power=%d (calibration readout)\n",
                analogRead(board::BTN_ADC1), analogRead(board::BTN_ADC2),
                digitalRead(board::BTN_POWER));

  Wire.begin(board::I2C_SDA, board::I2C_SCL, 400000);
  {
    // I2C fingerprint: X3-only peripherals distinguish X3 from X4.
    uint8_t probe = 0;
    bool x3Peripherals = i2cRead(board::ADDR_BQ27220, 0x00, &probe, 1) ||
                         i2cRead(board::ADDR_DS3231, 0x00, &probe, 1);
    Serial.printf("[hw] built for %s, X3 peripherals %s\n", board::DEVICE_NAME,
                  x3Peripherals ? "found" : "not found");
    if (x3Peripherals != board::HAS_GAUGE) {
      Serial.println("[hw] WARNING: firmware/device mismatch? Check you flashed the right .bin (x3 vs x4).");
    }
  }
  SPI.begin(board::EPD_SCLK, board::SPI_MISO, board::EPD_MOSI, board::EPD_CS);
  display.begin(SPI);
  sdOk = SD.begin(board::SD_CS, SPI, 10000000);
  Serial.printf("[sd] %s\n", sdOk ? "mounted" : "FAILED (check card / FAT32)");
  if (sdOk) {
    loadConfig();
    scanPhotos();
  }
  bool imu = imuInit();
  DateTime dt = readRtc();
  int pct = readBatteryPercent();
  Serial.printf("[hw] imu=%s rtc=%s %04d-%02d-%02d %02d:%02d battery=%d%%\n",
                imu ? "ok" : "absent", dt.valid ? "ok" : "invalid",
                dt.year, dt.month, dt.day, dt.hour, dt.minute, pct);

  // First boot / power-on: show something immediately.
  bool coldBoot = (cause == ESP_SLEEP_WAKEUP_UNDEFINED);
  bool userWake = (cause == ESP_SLEEP_WAKEUP_GPIO);
  int dayKey = dt.valid ? dt.year * 10000 + dt.month * 100 + dt.day : -1;
  bool newDay = dayKey != -1 && dayKey != rtcLastDayKey;
  if (newDay) rtcLastDayKey = dayKey;

  if (coldBoot) {
    if (cfg.startWithLostCard) showLostCard();
    else if (!maybeShowScheduled(dt) && !maybeShowCountdown(dt)) showPhoto(rtcPhotoIndex);
  } else if (newDay) {
    if (!maybeShowScheduled(dt) && !maybeShowCountdown(dt) && cfg.autoRotateMinutes > 0) showPhoto(rtcPhotoIndex + 1);
  } else if (cfg.autoRotateMinutes > 0) {
    rtcSecondsSinceRotate += cfg.sleepSeconds + cfg.advertiseSeconds;
    if (rtcSecondsSinceRotate >= (uint32_t)cfg.autoRotateMinutes * 60) {
      rtcSecondsSinceRotate = 0;
      if (!rtcShowingLost) showPhoto(rtcPhotoIndex + 1);
    }
  }

  if (!board::HAS_RTC && cfg.countdownDays > 0) {
    rtcSecondsSinceDayTick += cfg.sleepSeconds + cfg.advertiseSeconds;
    if (rtcSecondsSinceDayTick >= 86400) {
      rtcSecondsSinceDayTick = 0;
      rtcCountdownIndex = min(rtcCountdownIndex + 1, cfg.countdownDays - 1);
      if (!rtcShowingLost) maybeShowCountdown(dt);
    }
  }
  // Key rotation: advance one key per rotateMinutes of wall time.
  rtcSleepCycles++;
  uint32_t cycleSeconds = cfg.sleepSeconds + cfg.advertiseSeconds;
  if (cfg.rotateMinutes > 0 && cfg.publicKeys.size() > 1 &&
      rtcSleepCycles * cycleSeconds >= (uint32_t)cfg.rotateMinutes * 60) {
    rtcSleepCycles = 0;
    rtcKeyIndex++;
  }

  NimBLEDevice::init(cfg.nearFindName.c_str());
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);
  trackingBurst();
  if (userWake || coldBoot) {
    // Long near-find window so WebBluetooth can actually connect
    // (the 2s burst window is too short to pick + connect).
    Serial.println("[ble] near-find window 30s (user wake)");
    advertiseNearFind(30);
  }

  if (userWake || coldBoot || cfg.powerMode == "responsive") {
    // Awake window for gestures; extends while the user interacts.
    uint32_t window = (cfg.powerMode == "responsive") ? 8000 : 20000;
    while (pollGestures(window)) {
      trackingBurst();
      if (cfg.powerMode != "responsive") break;
    }
  }

  if (cfg.powerMode == "responsive") {
    // Light-sleep loop: shake/buttons stay responsive, at higher drain.
    // (Implemented as short deep-sleep cycles would lose IMU polling, so we
    // simply loop in setup via restart-free delay + periodic bursts.)
    while (true) {
      pollGestures(5000);
      trackingBurst();
    }
  }
  enterDeepSleep(max(5, cfg.sleepSeconds));
}

void loop() {
  // setup() never returns in normal operation (deep sleep or responsive loop).
  delay(1000);
}
