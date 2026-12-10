# Synthetic images and local protocol fixtures. Uses no translation account or desktop capture.
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    New-Item -ItemType Directory -Path build/translation-check -Force | Out-Null
    & gcc -Isrc -std=c11 -Os -Dhttp_text=unused_online_transport -c src/http.c -o build/translation-check/http.o
    if ($LASTEXITCODE -ne 0) { throw 'HTTP fixture compilation failed.' }
    $sources = @('src/start.S', 'tools/check_translation.c', 'src/translate.c', 'src/translate_config.c',
        'src/translate_providers.c', 'src/translate_offline.c', 'src/translate_layout.c', 'src/line2para.c',
        'src/ocr.c', 'src/ocr_get.c', 'src/module_archive.c', 'build/translation-check/http.o', 'src/update.c', 'src/ipc.c', 'src/util.c',
        'src/json.c', 'src/lang.c', 'src/crt.c')
    & gcc -Isrc -Ires -std=c11 -Os -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers `
        -ffunction-sections -fdata-sections -fno-math-errno @sources -nostdlib -nostartfiles -e start `
        '-Wl,--gc-sections,--subsystem,console' -lkernel32 -luser32 -lgdi32 -lbcrypt -lgcc `
        -o build/translation-check/check.exe
    if ($LASTEXITCODE -ne 0) { throw 'Translation check compilation failed.' }
    & ./build/translation-check/check.exe
    if ($LASTEXITCODE -ne 0) { throw "Translation fixture failed (exit $LASTEXITCODE)." }
} finally {
    Pop-Location
}
