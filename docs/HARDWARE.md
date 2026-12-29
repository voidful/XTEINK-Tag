# Xteink X3 / X4 硬體查證與疑難排解

本文件記錄 XTEINK-Tag 固件所依據的公開硬體事實與來源。
固件為獨立實作，未複製 CrossPoint/FreeInk 程式碼；腳位與格式是事實引用。
**尚未在實機完整驗證**——歡迎實機回報（尤其面板初始化與按鈕 ADC 校準）。

## X3 vs X4 差異

| | X3 | X4（原版） |
|---|---|---|
| 螢幕 | 3.7" 528×792，UC8253/UC8279d | 4.3" 480×800（220ppi），SSD1677 |
| SoC | ESP32-C3 | ESP32-C3 |
| 陀螺儀 | QMI8658 | 無 |
| RTC | DS3231 | 無（日期照片不可用） |
| 電量計 | BQ27220 | 無（GPIO0 電壓分壓估算，分壓比未公開，百分比為近似） |
| NFC | 被動 MIFARE Classic 1K 標籤 | 無 |
| 充電/刷機 | 磁吸 pogo pin（4-pin 線有資料） | USB-C |
| 電池 | 650mAh | 650mAh |
| 按鈕/SD | 實體按鈕 ADC 梯、microSD | 同左（共用 pinout） |

X4 規格來源：公開產品規格與評測（480×800/220ppi、ESP32-C3、650mAh、USB-C、無觸控/前光）；
X3 專屬周邊（IMU/RTC/電量計）以 I2C 指紋可分辨，固件開機探測並警告 .bin 與裝置不符。
注意 X4 後續有 Classic/Pro 等改版（ESP32-S3、觸控/前光），本專案只支援原版 ESP32-C3 X4。

## 腳位表（ESP32-C3，X3/X4 共用）

| GPIO | 功能 | 備註 |
|---|---|---|
| 8 | EPD SCLK | 與 SD 共用 SPI CLK |
| 10 | EPD MOSI | UC8279 探測時釋放為 input 讀 VER |
| 21 | EPD CS | active-low |
| 4 | EPD DC | |
| 5 | EPD RST | |
| 6 | EPD BUSY | |
| 7 | SPI MISO | SD 用；顯示一般只寫 |
| 12 | SD CS | 與 EPD 共用 SPI，靠 CS 區分 |
| 20 | I2C SDA | X3 專屬（X4 此腳用途不同） |
| 0 | I2C SCL | 400 kHz |
| 1 | 按鈕 ADC 梯 1 | Back/Confirm/Left/Right |
| 2 | 按鈕 ADC 梯 2 | Up/Down |
| 3 | Power 鍵 | digital、INPUT_PULLUP、active-LOW、deep sleep 喚醒 |
| 9 | BOOT strapping | 拉低 = download mode |
| 18/19 | USB D−/D+ | 磁吸 pogo pin；4-pin 線有資料、2-pin 只充電 |

來源：FreeInk SDK X3/UC8279 文件、CrossPoint `HalGPIO.h`（MIT）、
community-sdk 按鈕量測、X3 拆解逆向文（juyue.tw）。

## 面板：UC8253 / UC8279d 批次差異

- 3.7"、528×792（native 792×528）、約 259 ppi、無背光、無觸控。
- 舊批次控制器 **UC8253**；2026-07 起新批次 **UC8279d**，同板同玻璃、其餘腳位不變。
- 探測法：讀 VER（0x70）三 bytes，第三 byte `0x66` = UC8279，`0xFF` = 假設 UC8253。
  固件開機自動探測並在 log 印出（`[epd] panel kind: ...`）。
- 有 fork 文件把 X3 面板寫成 SSD1677，與 FreeInk/explorink 矛盾，判定為誤植
  （SSD1677 是 X4 800×480 的控制器）。
- 本驅動初始化值（PSR/PWR/BTST/PLL/TRES/VDCS/VCOM）依 UltraChip 同族 datasheet 典型值，
  **未實機驗證**；若畫面太淡/殘影/反白，先試 config `display.invert`，再回報面板批次與 log。

## I2C 周邊

| 裝置 | 型號 | 位址 | 備註 |
|---|---|---|---|
| RTC | DS3231 | 0x68 | BCD 時間暫存器 0x00 起 |
| IMU | QMI8658 | 0x6B（fallback 0x6A） | WHO_AM_I 0x00 = 0x05；搖晃換圖 |
| 電量計 | BQ27220 | 0x55 | SoC 0x2C、Voltage 0x08、Current 0x0C |

## 按鈕 ADC 梯（需實機校準）

量測平均值源自 X4（同梯、X3 沿用未有專屬實測表）；閾值取相鄰平均中點：

| 按鈕 | 腳位 | 平均 ADC |
|---|---|---|
| Back | GPIO1 | 3512 |
| Confirm | GPIO1 | 2694 |
| Left | GPIO1 | 1493 |
| Right | GPIO1 | 5 |
| Up | GPIO2 | 2242 |
| Down | GPIO2 | 5 |

注意 Back（3512）與閒置（~3800）很接近，固件以 3600 為界，**可能誤判**。
開機 log 會印 `adc1/adc2` 即時值；若手勢不靈，先看 log 校準 `include/board.h` 的閾值。
Deep sleep 喚醒：Power 鍵（GPIO3）可靠；ADC 梯只有 Right/Down（拉到近 0V）可能喚醒，
其餘按鈕在 deep sleep 下可能無反應——先按 Power 喚醒再操作，或改 config `powerMode:"responsive"`。

## NFC：被動標籤，韌體控制不到

官方頁面稱「Built-in NFC / card simulation」，但實測讀到的是
**ISO14443-3 Type A、MIFARE Classic 1K 被動標籤**，與裝置軟體無連接。
未找到 PN532/ST25/NTAG 主動控制器證據。結論：固件不做 NFC；
使用者可用手機 NFC Tools 寫入聯絡資訊/網址，碰一下讀取。

## Flash 與鎖版

- 16MB 外部 SPI NOR（Puya PY25Q128），原廠雙 OTA 佈局。
- 部分通路機型 eFuse 燒斷 serial download（**不可逆**）；鎖版機只能 SD 更新（`update.bin`，寫 0x10000）
  或 SPI programmer 直寫。刷入無 SD 更新路徑的固件可能永久變磚。
- 本專案預設只刷 app（0x10000），保留原廠 bootloader/分區/otadata。

## OpenHaystack 廣告格式

P-224 公鑰 28 bytes：前 6 bytes 做 BLE static random address（byte0 |= 0xC0），
manufacturer data = `4C 00 12 19 <status> key[6..27] <key[0]>>6> 00`（29 bytes）。
來源：seemoo-lab/openhaystack、timbeh/esp32c3-openhaystack、macless-haystack。

## Google FMDN 廣告格式（實驗）

`02 01 06 | 19 16 AA FE 41 <20-byte EID> 00`（service data UUID 0xFEAA）。
EID 需用 GoogleFindMyTools 綁 Google 帳號註冊；無 EID/MAC 輪替；
位置不進 Google「尋找裝置」App。來源：Google FMDN 規格、leonboe1/GoogleFindMyTools。

## 疑難排解

| 症狀 | 先查 |
|---|---|
| 刷機連不上 | 4-pin 線？鎖版機？序列埠被占用？按住 BOOT（GPIO9）再接線進 download mode |
| 螢幕沒畫面 | log 的 `[epd] panel kind`、SD 是否掛載、照片 .bin 是否 52272 bytes |
| 畫面反白 | config `display.invert: true` |
| 手勢不靈 | log 的 adc 值校準閾值；deep sleep 先按 Power 喚醒 |
| 定位查不到 | 私鑰備份是否正確、公鑰是否寫進 config、五連按是否暫停（LOC OFF）、附近有無 iPhone 經過 |
| 電量顯示異常 | BQ27220 是否回應（log battery=-1 表示讀不到） |
