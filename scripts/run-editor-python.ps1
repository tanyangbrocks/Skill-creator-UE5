<#
.SYNOPSIS
  用命令列（commandlet）執行 Editor 端的 Python 腳本，不用開 Editor、不用人在 Console 輸入 py。
  這是「需要 Editor 才能做的資產操作」的標準做法（CLAUDE.md「最小化使用者手動 Editor 操作」）。

.EXAMPLE
  .\scripts\run-editor-python.ps1 import_assets.py
  .\scripts\run-editor-python.ps1 generate_placeholders.py, import_icons.py

.NOTES
  - 執行前要關掉 Editor（commandlet 與開著的 Editor 會搶同一個專案）。
  - 需要專案已啟用 Python Editor Script Plugin（原本在 Console 輸入 py 能跑就已經啟用）。
  - 腳本內用 `import unreal` 的寫法與在 Console 執行相同；失敗時本腳本會以非 0 結束碼結束。
  - 2026-12-25 由雲端寫成、尚未在電腦端實測；第一次用請看輸出，有問題讓電腦端 AI 修。
#>
param(
    [Parameter(Mandatory = $true, Position = 0)][string[]]$Scripts,
    [string]$UProject = (Join-Path (Split-Path -Parent $PSScriptRoot) "SkillCreatorUE5.uproject"),   # 預設用這份 repo 自己的 uproject（2027-01-02 改用 $PSScriptRoot：用 -File 呼叫時 $MyInvocation.MyCommand.Path 在參數預設值裡是空的）
    [string]$UERoot   = "C:\Program Files\Epic Games\UE_5.9",
    [switch]$Render   # 腳本要編譯材質、貼圖壓縮等需要渲染器時加（commandlet 預設沒有 RHI）
)

$ErrorActionPreference = "Stop"
$Cmd = Join-Path $UERoot "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
if (-not (Test-Path $Cmd)) { throw "找不到 $Cmd（UE 安裝路徑不同請用 -UERoot 指定）" }

foreach ($S in $Scripts) {
    $Path = if (Test-Path $S) { (Resolve-Path $S).Path } else { Join-Path (Split-Path $UProject) $S }
    if (-not (Test-Path $Path)) { throw "找不到腳本：$S" }
    Write-Host "== 執行 $Path =="
    # 2027-01-02 修：以前 $Extra 是單一字串，@Extra 會被拆成一個字元一個參數（「- A l l o w …」），-Render 等於沒給，材質編譯會失敗
    [string[]]$Extra = @()
    if ($Render) { $Extra = @("-AllowCommandletRendering") }
    & $Cmd $UProject "-run=pythonscript" "-script=$Path" -unattended -nopause -nosplash -stdout -utf8output @Extra
    if ($LASTEXITCODE -ne 0) { throw "腳本失敗（結束碼 $LASTEXITCODE）：$S" }
}
Write-Host "全部完成"
