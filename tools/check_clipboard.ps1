$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    New-Item -ItemType Directory -Path build/clipboard-check -Force | Out-Null
    $flags = @('-Isrc', '-std=c11', '-Os', '-Wall', '-Wextra', '-Wno-unused-parameter',
        '-D_WIN32_WINNT=0x0A00', '-DWINVER=0x0A00', '-ffunction-sections', '-fdata-sections', '-fno-math-errno')
    & gcc @flags -c src/image.S -o build/clipboard-check/image.o `
        -DOpenClipboard=test_open -DEmptyClipboard=test_empty -DGlobalAlloc=test_alloc `
        -DGlobalLock=test_lock -DGlobalFree=test_free -DSetClipboardData=test_set -DRegisterClipboardFormatW=test_register
    if ($LASTEXITCODE -ne 0) { throw 'Clipboard assembly compilation failed.' }
    & gcc @flags -c src/image_clip.c -o build/clipboard-check/image_clip.o -Dcom_create=test_com_create
    if ($LASTEXITCODE -ne 0) { throw 'Clipboard PNG compilation failed.' }
    & gcc @flags -c src/lang.c -o build/clipboard-check/lang.o
    if ($LASTEXITCODE -ne 0) { throw 'Clipboard language compilation failed.' }
    & gcc @flags -DCONSOLE -o build/clipboard-check/check.exe src/start.S tools/check_clipboard.c `
        build/clipboard-check/image.o build/clipboard-check/image_clip.o build/clipboard-check/lang.o src/util.c src/crt.c `
        -nostdlib -nostartfiles -e start '-Wl,--gc-sections' -lkernel32 -luser32 -lgdi32 -luuid -lgcc
    if ($LASTEXITCODE -ne 0) { throw 'Clipboard check compilation failed.' }
    & ./build/clipboard-check/check.exe
    if ($LASTEXITCODE -ne 0) { throw "Clipboard checks failed (exit $LASTEXITCODE)." }
} finally {
    Pop-Location
}
