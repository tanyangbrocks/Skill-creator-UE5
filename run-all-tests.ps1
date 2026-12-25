# run-all-tests.ps1 — 一個指令跑完全部檢查，最後印總表。
# 用法：powershell -ExecutionPolicy Bypass -File run-all-tests.ps1 [-SkipUE] [-WithProto] [-Filter "AbilitySystem+NPCBrain"] [-EnginePath "C:\Program Files\Epic Games\UE_5.9"]
#
# 步驟：
#   1. preflight-check.ps1            靜態檢查（Godot/UE5 結構與公式）
#   2. check_ability_system_standalone.py   AbilitySystem 能否單獨搬走（需要 python）
#   3. UE5 Automation 測試             用 UnrealEditor-Cmd 無畫面執行（-SkipUE 可跳過）
#   4. 網頁原型回歸測試（-WithProto）  docs/網頁原型/tests/proto*.js（需要 node 與 playwright）
#
# 注意：
#   * 步驟 3 要求 Editor 已關閉、且 C++ 已編譯（改過 .h 要先完整 Rebuild）。
#   * 這支腳本是在雲端寫的，沒有在 Windows／UE5 實際執行過；第一次跑若指令列參數有誤，請把輸出貼回來修。
#   * Automation 測試的名稱前綴：SkillCreatorCore / SkillCreatorRuntime / AbilitySystem / NPCBrain / VoxelWorld / VoxelWorldShaders。
#   * 結束碼：全部通過 0，任何一步失敗 1。報告與完整 log 在 Saved\TestReports\。

param(
    [switch]$SkipUE,
    [switch]$WithProto,
    [string]$Filter = "SkillCreatorCore+SkillCreatorRuntime+AbilitySystem+NPCBrain+VoxelWorld+SkillEditorUI",
    [string]$EnginePath = "C:\Program Files\Epic Games\UE_5.9"
)

$root = $PSScriptRoot
$results = New-Object System.Collections.ArrayList
$reportDir = Join-Path $root "Saved\TestReports"
New-Item -ItemType Directory -Force -Path $reportDir | Out-Null

function Add-Result($name, $status, $detail) {
    [void]$results.Add([pscustomobject]@{ Step = $name; Status = $status; Detail = $detail })
    $color = switch ($status) { 'PASS' { 'Green' } 'FAIL' { 'Red' } default { 'DarkGray' } }
    Write-Host ("  [{0}] {1}  {2}" -f $status, $name, $detail) -ForegroundColor $color
}
function Head($msg) { Write-Host "`n== $msg ==" -ForegroundColor Cyan }
$sw = [System.Diagnostics.Stopwatch]::StartNew()

# ── 1. preflight ──
Head "1. preflight-check"
$pf = Join-Path $root "preflight-check.ps1"
if (Test-Path $pf) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $pf *>&1 | Tee-Object -FilePath (Join-Path $reportDir "preflight.log") | Select-Object -Last 6
    if ($LASTEXITCODE -eq 0) { Add-Result "preflight" "PASS" "" } else { Add-Result "preflight" "FAIL" "詳見 Saved\TestReports\preflight.log" }
} else { Add-Result "preflight" "SKIP" "找不到 preflight-check.ps1" }

# ── 2. AbilitySystem standalone ──
Head "2. AbilitySystem standalone 檢查"
$py = Get-Command python -ErrorAction SilentlyContinue
if ($py) {
    & python (Join-Path $root "check_ability_system_standalone.py") *>&1 | Tee-Object -FilePath (Join-Path $reportDir "standalone.log") | Select-Object -Last 6
    if ($LASTEXITCODE -eq 0) { Add-Result "standalone" "PASS" "" } else { Add-Result "standalone" "FAIL" "詳見 Saved\TestReports\standalone.log" }
} else { Add-Result "standalone" "SKIP" "找不到 python" }

# ── 3. UE5 Automation ──
Head "3. UE5 Automation 測試"
if ($SkipUE) {
    Add-Result "ue-automation" "SKIP" "-SkipUE"
} else {
    $cmd = Join-Path $EnginePath "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
    $uproject = Join-Path $root "SkillCreatorUE5.uproject"
    if (-not (Test-Path $cmd)) {
        Add-Result "ue-automation" "SKIP" "找不到 $cmd（用 -EnginePath 指定）"
    } elseif (Get-Process UnrealEditor -ErrorAction SilentlyContinue) {
        Add-Result "ue-automation" "FAIL" "UnrealEditor 還開著，請先關閉"
    } else {
        $ueReport = Join-Path $reportDir "ue"
        if (Test-Path $ueReport) { Remove-Item $ueReport -Recurse -Force }
        $ueLog = Join-Path $reportDir "ue-automation.log"
        $ueArgs = @(
            "`"$uproject`"",
            "-ExecCmds=`"Automation RunTests $Filter; Quit`"",
            "-unattended", "-nullrhi", "-nosplash", "-NoSound", "-stdout", "-utf8output",
            "-ReportExportPath=`"$ueReport`"",
            "-abslog=`"$ueLog`""
        )
        Write-Host "  執行：UnrealEditor-Cmd（過濾：$Filter），可能要幾分鐘..." -ForegroundColor Yellow
        $p = Start-Process -FilePath $cmd -ArgumentList $ueArgs -Wait -PassThru -NoNewWindow
        $idx = Join-Path $ueReport "index.json"
        if (Test-Path $idx) {
            $j = Get-Content $idx -Raw -Encoding UTF8 | ConvertFrom-Json
            $ok = [int]$j.succeeded; $ng = [int]$j.failed; $np = [int]$j.notRun
            $failedNames = @($j.tests | Where-Object { $_.state -eq 'Fail' } | ForEach-Object { $_.fullTestPath })
            if ($ng -eq 0 -and $ok -gt 0) { Add-Result "ue-automation" "PASS" "$ok 項通過，$np 項未執行" }
            else {
                Add-Result "ue-automation" "FAIL" "$ok 通過 / $ng 失敗 / $np 未執行"
                $failedNames | Select-Object -First 30 | ForEach-Object { Write-Host "      失敗：$_" -ForegroundColor Red }
            }
        } else {
            Add-Result "ue-automation" "FAIL" "沒有產生報告（結束碼 $($p.ExitCode)），請看 Saved\TestReports\ue-automation.log"
        }
    }
}

# ── 4. 網頁原型回歸 ──
Head "4. 網頁原型回歸測試"
if (-not $WithProto) {
    Add-Result "proto" "SKIP" "加 -WithProto 才跑"
} else {
    $node = Get-Command node -ErrorAction SilentlyContinue
    $testDir = Join-Path $root "docs\網頁原型\tests"
    if (-not $node) { Add-Result "proto" "SKIP" "找不到 node" }
    else {
        Push-Location $testDir
        foreach ($f in Get-ChildItem -Filter "proto*.js") {
            & node $f.Name *>&1 | Out-File (Join-Path $reportDir ($f.BaseName + ".log")) -Encoding utf8
            if ($LASTEXITCODE -eq 0) { Add-Result $f.BaseName "PASS" "" } else { Add-Result $f.BaseName "FAIL" "詳見 Saved\TestReports\$($f.BaseName).log" }
        }
        Pop-Location
    }
}

# ── 總表 ──
$sw.Stop()
Write-Host "`n========================================"
$results | Format-Table -AutoSize | Out-String | Write-Host
$nf = @($results | Where-Object { $_.Status -eq 'FAIL' }).Count
$col = if ($nf -eq 0) { 'Green' } else { 'Red' }
Write-Host ("  失敗 {0} 步，用時 {1:n0} 秒" -f $nf, $sw.Elapsed.TotalSeconds) -ForegroundColor $col
Write-Host "========================================"
if ($nf -gt 0) { exit 1 } else { exit 0 }
