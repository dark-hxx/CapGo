$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)

$checks = 0
$failures = 0
function Check([bool]$ok, [string]$msg) {
    $script:checks++
    if (-not $ok) {
        $script:failures++
        Write-Host "FAIL: $msg" -ForegroundColor Red
    }
}

function Invoke-Cli([string]$exe, [string[]]$cliArgs, [string]$stdinText = $null) {
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = (Resolve-Path $exe).Path
    $escaped = $cliArgs | ForEach-Object {
        if ($_ -match '[\s"]') { '"' + ($_ -replace '"', '\"') + '"' } else { $_ }
    }
    $psi.Arguments = ($escaped -join ' ')
    $psi.UseShellExecute = $false
    $psi.RedirectStandardInput = ($null -ne $stdinText)
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.StandardOutputEncoding = [System.Text.Encoding]::UTF8
    $psi.StandardErrorEncoding = [System.Text.Encoding]::UTF8
    $psi.CreateNoWindow = $true
    $p = [System.Diagnostics.Process]::Start($psi)
    if ($null -ne $stdinText) {
        $bytes = [System.Text.Encoding]::UTF8.GetBytes($stdinText)
        $p.StandardInput.BaseStream.Write($bytes, 0, $bytes.Length)
        $p.StandardInput.Close()
    }
    $outTask = $p.StandardOutput.ReadToEndAsync()
    $errTask = $p.StandardError.ReadToEndAsync()
    if (-not $p.WaitForExit(30000)) {
        try { $p.Kill() } catch {}
        return [pscustomobject]@{ Code = -99; Out = ''; Err = 'TIMEOUT' }
    }
    $stdout = $outTask.GetAwaiter().GetResult()
    $stderr = $errTask.GetAwaiter().GetResult()
    return [pscustomobject]@{ Code = $p.ExitCode; Out = $stdout; Err = $stderr }
}

$isoDir = 'build/cli-agent-check'
$tempFiles = New-Object System.Collections.Generic.List[string]
$copiedOcr = $false

try {
    if (-not (Test-Path 'build/CapGo.com') -or -not (Test-Path 'build/CapGo.exe')) {
        throw 'Build artifacts missing: run .\build.bat first.'
    }

    # Compile an isolated daemon + CLI pair with its own window class and mutex
    # so running tests never interacts with any user-launched CapGo.exe instance.
    New-Item -ItemType Directory -Path $isoDir -Force | Out-Null
    $defs = "$isoDir/agent_test_defs.h"
    @'
#define DAEMON_CLASS L"CapGo.agent_check.daemon"
#define DAEMON_MUTEX L"Local\\CapGo.agent_check.daemon"
#define REC_CLI_CLASS L"CapGo.agent_check.rec.cli"
#define SHELF_CLASS L"CapGo.agent_check.shelf"
#define SHELF_EDGE_CLASS L"CapGo.agent_check.shelf.e"
#define SHELF_PREVIEW_CLASS L"CapGo.agent_check.shelf.p"
#define SHELF_MUTEX L"Local\\CapGo.agent_check.shelf"
#define SHELF_READY_EVENT L"Local\\CapGo.agent_check.shelf.ready"
'@ | Set-Content -Path $defs -Encoding ASCII

    $cf = @('-Isrc', '-Ires', '-include', $defs, '-std=c11', '-Os', '-Wall', '-Wextra',
        '-Wno-unused-parameter', '-Wno-missing-field-initializers', '-D_WIN32_WINNT=0x0A00', '-DWINVER=0x0A00',
        '-fno-math-errno', '-ffunction-sections', '-fdata-sections', '-fno-ident')
    $ld = @('-nostdlib', '-nostartfiles', '-e', 'start', '-s', '-Wl,--gc-sections',
        '-Wl,--nxcompat', '-Wl,--dynamicbase', '-Wl,--high-entropy-va')

    & windres --input-format=rc -O coff -I res res/CapGo.rc "$isoDir/CapGo.res"
    if ($LASTEXITCODE -ne 0) { throw 'Isolated CapGo.rc compilation failed.' }
    & windres --input-format=rc -O coff -I res -DCAPGO_CLI res/CapGo.rc "$isoDir/cli.res"
    if ($LASTEXITCODE -ne 0) { throw 'Isolated cli.res compilation failed.' }

    $exeSrc = @(
        'src/start.S', 'src/main.c', 'src/ov_base.S', 'src/ov_edit.S', 'src/ov_paint.S', 'src/ov_show.S',
        'src/ov_input.S', 'src/present.S', 'src/shot.S', 'src/draw.S', 'src/blur.c', 'src/pin.c',
        'src/image.S', 'src/image_clip.c', 'src/config.c', 'src/ripple.c', 'src/ruler.c', 'src/ruler_win.c',
        'src/settings.c', 'src/update.c', 'src/http.c', 'src/uninstall.c', 'src/util.c', 'src/ipc.c',
        'src/lang.c', 'src/crt.c', 'src/translate.c', 'src/translate_providers.c', 'src/translate_config.c', 'src/translate_ui.c',
        'src/translate_picture.c', 'src/translate_layout.c', 'src/line2para.c', 'src/translate_offline.c', 'src/module_archive.c',
        'src/json.c', 'src/ocr.c', 'src/ocr_system.c', 'src/ocr_ui.c', 'src/privacy.c', 'src/annotate.c', 'src/ocr_table.c', 'src/ocr_get.c',
        'src/scroll.c', 'src/scroll_edit.c', 'src/snap.c', 'src/rec.c', 'src/rec_av.c', 'src/ov_style.c',
        'src/ov_arrow.c', 'src/ov_more.c', 'src/ui_chrome.c', 'src/icons.c',
        'src/shelf/shelf.c', 'src/shelf/shelf_ui.c', 'src/shelf/ole_drag.c', "$isoDir/CapGo.res"
    )
    & gcc @cf '-Wl,--subsystem,windows' -o "$isoDir/CapGo.exe" @exeSrc @ld -lkernel32 -luser32 -lgdi32 -ldwmapi -limm32 -luuid -lgcc
    if ($LASTEXITCODE -ne 0) { throw 'Isolated CapGo.exe compilation failed.' }

    $comSrc = @(
        'src/start.S', 'src/cli.c', 'src/update.c', 'src/http.c', 'src/util.c', 'src/ipc.c', 'src/lang.c',
        'src/crt.c', 'src/translate_cli.c', 'src/translate.c', 'src/translate_providers.c', 'src/translate_config.c',
        'src/translate_offline.c', 'src/module_archive.c', 'src/json.c', "$isoDir/cli.res"
    )
    & gcc @cf -DCONSOLE '-Wl,--subsystem,console' -o "$isoDir/CapGo.com" @comSrc @ld -lkernel32 -luser32 -lgdi32 -lgcc
    if ($LASTEXITCODE -ne 0) { throw 'Isolated CapGo.com compilation failed.' }

    $realCom = 'build/CapGo.com'
    $isoCom = "$isoDir/CapGo.com"
    $isoIni = "$isoDir/CapGo.ini"
    $isoOcr = "$isoDir/ocr"
    if (Test-Path $isoIni) { Remove-Item $isoIni -Force }
    if (Test-Path $isoOcr) { Remove-Item $isoOcr -Recurse -Force }

    # 1. Subcommand --help checks on real build/CapGo.com
    foreach ($sub in @('start', 'capture', 'ocr', 'monitors', 'windows', 'clipboard', 'pin', 'pick', 'ruler', 'status', 'settings', 'quit', 'update', 'translate')) {
        $r = Invoke-Cli $realCom @($sub, '--help')
        Check ($r.Code -eq 0 -and $r.Out.Trim().Length -gt 0) "$sub --help returns exit 0 with usage"
        $r2 = Invoke-Cli $realCom @('help', $sub)
        Check ($r2.Code -eq 0 -and $r2.Out -eq $r.Out) "help $sub matches $sub --help"
    }
    $rHelp = Invoke-Cli $realCom @('--help')
    Check ($rHelp.Code -eq 0 -and $rHelp.Out -match 'monitors' -and $rHelp.Out -match 'clipboard') 'top-level --help mentions new commands'

    # 2. monitors & windows on real build/CapGo.com (no daemon)
    $rMon = Invoke-Cli $realCom @('monitors', '--json')
    Check ($rMon.Code -eq 0) 'monitors --json exits 0'
    $jMon = $rMon.Out | ConvertFrom-Json
    Check ($jMon.ok -eq $true -and $jMon.monitors.Count -ge 1 -and $jMon.monitors[0].width -gt 0 -and $jMon.monitors[0].scale -gt 0) 'monitors --json returns >= 1 valid monitor'

    $rWin = Invoke-Cli $realCom @('windows', '--json')
    Check ($rWin.Code -eq 0) 'windows --json exits 0'
    $jWin = $rWin.Out | ConvertFrom-Json
    Check ($jWin.ok -eq $true -and $null -ne $jWin.windows) 'windows --json returns valid list'

    $rWinFilt = Invoke-Cli $realCom @('windows', '--filter', '__capgo_nonexistent_filter_xyz__', '--json')
    $jWinFilt = $rWinFilt.Out | ConvertFrom-Json
    Check ($rWinFilt.Code -eq 0 -and $jWinFilt.ok -eq $true -and $jWinFilt.windows.Count -eq 0) 'windows --filter returns empty array for unknown needle'

    # 3. Offline status on isolated CLI
    $rSt = Invoke-Cli $isoCom @('status', '--json')
    $jSt = $rSt.Out | ConvertFrom-Json
    Check ($rSt.Code -eq 3 -and $jSt.running -eq $false -and $jSt.cli_capture -eq $true -and $jSt.ocr_installed -eq $false -and $jSt.exe -match 'CapGo\.exe$') 'offline status --json reports running=false, cli_capture=true, ocr_installed=false'

    # 4. Headless captures on isolated daemon (--once)
    Add-Type -AssemblyName System.Drawing
    $rCapFull = Invoke-Cli $isoCom @('capture', '--full', '--monitor', '1', '--temp', '--max-width', '640', '--json', '--once')
    $jCapFull = $rCapFull.Out | ConvertFrom-Json
    Check ($rCapFull.Code -eq 0 -and $jCapFull.ok -eq $true -and $jCapFull.saved -eq $true -and (Test-Path $jCapFull.file)) 'capture --full --monitor 1 --temp --max-width 640 succeeds'
    if ($jCapFull.file -and (Test-Path $jCapFull.file)) {
        $tempFiles.Add($jCapFull.file)
        $bmp = [System.Drawing.Bitmap]::new($jCapFull.file)
        Check ($bmp.Width -le 640 -and $bmp.Width -eq $jCapFull.width -and $bmp.Height -eq $jCapFull.height) 'scaled PNG dimensions match JSON'
        Check ($bmp.GetPixel(0, 0).A -eq 255 -and $bmp.GetPixel([int]($bmp.Width / 2), [int]($bmp.Height / 2)).A -eq 255) 'scaled PNG preserves opaque alpha channel'
        $bmp.Dispose()
    }

    $rCapRect = Invoke-Cli $isoCom @('capture', '--rect', '0,0,120,90', '--temp', '--json', '--once')
    $jCapRect = $rCapRect.Out | ConvertFrom-Json
    Check ($rCapRect.Code -eq 0 -and $jCapRect.ok -eq $true -and $jCapRect.width -eq 120 -and $jCapRect.height -eq 90 -and (Test-Path $jCapRect.file)) 'capture --rect 0,0,120,90 --temp succeeds'
    if ($jCapRect.file) { $tempFiles.Add($jCapRect.file) }

    $rCapWin = Invoke-Cli $isoCom @('capture', '--window', 'active', '--temp', '--max-width', '800', '--json', '--once')
    $jCapWin = $rCapWin.Out | ConvertFrom-Json
    if ($rCapWin.Code -eq 0) {
        Check ($jCapWin.ok -eq $true -and $jCapWin.width -le 800 -and (Test-Path $jCapWin.file)) 'capture --window active produces valid file'
        if ($jCapWin.file) { $tempFiles.Add($jCapWin.file) }
    } else {
        Check ($jCapWin.ok -eq $false -and ($jCapWin.error -eq 'window_not_found' -or $jCapWin.error -eq 'window_minimized')) 'capture --window active reports clean JSON error when no foreground window'
    }

    # 5. Option conflict & range checks
    foreach ($bad in @(
        @('capture', '--full', '--rect', '0,0,10,10', '--json', '--once'),
        @('capture', '--monitor', '1', '--json', '--once'),
        @('capture', '--timeout', '5', '--json', '--once'),
        @('capture', '--full', '--max-width', '4', '--json', '--once'),
        @('capture', '--full', '--monitor', '99', '--json', '--once')
    )) {
        $rb = Invoke-Cli $isoCom $bad
        $jb = $rb.Out | ConvertFrom-Json
        Check ($rb.Code -eq 2 -and $jb.ok -eq $false -and $jb.code -eq 2) "invalid args ($($bad -join ' ')) returns exit 2 JSON error"
    }

    # 6. Security switch (cli_capture=0 -> exit 8)
    "[CapGo]`r`ncli_capture=0`r`n" | Set-Content -Path $isoIni -Encoding ASCII
    $rStOff = Invoke-Cli $isoCom @('status', '--json')
    $jStOff = $rStOff.Out | ConvertFrom-Json
    Check ($jStOff.cli_capture -eq $false) 'status --json reflects cli_capture=0'
    $rForbFull = Invoke-Cli $isoCom @('capture', '--full', '--temp', '--json', '--once')
    $jForbFull = $rForbFull.Out | ConvertFrom-Json
    Check ($rForbFull.Code -eq 8 -and $jForbFull.ok -eq $false -and $jForbFull.code -eq 8 -and $jForbFull.error -eq 'forbidden') 'cli_capture=0 blocks capture --full with exit 8'
    $rForbRect = Invoke-Cli $isoCom @('capture', '--rect', '0,0,50,50', '--temp', '--json', '--once')
    $jForbRect = $rForbRect.Out | ConvertFrom-Json
    Check ($rForbRect.Code -eq 8 -and $jForbRect.ok -eq $false -and $jForbRect.code -eq 8) 'cli_capture=0 blocks capture --rect with exit 8'
    $rForbPriv = Invoke-Cli $isoCom @('privacy', '--full', '--json', '--once')
    $jForbPriv = $rForbPriv.Out | ConvertFrom-Json
    Check ($rForbPriv.Code -eq 8 -and $jForbPriv.error -eq 'forbidden') 'cli_capture=0 blocks privacy --full with exit 8'
    $rForbCapPriv = Invoke-Cli $isoCom @('capture', '--rect', '0,0,50,50', '--privacy', '--json', '--once')
    $jForbCapPriv = $rForbCapPriv.Out | ConvertFrom-Json
    Check ($rForbCapPriv.Code -eq 8 -and $jForbCapPriv.error -eq 'forbidden') 'cli_capture=0 blocks capture --privacy with exit 8'
    $rForbRec = Invoke-Cli $isoCom @('record', '--rect', '0,0,120,100', '--duration', '1', '--json')
    $jForbRec = $rForbRec.Out | ConvertFrom-Json
    Check ($rForbRec.Code -eq 8 -and $jForbRec.error -eq 'forbidden') 'cli_capture=0 blocks record with exit 8'
    $rForbScroll = Invoke-Cli $isoCom @('scroll', '--rect', '0,0,200,200', '--steps', '2', '--json')
    $jForbScroll = $rForbScroll.Out | ConvertFrom-Json
    Check ($rForbScroll.Code -eq 8 -and $jForbScroll.error -eq 'forbidden') 'cli_capture=0 blocks scroll with exit 8'

    # 7. Synthetic images for pin, OCR, privacy, and annotate tests
    $samplePng = (Resolve-Path $isoDir).Path + '\sample_cli_test.png'
    $tempFiles.Add($samplePng)
    $sbmp = New-Object System.Drawing.Bitmap 320, 120
    $sg = [System.Drawing.Graphics]::FromImage($sbmp)
    $sg.Clear([System.Drawing.Color]::White)
    $sfont = New-Object System.Drawing.Font('Arial', 24)
    $sg.DrawString('CapGo 2026', $sfont, [System.Drawing.Brushes]::Black, 20, 35)
    $sfont.Dispose()
    $sg.Dispose()
    $sbmp.Save($samplePng, [System.Drawing.Imaging.ImageFormat]::Png)
    $sbmp.Dispose()

    $privSamplePng = (Resolve-Path $isoDir).Path + '\sample_privacy_test.png'
    $tempFiles.Add($privSamplePng)
    $pbmp = New-Object System.Drawing.Bitmap 540, 180
    $pg = [System.Drawing.Graphics]::FromImage($pbmp)
    $pg.Clear([System.Drawing.Color]::White)
    $pfont = New-Object System.Drawing.Font('Arial', 20)
    $pg.DrawString('Phone: 13800138000', $pfont, [System.Drawing.Brushes]::Black, 20, 28)
    $pg.DrawString('Email: alice@example.com', $pfont, [System.Drawing.Brushes]::Black, 20, 92)
    $pfont.Dispose()
    $pg.Dispose()
    $pbmp.Save($privSamplePng, [System.Drawing.Imaging.ImageFormat]::Png)
    $pbmp.Dispose()

    # 7b. Annotate (--ops, --spec, --stdin) allowed even when cli_capture=0
    $annOutOps = (Resolve-Path $isoDir).Path + '\ann_ops.png'
    $tempFiles.Add($annOutOps)
    $opsJson = '{"ops":[{"type":"rect","x":10,"y":10,"width":100,"height":40,"color":"#FF0000","stroke":4},{"type":"ellipse","x":120,"y":10,"width":60,"height":40,"color":"blue","stroke":3},{"type":"line","x1":10,"y1":70,"x2":100,"y2":70,"color":"#00FF00","stroke":4},{"type":"arrow","x1":110,"y1":70,"x2":200,"y2":70,"color":"orange","stroke":4},{"type":"highlight","x":10,"y":85,"width":120,"height":20,"color":"#FFFF00","alpha":128},{"type":"mosaic","x":220,"y":10,"width":50,"height":40,"block":8},{"type":"blur","x":220,"y":60,"width":50,"height":40,"radius":10},{"type":"number","x":290,"y":30,"value":7,"color":"#007AFF"},{"type":"text","x":150,"y":85,"text":"OK 2026","font_size":18,"color":"#FFFFFF","bg":"#000000"}]}'
    $rAnnOps = Invoke-Cli $isoCom @('annotate', '--image', $samplePng, '--ops', $opsJson, '--out', $annOutOps, '--json')
    $jAnnOps = $rAnnOps.Out | ConvertFrom-Json
    Check ($rAnnOps.Code -eq 0 -and $jAnnOps.ok -eq $true -and $jAnnOps.applied -eq 9 -and $jAnnOps.width -eq 320 -and $jAnnOps.height -eq 120 -and (Test-Path $annOutOps)) 'annotate --ops works with cli_capture=0 and applies all 9 ops'
    $abmp = [System.Drawing.Bitmap]::FromFile($annOutOps)
    try {
        $pBorder = $abmp.GetPixel(10, 10)
        $pCenter = $abmp.GetPixel(300, 110)
        Check ($pBorder.R -gt 200 -and $pBorder.G -lt 50 -and $pBorder.A -eq 255) 'annotate rect draws red border with opaque alpha'
        Check ($pCenter.A -eq 255) 'annotate preserves opaque 255 alpha after DrawTextW'
    } finally { $abmp.Dispose() }

    $specFile = (Resolve-Path $isoDir).Path + '\ann_spec.json'
    $tempFiles.Add($specFile)
    '[{"type":"spot","holes":[{"x":10,"y":10,"width":80,"height":80}]}]' | Set-Content -Path $specFile -Encoding UTF8
    $rAnnSpec = Invoke-Cli $isoCom @('annotate', '--image', $samplePng, '--spec', $specFile, '--temp', '--json')
    $jAnnSpec = $rAnnSpec.Out | ConvertFrom-Json
    if ($jAnnSpec.path) { $tempFiles.Add($jAnnSpec.path) }
    Check ($rAnnSpec.Code -eq 0 -and $jAnnSpec.ok -eq $true -and $jAnnSpec.applied -eq 1 -and (Test-Path $jAnnSpec.path)) 'annotate --spec supports array root and spot op'

    $rAnnStdin = Invoke-Cli $isoCom @('annotate', '--image', $samplePng, '--stdin', '--temp', '--json') '[{"type":"arrow","x1":5,"y1":5,"x2":50,"y2":50}]'
    $jAnnStdin = $rAnnStdin.Out | ConvertFrom-Json
    if ($jAnnStdin.path) { $tempFiles.Add($jAnnStdin.path) }
    Check ($rAnnStdin.Code -eq 0 -and $jAnnStdin.ok -eq $true -and $jAnnStdin.applied -eq 1 -and (Test-Path $jAnnStdin.path)) 'annotate --stdin applies inline JSON ops'

    $rAnnBad = Invoke-Cli $isoCom @('annotate', '--image', $samplePng, '--ops', '[{"type":"bogus"}]', '--temp', '--json')
    $jAnnBad = $rAnnBad.Out | ConvertFrom-Json
    Check ($rAnnBad.Code -eq 2 -and $jAnnBad.error -eq 'bad_spec') 'annotate with invalid op fails cleanly with exit 2 bad_spec'

    Remove-Item $isoIni -Force

    # 8. OCR & Privacy missing checks (then live OCR / privacy / capture --privacy if OCR files are present)
    $rOcrMiss = Invoke-Cli $isoCom @('ocr', '--image', $samplePng, '--json')
    $jOcrMiss = $rOcrMiss.Out | ConvertFrom-Json
    $probe = Invoke-Cli "$isoDir/CapGo.exe" @('--ocr-probe')
    if ($probe.Code -eq 0) {
        Check ($rOcrMiss.Code -eq 0 -and $jOcrMiss.ok -and $jOcrMiss.text -match 'CapGo') 'ocr --image uses Windows OCR without a local module'
    } else {
        Check ($rOcrMiss.Code -eq 1 -and $jOcrMiss.ok -eq $false -and $jOcrMiss.error -eq 'ocr_missing') 'ocr --image without OCR module returns clean ocr_missing JSON error'
    }
    $rPrivMiss = Invoke-Cli $isoCom @('privacy', '--image', $samplePng, '--json')
    $jPrivMiss = $rPrivMiss.Out | ConvertFrom-Json
    Check ($rPrivMiss.Code -eq 1 -and $jPrivMiss.error -eq 'ocr_missing') 'privacy --image without OCR module returns ocr_missing JSON error'

    $ocrSource = $null
    foreach ($cand in @('build/ocr', 'F:/soft/CapGo/ocr')) {
        if (Test-Path "$cand/onnxruntime.dll") { $ocrSource = $cand; break }
    }
    if ($ocrSource) {
        Copy-Item -Path $ocrSource -Destination $isoOcr -Recurse -Force
        $copiedOcr = $true
        $rOcrImg = Invoke-Cli $isoCom @('ocr', '--image', $samplePng, '--json')
        $jOcrImg = $rOcrImg.Out | ConvertFrom-Json
        Check ($rOcrImg.Code -eq 0 -and $jOcrImg.ok -eq $true -and $jOcrImg.blocks.Count -ge 1 -and $jOcrImg.text -match 'CapGo') 'ocr --image --json recognizes synthetic text and returns blocks'
        $rOcrRect = Invoke-Cli $isoCom @('ocr', '--rect', '0,0,240,120', '--json', '--once')
        $jOcrRect = $rOcrRect.Out | ConvertFrom-Json
        Check ($rOcrRect.Code -eq 0 -and $jOcrRect.ok -eq $true -and $null -ne $jOcrRect.blocks) 'ocr --rect --json --once succeeds cleanly'

        $rPrivImg = Invoke-Cli $isoCom @('privacy', '--image', $privSamplePng, '--whole-line', '--blur', '--temp', '--json')
        $jPrivImg = $rPrivImg.Out | ConvertFrom-Json
        if ($jPrivImg.path) { $tempFiles.Add($jPrivImg.path) }
        Check ($rPrivImg.Code -eq 0 -and $jPrivImg.ok -eq $true -and $jPrivImg.masks -ge 1 -and $jPrivImg.blur -eq $true -and $jPrivImg.whole_line -eq $true -and (Test-Path $jPrivImg.path)) 'privacy --image --whole-line --blur detects and masks sensitive PII'

        $rCapPriv = Invoke-Cli $isoCom @('capture', '--rect', '0,0,260,160', '--privacy', '--temp', '--json', '--once')
        $jCapPriv = $rCapPriv.Out | ConvertFrom-Json
        if ($jCapPriv.path) { $tempFiles.Add($jCapPriv.path) }
        Check ($rCapPriv.Code -eq 0 -and $jCapPriv.ok -eq $true -and (Test-Path $jCapPriv.path)) 'capture --rect --privacy --json --once produces redacted image'

        Remove-Item $isoOcr -Recurse -Force
        $copiedOcr = $false
    } else {
        Write-Host 'NOTE: OCR module not found locally; skipped live OCR inference check.'
    }

    # 9. Pin lifecycle (--pos, --list, --close, --once auto-exit)
    $rPin = Invoke-Cli $isoCom @('pin', $samplePng, '--pos', '40,40', '--json', '--once')
    $jPin = $rPin.Out | ConvertFrom-Json
    Check ($rPin.Code -eq 0 -and $jPin.ok -eq $true -and $jPin.id -ge 1 -and $jPin.x -eq 40 -and $jPin.y -eq 40 -and $jPin.width -eq 320 -and $jPin.height -eq 120) 'pin with --pos returns id and geometry'

    $rPinList = Invoke-Cli $isoCom @('pin', '--list', '--json')
    $jPinList = $rPinList.Out | ConvertFrom-Json
    $listed = $jPinList.pins | Where-Object { $_.id -eq $jPin.id }
    Check ($rPinList.Code -eq 0 -and $jPinList.ok -eq $true -and $null -ne $listed) 'pin --list --json includes created pin id'

    $rPinClose = Invoke-Cli $isoCom @('pin', '--close', "$($jPin.id)", '--json')
    $jPinClose = $rPinClose.Out | ConvertFrom-Json
    Check ($rPinClose.Code -eq 0 -and $jPinClose.ok -eq $true -and $jPinClose.closed -eq 1) 'pin --close <id> --json closes pin'

    Start-Sleep -Milliseconds 300
    $rAfterPin = Invoke-Cli $isoCom @('status', '--json')
    Check ($rAfterPin.Code -eq 3) 'once daemon exits automatically after last pin closes'

    # 10. Clipboard inspection (non-destructive)
    $rClip = Invoke-Cli $isoCom @('clipboard', '--once', '--json')
    $jClip = $rClip.Out | ConvertFrom-Json
    Check ($rClip.Code -eq 0 -and $jClip.ok -eq $true -and @('image', 'text', 'empty') -contains $jClip.type) 'clipboard inspect returns valid type'

    # 11. Help coverage for Phase 2 subcommands
    foreach ($hc in @('privacy', 'record', 'annotate', 'scroll')) {
        $rhc = Invoke-Cli $realCom @($hc, '--help')
        Check ($rhc.Code -eq 0 -and $rhc.Out -match "CapGo $hc") "subcommand help works for $hc"
    }

    # 12. Recording (idle status/stop, sync GIF, sync MP4, async start/status/stop)
    $rRecIdle = Invoke-Cli $isoCom @('record', '--status', '--json')
    $jRecIdle = $rRecIdle.Out | ConvertFrom-Json
    Check ($rRecIdle.Code -eq 4 -and $jRecIdle.error -eq 'no_recording') 'record --status when idle returns exit 4'

    $rGif = Invoke-Cli $isoCom @('record', '--rect', '0,0,160,120', '--format', 'gif', '--fps', '10', '--duration', '1', '--temp', '--json')
    $jGif = $rGif.Out | ConvertFrom-Json
    if ($jGif.file) { $tempFiles.Add($jGif.file) }
    Check ($rGif.Code -eq 0 -and $jGif.ok -eq $true -and $jGif.format -eq 'gif' -and $jGif.size_bytes -gt 0 -and (Test-Path $jGif.file)) 'sync record GIF produces non-empty output'

    $rMp4 = Invoke-Cli $isoCom @('record', '--rect', '0,0,160,120', '--format', 'mp4', '--duration', '1', '--temp', '--json')
    $jMp4 = $rMp4.Out | ConvertFrom-Json
    if ($jMp4.file) { $tempFiles.Add($jMp4.file) }
    Check ($rMp4.Code -eq 0 -and $jMp4.ok -eq $true -and $jMp4.format -eq 'mp4' -and $jMp4.size_bytes -gt 0 -and $jMp4.audio -eq $false -and (Test-Path $jMp4.file)) 'sync record MP4 produces non-empty silent video'

    $rAsyncStart = Invoke-Cli $isoCom @('record', '--start', '--rect', '0,0,160,120', '--format', 'gif', '--temp', '--json')
    $jAsyncStart = $rAsyncStart.Out | ConvertFrom-Json
    if ($jAsyncStart.file) { $tempFiles.Add($jAsyncStart.file) }
    Check ($rAsyncStart.Code -eq 0 -and $jAsyncStart.ok -eq $true -and $jAsyncStart.state -eq 'recording') 'async record --start begins background recording'

    Start-Sleep -Milliseconds 600
    $rAsyncStatus = Invoke-Cli $isoCom @('record', '--status', '--json')
    $jAsyncStatus = $rAsyncStatus.Out | ConvertFrom-Json
    Check ($rAsyncStatus.Code -eq 0 -and $jAsyncStatus.state -eq 'recording' -and $jAsyncStatus.elapsed_ms -ge 200) 'async record --status reports active elapsed time'

    $rAsyncStop = Invoke-Cli $isoCom @('record', '--stop', '--json')
    $jAsyncStop = $rAsyncStop.Out | ConvertFrom-Json
    if ($jAsyncStop.file) { $tempFiles.Add($jAsyncStop.file) }
    Check ($rAsyncStop.Code -eq 0 -and $jAsyncStop.ok -eq $true -and $jAsyncStop.state -eq 'stopped' -and $jAsyncStop.size_bytes -gt 0 -and (Test-Path $jAsyncStop.file)) 'async record --stop finalizes file cleanly'

    Start-Sleep -Milliseconds 200
    $rRecAfter = Invoke-Cli $isoCom @('record', '--status', '--json')
    Check ($rRecAfter.Code -eq 4) 'no active async recording remains after --stop'

    # 13. Auto-scroll long screenshot validation and smoke test
    $rScrollSmall = Invoke-Cli $isoCom @('scroll', '--rect', '0,0,16,16', '--steps', '2', '--json')
    $jScrollSmall = $rScrollSmall.Out | ConvertFrom-Json
    Check ($rScrollSmall.Code -eq 2 -and $jScrollSmall.error -eq 'scroll_small') 'scroll rejects tiny region with exit 2 scroll_small'

    # Synthetic CLI loop checks must not send wheel events to a user's desktop window.
    & "$PSScriptRoot/check_scroll_cli.ps1"
    Check ($?) 'scroll CLI synthetic regression checks complete without user input'

    Write-Host "$checks checks, $failures failures"
    if ($failures -gt 0) { exit 1 }
} finally {
    try { Invoke-Cli "$isoDir/CapGo.com" @('record', '--stop') | Out-Null } catch {}
    try { Invoke-Cli "$isoDir/CapGo.com" @('quit') | Out-Null } catch {}
    foreach ($f in $tempFiles) {
        if ($f -and (Test-Path $f)) { Remove-Item $f -Force -ErrorAction SilentlyContinue }
    }
    if (Test-Path "$isoDir/CapGo.ini") { Remove-Item "$isoDir/CapGo.ini" -Force -ErrorAction SilentlyContinue }
    if ($copiedOcr -and (Test-Path "$isoDir/ocr")) { Remove-Item "$isoDir/ocr" -Recurse -Force -ErrorAction SilentlyContinue }
    Pop-Location
}
