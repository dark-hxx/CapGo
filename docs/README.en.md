<div align="center">

<img src="../pics/logo.svg" width="96" alt="CapGo icon">

# CapGo

**📸 A lightweight Windows tool for screenshots, pins and screen recording**

[简体中文](../README.md) · [繁體中文](README.zh-TW.md) · [English](README.en.md)

![Windows 10 / 11 x64](https://img.shields.io/badge/Windows-10%20%2F%2011%20x64-1677e5?style=flat-square)
[![MIT](https://img.shields.io/badge/License-MIT-22a06b?style=flat-square)](../LICENSE)

[🧰 Features (简体中文)](../FEATURES.md) · [📝 Changelog (简体中文)](../CHANGELOG.md) · [📦 Releases](https://github.com/dark-hxx/CapGo/releases)

<img src="../pics/demo-edit.png" alt="Select an area and draw circles, arrows, text and numbers right on it" width="66%">
<br>
<img src="../pics/demo-select.png" alt="Before a capture, the window or control under the mouse is found for you; the magnifier shows pixels and colors" width="32.5%"> <img src="../pics/demo-pin.png" alt="Pin a screenshot or text on top of the screen; the wheel zooms" width="32.5%">
<br>
<img src="../pics/demo-ocr.png" alt="Read the text of what you select; a table keeps its columns" width="66%">
<br>
<img src="../pics/demo-long.png" alt="Scroll a page and it is stitched into one long screenshot" width="66%">

</div>

## ✨ Features

- **Capture and annotate** areas, windows and controls with curved arrows, text, rectangular or brush-applied pixelation, and highlights, plus undo / redo.
- **Pin and scroll**: keep images or text on top, stitch scrolling captures, pick colors and measure with rulers or crosshairs.
- **OCR and translation**: local recognition with Windows OCR or optional PP-OCR, table extraction, privacy masking, angled and vertical image translation, and online or offline translation.
- **Record and customize**: MP4 / GIF with pause, audio and cursor settings, themes, hotkeys, a dedicated toolbar settings page with live preview, and a command-line interface.
- **AI Agent & CLI integration**: `CapGo.com` offers monitor/window listing, targeted window and temporary captures, auto-scroll long capture, automatic privacy redaction, batch image annotation & text overlays, MP4/GIF recording, headless local OCR with bounding boxes, clipboard read/export, pin lifecycle control, and a dedicated **AI Agent** settings page with one-click `PATH` setup and bundled Skill installation (`.agents`, Claude Code, Cursor, Antigravity, Codex, Grok), plus a standard [Agent Skill](../skills/capgo/SKILL.md).

Built with C11, x86-64 assembly and native Windows APIs, without the C runtime. OCR and offline translation components are optional.

## 🚀 Get started

Once published, installers and portable builds will be available on [Releases](https://github.com/dark-hxx/CapGo/releases). The app runs in the system tray. Press **F1** to capture, **F3** to pin, or **F4** for OCR (requires Windows OCR or PP-OCR). Within a selection, **Enter** copies, **Ctrl+S** saves and **Ctrl+T** pins.

See the [feature list](../FEATURES.md), [translation guide](translation.md), and [Agent & CLI guide](agent-cli.md) (Simplified Chinese; install the skill with `npx skills add dark-hxx/CapGo -g`). To build, put MinGW-w64 `gcc` and `windres` on PATH and run:

```powershell
.\build.bat
.\build\CapGo.com help
.\build\CapGo.com version
```

## 🙏 Credits and license

CapGo is based on [MrTangLuyao/sniplite](https://github.com/MrTangLuyao/sniplite), migrated from [dark-hxx/sniplite](https://github.com/dark-hxx/sniplite). Thanks to the original author and contributors.

The current source code is licensed under [MIT](../LICENSE), with original copyright notices retained. Third-party OCR, offline translation and models have their own licenses: see the [OCR](../res/ocr-notice.txt), [offline translation](../res/translate-notice.txt) and [paragraph model](../res/line2para-license.txt) notices. Existing screenshots are retained and may show the original name.
