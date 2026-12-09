$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    New-Item -ItemType Directory -Path build/privacy-check -Force | Out-Null
    & gcc -Isrc -std=c11 -Os -DCONSOLE -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 `
        -ffunction-sections -fdata-sections -fno-math-errno `
        -o build/privacy-check/rules.exe src/start.S tools/check_privacy.c src/privacy.c src/util.c src/draw.S src/crt.c `
        -nostdlib -nostartfiles -e start '-Wl,--gc-sections' -lkernel32 -luser32 -lgdi32 -lgcc
    if ($LASTEXITCODE -ne 0) { throw 'Privacy check compilation failed.' }
    & ./build/privacy-check/rules.exe
    if ($LASTEXITCODE -ne 0) { throw "Privacy check failed (exit $LASTEXITCODE)." }
} finally {
    Pop-Location
}
