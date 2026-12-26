<#
.SYNOPSIS
  不開畫面、不用人操作，把技能面板截成 PNG（用 FWidgetRenderer，測試 SkillEditorUI.Snapshot.Panel）。
  開跑前先檢查電腦忙不忙：有人在編譯／打包／開著遊戲或 Editor、C 槽或記憶體吃緊，就等；等太久就放棄，不硬跑。
  跑的時候用低優先權，讓使用者的遊戲優先。

.EXAMPLE
  .\scripts\snapshot-panel.ps1                 # 截到 Hosts\SkillPanelHost\Saved\Screenshots\skill-panel.png
  .\scripts\snapshot-panel.ps1 -Out C:\x.png -WaitMinutes 10
  .\scripts\snapshot-panel.ps1 -Force          # 略過忙碌檢查（只有使用者明說才用）

.NOTES
  - 要先編好 SkillPanelHostEditor（build-panel-only.ps1 不加 -Test 即可）；本腳本不編譯，所以不會搶 UBT 鎖。
  - 不能加 -nullrhi（要真的畫）；用 -RenderOffScreen 不顯示視窗。
  - 不刪任何檔案：舊截圖由測試直接覆寫，用檔案寫入時間確認這次真的重畫過。
  - 結束碼：0 成功、2 電腦太忙放棄、3 截圖失敗。
#>
param(
    [string]$Out = "",
    [int]$MinFreeDiskGB = 8,
    [int]$MinFreeRamGB = 3,
    [int]$WaitMinutes = 5,
    [switch]$Force,
    [string]$EnginePath = "C:\Program Files\Epic Games\UE_5.9"
)
$ErrorActionPreference = "Stop"
$repo = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$uproject = Join-Path $repo "Hosts\SkillPanelHost\SkillPanelHost.uproject"
if (-not $Out) { $Out = Join-Path $repo "Hosts\SkillPanelHost\Saved\Screenshots\skill-panel.png" }
$cmd = Join-Path $EnginePath "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
if (-not (Test-Path $cmd)) { throw "找不到 $cmd" }

function Get-BusyReason {
    $r = @()
    $procs = Get-CimInstance Win32_Process | Where-Object {
        $_.Name -match '^(UnrealEditor|UnrealEditor-Cmd|UnrealBuildTool|AutomationTool|ShaderCompileWorker|UnrealLightmass|SkillCreatorUE5.*|SkillPanelHost.*)\.exe$' -or
        ($_.Name -eq 'dotnet.exe' -and $_.CommandLine -match 'UnrealBuildTool|AutomationTool|BuildCookRun')
    }
    foreach ($p in $procs) { $r += ("{0}（PID {1}）正在執行" -f $p.Name, $p.ProcessId) }
    $free = (Get-PSDrive C).Free / 1GB
    if ($free -lt $MinFreeDiskGB) { $r += ("C 槽只剩 {0:N1} GB（門檻 {1} GB）" -f $free, $MinFreeDiskGB) }
    $os = Get-CimInstance Win32_OperatingSystem
    $ram = $os.FreePhysicalMemory / 1MB
    if ($ram -lt $MinFreeRamGB) { $r += ("可用記憶體只剩 {0:N1} GB（門檻 {1} GB）" -f $ram, $MinFreeRamGB) }
    return $r
}

if (-not $Force) {
    $deadline = (Get-Date).AddMinutes($WaitMinutes)
    while ($true) {
        $busy = Get-BusyReason
        if (-not $busy) { break }
        if ((Get-Date) -gt $deadline) {
            Write-Host "電腦太忙，放棄截圖（不硬跑）：" -ForegroundColor Yellow
            $busy | ForEach-Object { Write-Host "  - $_" }
            exit 2
        }
        Write-Host ("等待中：" + ($busy -join "；"))
        Start-Sleep -Seconds 20
    }
}

New-Item -ItemType Directory -Force -Path (Split-Path $Out) | Out-Null
$start = Get-Date
$log = Join-Path (Split-Path $Out) "snapshot-panel.log"
$ueArgs = @("`"$uproject`"", "-ExecCmds=`"Automation RunTests SkillEditorUI.Snapshot.Panel; Quit`"",
    "-unattended", "-nopause", "-nosplash", "-NoSound", "-RenderOffScreen", "-stdout", "-utf8output",
    "-SnapshotOut=`"$Out`"", "-abslog=`"$log`"")
$proc = Start-Process -FilePath $cmd -ArgumentList $ueArgs -PassThru -WindowStyle Hidden
try { $proc.PriorityClass = 'BelowNormal' } catch {}
$proc | Wait-Process -Timeout 1200 -ErrorAction SilentlyContinue
if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force; Write-Host "逾時，已停止本腳本啟動的程序 $($proc.Id)" -ForegroundColor Red; exit 3 }

if ((Test-Path $Out) -and ((Get-Item $Out).LastWriteTime -ge $start)) { Write-Host "截圖完成：$Out" -ForegroundColor Green; exit 0 }
Write-Host "這次沒有產生新截圖，看 log：$log" -ForegroundColor Red
if (Test-Path $log) { Select-String -Path $log -Pattern 'Error|SNAPSHOT|略過' | Select-Object -Last 8 | ForEach-Object { $_.Line } }
exit 3
