# scripts/run-spellbaseline.ps1
# 不開視窗啟動遊戲（-nullrhi），自動進世界、跑 SpellBaseline、結束；把 [SpellBaseline] 行存檔並和基準比對。
# 用法：.\scripts\run-spellbaseline.ps1 -Out docs\history\spellbaseline-after-step1.log [-Baseline docs\history\spellbaseline-before.log]
# 比對規則（docs/給電腦端-施法解耦驗證清單.md）：以 cast、mp…Δ、cost、ap 為準；血量只看有沒有掉（兩份都不掉也算一致）。
# 結束碼：0 一致、1 不一致、2 沒跑出結果、5 電腦忙。
param([Parameter(Mandatory=$true)][string]$Out, [string]$Baseline = "docs\history\spellbaseline-before.log")
$root = Split-Path $PSScriptRoot -Parent
$uproject = Join-Path $root "SkillCreatorUE5.uproject"
$raw = Join-Path $root "Hosts\SkillPanelHost\Saved\BuildLogs\baseline-run.log"
$busy = Get-CimInstance Win32_Process | Where-Object { $_.Name -match '^(UnrealEditor|UnrealEditor-Cmd|AutomationTool|SkillCreatorUE5.*)\.exe$' -or ($_.Name -eq 'dotnet.exe' -and $_.CommandLine -match 'UnrealBuildTool|AutomationTool|BuildCookRun') }
if ($busy) { Write-Host "電腦忙（$($busy[0].Name)），不跑"; exit 5 }
$p = Start-Process "C:\Program Files\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -ArgumentList "`"$uproject`"",'/Game/MainMap','-game','-nullrhi','-AutoStart','-AutoSpellBaseline','-unattended','-nosplash','-nosound',"-ABSLOG=$raw" -PassThru -WindowStyle Hidden
if (-not $p.WaitForExit(420000)) { Stop-Process -Id $p.Id -Force; Write-Host "逾時，已停止自己啟動的行程" }
$lines = @(Select-String -Path $raw -Pattern '\[SpellBaseline\]' | ForEach-Object { ($_.Line -replace '^\[[^\]]*\]\[[^\]]*\]LogTemp: ','').Trim() })
if ($lines.Count -lt 10) { Write-Host "沒跑出結果（$($lines.Count) 行）"; exit 2 }
$enc = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllLines((Join-Path $root $Out), $lines, $enc)
Write-Host "已存 $($lines.Count) 行 → $Out"
$bPath = Join-Path $root $Baseline
if (-not (Test-Path $bPath)) { Write-Host "沒有基準檔，略過比對"; exit 0 }
function Norm($l) { ($l -replace 'pos=\([^)]*\)','' -replace 'targetHp=[-0-9.]+','' -replace 'targetHpBefore=[-0-9.]+','' -replace 'hpDelta=[-0-9.]+','').Trim() }
$a = @(Get-Content $bPath -Encoding UTF8 | ForEach-Object { Norm $_ })
$b = @($lines | ForEach-Object { Norm $_ })
$diff = Compare-Object $a $b
if ($diff) { Write-Host "與基準不一致："; $diff | ForEach-Object { Write-Host ("  {0} {1}" -f $_.SideIndicator, $_.InputObject) }; exit 1 }
Write-Host "與基準一致"; exit 0
