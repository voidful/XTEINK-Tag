// Xteink X3 / X4 (ESP32-C3) board definitions for XTEINK-Tag.
//
// The two devices share the same pinout; they differ in panel and peripherals:
//   X3: 3.7" 528x792 UC8253/UC8279d, QMI8658 IMU, DS3231 RTC, BQ27220 gauge,
//       passive NFC tag, magnetic pogo-pin charging.
//   X4: 4.3" 480x800 SSD1677, USB-C, no IMU/RTC/gauge/NFC (original X4).
// Build with -DXTEINK_TAG_X4 for X4, default is X3. At boot the firmware also
// probes the X3-only I2C peripherals as a fingerprint and warns if the binary
// does not match the hardware.
//
// Pin values are taken from public hardware documentation (facts, not code):
//   - FreeInk SDK X3/UC8279 support notes: https://github.com/free-ink/freeink-sdk
//   - CrossPoint HalGPIO definitions (MIT): https://github.com/crosspoint-reader/crosspoint-reader
//   - Community SDK button measurements: https://deepwiki.com/open-x4-epaper/community-sdk
// See docs/HARDWARE.md for the full source list and known contradictions.
// This firmware is an independent implementation; no CrossPoint/FreeInk code is copied.
#pragma once
#include <cstdint>

namespace board {
#ifdef XTEINK_TAG_X4
constexpr const char* DEVICE_NAME = "X4";
constexpr int PANEL_W = 480;
constexpr int PANEL_H = 800;
constexpr bool HAS_IMU = false;
constexpr bool HAS_RTC = false;
constexpr bool HAS_GAUGE = false;
#else
constexpr const char* DEVICE_NAME = "X3";
constexpr int PANEL_W = 528;
constexpr int PANEL_H = 792;
constexpr bool HAS_IMU = true;
constexpr bool HAS_RTC = true;
constexpr bool HAS_GAUGE = true;
#endif
constexpr int FRAME_BYTES = PANEL_W * PANEL_H / 8;

// E-ink panel SPI (shared pinout on X3/X4)
constexpr int EPD_SCLK = 8;
constexpr int EPD_MOSI = 10;   // X3: also used to read back VER during UC8279 probe
constexpr int EPD_CS = 21;
constexpr int EPD_DC = 4;
constexpr int EPD_RST = 5;
constexpr int EPD_BUSY = 6;

// microSD shares the SPI bus with the panel; separate chip select.
constexpr int SPI_MISO = 7;
constexpr int SD_CS = 12;

// I2C peripherals (X3 only; on X4 GPIO20 = VBUS detect, GPIO0 = battery ADC)
constexpr int I2C_SDA = 20;
constexpr int I2C_SCL = 0;
constexpr uint8_t ADDR_DS3231 = 0x68;   // RTC
constexpr uint8_t ADDR_QMI8658 = 0x6B;  // IMU (fallback 0x6A)
constexpr uint8_t ADDR_QMI8658_ALT = 0x6A;
constexpr uint8_t ADDR_BQ27220 = 0x55;  // fuel gauge
constexpr int X4_BATTERY_ADC = 0;       // X4 battery voltage divider (approx.)

// Buttons: two resistor-ladder ADC channels + digital power key.
// Thresholds are midpoints of measured averages from the community SDK
// (measured on X4, same ladder on X3; calibrate on real hardware, see
// docs/HARDWARE.md). Idle reading is ~3800.
constexpr int BTN_ADC1 = 1;  // Back / Confirm / Left / Right
constexpr int BTN_ADC2 = 2;  // Up / Down
constexpr int BTN_POWER = 3; // digital, INPUT_PULLUP, active LOW

enum class Button : uint8_t { None, Back, Confirm, Left, Right, Up, Down, Power };

inline Button decodeAdc1(int v) {
  if (v > 3600) return Button::None;      // idle ~3800; Back averages 3512
  if (v > 3100) return Button::Back;
  if (v > 2090) return Button::Confirm;
  if (v > 750) return Button::Left;
  return Button::Right;
}
inline Button decodeAdc2(int v) {
  if (v > 3200) return Button::None;      // idle ~3800; Up averages 2242
  if (v > 1120) return Button::Up;
  return Button::Down;
}
}  // namespace board
