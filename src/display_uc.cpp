#include "display_uc.h"

static SPISettings kSpiSettings(10000000, MSBFIRST, SPI_MODE0);

void DisplayUC::begin(SPIClass& spi) {
  spi_ = &spi;
  pinMode(board::EPD_CS, OUTPUT);
  pinMode(board::EPD_DC, OUTPUT);
  pinMode(board::EPD_RST, OUTPUT);
  pinMode(board::EPD_BUSY, INPUT);
  digitalWrite(board::EPD_CS, HIGH);
  digitalWrite(board::EPD_RST, HIGH);
}

void DisplayUC::cmd(uint8_t c) {
  spi_->beginTransaction(kSpiSettings);
  digitalWrite(board::EPD_DC, LOW);
  digitalWrite(board::EPD_CS, LOW);
  spi_->transfer(c);
  digitalWrite(board::EPD_CS, HIGH);
  spi_->endTransaction();
}

void DisplayUC::data(const uint8_t* d, size_t n) {
  spi_->beginTransaction(kSpiSettings);
  digitalWrite(board::EPD_DC, HIGH);
  digitalWrite(board::EPD_CS, LOW);
  // transferBytes writes in place on some cores; copy via const cast is safe
  // because the Arduino ESP32 implementation does not modify the source.
  spi_->transferBytes(const_cast<uint8_t*>(d), nullptr, n);
  digitalWrite(board::EPD_CS, HIGH);
  spi_->endTransaction();
}

void DisplayUC::reset() {
  digitalWrite(board::EPD_RST, HIGH);
  delay(10);
  digitalWrite(board::EPD_RST, LOW);
  delay(10);
  digitalWrite(board::EPD_RST, HIGH);
  delay(10);
}

void DisplayUC::waitBusy(uint32_t timeoutMs) {
  // UC8253: BUSY low while busy. UC8279 family notes describe waiting for
  // BUSY high after reset/probe. To be safe across batches we wait until the
  // line is stable at its post-command level or the timeout expires; a
  // timeout never blocks the firmware forever.
  uint32_t start = millis();
  int last = digitalRead(board::EPD_BUSY);
  uint32_t stableSince = millis();
  while (millis() - start < timeoutMs) {
    int v = digitalRead(board::EPD_BUSY);
    if (v != last) {
      last = v;
      stableSince = millis();
    }
    // Busy released: UC8253 goes high, UC8279 goes low after refresh.
    bool released = (kind_ == PanelKind::UC8279) ? (v == LOW) : (v == HIGH);
    if (released && millis() - stableSince > 5) return;
    delay(2);
  }
  Serial.println("[epd] busy wait timeout (continuing)");
}

PanelKind DisplayUC::probe() {
  reset();
  waitBusy(1000);
  // Read VER (0x70): bit-bang because MOSI doubles as the read line.
  // Send command via hardware SPI, then release MOSI to input and clock
  // three bytes back in.
  cmd(0x70);
  pinMode(board::EPD_MOSI, INPUT);
  pinMode(board::EPD_SCLK, OUTPUT);
  digitalWrite(board::EPD_DC, HIGH);
  digitalWrite(board::EPD_CS, LOW);
  uint8_t ver[3] = {0, 0, 0};
  for (int i = 0; i < 3; i++) {
    for (int bit = 7; bit >= 0; bit--) {
      digitalWrite(board::EPD_SCLK, HIGH);
      delayMicroseconds(2);
      if (digitalRead(board::EPD_MOSI)) ver[i] |= (1 << bit);
      digitalWrite(board::EPD_SCLK, LOW);
      delayMicroseconds(2);
    }
  }
  digitalWrite(board::EPD_CS, HIGH);
  // Restore SPI pin functions (SPI.begin re-muxes them).
  spi_->begin(board::EPD_SCLK, board::SPI_MISO, board::EPD_MOSI, board::EPD_CS);
  Serial.printf("[epd] VER = %02X %02X %02X\n", ver[0], ver[1], ver[2]);
  kind_ = (ver[2] == 0x66) ? PanelKind::UC8279 : PanelKind::UC8253;
  Serial.printf("[epd] panel kind: %s\n", kind_ == PanelKind::UC8279 ? "UC8279" : "UC8253 (assumed)");
  return kind_;
}

void DisplayUC::initPanel() {
  reset();
  waitBusy(1000);
  // PSR: panel setting — 528x792 class, LUT from OTP, booster on
  cmd(0x00);
  const uint8_t psr[] = {0x1F, 0x0D};
  data(psr, sizeof(psr));
  // PWR: power setting (datasheet typicals for 3.7" class panels)
  cmd(0x01);
  const uint8_t pwr[] = {0x03, 0x00, 0x2B, 0x2B, 0x09};
  data(pwr, sizeof(pwr));
  // BTST: booster soft start
  cmd(0x06);
  const uint8_t btst[] = {0x17, 0x17, 0x17};
  data(btst, sizeof(btst));
  // PLL: frame rate
  cmd(0x30);
  dataByte(0x3C);
  // TRES: resolution 528 x 792
  cmd(0x61);
  const uint8_t tres[] = {0x02, 0x10, 0x03, 0x18};  // 0x0210=528, 0x0318=792
  data(tres, sizeof(tres));
  // VDCS: VCOM DC setting
  cmd(0x82);
  dataByte(0x12);
  // VCOM and data interval: border white, no interval
  cmd(0x50);
  dataByte(0x97);
  // TSE / CDI defaults left at OTP for UC8279; harmless on UC8253.
  cmd(0xE5);
  dataByte(0x03);
}

void DisplayUC::showFrame(const uint8_t* frame, bool invertBits) {
  if (kind_ == PanelKind::Unknown) probe();
  initPanel();
  // DTM1: previous frame (all white baseline for a clean full refresh)
  cmd(0x10);
  {
    uint8_t white[256];
    memset(white, invertBits ? 0x00 : 0xFF, sizeof(white));
    size_t left = board::FRAME_BYTES;
    while (left) {
      size_t n = min(left, sizeof(white));
      data(white, n);
      left -= n;
    }
  }
  // DTM2: new frame
  cmd(0x13);
  if (!invertBits) {
    data(frame, board::FRAME_BYTES);
  } else {
    uint8_t buf[256];
    size_t left = board::FRAME_BYTES;
    const uint8_t* p = frame;
    while (left) {
      size_t n = min(left, sizeof(buf));
      for (size_t i = 0; i < n; i++) buf[i] = ~p[i];
      data(buf, n);
      p += n;
      left -= n;
    }
  }
  cmd(0x04);  // PON
  waitBusy(5000);
  cmd(0x12);  // DRF: display refresh
  delay(10);
  waitBusy(15000);
  cmd(0x02);  // POF
  waitBusy(5000);
}

void DisplayUC::sleep() {
  cmd(0x07);  // DSLP
  dataByte(0xA5);
}
