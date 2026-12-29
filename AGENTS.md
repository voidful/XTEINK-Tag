# AGENTS.md — XTEINK-Tag（給 AI 程式工具的指引）

你是被使用者請來把 XTEINK-Tag 固件刷進 Xteink 閱星瞳 X3 或 X4 的 AI 工具。先確認裝置型號（X3 較小、pogo pin 充電；X4 較大、USB-C），x3/x4 的 .bin 不能混刷（刷錯面板不工作，重刷正確版即可）。照下面做，不要跳步。

## 安全紅線（先讀）

1. **先確認鎖版狀態**：問使用者購買通路。Xteink 官網直購海外版可 USB 刷；
   中國市場/部分第三方通路（AliExpress、淘寶）機型可能 eFuse 鎖死 USB 刷機（不可逆）。
   疑似鎖版就**停下來**說明，不要硬刷——刷入無 SD 更新路徑的固件可能永久變磚。
2. **只刷 app 分區 0x10000**，保留原廠 bootloader/分區表。不要刷 merged bin 到 0x0，
   除非使用者明確要求且確認未鎖版。
3. **不要跟使用者要定位私鑰**，也不要把私鑰寫進任何檔案/repo。config.json 只含公鑰。
4. 刷機前確認電量充足、用 4-pin 磁吸線（2-pin 只充電、沒有資料）。

## 步驟

```bash
./scripts/build.sh x3         # PlatformIO 編譯（X4 用 x4），回報固件大小
ls /dev/tty.* /dev/ttyUSB* /dev/ttyACM* 2>/dev/null   # 列序列埠，讓使用者確認是哪一個
./scripts/flash.sh x3 <port>  # 只刷 0x10000（X4 用 x4）
```

刷完開 serial monitor（115200）看開機 log，確認這幾行：

- `[sd] mounted` 與照片數（`[sd] N photos in /xteink-tag/albums/...`）
- `[epd] panel kind: UC8253` 或 `UC8279`（開機自動探測）
- `[hw] imu=ok rtc=ok ... battery=NN%`
- `[ble] haystack key 1/N`（定位廣播啟動）

把 log 重點回報使用者。若面板沒畫面或 log 有 FAILED，查 `docs/HARDWARE.md` 疑難排解，
不要亂改腳位——腳位有公開來源，改之前先跟使用者確認實機量測結果。

## SD 卡內容

使用者在網頁（https://voidful.github.io/XTEINK-Tag/）設定後下載 `xteink-tag-sd-pack.zip`，
解壓到 microSD 根目錄得到 `/xteink-tag/config.json`、`/xteink-tag/albums/<album>/*.bin`、
`/xteink-tag/lost.bin`、`/xteink-tag/schedule/MM-DD.bin`。你可以檢查 config.json：
`version:1`、`tracking.publicKeysHex` 每把 56 hex 字元、照片 .bin 每個 52272 bytes。

## 驗證清單（教使用者做）

- 雙擊按鈕 → 下一張照片
- 長按 → 遺失聯絡卡；再長按回照片
- 五連按 → 定位暫停（螢幕下方出現 `LOC OFF`）；再五連按恢復
- 搖晃（喚醒狀態下）→ 下一張
- 網頁第 8 步近距離尋找 → 訊號條 + 螢幕閃爍

## 開發注意

- 固件：PlatformIO + Arduino（理由見 platformio.ini 註解）。`pio run -e x3`。
- 網頁核心邏輯測試：`node test/core.test.js`（P-224 金鑰、抖動、ZIP、廣告格式）。
- 不要複製 CrossPoint/FreeInk 的程式碼；硬體事實引用需註明來源（見 docs/HARDWARE.md）。
- 定位限制要誠實：不進「尋找」App、無 UWB、無喇叭、FMDN 為實驗支援。不要向使用者保證官方定位體驗。
