<#
.SYNOPSIS
  從腳本重建所有「生成資產」（物品／生物／結構元件模型、物品與材質圖示、技能面板素材、登記表）。
  這些 .uasset 與生成的 FBX／PNG 不進 git，換電腦或重新拉取後跑這支即可。

.EXAMPLE
  .\scripts\rebuild-assets.ps1                  # 生成 + 匯入（Editor 目標要已編譯過）
  .\scripts\rebuild-assets.ps1 -Build           # 先編譯 Editor 目標（匯入生物登記表要用到 C++ 結構）
  .\scripts\rebuild-assets.ps1 -GenerateOnly    # 只做 Blender／Python 生成，不碰 Editor
  .\scripts\rebuild-assets.ps1 -ImportOnly      # 只匯入（FBX／PNG 已經有了）
  .\scripts\rebuild-assets.ps1 -SkillPanel      # 一併重建技能面板圖示與底圖（要 Node + Playwright）
  .\scripts\rebuild-assets.ps1 -Player          # 一併匯入玩家與魔劍（來源 FBX 不在 git，要自己放進 asset\3d）
  .\scripts\rebuild-assets.ps1 -AttackSetup     # 匯入後加攻擊動畫的近戰判定通知＋建骨架 Physics Asset（要先編譯過 C++；設定在 asset\data\attack_anim_setup.json）

.NOTES
  - 不刪任何檔案：生成腳本對已存在的 FBX／PNG 自動跳過（要重生請先自行處理舊檔），匯入腳本是覆蓋同名資產。
  - 執行前要關掉 Editor，且不能有別的編譯、匯入、打包行程用同一個專案。
  - 匯入走 commandlet（run-editor-python.ps1），不用開 Editor。
#>
param(
    [switch]$Build, [switch]$GenerateOnly, [switch]$ImportOnly,
    [switch]$SkillPanel, [switch]$Player, [switch]$AttackSetup,
    [string]$Blender = "C:\Program Files\Blender Foundation\Blender 5.1\blender.exe",
    [string]$UERoot  = "C:\Program Files\Epic Games\UE_5.9"
)
$ErrorActionPreference = "Stop"
$Repo = Split-Path -Parent $PSScriptRoot
Set-Location $Repo
function Step($t) { Write-Host "`n=== $t ===" -ForegroundColor Cyan }

if ($GenerateOnly -and $ImportOnly) { throw "-GenerateOnly 與 -ImportOnly 不能同時用" }

if (-not $ImportOnly) {
    if (-not (Test-Path $Blender)) { throw "找不到 Blender：$Blender（用 -Blender 指定）" }
    foreach ($s in "generate_models.py", "generate_mobs.py", "generate_scenery.py") {
        Step "Blender 生成 $s"
        & $Blender --background --python (Join-Path $Repo $s)
        if ($LASTEXITCODE -ne 0) { throw "$s 失敗（結束碼 $LASTEXITCODE）" }
    }
    Step "物品圖示（PIL）generate_icons.py"
    python (Join-Path $Repo "generate_icons.py"); if ($LASTEXITCODE -ne 0) { throw "generate_icons.py 失敗" }
    Step "材質／物品圖示（Blender 渲染）render_icons.py"
    & $Blender --background --python (Join-Path $Repo "render_icons.py")
    if ($LASTEXITCODE -ne 0) { throw "render_icons.py 失敗" }
    if ($SkillPanel) {
        Step "技能面板圖示 gen-skill-icons.js"
        node (Join-Path $Repo "scripts\gen-skill-icons.js"); if ($LASTEXITCODE -ne 0) { throw "gen-skill-icons.js 失敗" }
    }
}

if (-not $GenerateOnly) {
    $busy = Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -match '^(UnrealEditor|UnrealEditor-Cmd|dotnet|cl|link)$' }
    if ($busy) { throw "有行程在用專案，請等結束再跑：" + (($busy | ForEach-Object { "$($_.ProcessName)($($_.Id))" }) -join ", ") }

    if ($Build) {
        Step "編譯 Editor 目標"
        & (Join-Path $UERoot "Engine\Build\BatchFiles\Build.bat") SkillCreatorUE5Editor Win64 Development (Join-Path $Repo "SkillCreatorUE5.uproject") -WaitMutex
        if ($LASTEXITCODE -ne 0) { throw "編譯失敗（結束碼 $LASTEXITCODE）" }
    }

    $run = Join-Path $PSScriptRoot "run-editor-python.ps1"
    $scripts = @("import_items.py", "import_scenery.py", "import_icons.py", "import_mobs.py")
    if ($Player) { $scripts += "import_assets.py" }
    if ($SkillPanel) { $scripts += @("scripts\import_skill_icons.py", "scripts\import_ui_bases.py", "scripts\make_skedit_registry.py") }
    if ($AttackSetup) { $scripts += @("scripts\setup_attack_anims.py", "scripts\setup_body_colliders.py") }   # 設定來源 asset\data\attack_anim_setup.json；缺漏會讓腳本失敗
    $scripts += "scripts\make_game_asset_registry.py"   # 最後：掃已匯入的素材填登記表
    foreach ($s in $scripts) {
        Step "匯入 $s"
        & $run $s -UERoot $UERoot
    }
}
Write-Host "`n重建完成" -ForegroundColor Green
