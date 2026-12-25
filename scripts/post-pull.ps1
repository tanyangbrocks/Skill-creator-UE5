<#
.SYNOPSIS
  拉完新程式後，電腦端一次做完：編譯 → 補資產（佔位模型／圖示／物理材質）。使用者不需要手動操作。
  CLAUDE.md「最小化使用者手動 Editor 操作」規定：需要 Editor 的步驟一律寫成腳本，由電腦端 AI 執行。

.EXAMPLE
  .\scripts\post-pull.ps1            # 編譯＋補資產
  .\scripts\post-pull.ps1 -SkipBuild # 只補資產
  .\scripts\post-pull.ps1 -SkipAssets

.NOTES
  - 執行前關 Editor。改了 .h 用一般 Build 即可（不要 Rebuild；要 Rebuild 先問使用者）。
  - 補資產的腳本都假設「已存在就跳過／覆蓋同名」（generate_placeholders.py、import_assets.py、import_icons.py、
    generate_physical_materials.py），可重複執行；若某支不是這樣，請電腦端 AI 在此註記並修正。
  - 2026-12-25 由雲端寫成、尚未在電腦端實測。
#>
param(
    [switch]$SkipBuild,
    [switch]$SkipAssets,
    [string]$UProject = (Join-Path (Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)) "SkillCreatorUE5.uproject"),   # 預設用這份 repo 自己的專案（在 _split 就不會誤動根目錄的 sandbox）
    [string]$UERoot   = "C:\Program Files\Epic Games\UE_5.9"
)

$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path

if (-not $SkipBuild) {
    $Build = Join-Path $UERoot "Engine\Build\BatchFiles\Build.bat"
    Write-Host "== 編譯（一般 Build）=="
    & $Build "SkillCreatorUE5Editor" Win64 Development "-project=$UProject" -waitmutex
    if ($LASTEXITCODE -ne 0) { throw "編譯失敗（結束碼 $LASTEXITCODE）" }
}

if (-not $SkipAssets) {
    $Root = Split-Path -Parent $Here
    & (Join-Path $Here "run-editor-python.ps1") @(
        (Join-Path $Root "generate_placeholders.py"),
        (Join-Path $Root "import_assets.py"),
        (Join-Path $Root "import_icons.py"),
        (Join-Path $Root "generate_tile_materials.py"),
        (Join-Path $Root "generate_physical_materials.py")
    ) -UProject $UProject -UERoot $UERoot
}
Write-Host "post-pull 完成"
