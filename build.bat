@echo off
rem Build CapGo: x86-64 assembly where speed matters (capture, composition, drawing,
rem the capture overlay, images: src\*.S, GNU as through gcc) and C for the rest
rem (src\*.c). No C runtime: src\crt.c has the few library functions the C uses.
rem Each program carries its texts in every language (src\lang.c, src\lang_text.h).
rem Needs MinGW-w64 binutils and gcc on PATH (e.g. w64devkit). Output goes to build\.
setlocal
cd /d "%~dp0"
where gcc >nul 2>nul || (echo gcc not found: put MinGW-w64 ^(e.g. w64devkit^) on PATH & exit /b 1)
if not exist build mkdir build

rem src\start.S is the entry point (start); every program links only what it uses.
set CF=-Isrc -Ires -std=c11 -Os -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers ^
 -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -fno-math-errno -ffunction-sections -fdata-sections -fno-ident
set LDFLAGS=-nostdlib -nostartfiles -e start -s -Wl,--gc-sections -Wl,--nxcompat -Wl,--dynamicbase ^
 -Wl,--high-entropy-va

windres --input-format=rc -O coff -I res res\CapGo.rc build\CapGo.res || exit /b 1
windres --input-format=rc -O coff -I res -DCAPGO_CLI res\CapGo.rc build\cli.res || exit /b 1

gcc %CF% -Wl,--subsystem,windows -o build\CapGo.exe src\start.S src\main.c src\ov_base.S src\ov_edit.S ^
 src\ov_paint.S src\ov_show.S src\ov_input.S src\present.S src\shot.S src\draw.S src\blur.c src\pin.c src\image.S src\image_clip.c ^
 src\config.c src\ripple.c src\ruler.c src\ruler_win.c src\settings.c src\update.c src\http.c src\uninstall.c src\util.c src\ipc.c src\lang.c src\crt.c ^
 src\translate.c src\translate_providers.c src\translate_config.c src\translate_ui.c src\translate_picture.c src\translate_layout.c src\line2para.c src\translate_offline.c src\module_archive.c src\json.c ^
 src\ocr.c src\ocr_system.c src\ocr_ui.c src\privacy.c src\annotate.c src\ocr_table.c src\ocr_get.c src\scroll.c src\scroll_edit.c src\snap.c src\rec.c src\rec_av.c src\ov_style.c src\ov_arrow.c src\ov_more.c src\ui_chrome.c src\icons.c ^
 src\shelf\shelf.c src\shelf\shelf_ui.c src\shelf\ole_drag.c build\CapGo.res ^
 %LDFLAGS% -lkernel32 -luser32 -lgdi32 -ldwmapi -limm32 -luuid -lgcc || exit /b 1
gcc %CF% -DCONSOLE -Wl,--subsystem,console -o build\CapGo.com src\start.S src\cli.c src\update.c src\http.c src\util.c ^
 src\ipc.c src\lang.c src\crt.c src\translate_cli.c src\translate.c src\translate_providers.c src\translate_config.c src\translate_offline.c src\module_archive.c src\json.c build\cli.res %LDFLAGS% -lkernel32 -luser32 -lgdi32 -lgcc || exit /b 1

rem The installer carries both files above as resources, so it is built last.
windres --input-format=rc -O coff -I res -I build res\setup.rc build\setup.res || exit /b 1
gcc %CF% -DSETUP -Wl,--subsystem,windows -o build\CapGo_win_setup_amd64.exe src\start.S src\setup.c ^
 src\util.c src\lang.c src\crt.c build\setup.res %LDFLAGS% -lkernel32 -luser32 -lgdi32 -lole32 -lshell32 -ladvapi32 -luuid -lgcc ^
 || exit /b 1

for %%f in (build\CapGo.exe build\CapGo.com build\CapGo_win_setup_amd64.exe) do echo %%~nxf  %%~zf bytes
