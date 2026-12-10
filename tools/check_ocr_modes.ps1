param([switch]$DownloadSmall)
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    $dir = 'build/ocr-modes-check'
    New-Item -ItemType Directory -Force -Path "$dir/ocr" | Out-Null
    $tiny = @('onnxruntime.dll','PP-OCRv6_det_tiny.onnx','PP-OCRv6_rec_tiny.onnx')
    foreach ($file in $tiny) { Copy-Item -LiteralPath "build/ocr/$file" -Destination "$dir/ocr" -Force }
    Get-ChildItem build/ocr -Filter '*140*.dll' | Copy-Item -Destination "$dir/ocr" -Force
    $sources = @('src/start.S','tools/check_ocr_modes.c','src/ocr.c','src/ocr_system.c','src/ocr_get.c',
        'src/http.c','src/update.c','src/ipc.c','src/lang.c','src/util.c','src/module_archive.c','src/crt.c')
    & gcc -Isrc -Ires -std=c11 -Os -DCONSOLE -ffunction-sections -fdata-sections -fno-math-errno @sources `
        -nostdlib -nostartfiles -e start '-Wl,--gc-sections,--subsystem,console' -lkernel32 -luser32 -lgdi32 -lgcc -o "$dir/check.exe"
    if ($LASTEXITCODE -ne 0) { throw 'OCR fixture compilation failed.' }
    Set-Content "$dir/CapGo.ini" -Encoding Unicode -Value "[CapGo]`r`nocr_small=0"
    & "$dir/check.exe" tiny
    if ($LASTEXITCODE -ne 0) { throw "Tiny fixture failed (exit $LASTEXITCODE)." }
    & "$dir/check.exe" system
    if ($LASTEXITCODE -eq 77) { Write-Output 'Windows OCR unavailable in this process.' }
    elseif ($LASTEXITCODE -ne 0) { throw "System OCR fixture failed (exit $LASTEXITCODE)." }
    if ($DownloadSmall) {
        & "$dir/check.exe" download
        if ($LASTEXITCODE -ne 0) { throw "Small download fixture failed (exit $LASTEXITCODE)." }
        Set-Content "$dir/CapGo.ini" -Encoding Unicode -Value "[CapGo]`r`nocr_small=1"
        & "$dir/check.exe" small
        if ($LASTEXITCODE -ne 0) { throw "Small fixture failed (exit $LASTEXITCODE)." }
    }
} finally {
    Pop-Location
}
