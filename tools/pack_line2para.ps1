# Stage only the verified weights used in the portable with OCR.
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    $header = Get-Content -Raw src/line2para.h
    function ModelValue([string]$name) {
        if ($header -match "(?m)^#define PARA_MODEL_$name L?\x22([^\x22]+)\x22") { return $Matches[1] }
        throw "Missing PARA_MODEL_$name in src/line2para.h"
    }
    function ModelHash([string]$path) {
        $hash = [Security.Cryptography.SHA256]::Create()
        $file = [IO.File]::OpenRead((Resolve-Path -LiteralPath $path).Path)
        try {
            return [BitConverter]::ToString($hash.ComputeHash($file)).Replace('-', '')
        } finally {
            $file.Dispose()
            $hash.Dispose()
        }
    }
    $name = ModelValue NAME
    $sha = ModelValue SHA256
    $target = 'build/line2para.onnx'
    foreach ($path in @($target, "build/ocr/$name")) {
        if ((Test-Path -LiteralPath $path -PathType Leaf) -and (ModelHash $path) -eq $sha) {
            if ($path -ne $target) { Copy-Item -LiteralPath $path -Destination $target }
            return
        }
    }
    $temp = "$target.$PID.part"
    try {
        & curl.exe --fail --location --silent --show-error --retry 2 --max-time 120 --output $temp ((ModelValue BASE) + $name + '?download=true')
        if ($LASTEXITCODE -ne 0) { throw 'Failed to download the line2para model.' }
        if ((ModelHash $temp) -ne $sha) { throw 'line2para SHA-256 mismatch' }
        Move-Item -LiteralPath $temp -Destination $target -Force
    } finally {
        if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp }
    }
} finally {
    Pop-Location
}
