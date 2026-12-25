# sync-ui-bases.ps1 — 一個指令：依 scripts/ui-bases.json 從網頁原型截底圖 → 無頭 Editor 匯入 /Game/SkEdUiBases。
# 用法：powershell -ExecutionPolicy Bypass -File scripts\sync-ui-bases.ps1 [-NodeModules <含 playwright 的 node_modules 路徑>]
# 不需要開 Editor（若 Editor 開著，先關閉，或改在 Editor 內執行 scripts/import_ui_bases.py）。
param([string]$NodeModules = "$env:LOCALAPPDATA\Temp\claude\s\526234725035\scratchpad\pw\node_modules")
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$env:NODE_PATH = $NodeModules
node "$root\scripts\capture-ui-bases.js"
$ue = 'C:\Program Files\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
& $ue "$root\Hosts\SkillPanelHost\SkillPanelHost.uproject" "-ExecutePythonScript=$root\scripts\import_ui_bases.py" -unattended -nosplash -NoSound -stdout -FullStdOutLogOutput | Select-String '\[OK\]|Error:'
Write-Host '完成。邊界清單 SkEdUiBases.inc 若有變動，需重新編譯。'
