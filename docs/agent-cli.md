# CapGo AI Agent 与命令行使用指南

CapGo 提供轻量、原生、支持结构化 JSON 输出的命令行接口（`CapGo.com`）以及标准化的 Agent Skill（`skills/capgo/SKILL.md`），无需 Node.js、Python 或额外运行时即可让各类 AI Coding Agent（Claude Code、Cursor、Codex CLI、Antigravity、OpenCode、Windsurf、Cline 等）安全调用截图、窗口发现、自动滚动长截图、隐私自动打码、批量图像标注文字、屏幕录制（MP4/GIF）、本地 OCR、剪贴板读取、屏幕贴图与取色能力。

## 安装与配置

### 1. 在 CapGo 设置里一键安装（推荐，无需 Node.js）

打开 **首选项 → AI Agent** 页面（或运行 `CapGo.com settings agent`）：

- **一键添加到 PATH**：点击「添加到 PATH」将 `CapGo.com` 所在目录写入当前用户环境变量 `Path`（新开终端即可直接运行 `CapGo.com`）。
- **可选安装 Agent Skill**：内建打包的 `SKILL.md` 支持一键勾选安装或卸载到以下全局目录（附带独立图标开关与「全部安装 / 更新」）：
  - 通用：`~/.agents/skills/capgo/`
  - Claude Code：`~/.claude/skills/capgo/`
  - Cursor：`~/.cursor/skills/capgo/`
  - Antigravity (`agy`)：`~/.gemini/config/skills/capgo/`
  - Codex：`~/.codex/skills/capgo/`
  - Grok：`~/.grok/skills/capgo/`

### 2. 通过 `npx skills add` 安装

在终端运行：

```bash
npx skills add dark-hxx/CapGo -g
```

也可直接将仓库中的 [skills/capgo/SKILL.md](../skills/capgo/SKILL.md) 复制到对应客户端的 Skills 目录。

> **WSL2 用户**：只要保留 WSL 的 Windows PATH 互操作，即可在 WSL 终端中直接调用 `CapGo.com`，并配合 `wslpath -u` / `wslpath -w` 转换路径。

---

## 隐私与安全开关

在 **首选项 → AI Agent** 中提供了 **「允许命令行无交互采集」** 开关（对应 `CapGo.ini` 中的 `cli_capture=1|0`，默认开启）：

- **开启（默认）**：允许命令行直接执行无交互屏幕采集（`--full`、`--window`、`--rect`，包括 `capture`、`ocr`、`privacy`、`record`、`scroll`）。
- **关闭**：拒绝所有无交互屏幕采集并返回退出码 `8`（`forbidden`），但仍允许需要人工框选的 `--wait` 交互截图、基于已有本地图片文件的离线操作（`ocr --image`、`privacy --image`、`annotate --image`）以及剪贴板/贴图操作。

---

## 命令行参考

所有命令均支持 `--help` / `-h` 即时打印用法并退出（返回码 `0`）；支持 `--json` 输出纯 UTF-8 JSON；非持久化单次操作可加 `--once`（未运行后台时执行完毕自动退出）。

### 退出码

| 退出码 | 常量 | 含义 |
| --- | --- | --- |
| `0` | `EXIT_OK` | 成功 |
| `1` | `EXIT_FAIL` | 执行失败（如窗口不存在/已最小化、OCR 模块缺失、读写失败） |
| `2` | `EXIT_USAGE` | 参数或选项组合无效 |
| `3` | `EXIT_NOT_RUNNING` | `status` / `quit` 时后台未运行 |
| `4` | `EXIT_NOTHING` | 目标为空或不存在（如剪贴板无图/无文字、贴图 ID 不存在） |
| `5` | `EXIT_HOTKEY` | `start` 注册热键被其他程序占用 |
| `6` | `EXIT_CANCELLED` | 用户取消了框选或取色 |
| `7` | `EXIT_TIMEOUT` | `--wait --timeout <秒>` 等待超时 |
| `8` | `EXIT_FORBIDDEN` | 已关闭“允许命令行无交互截屏”开关 |

JSON 失败响应统一格式：

```json
{"ok":false,"code":8,"error":"forbidden","message":"..."}
```

---

### `monitors` — 枚举显示器（无需后台）

```powershell
CapGo.com monitors --json
```

返回：

```json
{
  "ok": true,
  "monitors": [
    {
      "index": 1,
      "name": "\\\\.\\DISPLAY1",
      "x": 0,
      "y": 0,
      "width": 1920,
      "height": 1080,
      "work": {"x": 0, "y": 0, "width": 1920, "height": 1040},
      "scale": 1.00,
      "primary": true
    }
  ]
}
```

### `windows` — 枚举可见窗口（无需后台）

```powershell
CapGo.com windows [--filter <关键词>] [--json]
```

按 Z 序返回可见顶层窗口（自动解析 UWP 应用真实进程名）：

```json
{
  "ok": true,
  "windows": [
    {
      "hwnd": "0x001A0B2C",
      "title": "CapGo - Visual Studio Code",
      "process": "Code.exe",
      "pid": 12345,
      "x": 0,
      "y": 0,
      "width": 1920,
      "height": 1040,
      "active": true,
      "minimized": false
    }
  ]
}
```

### `capture` — 截图

```powershell
CapGo.com capture [--full [--monitor <N>] | --window <hwnd|title|active> | --rect X,Y,W,H | --wait [--timeout <秒>]]
                  [--out <文件或文件夹\> | --temp] [--clip] [--pin] [--max-width <PX>]
                  [--privacy [--privacy-line] [--blur]] [--once] [--json]
```

- `--window`：支持 `active`（当前前台窗口）、十六进制/十进制句柄（如 `0x001A0B2C`），或窗口标题/进程名精确与子串匹配（不区分大小写）。
- `--monitor <N>`：仅与 `--full` 配合，截取指定 1 基编号显示器。
- `--temp`：自动保存至 `%TEMP%\CapGo\cap_*.png` 并在 JSON `"file"` 返回绝对路径。
- `--max-width <PX>`：超过该宽度时按比例高质量缩放（`16`–`16384`），降低多模态模型视觉 token 消耗。
- `--wait [--timeout <1..3600>]`：打开交互框选界面并等待用户确认，支持超时自动关闭。
- `--privacy [--privacy-line] [--blur]`：先截屏并自动识别敏感信息（手机号/邮箱/密钥/聊天头像等）打码后保存（支持整行与高斯模糊，不可与 `--clip`/`--pin` 混用）。

### `ocr` — 本地离线文字识别（需 OCR 模块）

```powershell
CapGo.com ocr [--copy]
CapGo.com ocr (--image <FILE> | --full [--monitor <N>] | --window <TARGET> | --rect X,Y,W,H | --wait [--timeout <秒>])
              [--tab] [--once] [--json]
```

- `--image`：直接对本地图片运行本地 PP-OCRv6 识别（不启动后台进程）。
- `--full` / `--window` / `--rect` / `--wait`：自动截临时图、OCR 识别并清理临时文件。
- `--tab`：表格布局按制表符分列输出。
- `--json` 返回全文与每行文字坐标框：

```json
{
  "ok": true,
  "text": "Hello CapGo",
  "blocks": [
    {"text": "Hello CapGo", "score": 0.99, "row": 0, "x": 12, "y": 8, "width": 140, "height": 24}
  ],
  "width": 800,
  "height": 600,
  "find_ms": 18.2,
  "read_ms": 24.6
}
```

### `clipboard` — 剪贴板检查与导出

```powershell
CapGo.com clipboard [--save <文件或文件夹\> | --temp | --text] [--once] [--json]
```

- 无参数：检测剪贴板内容类型，返回 `{"ok":true,"type":"image"|"text"|"empty"}`。
- `--save` / `--temp`：导出剪贴板图片并返回文件路径与宽高；无图片返回退出码 `4`。
- `--text`：读取剪贴板纯文本；无文本返回退出码 `4`。

### `pin` — 屏幕贴图与生命周期管理

```powershell
CapGo.com pin [<FILE>] [--pos X,Y] [--once] [--json]
CapGo.com pin --list [--json]
CapGo.com pin --close <ID|all> [--json]
```

- 创建贴图返回 `{"ok":true,"id":1,"x":100,"y":100,"width":400,"height":300}`。
- `--list` 列出当前全部贴图及坐标、尺寸、缩放比例和可见状态。
- `--close <ID|all>` 关闭指定编号或全部贴图。

### `pick` — 取色器

```powershell
CapGo.com pick [--wait [--timeout <秒>]] [--once] [--json]
```

带 `--wait` 时进入取色器并等待用户单击一次像素后立即退出，返回：

```json
{"ok":true,"hex":"#1A8CFF","r":26,"g":140,"b":255,"rgb":"26, 140, 255","x":512,"y":384}
```

### `privacy` — 隐私截图与敏感信息打码（需 OCR 模块）

```powershell
CapGo.com privacy (--image <FILE> | --full [--monitor <N>] | --window <TARGET> | --rect X,Y,W,H | --wait [--timeout <S>])
                  [--out <FILE|DIR\> | --temp] [--whole-line] [--blur] [--once] [--json]
```

- `--image` 直接处理本地图片；其余来源自动截临时图打码后输出并清理临时文件。
- `--whole-line` 按整行遮罩；`--blur` 使用高斯模糊代替马赛克方块。
- JSON 返回：`{"ok":true,"path":"...","masks":2,"blur":false,"whole_line":true,"width":540,"height":180,"boxes":[...]}`。

### `annotate` — 批量自动标注与文字叠加（离线可用）

```powershell
CapGo.com annotate --image <FILE> (--spec <FILE> | --ops <JSON> | --stdin) [--out <FILE|DIR\> | --temp] [--json]
```

`spec` 根结构支持操作数组 `[...]` 或 `{"ops": [...]}`。支持 `type` 类型：

| `type` | 常用字段 | 说明 |
| --- | --- | --- |
| `rect` | `x, y, width, height, color, stroke, fill, alpha` | 矩形框或半透明填充框 |
| `ellipse` | `x, y, width, height, color, stroke, alpha` | 椭圆圈注 |
| `line` / `arrow` | `x1, y1, x2, y2, color, stroke` | 直线或箭头 |
| `highlight` / `marker` / `pen` | `points: [[x,y],...]` 或 `x,y,width,height`, `color, stroke, alpha` | 高亮荧光笔 / 自由画笔 |
| `mosaic` / `blur` | `x, y, width, height, block\|radius` | 局部马赛克或高斯模糊 |
| `spot` | `holes: [{x,y,width,height},...]` 或单框 `x,y,width,height` | 聚光灯高亮（其余区域压暗） |
| `number` | `x, y, value, radius, color, text_color` | 自动递增序号圆标 |
| `text` | `x, y, text, font_size, color, bold, bg, bg_alpha, max_width` | 文字标注（支持带背板背景与自动换行） |

### `record` — 屏幕录制 MP4 / GIF（同步与后台会话）

```powershell
# 同步定量录制（音频默认 off）
CapGo.com record [--full [--monitor <N>] | --window <TARGET> | --rect X,Y,W,H]
                 --duration <1..300> [--format mp4|gif] [--fps <5..60>]
                 [--audio off|sys|mic|both] [--cursor | --no-cursor] [--click-fx]
                 [--out <FILE|DIR\> | --temp] [--json]

# 异步分段录制（配合 Agent 操作步骤）
CapGo.com record --start [--full | --window <TARGET> | --rect X,Y,W,H] [--duration <S>] [...] [--json]
CapGo.com record --status [--json]
CapGo.com record --stop [--json]
```

### `scroll` — 自动滚动长截图

```powershell
CapGo.com scroll (--window <TARGET> | --rect X,Y,W,H | --full [--monitor <N>])
                 [--steps <1..500>] [--wheel <-50..50>] [--delay <50..5000>]
                 [--max-height <64..32000>] [--max-width <16..16384>]
                 [--timeout <1..300>] [--scroll-at X,Y] [--out <FILE|DIR\> | --temp] [--json]
```

向首次确定的目标窗口发送有超时限制的 `WM_MOUSEWHEEL` 消息，并按行哈希拼接长图；不移动真实鼠标、不激活窗口，也不回退到 `SendInput`。`--scroll-at` 为截图区域内的屏幕坐标（各轴范围 `-32768..32767`），默认取区域中心，建议显式指定可滚动正文位置。区域最小 `32×32`。

- **窗口后台与非前台支持**：
  - `--window` 通过 `PrintWindow` 离屏抓取目标窗口，并在窗口树内定位滚动控件（`ChildWindowFromPointEx`）：目标窗口**无需保持在前台或不被遮挡**，用户可正常切换到其他窗口继续操作。限制：窗口不能处于最小化状态，位置或尺寸变化/关闭会返回 `1 / scroll_target_changed`；部分 Chromium/Electron 应用在被 **100% 完全遮挡**时会暂停重绘以节能（此时返回 `1 / scroll_no_progress`，露出窗口一角即可恢复）。注意开启 `cli_capture` 后，`--window` 可采集被其他窗口遮挡但未最小化的窗口画面。
  - `--rect` / `--full` 仍采用屏幕采样（根据滚动点锁定窗口）：允许切换前台窗口，但滚动点须保持不被遮挡且目标窗口位置固定；若目标移动、关闭、最小化或滚动点被遮挡则返回 `1 / scroll_target_changed`。不要通过抢焦点或全局输入来绕过失败。
- **支持范围**：部分 UWP / 自绘控件不接受滚轮消息。消息发送失败返回 `1 / scroll_input_failed`；目标未响应、已在边界、因完全遮挡暂停重绘或未拼出超出首屏的内容时返回 `1 / scroll_no_progress`，不将一张首屏图报成长截图成功。
- **拼接失败**：一旦丢失对齐，返回 `1 / scroll_lost`。这些失败均为 `ok:false`，不保存不完整长图，也不自动重试。
- 成功 JSON 保留 `path`、`width`、`height`、`steps`、`stop_reason` 和 `lost:false`。连续三步没有位置变化时停止；`stop_reason` 可为 `bottom_reached` / `max_steps` / `max_height` / `timeout`。因步数、高度或时间上限结束只表示得到有界长图，不保证截完整页。
- **Skill 使用限制**：只有用户明确要求自动滚动 / 长截图时才调用；普通截图、OCR 或检查已有附件不应触发滚动。旧版实现会移动真实光标并注入全局滚轮，未确认已更新到非全局输入实现时不要自动调用。

### `status` — 状态检查

```powershell
CapGo.com status [--json]
```

无论后台是否运行均返回 `version`、`ocr_installed`、`cli_capture` 与 `exe` 路径；未运行时返回退出码 `3` 且 `"running":false`。
