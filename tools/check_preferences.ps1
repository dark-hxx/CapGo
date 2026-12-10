$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    New-Item -ItemType Directory -Path build/preferences-check -Force | Out-Null
    $flags = @('-Isrc', '-Ires', '-std=c11', '-Os', '-Wall', '-Wextra', '-Wno-unused-parameter',
        '-Wno-missing-field-initializers', '-D_WIN32_WINNT=0x0A00', '-DWINVER=0x0A00',
        '-fno-math-errno', '-ffunction-sections', '-fdata-sections', '-fno-ident')
    & windres --input-format=rc -O coff -I res res/CapGo.rc build/preferences-check/app.res
    if ($LASTEXITCODE -ne 0) { throw 'Preferences resources failed.' }
    & gcc @flags '-Wl,--subsystem,console' -o build/preferences-check/check.exe `
        src/start.S tools/check_preferences.c src/config.c src/ripple.c src/lang.c src/util.c src/ipc.c `
        src/update.c src/http.c src/translate.c src/translate_providers.c src/translate_config.c src/translate_ui.c src/translate_offline.c src/module_archive.c src/json.c src/ocr_get.c src/ocr.c src/draw.S src/icons.c src/crt.c build/preferences-check/app.res `
        -nostdlib -nostartfiles -e start '-Wl,--gc-sections' -lkernel32 -luser32 -lgdi32 -ldwmapi -luuid -lgcc
    if ($LASTEXITCODE -ne 0) { throw 'Preferences check compilation failed.' }
    & ./build/preferences-check/check.exe
    if ($LASTEXITCODE -ne 0) { throw "Preferences checks failed (exit $LASTEXITCODE)." }
} finally {
    Pop-Location
}
