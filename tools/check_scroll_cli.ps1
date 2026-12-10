$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    New-Item -ItemType Directory -Path build/scroll-cli-check -Force | Out-Null
    & gcc -Isrc -Ires -std=c11 -Os -fwhole-program -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 `
        tools/check_scroll_cli.c -o build/scroll-cli-check/check.exe -lgdi32 -luser32
    if ($LASTEXITCODE -ne 0) { throw 'Scroll CLI check compilation failed.' }
    & ./build/scroll-cli-check/check.exe
    if ($LASTEXITCODE -ne 0) { throw "Scroll CLI checks failed (exit $LASTEXITCODE)." }
} finally {
    Pop-Location
}
