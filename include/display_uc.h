// UC8253 / UC8279d e-ink driver for the Xteink X3 528x792 panel.
//
// Written from the UltraChip UC8253/UC8179-family public datasheet command
// set (PSR/PWR/BTST/PLL/TRES/VDCS/VCOM/DTM1/DTM2/DRF/PON/POF/DSLP) and the
// publicly documented X3 pinout + controller-probe method (read VER 0x70;
// third byte 0x66 = UC8279, 0xFF = assume UC8253) from the FreeInk SDK notes.
// No CrossPoint/FreeInk code is copied. NOT yet verified on real hardware:
// init values follow the datasheet typicals for this panel class and may
// need tuning per batch — see docs/HARDWARE.md.
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include "board.h"

enum class PanelKind : uint8_t { UC8253, UC8279, Unknown };

class DisplayUC {
 public:
  void begin(SPIClass& spi);
  PanelKind probe();                 // reads VER, sets kind_
  PanelKind kind() const { return kind_; }
  // frame: board::FRAME_BYTES, MSB first, 1 = white. Full refresh.
  void showFrame(const uint8_t* frame, bool invertBits = false);
  void sleep();

 private:
  SPIClass* spi_ = nullptr;
  PanelKind kind_ = PanelKind::Unknown;
  void cmd(uint8_t c);
  void data(const uint8_t* d, size_t n);
  void dataByte(uint8_t d) { data(&d, 1); }
  void reset();
  void waitBusy(uint32_t timeoutMs);
  void initPanel();
};
