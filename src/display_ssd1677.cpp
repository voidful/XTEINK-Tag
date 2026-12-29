#include "display_ssd1677.h"

static SPISettings kSpiSettings(10000000, MSBFIRST, SPI_MODE0);
// Native RAM geometry: 800 source outputs x 480 gate lines.
// Our portrait frame is 480 wide x 800 tall; transpose on write.
static constexpr int kRamW = 800;
static constexpr int kRamH = 480;

void DisplaySSD1677::begin(SPIClass& spi) {
  spi_ = &spi;
  pinMode(board::EPD_CS, OUTPUT);
  pinMode(board::EPD_DC, OUTPUT);
  pinMode(board::EPD_RST, OUTPUT);
  pinMode(board::EPD_BUSY, INPUT);
  digitalWrite(board::EPD_CS, HIGH);
  digitalWrite(board::EPD_RST, HIGH);
}

void DisplaySSD1677::cmd(uint8_t c) {
  spi_->beginTransaction(kSpiSettings);
  digitalWrite(board::EPD_DC, LOW);
  digitalWrite(board::EPD_CS, LOW);
  spi_->transfer(c);
  digitalWrite(board::EPD_CS, HIGH);
  spi_->endTransaction();
}

void DisplaySSD1677::data(const uint8_t* d, size_t n) {
  spi_->beginTransaction(kSpiSettings);
  digitalWrite(board::EPD_DC, HIGH);
  digitalWrite(board::EPD_CS, LOW);
  spi_->transferBytes(const_cast<uint8_t*>(d), nullptr, n);
  digitalWrite(board::EPD_CS, HIGH);
  spi_->endTransaction();
}

void DisplaySSD1677::reset() {
  digitalWrite(board::EPD_RST, HIGH);
  delay(10);
  digitalWrite(board::EPD_RST, LOW);
  delay(10);
  digitalWrite(board::EPD_RST, HIGH);
  delay(10);
}

void DisplaySSD1677::waitBusy(uint32_t timeoutMs) {
  // SSD1677: BUSY high while busy.
  uint32_t start = millis();
  while (digitalRead(board::EPD_BUSY) == HIGH && millis() - start < timeoutMs) delay(2);
  if (millis() - start >= timeoutMs) Serial.println("[epd] busy wait timeout (continuing)");
}

void DisplaySSD1677::initPanel() {
  reset();
  waitBusy(1000);
  cmd(0x12);  // SWRESET
  waitBusy(1000);
  cmd(0x01);  // Driver output control: 480 gate lines
  const uint8_t drv[] = {(uint8_t)((kRamH - 1) & 0xFF), (uint8_t)(((kRamH - 1) >> 8) & 0x01), 0x00};
  data(drv, sizeof(drv));
  cmd(0x11);  // Data entry mode: X increment, Y increment
  dataByte(0x03);
  cmd(0x44);  // RAM X window: 0 .. 99 (800/8 - 1)
  const uint8_t xwin[] = {0x00, (uint8_t)(kRamW / 8 - 1)};
  data(xwin, sizeof(xwin));
  cmd(0x45);  // RAM Y window: 0 .. 479
  const uint8_t ywin[] = {0x00, 0x00, (uint8_t)((kRamH - 1) & 0xFF), (uint8_t)(((kRamH - 1) >> 8) & 0x01)};
  data(ywin, sizeof(ywin));
  cmd(0x3C);  // Border waveform: white border
  dataByte(0x05);
  cmd(0x18);  // Temperature sensor: internal
  dataByte(0x80);
  cmd(0x21);  // Display update control 1: normal RAM content
  const uint8_t upd1[] = {0x00, 0x80};
  data(upd1, sizeof(upd1));
  cmd(0x4E);  // RAM X counter = 0
  dataByte(0x00);
  cmd(0x4F);  // RAM Y counter = 0
  const uint8_t yctr[] = {0x00, 0x00};
  data(yctr, sizeof(yctr));
}

void DisplaySSD1677::showFrame(const uint8_t* frame, bool invertBits) {
  initPanel();
  cmd(0x24);  // Write B/W RAM, transposed portrait -> landscape
  // RAM row ry (0..479) maps to portrait column x = ry;
  // RAM column rx (0..799) maps to portrait row y = 799 - rx.
  uint8_t row[kRamW / 8];
  for (int ry = 0; ry < kRamH; ry++) {
    memset(row, invertBits ? 0x00 : 0xFF, sizeof(row));
    int x = ry;
    for (int rx = 0; rx < kRamW; rx++) {
      int y = (board::PANEL_H - 1) - rx;
      int idx = y * board::PANEL_W + x;
      bool white = (frame[idx >> 3] >> (7 - (idx & 7))) & 1;
      if (invertBits) white = !white;
      if (white) row[rx >> 3] |= (0x80 >> (rx & 7));
      else row[rx >> 3] &= ~(0x80 >> (rx & 7));
    }
    data(row, sizeof(row));
  }
  cmd(0x22);  // Display update control 2: enable clock/analog, full update
  dataByte(0xF7);
  cmd(0x20);  // Master activation
  waitBusy(15000);
}

void DisplaySSD1677::sleep() {
  cmd(0x10);  // Deep sleep mode 1 (RAM retained)
  dataByte(0x01);
}
