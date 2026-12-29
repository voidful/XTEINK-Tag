// SSD1677 e-ink driver for the Xteink X4 480x800 panel (GDEQ0426T82 class).
//
// Written from the public SSD1677 datasheet command set (SWRESET, driver
// output, data entry mode, RAM windows, border waveform, temperature sensor,
// display update control, RAM write, master activation, deep sleep).
// Frame format matches the rest of XTEINK-Tag: portrait 480x800, MSB first,
// 1 = white. The panel RAM is landscape-native, so the driver transposes.
// NOT yet verified on real hardware; orientation may need flipping per batch
// (see docs/HARDWARE.md). No CrossPoint/FreeInk code is copied.
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include "board.h"

class DisplaySSD1677 {
 public:
  void begin(SPIClass& spi);
  void showFrame(const uint8_t* frame, bool invertBits = false);
  void sleep();

 private:
  SPIClass* spi_ = nullptr;
  void cmd(uint8_t c);
  void data(const uint8_t* d, size_t n);
  void dataByte(uint8_t d) { data(&d, 1); }
  void reset();
  void waitBusy(uint32_t timeoutMs);
  void initPanel();
};
