# Requires the OCR module and verified line2para weights in build/ocr.
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    & gcc -Isrc -Ires -std=c11 -Os -DCONSOLE -ffunction-sections -fdata-sections -fno-math-errno @(
        '-o', 'build/line2para-check.exe', 'src/start.S', 'tools/check_line2para.c', 'src/line2para.c',
        'src/ocr.c', 'src/ocr_get.c', 'src/module_archive.c', 'src/http.c', 'src/update.c', 'src/util.c',
        'src/ipc.c', 'src/lang.c', 'src/crt.c', '-nostdlib', '-nostartfiles', '-e', 'start', '-Wl,--gc-sections',
        '-lkernel32', '-luser32', '-lgdi32', '-lgcc')
    if ($LASTEXITCODE -ne 0) { throw 'line2para check compilation failed.' }
    & ./build/line2para-check.exe
    if ($LASTEXITCODE -ne 0) { throw "line2para check failed (exit $LASTEXITCODE). Check build/ocr." }
} finally {
    Pop-Location
}
