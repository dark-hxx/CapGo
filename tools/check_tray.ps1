$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    New-Item -ItemType Directory -Path build/tray-check -Force | Out-Null
    $flags = @('-Isrc', '-Ires', '-std=c11', '-Os', '-Wall', '-Wextra', '-Wno-unused-parameter',
        '-Wno-missing-field-initializers', '-D_WIN32_WINNT=0x0A00', '-DWINVER=0x0A00',
        '-fno-math-errno', '-ffunction-sections', '-fdata-sections', '-fno-ident')
    $sources = @('src/start.S', 'tools/check_tray.c', 'tools/check_rec_controls.c',
        'src/ov_base.S', 'src/ov_edit.S', 'src/ov_paint.S', 'src/ov_show.S', 'src/ov_input.S',
        'src/present.S', 'src/shot.S', 'src/draw.S', 'src/blur.c', 'src/pin.c', 'src/image.S', 'src/image_clip.c', 'src/config.c',
        'src/ripple.c', 'src/ruler.c', 'src/ruler_win.c', 'src/settings.c', 'src/update.c', 'src/http.c', 'src/translate.c', 'src/translate_providers.c', 'src/translate_config.c', 'src/translate_ui.c', 'src/translate_picture.c', 'src/translate_layout.c', 'src/line2para.c', 'src/translate_offline.c', 'src/module_archive.c', 'src/json.c',
        'src/uninstall.c', 'src/util.c', 'src/ipc.c', 'src/lang.c', 'src/crt.c', 'src/ocr.c', 'src/ocr_system.c',
        'src/ocr_ui.c', 'src/privacy.c', 'src/annotate.c', 'src/ocr_table.c', 'src/ocr_get.c', 'src/scroll.c', 'src/scroll_edit.c', 'src/snap.c',
        'src/rec_av.c', 'src/ov_style.c', 'src/ov_arrow.c', 'src/ov_more.c', 'src/ui_chrome.c', 'src/icons.c',
        'src/shelf/shelf.c', 'src/shelf/shelf_ui.c', 'src/shelf/ole_drag.c')
    & gcc @flags '-Wl,--subsystem,console' -o build/tray-check/check.exe @sources `
        -nostdlib -nostartfiles -e start '-Wl,--gc-sections' -lkernel32 -luser32 -lgdi32 -ldwmapi -limm32 -luuid -lgcc
    if ($LASTEXITCODE -ne 0) { throw 'Tray check compilation failed.' }
    & ./build/tray-check/check.exe
    if ($LASTEXITCODE -ne 0) { throw "Tray checks failed (exit $LASTEXITCODE)." }
} finally {
    Pop-Location
}
