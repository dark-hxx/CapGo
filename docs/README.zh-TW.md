<div align="center">

<img src="../pics/logo.svg" width="96" alt="CapGo 圖示">

# CapGo

**📸 輕量、快速的 Windows 截圖、貼圖與螢幕錄製工具**

[简体中文](../README.md) · [繁體中文](README.zh-TW.md) · [English](README.en.md)

![Windows 10 / 11 x64](https://img.shields.io/badge/Windows-10%20%2F%2011%20x64-1677e5?style=flat-square)
[![MIT](https://img.shields.io/badge/License-MIT-22a06b?style=flat-square)](../LICENSE)

[🧰 功能清單（簡中）](../FEATURES.md) · [📝 更新日誌（簡中）](../CHANGELOG.md) · [📦 Releases](https://github.com/dark-hxx/CapGo/releases)

<img src="../pics/zh/demo-edit.png" alt="框選一塊區域，直接在上面畫圈、箭頭、文字和序號" width="66%">
<br>
<img src="../pics/zh/demo-select.png" alt="截圖前自動辨識滑鼠下的視窗和控制項，放大鏡能看清像素和顏色" width="32.5%"> <img src="../pics/zh/demo-pin.png" alt="把截圖或文字釘在螢幕最上層，滾輪縮放" width="32.5%">
<br>
<img src="../pics/zh/demo-ocr.png" alt="辨識選取範圍裡的文字，表格保持分欄" width="66%">
<br>
<img src="../pics/zh/demo-long.png" alt="捲動頁面，自動拼成一張長截圖" width="66%">

</div>

## ✨ 能做什麼

- **截圖與標註**：區域、視窗和控制項截圖，曲線箭頭、文字、矩形與畫筆馬賽克、螢光筆，支援復原與重做。
- **貼圖與長截圖**：將圖片或文字釘在桌面，捲動拼接長圖；另有取色器、螢幕尺規與十字線。
- **OCR 與翻譯**：系統 OCR 或選用的 PP-OCR 本機辨識，支援表格、隱私遮擋、斜排與直排譯圖、線上和離線翻譯。
- **錄製與自訂**：錄製 MP4 / GIF，支援暫停、音訊與游標設定；提供主題、快捷鍵、帶即時預覽的獨立工具列設定頁和命令列。
- **AI Agent 與 CLI 整合**：`CapGo.com` 提供顯示器/視窗列舉、精準視窗與暫存截圖、自動捲動長截圖、隱私自動打碼、批次圖片標註文字、MP4/GIF 錄製、無頭本機 OCR（含座標框）、剪貼簿讀寫與貼圖管理；偏好設定內建獨立 **AI Agent** 分頁一鍵設定 `PATH` 與安裝 Skill（支援 `.agents`、Claude Code、Cursor、Antigravity、Codex、Grok），亦提供標準 [Agent Skill](../skills/capgo/SKILL.md)。

使用 C11、x86-64 組合語言及 Windows 原生介面，不依賴 C 執行階段。OCR、模型與離線翻譯按需安裝，不影響基本截圖。

## 🚀 開始使用

發布後可從 [Releases](https://github.com/dark-hxx/CapGo/releases) 取得安裝版或免安裝版。啟動後常駐系統匣，按 **F1** 截圖、**F3** 貼圖；**F4** 截圖辨識文字（需可用的系統 OCR 或 PP-OCR）。選取範圍內按 **Enter** 複製、**Ctrl+S** 儲存、**Ctrl+T** 貼圖。

完整功能與快捷鍵見 [功能清單](../FEATURES.md)，翻譯設定見 [使用說明](translation.md)，AI Agent 整合見 [Agent 與命令列指南](agent-cli.md)（簡體中文，支援 `npx skills add dark-hxx/CapGo -g` 安裝 Skill）。從原始碼建置，請先將 MinGW-w64 的 `gcc` 與 `windres` 加入 PATH：

```powershell
.\build.bat
.\build\CapGo.com help
.\build\CapGo.com version
```

## 🙏 來源與授權

CapGo 基於 [MrTangLuyao/sniplite](https://github.com/MrTangLuyao/sniplite) 開發，由原分支 [dark-hxx/sniplite](https://github.com/dark-hxx/sniplite) 遷移，感謝原作者與貢獻者。

目前原始碼採用 [MIT 授權](../LICENSE)，保留原專案著作權聲明。OCR、離線翻譯和模型等第三方元件遵循各自授權，詳見 [OCR](../res/ocr-notice.txt)、[離線翻譯](../res/translate-notice.txt) 與 [段落模型](../res/line2para-license.txt) 聲明。截圖沿用原專案示範，部分介面可能仍顯示原名稱。
