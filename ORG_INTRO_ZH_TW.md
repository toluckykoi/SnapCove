<div align="center">

<img src="packaging/branding/png/snapcove-256.png" width="112" alt="SnapCove 圖示">

# SnapCove — 專案介紹

[简体中文](./ORG_INTRO.md) | [English](./ORG_INTRO_EN.md) | **繁體中文**

*截圖、標註、長截圖、螢幕錄影、OCR、翻譯與剪貼簿，一個托盤工具全部搞定*

</div>

## 🏢 專案介紹

SnapCove 是一款常駐系統托盤的桌面效率工具，支援 Windows、Linux/X11 與 macOS，涵蓋「擷取 → 標註 → 輸出 → 貼圖 → 歷史管理」的完整截圖流程，並整合螢幕錄影、OCR、翻譯與剪貼簿歷史。核心功能以 C++20 + Qt 6 Widgets 實作，三端共用同一套程式碼，平台能力統一收斂在 `libs/platform`。

**我們的定位**：用一套輕量、原生、跨平台的小工具，把日常辦公、教學簡報與內容創作中最常用的截圖和剪貼簿工作流程裝進系統托盤——

- 📸 **截圖擷取**：區域 / 全螢幕 / 目前螢幕 / 延遲截圖，智慧視窗與元素偵測，懸停高亮、單擊即截；被遮擋的視窗也能直接擷取自身內容
- ✏️ **標註編輯**：矩形、橢圓、箭頭、文字、序號、螢光筆、馬賽克、模糊、放大鏡等標註工具，支援復原 / 重做、樣式記憶與 `<image>.snapcove.json` 繼續編輯
- 📜 **長截圖**：OpenCV 灰階 SAD 位移偵測 + 雙向自動捲動，週期性內容智慧消歧，超過 29000px 自動進入超長串流編碼
- 🎬 **螢幕錄影**：螢幕 / 滑鼠 / 鍵盤 / 音訊 / 攝影機多軌分離錄製，匯出 MP4 或 GIF
- 🔤 **貼圖 · OCR · 翻譯**：圖片、文字、顏色、檔案卡片與動圖貼圖；背景 OCR 支援按字元 / 單詞框選；支援截圖翻譯與雙欄文字翻譯
- 📋 **剪貼簿歷史**：獨立 SQLite 儲存、CRC32 去重並置頂、分組 / 固定 / 搜尋 / 複製緩衝，`` Ctrl+` `` 快速貼上
- 🌍 **多語言與主題**：簡體中文、繁體中文、English、日本語、한국어、Русский、Deutsch 七種介面語言，淺色 / 深色 / 跟隨系統
- 🛡️ **本機優先**：設定、歷史、貼圖與剪貼簿資料全部保存在本機資料目錄，無需帳號即可使用

| 標註編輯器 | 剪貼簿歷史 |
|------------|--------------|
| ![標註編輯器](./docs/annotation_editor.png) | ![剪貼簿歷史](./docs/clipboard_history.png) |

## 🚀 快速開始

### 取得原始碼

```bash
git clone git@gitee.com:snapcove/SnapCove.git
cd SnapCove
```

### 建置與執行

```bash
# Linux / X11
export CMAKE_PREFIX_PATH=$HOME/Qt/6.5.3/gcc_64
scripts/build-linux.sh
./build/linux-release/bin/SnapCove
```

```powershell
# Windows
.\scripts\build-windows.ps1
.\build\ninja-release\bin\SnapCove.exe
```

```bash
# macOS
export CMAKE_PREFIX_PATH=$HOME/Qt/6.5.3/macos
scripts/build-macos.sh
open build/macos-release-arm64/bin/SnapCove.app
```

OCR 模型已隨倉庫分發；缺失時可執行 `scripts/download-ocr-models.sh`（macOS / Linux）或 `.\scripts\download-ocr-models.ps1`（Windows）重新下載。完整的依賴安裝、打包與平台注意事項見 [README](./README.md) 與[建置指南](./docs/build.md)。

### 常用快速鍵

| 功能 | 預設快速鍵 |
|------|------------|
| 區域截圖 | `Ctrl+Alt+W` |
| 長截圖 | `Ctrl+Alt+L` |
| 截圖翻譯 | `Ctrl+Alt+Y` |
| 文字翻譯視窗 | `Ctrl+Alt+Q` |
| 快速查看剪貼簿歷史 | `` Ctrl+` `` |
| 顯示 / 隱藏全部貼圖 | `Ctrl+Alt+H` |

所有快速鍵均可在設定中修改。

## 🤝 參與貢獻

歡迎提交 Issue 與 Pull Request，也歡迎參與文件、翻譯與測試。參與方式：

1. Fork 本倉庫
2. 建立分支：`git checkout -b feature/<name>`
3. 提交變更：`git commit -m "feat: <描述>"`
4. 推送並發起 Pull Request

提交前請確保 `ctest` 全部通過。如果你有明確想參與的方向（截圖擷取 / 標註編輯 / 螢幕錄影 / 文件 / 測試），也歡迎先透過郵件說明。

## 📮 聯絡我們

- 倉庫：<https://gitee.com/snapcove/SnapCove>
- 信箱：toluckykoi@163.com
- 問題回報：請提交到 Gitee 倉庫 Issue，並附上系統版本、SnapCove 版本與重現步驟

## 📄 開源授權

本專案基於 [Apache License 2.0](./LICENSE) 授權開源。

Copyright © 2026 luckykoi

## 🙏 致謝

- 感謝 [PixPin](https://pixpin.cn/)：SnapCove 的截圖、貼圖、長截圖與螢幕錄影等互動體驗參考了 PixPin，本專案以獨立實作補齊跨平台與功能客製需求。
- 感謝 Ditto：剪貼簿歷史的分組、固定項與快速貼上等設計參考了 Ditto。
