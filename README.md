# XTEINK-Tag 幻燈標籤

![XTEINK-Tag 封面](docs/assets/cover.png)

把 **Xteink 閱星瞳 X3 / X4** 電子書閱讀器刷成一塊開源「幻燈片框照片牌」：
電子墨水大螢幕放照片與遺失聯絡卡，雙擊換圖（X3 還能搖晃換圖），長按切遺失卡，
並透過 **OpenHaystack** 借用 Apple「尋找」網絡廣播定位信標（另有實驗性 Google FMDN 廣播）。

靈感來自 Kodak SlideTag 那種「幻燈片框鑰匙圈 + 定位」的體驗，但用 X3 的硬體做得更大、更自由：
**不用裝 App**——所有設定在網頁完成，照片與金鑰只在你的瀏覽器運算、不上傳；
甚至可以把網頁產生的 prompt 貼給 Claude Code / Codex 等 AI 工具，讓它照 `AGENTS.md` 幫你編譯刷機。

👉 **網頁設定工具（GitHub Pages）**：https://eric-lam.com/XTEINK-Tag/

> **非 Xteink 官方專案**，與 Xteink、Kodak、Apple、Google 無隸屬關係；
> 「XTEINK-Tag」名稱僅表示相容裝置。SlideTag 為 Kodak 商標，本專案不使用其商標。

[範例](examples) · [文件](docs) · [測試](test) · [原始碼](src)

## 功能

- 📷 **照片牌**：SD 卡相簿（100+ 張，不止 12 張）、528×792 Floyd–Steinberg 黑白抖動、
  雙擊/單擊下一張、**搖晃換圖**（QMI8658 陀螺儀）、自動輪播（每小時/每天可設）、
  **日期指定照片**（生日/紀念日當天自動顯示，DS3231 RTC）
- 🪪 **遺失聯絡卡**：長按常駐顯示大字電話 + QR Code，撿到的人掃一下就能聯絡你
- 📍 **定位廣播**：OpenHaystack P-224 公鑰 BLE 廣告、多金鑰輪替、deep sleep 間歇廣播省電、
  **五連按暫停/恢復定位**（螢幕下方顯示 `LOC OFF`）；實驗性 Google FMDN EID 廣播
- 🔎 **近距離尋找**：網頁 WebBluetooth 訊號強度條（越近越滿）+ 連線觸發螢幕黑白閃爍（代替蜂鳴）
- 🔋 **電量顯示**：650mAh 可充電電池，螢幕下方顯示百分比（BQ27220 電量計）
- 🗓️ **資訊卡**：網頁一鍵產生日期卡/倒數日/待辦卡放進相簿
- 🌐 **免 App**：網頁完成照片裁切、遺失卡、金鑰產生、SD 包下載、WebSerial 刷機、AI 工具 prompt
- 🔓 **開源 MIT**：照片不經雲端，固件與網頁都可自己改

## 誠實對照：XTEINK-Tag vs Kodak SlideTag

目標是體驗整體贏過 SlideTag（US$34.99、1.54" 六色電子墨水、12 張照片、官方 Find My/Find Hub、75dB 蜂鳴），
但輸的項目照實標：

| 項目 | XTEINK-Tag（X3） | XTEINK-Tag（X4） | Kodak SlideTag | 誰贏 |
|---|---|---|---|---|
| 螢幕 | 3.7" 528×792 黑白 | 4.3" 480×800 黑白 | 1.54" 240×240 六色 | 大小 Tag／色彩 SlideTag |
| 照片數 | SD 100+ 張、相簿、日期照片、自動輪播 | SD 100+ 張、相簿、自動輪播 | 12 張 | **Tag** |
| 設定方式 | 網頁精靈一條龍、免 App、AI 工具刷機 | 同左 | 需 Kodak App | **Tag** |
| 電池 | 650mAh 可充電 + 電量計 % | 650mAh 可充電 + 電壓估算 % | CR2032 不可充 | **Tag** |
| 換圖手勢 | 雙擊、搖晃、長按遺失卡、五連按暫停定位 | 雙擊、長按遺失卡、五連按暫停定位 | 雙擊、五連按暫停定位 | **Tag** |
| 遺失卡 | 大字電話 + QR | 大字電話 + QR | 小螢幕聯絡資訊 | **Tag** |
| 定位網絡 | OpenHaystack 非官方；FMDN 實驗 | 同左 | 官方 Find My + Find Hub | SlideTag |
| 近距離尋找 | 訊號條 + 螢幕閃爍；無 UWB/喇叭 | 同左 | 75dB 蜂鳴 + 精確尋找 | SlideTag |
| NFC | 被動 MIFARE 標籤（韌體控制不到） | 無 | 無 | X3（半） |
| 資訊卡 | 日期/倒數/待辦 + RTC 日期照片 | 日期/倒數/待辦 | 無 | **Tag** |
| 隱私/開源 | MIT 開源、照片不上雲 | 同左 | 封閉、經 App | **Tag** |
| 體積/防水 | 閱讀器體積、無防水標示 | 同左 | 鑰匙圈、IP54 | SlideTag |

## 定位限制（重要，先看）

- **不會出現在 iPhone「尋找」App**。OpenHaystack 是借用 Apple 網絡的非官方路徑：
  裝置廣播公鑰，附近 iPhone 上傳加密報告，你要用自有客戶端
  （[OpenHaystack Mac app](https://github.com/seemoo-lab/openhaystack)、
  [macless-haystack](https://github.com/dchristl/macless-haystack) 等）用私鑰解密查詢。
- **沒有 UWB、沒有喇叭**（X3 硬體沒有）：沒有精確方向箭頭與蜂鳴，用訊號強度條 + 螢幕閃爍補償。
- **Google FMDN 為實驗支援**：固件能廣播 FMDN EID，但 EID 要先用
  [GoogleFindMyTools](https://github.com/leonboe1/GoogleFindMyTools) 綁你的 Google 帳號註冊，
  位置不會出現在 Google「尋找裝置」App，要用該工具腳本查，且無 EID/MAC 輪替（隱私較弱）。
- 私鑰只在你手上：網頁產生後請下載備份。遺失私鑰 = 查不到位置；外流私鑰 = 別人能追蹤你。

## 刷機前必看：鎖版警告 ⚠️

- **Xteink 官網直購的海外版**：USB 刷機不限制，可直接刷。
- **中國市場 / 部分第三方通路（如 AliExpress、淘寶）機型**：出廠可能已用 **eFuse 鎖死 USB 刷機（不可逆）**。
  這類機器只能走原廠 SD 卡更新（`update.bin`）或社群 Unlocker 工具；
  **若刷入沒有 SD 更新路徑的固件，可能永久變磚**。不確定通路就先不要刷。
- 本專案預設**只刷 app 分區（0x10000）**，保留原廠 bootloader/分區表，風險最低。
- X3 用磁吸 pogo pin 線連電腦：**4-pin 線才有資料**，2-pin 只充電。刷機前充飽電。
- 刷機風險自負。本固件尚未在實機上完整驗證（面板初始化參數依 datasheet 典型值，見 `docs/HARDWARE.md`），
  歡迎實機回報。

## 快速開始

1. 開 [網頁設定工具](https://eric-lam.com/XTEINK-Tag/)：選裝置（X3/X4）→ 通路分流（鎖版檢查）→ 上傳照片 → 填遺失卡 → 定位金鑰（選填；產生了務必下載私鑰備份；只想當行李牌可一鍵跳過定位）
2. 下載 **SD 檔案包 ZIP**，解壓到 microSD 根目錄（得到 `/xteink-tag/…`），插回 X3
3. 刷固件三選一：
   - **WebSerial**：網頁第 6 步，Chrome/Edge 直接刷（抓 GitHub Release 或上傳 .bin）
   - **AI 工具**：網頁第 7 步產生 prompt，貼給 Claude Code / Codex
   - **自己編譯**：`./scripts/build.sh x3 && ./scripts/flash.sh x3 <port>`（X4 把 x3 換 x4）
4. 裝置操作：**雙擊**下一張、**搖晃**下一張、**長按**遺失卡、**五連按**暫停/恢復定位

## NFC 說明

X3 內建的是**被動 MIFARE Classic 1K 標籤**（實測與裝置軟體無連接，等同貼在背面的 NFC 貼紙），
ESP32-C3 韌體控制不到它，所以固件沒有 NFC 功能（不假裝）。替代玩法：
用手機 NFC Tools 等 App 把你的聯絡資訊/網址寫進這張標籤，別人手機碰一下就能讀——
效果接近「碰一下開聯絡資訊」，只是內容要手動寫一次。官方「card simulation」文案與實測矛盾，見 `docs/HARDWARE.md`。

## 專案結構

```
src/main.cpp          固件主程式（手勢、廣播、睡眠、SD、感測器）
src/display_uc.cpp    X3 UC8253/UC8279d 面板驅動（開機探測 VER 自動切換）
src/display_ssd1677.cpp  X4 SSD1677 面板驅動
include/board.h       X3/X4 腳位與裝置 profile（來源見 docs/HARDWARE.md）
docs/                 GitHub Pages 網頁設定工具（index.html + js/）
docs/HARDWARE.md      硬體查證、腳位來源、已知矛盾、疑難排解
docs/CROSSPOINT-LESSONS.md  CrossPoint 體驗借鑒清單
scripts/              build.sh / flash.sh（給人與 AI 工具用）
AGENTS.md             AI 程式工具刷機指引
test/core.test.js     網頁核心邏輯測試（P-224、抖動、ZIP、廣告格式）
examples/config.json  設定檔範例
QUALITY.md            sims 模擬使用者品質報告
```

## 授權與參考

MIT License。硬體腳位與格式事實參考以下公開專案（未複製其程式碼）：

- [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)（MIT）— X3/X4 社群固件、腳位定義
- [FreeInk SDK](https://github.com/free-ink/freeink-sdk) — UC8253/UC8279 面板批次與探測方法
- [OpenHaystack](https://github.com/seemoo-lab/openhaystack)、[esp32c3-openhaystack](https://github.com/timbeh/esp32c3-openhaystack) — 定位廣告格式
- [GoogleFindMyTools](https://github.com/leonboe1/GoogleFindMyTools) — FMDN EID 註冊與廣告格式
- [esptool-js](https://github.com/espressif/esptool-js) — WebSerial 刷機
