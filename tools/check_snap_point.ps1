$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    New-Item -ItemType Directory -Path build/snap-point-check -Force | Out-Null
    $flags = @('-Isrc', '-Ires', '-std=c11', '-Os', '-Wall', '-Wextra', '-Wno-unused-parameter',
        '-Wno-missing-field-initializers', '-D_WIN32_WINNT=0x0A00', '-DWINVER=0x0A00',
        '-fno-math-errno', '-ffunction-sections', '-fdata-sections', '-fno-ident')
    & gcc @flags '-Wl,--subsystem,console' -o build/snap-point-check/check.exe `
        src/start.S tools/check_snap_point.c src/shot.S src/util.c src/crt.c `
        -nostdlib -nostartfiles -e start '-Wl,--gc-sections' -lkernel32 -luser32 -lgdi32 -ldwmapi -luuid -lgcc
    if ($LASTEXITCODE -ne 0) { throw 'Element-at-point check compilation failed.' }
    & ./build/snap-point-check/check.exe
    if ($LASTEXITCODE -ne 0) { throw "Element-at-point checks failed (exit $LASTEXITCODE)." }
} finally {
    Pop-Location
}
