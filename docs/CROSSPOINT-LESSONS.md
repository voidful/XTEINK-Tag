# CrossPoint 體驗借鑒清單

XTEINK-Tag 參考了社群固件 [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)
（MIT License）的**體驗設計與流程機制**，未複製其程式碼。本清單註明借鑒了什麼、我們怎麼做得更順。

## 借鑒的機制（事實與流程）

| CrossPoint 的做法 | 來源 | XTEINK-Tag 的對應 |
|---|---|---|
| WebSerial 網頁刷機（crosspointreader.com/#flash-tools），選裝置 + 選官方 release 或 Custom .bin | CrossPoint README「Install firmware」 | 網頁第 6 步 esptool-js 刷機；再進一步：同頁完成設定→SD 包→刷機→驗證一條龍，不跳頁找文件 |
| 只刷 app 分區 0x10000，保留原廠 bootloader；可刷回原廠固件還原 | CrossPoint README 命令列刷機段落 | 同樣只刷 0x10000；網頁刷前檢查清單明寫備份/還原路徑 |
| 鎖版機警告前置：第三方通路機 USB 刷機被鎖、官網直購不鎖；不確定先試 web flasher，裝置不出現在序列埠清單再懷疑鎖版；Unlocker 只支援特定固件、亂刷永久變磚 | CrossPoint README「USB-locked devices」 | 網頁與 README 同等警告，且刷機按鈕需勾選確認才啟用；明確說本固件不在 Unlocker 支援名單，鎖版機不要刷 |
| 睡眠畫面自訂、按鈕映射、狀態列控制 | CrossPoint README「Customization」 | 照片牌本身就是常駐畫面；手勢固定但可在 config 開關（雙擊/長按/搖晃/五連按）；狀態列顯示電量/LOC OFF/時鐘 |
| SD 卡放自訂字型/檔案、免重刷更新內容 | CrossPoint README「Custom SD-card fonts」 | 照片/遺失卡/config 全放 SD，換照片不用重刷固件 |
| 檔案管理與無線傳輸（web UI、WebDAV、OPDS） | CrossPoint README「Wireless workflows」 | 我們不用 Wi-Fi：網頁產生 SD 包一次到位，裝置平時 deep sleep 省電（定位牌不需要常開無線） |
| 變磚救援文件（SPI programmer 直寫 flash、esptool read_flash 備份整顆 flash） | CrossPoint docs/fix-bricked-xteink.md | 網頁救援段落：bootloader 模式進法、重刷路徑、整顆 flash 備份指令；SPI 直寫列為最後手段並連結其文件 |
| OTA 更新檢查（GitHub releases） | CrossPoint README | 未做 OTA（定位牌 deep sleep 為主）；網頁一鍵抓最新 Release .bin 重刷，列入 roadmap |
| 多語言 UI、CJK 字型 | CrossPoint README「Localization」 | 網頁繁體中文；裝置端中文由網頁預渲染成圖，免裝置字型 |

## 我們刻意做得更順的地方

1. **單一引導精靈**：選裝置 → 照片/遺失卡/資訊卡 → 定位金鑰 → SD 包 → 刷機 → 完成檢查，
   全在同一頁依序完成（CrossPoint 的設定散在裝置選單、web UI、文件之間）。
2. **刷前自動檢查**：鎖版確認勾選、電量/SD 提醒、原廠備份與還原路徑、晶片型號偵測
   （WebSerial 連上讀晶片，非 ESP32-C3 直接中止）。
3. **刷後驗證清單**：螢幕測試（第一張照片）、按鈕手勢測試、定位廣播確認（近距離尋找掃描），同頁勾選。
4. **失敗救援同頁**：bootloader 模式、重刷、整顆 flash 備份指令，不用另外搜文件。
5. **AI 工具刷機**：網頁產生 prompt + repo `AGENTS.md`，CrossPoint 沒有這個流程。

## 誠實差距

CrossPoint 是成熟的閱讀器固件（EPUB 引擎、34 種語言、OTA、無線傳輸），
XTEINK-Tag 只做照片定位牌這一件事，成熟度與實機驗證都遠不如它。
借鑒的是流程設計，不是功能規模。
