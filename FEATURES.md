# 🧰 CapGo 功能清单

面向 Windows 10 / 11 x64。以下为当前代码已有能力，后续变更见 [更新日志](CHANGELOG.md)。

## 📸 截图与标注

| 功能 | 说明 |
| --- | --- |
| 区域、窗口与控件截图 | 自动探测窗口与 UI 元素，支持手动框选、坐标输入和预设尺寸 |
| 快速截屏 | 直接保存鼠标所在屏幕；支持截图后自动复制、打开即截图与完成后退出 |
| 标注编辑 | 矩形、椭圆、直线、曲线箭头、画笔、文字、序号、聚光灯与荧光笔 |
| 样式调整 | 实心填充、渐变描边、渐变线条、虚线、圆角、自定义颜色与截图取色 |
| 马赛克 | 可框选像素化或高斯模糊，也可在属性栏选择画笔，点按或拖动涂抹，用滚轮调节笔宽；长截图编辑器提供独立的马赛克画笔按钮 |
| 编辑与输出 | 移动、缩放标注，撤销与重做，复制、保存及贴图 |
| 图片复制 | 同时提供 PNG 与 DIB 剪贴板格式，兼容不同应用的图片粘贴 |
| 工具栏定制 | 独立设置页与实时预览，拖动或使用箭头排序，切换主栏 / 折叠 / 停用状态；下次截图生效 |
| 桌面捕获 | 优先 DXGI，必要时回退 GDI；支持多显示器与 DPI 缩放 |

## 📌 贴图与长截图

- 将截图、剪贴板图片或文字固定在桌面上；支持缩放、置顶与统一隐藏 / 显示。
- 新增顶部「贴图架」（默认开启）：鼠标悬停屏幕顶边或按 `Alt+F3` 滑出圆角浮窗卡片架；可将桌面贴图拖至顶边吸附或右键「收到贴图架」、按 `Alt+Shift+F3` 收取剪贴板图片，或开启「截图后自动放入贴图架」。支持顶栏快捷打开目录/清空、卡片悬停大图预览与右上角还原贴图/移除按钮、单击复制、向下直接拖出 PNG 到外部应用及右键保存/OCR（可在 **首选项 → 贴图** 管理）。
- 长截图通过手动滚动实时拼接，回滚可裁掉多截部分，并可复制、保存、贴图或识别文字。

## 🔤 OCR 与隐私截图 · 可选本地模块

- 识别选区、图片中的文字与表格，支持编辑、复制和 Markdown 表格输出。
- 截图、贴图和 CLI 在本地识字。优先使用 PP-OCRv6 Tiny，可在首选项的 OCR 页下载和切换 Small（日文假名）。未安装模块时，普通识字和译图可调用已安装语言包的 Windows OCR。
- 隐私截图辅助识别微信、QQ 聊天中的头像、群昵称与敏感文字，加入可撤销的马赛克标注。
- 改善白底头像、多底色聊天面板，以及图片、贴纸、语音等无 OCR 文字消息旁的头像识别；默认在主工具栏显示隐私截图入口（需 PP-OCR）。
- 隐私遮挡范围可选择命中词或整行，输出前应检查识别结果并按需补遮。

## 🌐 文本与图片翻译

- 独立文本翻译、剪贴板翻译，以及截图、贴图和 OCR 面板入口。
- 内置 Google、B 站 Index、有道翻译、百度翻译和微软翻译（Azure）。后三项可直接选中并保存自己的凭据；另可添加 Chat Completions 或 HTTP JSON 服务。截图只向选定服务发送识别文字。
- PP-OCR 可校正斜排文字并按原角度绘制译文，竖排按列阅读。图片翻译保留 OCR 坐标和原图，支持原图 / 译图切换、复制译文 / 图片、贴图与保存；排版不完整时禁止导出截断译图。
- 离线简繁转换直接使用 Windows 字形映射；其他离线方向使用按需安装的 Bergamot 引擎和语言包。
- 可在 **首选项 → 翻译** 或翻译窗口弹窗管理服务、默认语言与快捷键。原文在手动提交后发送，失败不自动切换服务。
- 服务密钥使用当前 Windows 用户的 DPAPI 加密保存。详细配置见 [翻译说明](docs/translation.md) 和 [段落模型说明](docs/line2para.md)。

## 🎬 录屏

- 选区录制 MP4（H.264）或 GIF，支持倒计时、暂停 / 继续、停止与保存。
- 可设置帧率、输出目录、光标与点击效果；MP4 支持系统音频、麦克风或两者混合，GIF 不包含音频。
- 使用 DXGI / GDI 捕获与 Windows 编码接口，单次录制一个显示器上的区域。

## 📏 取色与测量

- 放大镜取色，单击复制颜色，可切换 HEX / RGB。
- 屏幕标尺显示宽高、距离和角度，支持角度吸附、从中心测量与键盘微调。
- 边缘刻度尺、跟随鼠标的十字线与坐标 / 像素放大镜，可独立开关。

## ⚙️ 首选项与命令行

- 八种界面语言，明亮 / 深色 / 跟随系统主题，托盘常驻与可配置全局快捷键。
- 可设置保存目录、文件命名、自动保存、开机启动、命令行无交互截屏开关，以及全屏或指定程序的快捷键让出规则。
- 支持安装版、便携版与可选 OCR 包；首选项将「关于」与「更新」合并于同一页面，应用更新指向 [CapGo 仓库](https://github.com/dark-hxx/CapGo)。
- 首选项新增独立 **AI Agent** 设置页：支持一键将 `CapGo.com` 加入用户 `PATH`、管理「允许命令行无交互采集」开关，并内置 `SKILL.md` 一键可选安装到 `.agents`、Claude Code、Cursor、Antigravity (`agy`)、Codex 与 Grok 全局目录（不依赖 Node.js）。
- 面向 AI Agent 与脚本的命令行接口：支持全部子命令 `--help`、`--json` 结构化输出、`--once` 用完即退、`--timeout` 等待超时、显示器与可见窗口枚举（`monitors` / `windows`）、窗口/显示器/等比缩放/临时目录截屏（`capture`）、无头本地 OCR 与行坐标输出（`ocr`）、自动隐私打码（`privacy` / `capture --privacy`）、批量图像标注与文字叠加（`annotate`）、同步/异步录屏与 GIF（`record`）、自动滚动长截图（`scroll`）、剪贴板检查与导出（`clipboard`）、贴图生命周期管理（`pin --list` / `--close` / `--pos`）和单次等待取色（`pick --wait`）。
- 命令行自动长截图向固定目标发送滚轮消息，不移动真实鼠标或激活窗口；目标变化、拼接丢失或没有超出首屏的内容时明确失败。部分 UWP / 自绘控件不支持此方式，Skill 不会回退到全局鼠标输入。
- 提供标准 Agent Skill（`skills/capgo/SKILL.md`），可通过 **首选项 → AI Agent** 离线一键安装或 `npx skills add dark-hxx/CapGo -g` 安装；完整接口说明见 [Agent 与命令行指南](docs/agent-cli.md)。

```powershell
.\build\CapGo.com status --json
.\build\CapGo.com windows --json
.\build\CapGo.com capture --window active --temp --max-width 1600 --once --json
.\build\CapGo.com ocr --image shot.png --json
.\build\CapGo.com translate --text "Hello" --to zh-CN --json
```

## ⌨️ 常用默认快捷键

| 按键 | 作用 |
| --- | --- |
| F1 / Shift+F1 | 截图 / 快速截屏 |
| F3 / Shift+F3 | 贴图 / 隐藏或显示全部贴图 |
| Alt+F3 / Alt+Shift+F3 | 显隐贴图架 / 剪贴板图片收至贴图架 |
| F4 / Shift+F4 | 截图识字 / 截图后复制文字（需 OCR） |
| Enter / Ctrl+S / Ctrl+T | 复制 / 保存 / 贴图当前截图 |
| Ctrl+Z / Ctrl+Y | 撤销 / 重做 |
| Ctrl+O / Ctrl+Shift+C | 识别文字 / 直接复制选区文字（需 OCR） |
| Ctrl+Shift+O | 隐私截图（需 PP-OCR） |
| Ctrl+L / Ctrl+R | 长截图 / 输入选区位置与大小 |
| Ctrl+Shift+R / Ctrl+Shift+G | 录制 MP4 / GIF |
| Ctrl+Shift+P | 暂停或继续录屏 |
| Esc | 取消当前操作或结束录屏 |

取色器、屏幕标尺、翻译等也可从托盘或 CLI 打开；可配置动作以首选项实际显示为准。

## 🛠️ 构建与来源

使用 C11、x86-64 汇编与 Win32 / GDI / DXGI / D3D11；保留自定义入口，不链接 C 运行库。准备 MinGW-w64 GCC 与 binutils 后运行 `build.bat`；`pack.bat` 用于打包，OCR 包需要额外准备。

源项目：[MrTangLuyao/sniplite](https://github.com/MrTangLuyao/sniplite)；迁移前分支：[dark-hxx/sniplite](https://github.com/dark-hxx/sniplite)。当前源码使用 [MIT](LICENSE)，可选模型和第三方组件遵循各自许可，详见 `res/` 内的许可与 notice 文件。
