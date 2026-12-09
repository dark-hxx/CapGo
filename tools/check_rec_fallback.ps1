$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    New-Item -ItemType Directory -Path build/rec-fallback-check -Force | Out-Null
    $flags = @('-Isrc', '-Ires', '-std=c11', '-Os', '-Wall', '-Wextra', '-Wno-unused-parameter',
        '-Wno-missing-field-initializers', '-D_WIN32_WINNT=0x0A00', '-DWINVER=0x0A00',
        '-fno-math-errno', '-ffunction-sections', '-fdata-sections', '-fno-ident')
    $sources = @('src/start.S', 'tools/check_rec_fallback.c', 'src/util.c', 'src/crt.c', 'src/draw.S')
    & gcc @flags '-Wl,--subsystem,console' -o build/rec-fallback-check/check.exe @sources `
        -nostdlib -nostartfiles -e start '-Wl,--gc-sections' -lkernel32 -luser32 -lgdi32 -ldwmapi -limm32 -luuid -lgcc
    if ($LASTEXITCODE -ne 0) { throw 'Recording fallback check compilation failed.' }
    & ./build/rec-fallback-check/check.exe
    if ($LASTEXITCODE -ne 0) { throw "Recording fallback checks failed (exit $LASTEXITCODE)." }
} finally {
    Pop-Location
}
