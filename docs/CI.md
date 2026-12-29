# CI 說明

GitHub Actions workflow（`.github/workflows/build.yml`）會以 matrix 編譯 x3/x4 兩個固件、
跑網頁核心邏輯測試、上傳 .bin artifact，tag `v*` 時自動發 Release。

**目前狀態**：推送者的 OAuth token 缺 `workflow` scope，workflow 檔案無法由程式推送，
因此 CI 尚未啟用；v0.1.0 的 .bin 是本機 PlatformIO 編譯後手動發的 Release。
啟用方法（repo 擁有者一次操作）：

```bash
gh auth refresh -h github.com -s workflow
git add .github/workflows/build.yml && git commit -m "Enable CI" && git push
```

workflow 內容見 repo 內 `.github/workflows/build.yml`（本機）或下方摘要：
ubuntu-latest + Python 3.12 + PlatformIO，matrix device=[x3,x4]，
`node test/core.test.js` → `pio run -e <device>` → upload-artifact → tag 時 release。
