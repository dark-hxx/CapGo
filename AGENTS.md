# 仓库开发约定

本文件适用于整个仓库。目标是保持 CapGo 的轻量、低延迟、Windows 原生体验，以及本分支已有功能。修改前以当前源码、`build.bat` 和相关头文件为准；架构或流程变化时同步维护本文。

## 版本与变更记录

- 每次修改代码、资源、构建、配置或文档，都必须明确归属版本并同步更新根目录 `CHANGELOG.md`。用户提供版本号时使用该版本号；未提供时统一记录在 `TEMP` 下，不为记录版本反复询问，也不自行推定正式版本。
- `CHANGELOG.md` 按版本分节，新版本在前，`TEMP` 固定置顶；不记录日期。变更用简短中文概括用户可感知的新增、修复或调整；同一事项合并，避免逐文件罗列、流水账及未经验证的结论。
- 收尾回复注明本次归属版本或 `TEMP`。`TEMP` 仅表示待归档变更，不写入程序版本、资源版本或发布 tag；用户明确指定正式版本后，将本次待发布条目归入该版本，再同步程序与资源版本。
- 功能新增、删除或交互变化时同步维护 `FEATURES.md`；README 保持简洁，保留基本介绍、截图、入口链接与来源署名，详细使用说明放入功能清单或 `docs/`。
- README 仅维护根目录 `README.md`（默认简体中文）、`docs/README.zh-TW.md`（繁体中文）与 `docs/README.en.md`（英文），保持内容与链接对应，不额外维护其它语言或重复的简中 README。应用界面仍保留原有八种语言。

## 项目架构

CapGo 面向 Windows 10/11 x64，使用 C11 和 x86-64 汇编，直接调用 Win32、GDI、DXGI/D3D11 等系统接口。不链接 C 运行库；OCR 是可选的本地模块。

### 程序入口与进程边界

- `src/start.S`：三个程序共享的自定义入口 `start`，根据编译宏调用 `wWinMain` 或 `wmain`。
- `src/main.c` → `build/CapGo.exe`：托盘常驻进程，管理热键、截图、贴图、命令分发及生命周期；同一程序还提供设置、保存对话框、OCR、录屏、更新和卸载等辅助进程模式。
- `src/cli.c` → `build/CapGo.com`：控制台前端，按需启动常驻进程，通过 `src/ipc.c` 的 `WM_COPYDATA` 协议发送命令和接收结果。协议、退出码和公共声明见 `src/common.h`。
- `src/setup.c` → `build/CapGo_win_setup_amd64.exe`：安装程序，将前两个构建产物作为资源嵌入，因此必须最后构建。

### 功能模块

| 模块 | 主要文件及职责 |
| --- | --- |
| 桌面捕获 | `shot.S` / `shot.h`：多显示器截图，优先 DXGI，必要时回退 GDI；`snap.c`：窗口与 UI Automation 元素探测 |
| 截图覆盖层 | `ov_base.S`：状态、基础对象及标注渲染；`ov_input.S`：窗口消息、键鼠输入；`ov_edit.S`：标注编辑、文字、撤销与重做；`ov_show.S`：显示、状态切换和输出；`ov_paint.S`：工具栏、布局、命中检测和重绘 |
| 合成与绘图 | `present.S`：GPU 合成与呈现；`draw.S` / `draw.h`：软件光栅绘制；`blur.c`：马赛克的高斯模糊样式；`ov_style.c`：图形样式、填充和取色；`ov_arrow.c`：三次贝塞尔箭头的控制点、绘制和命中检测；`icons.c`：图标绘制 |
| 图片与贴图 | `image.S` / `image.h`：图片编解码、剪贴板、保存对话框；`image_clip.c`：剪贴板 PNG 内存编码；`pin.c`：贴图窗口 |
| 扩展工具 | `scroll.c`：滚动拼接长截图；`ruler.c` / `ruler_win.c`：测量、边缘刻度尺和十字线 |
| OCR | `ocr.c`：PP-OCRv6 Tiny / Small 本地推理与方向校正；`ocr_system.c`：辅助进程内的 Windows OCR 探测与识别；`ocr_ui.c`：交互；`ocr_table.c`：表格输出；`privacy.c`：微信、QQ 聊天头像、群昵称和敏感文本区域识别。隐私截图由 OCR 辅助进程返回当前选区的矩形，覆盖层将其加入马赛克标注与撤销历史；`ocr_get.c`：模块下载、校验和解包；`ort.h`：所需 ONNX Runtime C 接口声明 |
| 翻译 | `translate.c` / `translate.h`：在线请求与适配器；`translate_providers.c`：Azure / 有道 / 百度正式接口、Index 并发调度；`translate_config.c`：服务配置、DPAPI 凭据；`translate_ui.c`：辅助进程内的文本对照窗口（服务管理复用 `settings_translate_manage`）；`translate_cli.c`：控制台翻译、UTF-8 输入及图片 OCR 辅助进程；`translate_layout.c`：OCR 快照、译图分组与方向排版；`translate_picture.c`：译图预览及导出交互；`line2para.c` / `line2para_style.inc`：原图与 OCR 行框的本地段落分组；`translate_offline.c`：可选原生引擎的下载、校验和子进程推理 |
| 模块校验 | `module_archive.c` / `module_archive.h`：OCR 与离线翻译共用的 SHA-256、受限 DEFLATE 解码；离线版本清单在 `translate_engine.inc`、`translate_models.inc` |
| 网络与 JSON | `http.c` / `http.h`：按需加载 WinHTTP，供更新、下载和翻译使用；翻译请求异步取消、限制响应体并禁止自动重定向；`json.c` / `json.h`：受限 JSON 解析、JSON Pointer 和模板字符串替换 |
| 录屏 | `rec.c`：区域准备、倒计时及控制界面；`rec_av.c`：DXGI/GDI 捕获、MP4/GIF 编码、可选 WASAPI 音频及光标/点击效果 |
| 配置与语言 | `config.c` / `config.h`：INI 配置；`settings.c`：首选项行为，`preferences_pages.inc` / `preferences_style.inc`：十一页布局与主题绘制，`ripple.c` / `ripple.h`：按钮动画；`lang.c` / `lang.h` / `lang.inc` / `lang_text.h`：八语言文案及 C、汇编访问接口 |
| 公共基础 | `common.h` / `util.c`：内存、字符串、参数、几何、图像及系统工具；`crt.c`：程序实际需要的少量 C 库函数实现 |
| 安装与更新 | `setup.c`、`install.h`、`update.c`、`uninstall.c`；资源定义在 `res/` |

上表未带目录的源码均位于 `src/`。`docs/` 保存各语言说明及上游同步记录，`pics/` 保存展示图片；`tools/` 保存开发工具和可复现检查；`build/` 为忽略的构建、打包及检查产物目录。

## 语言与依赖限制

- 应用代码使用 **C11 + GNU as x86-64 汇编**；`.S` 经 GCC 预处理，采用 Intel 语法。保持现有技术栈，不为普通功能引入 C++、Rust、托管运行时、Web UI 或大型框架。
- 默认使用 MinGW-w64 GCC/binutils（例如 w64devkit），以 `build.bat` 中的编译和链接选项为准。保留 `-nostdlib`、`-nostartfiles` 和自定义入口；不得用链接 CRT 的方式绕过编译或链接问题。
- C 代码可使用现有标准头文件和 `crt.c` 已实现的函数，但不能假设完整标准库可用。新增库调用前确认实现和链接来源；堆内存优先使用 `mem_alloc`、`mem_grow`、`mem_free`。
- Python 仅用于开发期生成工具（如 `tools/gen_icons.py`）；PowerShell 和批处理用于构建、检查及打包。开发工具不得成为程序运行时依赖。
- 系统能力沿用现有按需加载和辅助进程机制。OCR 的 ONNX Runtime、模型及其运行库属于可选模块，不得变成基础截图功能的启动前提。
- 默认用简体中文沟通和编写新增仓库规范；源码标识符、API 名称使用英文，源码注释遵循现有英文风格。README 维护简中、繁中、英文三个版本，不进行无关翻译或全仓格式改写。
- 文本文件保持 UTF-8，保留既有换行风格。Windows 路径和内部文本使用 `WCHAR` / UTF-16 及 `W` 系列 API；CLI 控制台输出保持 Unicode，重定向到文件或管道时保持 UTF-8。

## 复用与模块边界

1. **先找已有实现，再新增。** 修改前检查相邻模块及头文件，优先复用内存、`Str`、矩形、图像、配置、语言、命令行转义和 IPC 工具。避免复制一套截图、保存、剪贴板或进程启动逻辑。
2. 共性行为放在最贴近领域的模块中，通过对应头文件暴露最小接口；模块内部函数使用 `static`。只将确实跨模块共享的基础声明放入 `common.h`，不要把它变成所有功能的入口集合。
3. 只有在多个调用点语义一致时才提取共享实现，保持错误处理、内存所有权及性能要求清晰；不为假设中的未来需求增加通用框架。
4. GUI、热键和 CLI 的同一动作应复用现有功能入口。命令变更同时检查 `cli.c`、`main.c`、IPC 约定、帮助文本和相关文档，保持退出码、JSON 输出及等待/取消语义兼容。
5. 现有 SVG 图标由 `tools/gen_icons.py` 生成 `src/icons_data.h`，枚举定义见 `draw.h`。修改图标应更新生成源并重新生成，保持枚举顺序及许可证说明，不只手改生成结果。
   应用 Logo 单独使用 `pics/logo.svg`，运行 `python tools/gen_app_icon.py` 生成 `pics/icon.png` 与 `res/CapGo.ico`（开发期需 Pillow 与 resvg-py，依赖见脚本）。README 引用 SVG，窗口、托盘和安装程序共用 ICO；修改时同步保留源文件与生成结果，不为此增加运行时或完整构建依赖。
6. 沿用 C 代码的四空格缩进、`snake_case` 函数名和头文件声明方式，局部修改遵循周边风格，不顺带重命名或重新格式化无关代码。

## 适度防御，保持直接

- 校验集中在真实边界：用户输入、文件/网络数据、IPC 消息和可能失败的系统 API。内部调用遵守已明确的接口约定，不逐层重复判空、检查范围或补默认值。
- 新增防御分支应有具体依据：可达的失败路径、API 契约或可复现问题。不为假设中的异常状态堆叠兜底、重试、兼容层和配置开关。
- 内部不变量被破坏时修复调用方或状态流转，不用静默返回、吞错或自动修正掩盖缺陷。确需回退时复用现有路径，并保留清晰的失败结果。
- 验证围绕本次行为和实际风险展开；简单、可逆的改动不添加形式化测试，不为无关场景扩展检查清单。

## C 与汇编协作规则

- 遵守 `src/asm.inc` 的 Windows x64 ABI：调用前栈 16 字节对齐、预留 32 字节 shadow space、正确保存非易失寄存器，并考虑结构体传参与隐藏返回指针。
- 汇编函数使用现有 `FUNC` / `SFUNC`、序言宏及 `.seh_*` 展开约定；性能路径已有的 `HFUNC` 布局有测量依据，不随意改变。函数体内保持稳定栈帧；栈帧小于 4 KB，大缓冲区放到堆上。
- `src/ov_layout.inc` 是覆盖层和捕获结构的共享偏移/大小约定。变更 `Shot`、`Tile`、标注或覆盖层状态时，同步对应 C 结构、汇编偏移、大小、常量及全部访问位置；对 C 可见的共享结构保留或补充有意义的 `_Static_assert(sizeof/offsetof)`。
- 不在多个文件中新增同义的偏移或工具编号。标注工具编号由 `src/annotation_tools.h` 供 C 与汇编共享。每次截图开始时按配置生成工具栏，绘制和命中检测使用同一顺序，快捷键按工具编号和启用状态处理。修改标注工具、按钮或状态时检查布局、输入、命中检测、绘制、撤销重做和输出路径。
- 区分屏幕坐标、虚拟桌面相对坐标、窗口坐标和像素坐标；遵循现有半开矩形约定。区分以像素计的 `stride` 和以字节计的 `pitch`，处理多屏负坐标及不同 DPI。
- 保持捕获、合成和显示的先后顺序，避免覆盖层进入截图、首帧闪烁或回退路径失效。修改鼠标移动、重绘和截图启动路径时，关注额外分配、全屏重绘及耗时变化。

## 文案、资源与配置

- 面向用户的新增文本集中放入 `src/lang_text.h`，按既有顺序提供简中、繁中、英文、日文、韩文、法文、德文、西文八列；各语言格式占位符的类型和顺序必须一致。
- C 使用 `T(name)`，汇编使用 `lang.inc` 的 `TR` 宏；不要硬编码已可翻译的文案，也不要长期缓存语言切换前的文本指针。注意 `CONSOLE`、`SETUP` 和主程序的条件编译分区。
- 新配置同时更新默认值、读取、写入、设置界面及需要的帮助说明，保持旧 INI 可用。不要让测试或验证意外覆盖用户的真实配置。
- 翻译服务保存在独立 `translate.ini`，密钥使用当前用户 DPAPI，不写入命令行或日志。GUI 请求只在辅助进程内执行，CLI 数据请求在控制台进程内执行，均不阻塞常驻进程；不自动跨服务回退。离线引擎只在专用子进程加载，原文通过继承共享内存传递；模型固定版本、大小与 SHA-256，放在可选 `translate-offline/` 中，不随基础安装包发布。译图贴图通过 `IPC_PIN` 的受限像素消息交给主进程，不写剪贴板或临时图片文件；验证尺寸、字节数与 256 MiB 消息上限。图片翻译保留 OCR 坐标和原图快照，无法完整排版时禁止导出截断译图。修改 HTTP 共性实现时同时检查更新与 OCR 下载的重定向和状态码语义。
- 资源 ID 统一维护于 `res/resource.h` 并与 `.rc` 文件一致。功能或快捷键变化时同步功能清单及相关 README；简中、繁中、英文 README 保持对应关系，避免静默遗漏翻译。

## 开发与验证流程

1. **确认工作区。** 先运行 `git status --short`，识别用户已有改动。只修改任务所需文件，不撤销、覆盖或提交无关改动。
2. **定位路径。** 阅读相关接口并追踪实际调用者，确认是否跨 GUI/CLI、辅助进程或 C/汇编边界。没有索引时使用 `rg`；不要为了定位代码擅自创建索引。
3. **实施最小完整修改。** 同步必要接口、布局、语言、配置和文档；新增 `.c` / `.S` 文件必须加入 `build.bat` 对应程序的源文件列表及受影响检查脚本。
4. **按影响验证。** 仅文档变更检查内容、路径和差异即可；源码、汇编、资源或构建变更运行完整构建，再执行与改动有关的自动或手动检查。检查返回码，不能只看是否生成了文件。
5. **交付结果。** 检查本次差异及空白错误，说明行为变化、实际执行的验证和未覆盖部分。环境不足时明确说明，不宣称通过未执行的检查。

从仓库根目录使用 PowerShell：

```powershell
# 前提：MinGW-w64 的 gcc、windres 在 PATH 中；同时构建主程序、CLI 和安装程序。
.\build.bat

# CLI 基础检查：显式指定 .com，避免误启动 GUI。
.\build\CapGo.com help
.\build\CapGo.com version

# 图片剪贴板兼容与失败路径检查；使用独立窗口站，不操作用户剪贴板。
.\tools\check_clipboard.ps1

# 修改录屏捕获、GDI 回退或资源释放后执行；会录制短桌面片段到 build/。
.\tools\check_rec_fallback.ps1

# 首选项布局、设置保存与托盘菜单/录制控制；隔离配置，不操作正在运行的用户实例。
.\tools\check_translation.ps1  # 本地协议、并发顺序与译图布局样例
.\tools\check_preferences.ps1
.\tools\check_tray.ps1

# 交付前检查空白错误；已有工作区改动需与本次改动分别审阅。
git diff --check
```

- 当前没有覆盖所有模块的统一测试入口。`tools/check_rec_fallback.ps1` 是已跟踪的录屏检查，不代表全部功能验证。
- 首选项检查覆盖八种语言、明暗主题、安装/便携模式、多种页宽及保存失败；托盘检查覆盖菜单结构和录制控制消息，均不采集桌面。构建后的 `build/preferences-check/check.exe --render` 可输出自身窗口的 BMP 到同目录，`--preview` 可打开隔离的首选项预览。实际多显示器 DPI 切换仍需人工验证。
- `tests/` 当前被 `.gitignore` 忽略，是本地历史检查目录；不能依赖其中的脚本在干净检出时存在。需要长期维护的回归检查放入已跟踪的目录（如 `tools/`）；若要改为正式测试目录，应显式调整忽略规则及构建入口。
- 截图或绘图改动按影响检查框选、标注、撤销重做、复制/保存/贴图、DXGI/GDI、多显示器及 DPI；文案改动检查语言切换和布局；录屏改动检查格式、暂停恢复、停止保存及受影响的音频/光标开关。
- 修改资源生命周期时，按实际获取顺序处理失败和取消，配对释放已取得的资源，遵守 `Img`、剪贴板及接口的所有权约定。
- 不提交 `build/`、本地 INI、录屏、下载模型或临时二进制；需要更新已跟踪的生成文件时，提交生成源和结果。

## 打包、发布与上游同步

- `build.bat` 为唯一现有完整构建入口；`pack.bat` 在构建完成后生成 `build/dist/` 发布包。默认打包需预备 `build/ocr/` 中的模块文件；`pack.bat /published-ocr` 复用 `build/CapGo_ocr.zip` 与 `build/CapGo_ocr_runtime.zip`，仍检查发布大小。带 OCR 的便携版额外携带经 SHA-256 校验的 line2para 权重，放在原版 OCR ZIP 之前；其它构建按需获取，离线译图只读本地或包内权重。
- OCR 包变更须同步检查 `ocr_get.c` 的模块 tag、大小、文件白名单与哈希及相关许可证，不能仅更换下载地址或跳过校验。
- 发布版本同步更新 `src/common.h` 的 `CAPGO_VERSION`，`res/CapGo.rc`、`res/setup.rc` 的数字及字符串版本，以及 `res/CapGo.manifest`、`res/cli.manifest` 中应用自身的 `assemblyIdentity` 版本；tag 使用 `vMAJOR.MINOR.PATCH`。安装包固定名称被更新器依赖，不随意修改。
- `.github/workflows/release.yml` 在版本 tag 推送时校验、构建、打包并发布。普通开发不要自动升级版本、创建/推送 tag 或触发发布；仅在用户要求发布时执行。
- 上游补丁按 `docs/upstream-sync.md` 选择性集成：先确认问题在本分支存在，独立补丁使用 `git cherry-pick -x`，适配移植记录完整来源提交。保留本地录屏、图标、编辑和标尺等功能，不整文件覆盖或整分支合并来代替适配。
- `origin` 指向 `https://github.com/dark-hxx/CapGo.git`。如需同步原项目，可配置只读 `upstream` remote（禁用自动拉取 tag `--no-tags`、push 设为 `no_push`）并维护 `upstream-main`（严格跟踪 `upstream/main`，不在其上直接提交本地改动）。`main` 为 CapGo 主干与发布源，`feat/*` / `fix/*` 与 `sync/upstream-*` 基于 `main`；仅向上游提交通用 PR 时从 `upstream-main` 切出 `pr/*` 分支并迁移对应修改。独立仓库没有旧提交祖先时，手动适配补丁并记录完整来源，不假设旧提交可直接 cherry-pick。

<!-- CODEGRAPH_START -->
## CodeGraph

In repositories indexed by CodeGraph (a `.codegraph/` directory exists at the repo root), reach for it BEFORE grep/find or reading files when you need to understand or locate code:

- **MCP tool** (when available): `codegraph_explore` answers most code questions in one call — the relevant symbols' verbatim source plus the call paths between them, including dynamic-dispatch hops grep can't follow. Name a file or symbol in the query to read its current line-numbered source. If it's listed but deferred, load it by name via tool search.
- **Shell** (always works): `codegraph explore "<symbol names or question>"` prints the same output.

If there is no `.codegraph/` directory, skip CodeGraph entirely — indexing is the user's decision.
<!-- CODEGRAPH_END -->
