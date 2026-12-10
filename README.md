<div align="center">

<img src="pics/logo.svg" width="96" alt="CapGo 图标">

# CapGo

**📸 轻量、快速的 Windows 截图、贴图与录屏工具**

[简体中文](README.md) · [繁體中文](docs/README.zh-TW.md) · [English](docs/README.en.md)

![Windows 10 / 11 x64](https://img.shields.io/badge/Windows-10%20%2F%2011%20x64-1677e5?style=flat-square)
[![MIT](https://img.shields.io/badge/License-MIT-22a06b?style=flat-square)](LICENSE)

[🧰 功能清单](FEATURES.md) · [📝 更新日志](CHANGELOG.md) · [📦 Releases](https://github.com/dark-hxx/CapGo/releases)

<img src="pics/zh/demo-edit.png" alt="框选一块区域，直接在上面画圈、箭头、文字和序号" width="66%">
<br>
<img src="pics/zh/demo-select.png" alt="截图前自动识别鼠标下的窗口和控件，放大镜能看清像素和颜色" width="32.5%"> <img src="pics/zh/demo-pin.png" alt="把截图或文字钉在屏幕最上层，滚轮缩放" width="32.5%">
<br>
<img src="pics/zh/demo-ocr.png" alt="识别选区里的文字，表格保持分列" width="66%">
<br>
<img src="pics/zh/demo-long.png" alt="滚动页面，自动拼成一张长截图" width="66%">

</div>

## ✨ 能做什么

- **截图与标注**：区域、窗口和控件截图，曲线箭头、文字、矩形与画笔马赛克、荧光笔，支持撤销与重做。
- **贴图与长截图**：把图片或文字钉在桌面，滚动拼接长图；另有取色器、屏幕标尺与十字线。
- **OCR 与翻译**：系统 OCR 或可选 PP-OCR 本地识字，支持表格、隐私遮挡、斜排与竖排译图、在线和离线翻译。
- **录屏与自定义**：录制 MP4 / GIF，支持暂停、音频与光标设置；提供主题、快捷键、带实时预览的独立工具栏设置页和命令行。
- **AI Agent 与 CLI 集成**：`CapGo.com` 提供显示器/窗口枚举、精准窗口与临时截图、自动滚动长截图、隐私自动打码、批量图像标注文字、MP4/GIF 录制、无头本地 OCR（含坐标框）、剪贴板读写与贴图管理；设置内置独立 **AI Agent** 页一键配置 `PATH` 与 Skill（支持 `.agents`、Claude Code、Cursor、Antigravity、Codex、Grok），也提供标准 [Agent Skill](skills/capgo/SKILL.md)。

使用 C11、x86-64 汇编和 Windows 原生接口，不依赖 C 运行库。OCR、模型与离线翻译按需安装，不影响基础截图。

## 🚀 开始使用

发布后可从 [Releases](https://github.com/dark-hxx/CapGo/releases) 获取安装版或便携版。启动后驻留系统托盘，按 **F1** 截图、**F3** 贴图；**F4** 截图识字（需可用的系统 OCR 或 PP-OCR）。选区内按 **Enter** 复制、**Ctrl+S** 保存、**Ctrl+T** 贴图。

更多功能、快捷键和构建说明见 [功能清单](FEATURES.md)，翻译配置见 [使用说明](docs/translation.md)，AI Agent 接入见 [Agent 与命令行指南](docs/agent-cli.md)（支持 `npx skills add dark-hxx/CapGo -g` 安装 Skill）。

从源码构建需在 PATH 中准备 MinGW-w64 的 `gcc` 与 `windres`：

```powershell
.\build.bat
.\build\CapGo.com help
.\build\CapGo.com version
```

## 🙏 来源与许可

CapGo 基于 [MrTangLuyao/sniplite](https://github.com/MrTangLuyao/sniplite) 开发，由原分支 [dark-hxx/sniplite](https://github.com/dark-hxx/sniplite) 迁移，感谢原作者及贡献者。

当前仓库源码采用 [MIT 许可证](LICENSE)，保留原项目版权声明。OCR、离线翻译和模型等第三方组件遵循各自许可，相关声明见 [OCR](res/ocr-notice.txt)、[离线翻译](res/translate-notice.txt) 和 [段落模型](res/line2para-license.txt)。截图沿用原项目演示，部分界面可能仍显示原名称。
