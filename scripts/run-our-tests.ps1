# scripts/run-our-tests.ps1
# 不開視窗跑我們自己的自動測試（SkillCreatorCore.NPC、SkillCreatorRuntime.NPC／SpellCaster、AbilitySystem 外掛），並只統計「我們的」結果
# （過濾字串 AbilitySystem 也會比對到引擎自帶的 System.AbilitySystem.* 測試，那些排除）。
# 結束碼：0 全過、1 有失敗、2 沒跑出結果、5 電腦忙。
param([int]$ExpectAtLeast = 98)
$root = Split-Path $PSScriptRoot -Parent
$uproject = Join-Path $root "SkillCreatorUE5.uproject"
$raw = Join-Path $root "Hosts\SkillPanelHost\Saved\BuildLogs\tests-ours.log"
$busy = Get-CimInstance Win32_Process | Where-Object { $_.Name -match '^(UnrealEditor|UnrealEditor-Cmd|AutomationTool|SkillCreatorUE5.*)\.exe$' -or ($_.Name -eq 'dotnet.exe' -and $_.CommandLine -match 'UnrealBuildTool|AutomationTool|BuildCookRun') }
if ($busy) { Write-Host "電腦忙（$($busy[0].Name)），不跑"; exit 5 }
$p = Start-Process "C:\Program Files\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -ArgumentList "`"$uproject`"",'-ExecCmds="Automation RunTests SkillCreatorCore.NPC+SkillCreatorRuntime.NPC+SkillCreatorRuntime.SpellCaster+AbilitySystem; Quit"','-unattended','-nullrhi','-nosplash',"-ABSLOG=$raw" -PassThru -WindowStyle Hidden
if (-not $p.WaitForExit(1500000)) { Stop-Process -Id $p.Id -Force; Write-Host "逾時，已停止自己啟動的行程" }
$res = @(Select-String -Path $raw -Pattern 'Test Completed\. Result=\{(\w+)\} Name=\{[^}]*\} Path=\{([^}]*)\}' | ForEach-Object { [pscustomobject]@{ R=$_.Matches[0].Groups[1].Value; P=$_.Matches[0].Groups[2].Value } } | Where-Object { -not $_.P.StartsWith('System.') })
$fail = @($res | Where-Object { $_.R -ne 'Success' })
Write-Host ("我們的測試：{0} 個，失敗 {1}" -f $res.Count, $fail.Count)
$fail | ForEach-Object { Write-Host ("  失敗：" + $_.P) }
if ($res.Count -lt $ExpectAtLeast) { Write-Host "數量少於預期（$ExpectAtLeast）"; exit 2 }
if ($fail.Count -gt 0) { exit 1 }
exit 0
