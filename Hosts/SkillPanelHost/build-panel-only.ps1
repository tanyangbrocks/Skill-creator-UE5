# build-panel-only.ps1 — 只編譯「技能核心＋技能面板」（不含世界、地形、NPC、舊積木編輯器）。
# 用法：powershell -ExecutionPolicy Bypass -File Hosts\SkillPanelHost\build-panel-only.ps1 [-Test] [-EnginePath "C:\Program Files\Epic Games\UE_5.9"]
#
# 做的事：
#   1. 在 Hosts\SkillPanelHost\Plugins\ 建立資料夾連結（Junction），指向 repo 的 Plugins\AbilitySystem 與 Plugins\SkillEditorUI
#      （外掛程式碼只有一份；連結不需要系統管理員權限；連結本身被 .gitignore 排除，不會進版本控制）
#   2. 用 UBT 編譯 SkillPanelHostEditor（Win64 Development）
#   3. 加 -Test：用 UnrealEditor-Cmd 無畫面執行 Automation 測試（名稱前綴 SkillEditorUI）
#
# ⚠️ 這支腳本與整個宿主專案是在沒有 UE5 的雲端環境寫的，**從未執行過**。第一次跑若有錯誤（參數、Target 設定、StructUtils 外掛名稱等），
#    請把 Hosts\SkillPanelHost\Saved\BuildLogs\ 裡的 log 結尾貼回來修。
# 若錯誤訊息說找不到 StructUtils 外掛／模組（可能已併入引擎）：把 SkillPanelHost.uproject 與
#    Plugins\AbilitySystem\Source\AbilitySystem\AbilitySystem.Build.cs、AbilitySystem.uplugin 裡的 StructUtils 拿掉再試。

param(
    [switch]$Test,
    [string]$EnginePath = "C:\Program Files\Epic Games\UE_5.9"
)

$ErrorActionPreference = "Stop"
$host_ = $PSScriptRoot
$repo = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$uproject = Join-Path $host_ "SkillPanelHost.uproject"
$logDir = Join-Path $host_ "Saved\BuildLogs"
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$results = New-Object System.Collections.ArrayList
function Add-Result($name, $status, $detail) {
    [void]$results.Add([pscustomobject]@{ Step = $name; Status = $status; Detail = $detail })
    $color = switch ($status) { 'PASS' { 'Green' } 'FAIL' { 'Red' } default { 'DarkGray' } }
    Write-Host ("  [{0}] {1}  {2}" -f $status, $name, $detail) -ForegroundColor $color
}

# ── 1. 資料夾連結 ──
Write-Host "`n== 1. 建立外掛連結 ==" -ForegroundColor Cyan
$pluginRoot = Join-Path $host_ "Plugins"
New-Item -ItemType Directory -Force -Path $pluginRoot | Out-Null
$linkOk = $true
foreach ($name in @("AbilitySystem", "SkillEditorUI")) {
    $link = Join-Path $pluginRoot $name
    $target = Join-Path $repo "Plugins\$name"
    if (-not (Test-Path $target)) { Add-Result "link:$name" "FAIL" "找不到來源 $target"; $linkOk = $false; continue }
    if (Test-Path $link) {
        $item = Get-Item $link -Force
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { Add-Result "link:$name" "PASS" "已存在"; continue }
        Add-Result "link:$name" "FAIL" "$link 是真的資料夾（不是連結），請手動刪除後重跑"; $linkOk = $false; continue
    }
    try { New-Item -ItemType Junction -Path $link -Target $target | Out-Null; Add-Result "link:$name" "PASS" "已建立 → $target" }
    catch { Add-Result "link:$name" "FAIL" $_.Exception.Message; $linkOk = $false }
}

# ── 2. 編譯 ──
Write-Host "`n== 2. 編譯 SkillPanelHostEditor ==" -ForegroundColor Cyan
$buildBat = Join-Path $EnginePath "Engine\Build\BatchFiles\Build.bat"
if (-not $linkOk) { Add-Result "build" "SKIP" "連結沒建好" }
elseif (-not (Test-Path $buildBat)) { Add-Result "build" "FAIL" "找不到 $buildBat（用 -EnginePath 指定）" }
else {
    $buildLog = Join-Path $logDir "build.log"
    & $buildBat SkillPanelHostEditor Win64 Development "-Project=$uproject" -WaitMutex 2>&1 | Tee-Object -FilePath $buildLog | Select-Object -Last 25
    if ($LASTEXITCODE -eq 0) { Add-Result "build" "PASS" "完整 log：$buildLog" }
    else { Add-Result "build" "FAIL" "結束碼 $LASTEXITCODE；完整 log：$buildLog" }
}

# ── 3. 測試 ──
Write-Host "`n== 3. Automation 測試 ==" -ForegroundColor Cyan
if (-not $Test) { Add-Result "test" "SKIP" "加 -Test 才跑" }
elseif (($results | Where-Object { $_.Step -eq "build" -and $_.Status -ne "PASS" })) { Add-Result "test" "SKIP" "編譯沒過" }
else {
    $cmd = Join-Path $EnginePath "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
    $report = Join-Path $logDir "ue"
    if (Test-Path $report) { Remove-Item $report -Recurse -Force }
    $ueLog = Join-Path $logDir "ue-automation.log"
    $ueArgs = @("`"$uproject`"", "-ExecCmds=`"Automation RunTests SkillEditorUI; Quit`"", "-unattended", "-nullrhi", "-nosplash", "-NoSound", "-stdout", "-utf8output", "-ReportExportPath=`"$report`"", "-abslog=`"$ueLog`"")
    $p = Start-Process -FilePath $cmd -ArgumentList $ueArgs -Wait -PassThru -NoNewWindow
    $idx = Join-Path $report "index.json"
    if (Test-Path $idx) {
        $j = Get-Content $idx -Raw -Encoding UTF8 | ConvertFrom-Json
        if ([int]$j.failed -eq 0 -and [int]$j.succeeded -gt 0) { Add-Result "test" "PASS" "$($j.succeeded) 項通過" }
        else { Add-Result "test" "FAIL" "$($j.succeeded) 通過 / $($j.failed) 失敗；log：$ueLog" }
    } else { Add-Result "test" "FAIL" "沒有產生報告（結束碼 $($p.ExitCode)）；log：$ueLog" }
}

Write-Host "`n========================================"
$results | Format-Table -AutoSize | Out-String | Write-Host
$nf = @($results | Where-Object { $_.Status -eq 'FAIL' }).Count
Write-Host ("  失敗 {0} 步" -f $nf) -ForegroundColor $(if ($nf -eq 0) { 'Green' } else { 'Red' })
Write-Host "========================================"
if ($nf -gt 0) { exit 1 } else { exit 0 }
