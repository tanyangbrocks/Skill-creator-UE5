# link-plugins.ps1 — 一鍵把技能系統外掛「連結」進另一個 UE 專案（不複製；原始碼只有 repo 這一份）。
# 用法：
#   powershell -ExecutionPolicy Bypass -File link-plugins.ps1 -Project "D:\MyGame"            （資料夾或 .uproject 路徑都可以）
#   選項：
#     -Plugins AbilitySystem,SkillEditorUI   要連結哪些（預設兩個；只要執行引擎不要面板就只給 AbilitySystem）
#     -NoUProject                            只建連結，不動 .uproject
#     -NoGuide                               不在專案根目錄寫「技能系統使用規則.md」指標檔
#     -Remove                                移除這些連結（只刪連結本身，不會動 repo 的原始碼）
#     -DryRun                                只印出會做什麼，不實際改
#
# 做的事：
#   1. 在 <專案>\Plugins\ 建立資料夾連結（Junction）指向 <repo>\Plugins\<外掛>；不需要系統管理員權限。
#   2. 預設會在 .uproject 的 Plugins 啟用：StructUtils、AbilitySystem，以及（有連結的話）SkillEditorUI；
#      修改前先存備份 <專案>.uproject.bak。
#   3. 印出還要你手動做的事（遊戲模組 Build.cs 加依賴、gitignore、接遊戲端注入點）。
#
# 注意：連結＝同一份原始碼。在 repo 改外掛，所有掛上的專案都會一起變；各專案各自編譯。
# 注意：只有 Windows 的 Junction；目標專案必須和 repo 在同一台電腦。
# ⚠️ 這支腳本是在沒有 PowerShell 的雲端環境寫的，**從未執行過**；先加 -DryRun 看輸出，有錯請貼回來。

param(
    [Parameter(Mandatory = $true)][string]$Project,
    [string[]]$Plugins = @("AbilitySystem", "SkillEditorUI"),
    [switch]$NoUProject,
    [switch]$NoGuide,
    [switch]$Remove,
    [switch]$DryRun
)

$ErrorActionPreference = "Stop"
$repo = $PSScriptRoot

# ── 找專案 ──
if (-not (Test-Path $Project)) { throw "找不到專案路徑：$Project" }
$projItem = Get-Item $Project
if ($projItem.PSIsContainer) {
    $projDir = $projItem.FullName
    $uprojects = @(Get-ChildItem -Path $projDir -Filter *.uproject -File)
    if ($uprojects.Count -eq 0) { throw "$projDir 裡沒有 .uproject；這不像 UE 專案資料夾" }
    if ($uprojects.Count -gt 1) { throw "$projDir 裡有多個 .uproject，請直接指定 .uproject 檔路徑" }
    $uprojectPath = $uprojects[0].FullName
} else {
    if ($projItem.Extension -ne ".uproject") { throw "$Project 不是資料夾也不是 .uproject" }
    $projDir = $projItem.DirectoryName
    $uprojectPath = $projItem.FullName
}
if ($projDir.TrimEnd('\') -ieq $repo.TrimEnd('\')) { throw "目標專案不能就是 repo 本身（它有自己的 Plugins）" }

# ── 檢查來源 ──
$known = @("SkillDiag", "AbilitySystem", "SkillEditorUI")
foreach ($p in $Plugins) {
    if ($known -notcontains $p) { throw "不認得的外掛「$p」（可選：$($known -join '、')）" }
    if (-not (Test-Path (Join-Path $repo "Plugins\$p"))) { throw "repo 裡找不到 Plugins\$p：$repo" }
}
if (($Plugins -contains "SkillEditorUI") -and ($Plugins -notcontains "AbilitySystem")) {
    Write-Host "提醒：SkillEditorUI 依賴 AbilitySystem，已自動一併處理 AbilitySystem。" -ForegroundColor Yellow
    $Plugins = @("AbilitySystem") + $Plugins
}
if ($Plugins -notcontains "SkillDiag") { $Plugins = @("SkillDiag") + $Plugins }   # log 外掛：AbilitySystem 與 SkillEditorUI 都依賴

function Say($tag, $msg, $color = "Gray") { Write-Host ("  [{0}] {1}" -f $tag, $msg) -ForegroundColor $color }

Write-Host "`n專案：$uprojectPath"
Write-Host "repo ：$repo"
if ($DryRun) { Write-Host "（DryRun：只顯示，不實際改動）" -ForegroundColor Yellow }

# ── 1. 連結 ──
Write-Host "`n== 1. 外掛連結 ==" -ForegroundColor Cyan
$pluginRoot = Join-Path $projDir "Plugins"
$failed = $false
foreach ($name in $Plugins) {
    $link = Join-Path $pluginRoot $name
    $target = Join-Path $repo "Plugins\$name"
    $exists = Test-Path $link
    $isLink = $false
    if ($exists) { $isLink = [bool]((Get-Item $link -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) }

    if ($Remove) {
        if (-not $exists) { Say "略過" "$name：本來就沒有" "DarkGray"; continue }
        if (-not $isLink) { Say "失敗" "$link 是真的資料夾（不是連結），不敢刪，請手動處理" "Red"; $failed = $true; continue }
        if ($DryRun) { Say "將移除" $link; continue }
        # 只移除連結本身：用 .NET 刪除 reparse point，不會跟進去刪 repo 的檔案
        [System.IO.Directory]::Delete($link, $false)
        Say "已移除" $link "Green"
        continue
    }

    if ($exists -and $isLink) {
        $current = (Get-Item $link -Force).Target
        if ($current -and (($current | Select-Object -First 1).TrimEnd('\') -ieq $target.TrimEnd('\'))) { Say "已存在" "$name 已連到正確位置" "DarkGray"; continue }
        Say "失敗" "$link 是連結，但指向 $current（不是這個 repo）；請先用 -Remove 或手動移除" "Red"; $failed = $true; continue
    }
    if ($exists) { Say "失敗" "$link 已存在且是真的資料夾（可能是複製進去的舊版）；請先備份並刪除再重跑" "Red"; $failed = $true; continue }
    if ($DryRun) { Say "將建立" "$link → $target"; continue }
    New-Item -ItemType Directory -Force -Path $pluginRoot | Out-Null
    New-Item -ItemType Junction -Path $link -Target $target | Out-Null
    Say "已建立" "$link → $target" "Green"
}
if ($failed) { throw "有連結沒處理成功，請看上面的訊息" }

# ── 2. .uproject ──
if ($Remove -or $NoUProject) {
    Write-Host "`n== 2. .uproject ==" -ForegroundColor Cyan
    Say "略過" ($(if ($Remove) { "-Remove 不改 .uproject（外掛啟用項請自行決定是否移除）" } else { "-NoUProject" })) "DarkGray"
} else {
    Write-Host "`n== 2. 在 .uproject 啟用外掛 ==" -ForegroundColor Cyan
    $json = Get-Content $uprojectPath -Raw -Encoding UTF8 | ConvertFrom-Json
    if (-not ($json.PSObject.Properties.Name -contains "Plugins")) { $json | Add-Member -NotePropertyName Plugins -NotePropertyValue @() }
    $list = New-Object System.Collections.ArrayList
    foreach ($e in @($json.Plugins)) { if ($null -ne $e) { [void]$list.Add($e) } }
    $want = @("StructUtils") + $Plugins
    $changed = $false
    foreach ($name in $want) {
        $hit = $list | Where-Object { $_.Name -eq $name } | Select-Object -First 1
        if ($hit) {
            if ($hit.Enabled -eq $true) { Say "已啟用" $name "DarkGray" }
            else { if (-not $DryRun) { $hit.Enabled = $true }; Say "改為啟用" $name; $changed = $true }
        } else {
            if (-not $DryRun) { [void]$list.Add([pscustomobject]@{ Name = $name; Enabled = $true }) }
            Say "新增啟用" $name; $changed = $true
        }
    }
    if ($changed -and -not $DryRun) {
        Copy-Item $uprojectPath "$uprojectPath.bak" -Force
        $json.Plugins = $list.ToArray()
        $text = $json | ConvertTo-Json -Depth 20
        [System.IO.File]::WriteAllText($uprojectPath, $text, (New-Object System.Text.UTF8Encoding($false)))
        Say "已寫入" "$uprojectPath（備份：$uprojectPath.bak；縮排格式可能和原檔不同，內容不變）" "Green"
    }
}

# ── 2b. 給 AI 的指標檔 ──
if (-not $Remove -and -not $NoGuide) {
    Write-Host "`n== 2b. 寫給 AI 的使用規則指標檔 ==" -ForegroundColor Cyan
    $guideFile = Join-Path $projDir "技能系統使用規則.md"
    $guideText = @"
# 技能系統使用規則（自動產生，指向 repo 內的正本）

本專案的 ``Plugins/AbilitySystem`` 與 ``Plugins/SkillEditorUI`` 是**連結**，原始碼在：

    $repo

**任何 AI 在本專案使用、接入或修改技能系統之前，必須先完整讀：**

    $repo\docs\使用技能系統-給AI.md

重點（細節看上面那份）：
- 外掛原始碼只有 repo 一份；不要在本專案為了編譯而改外掛，遊戲相關程式寫在本專案自己的模組。
- 外掛不可依賴本專案的程式；遊戲端只透過 FExecutionContext／FSpellRunner 的注入函式接入（docs\spell-host-interface.md）。
- OpCode／EBlockType 等列舉只能在尾端追加（存檔相容，docs\skill-save-format.md）。
- 改外掛的 .h 要關 Editor 完整 Rebuild。
- 回覆一律繁體中文。
"@
    if ($DryRun) { Say "將寫入" $guideFile }
    elseif (Test-Path $guideFile) { Say "已存在" "$guideFile（不覆蓋）" "DarkGray" }
    else { [System.IO.File]::WriteAllText($guideFile, $guideText, (New-Object System.Text.UTF8Encoding($true))); Say "已寫入" $guideFile "Green" }
}

# ── 3. 還要手動做的事 ──
if (-not $Remove) {
    Write-Host "`n== 3. 接下來要你自己做的 ==" -ForegroundColor Cyan
    Write-Host @"
  a) 遊戲模組的 Build.cs，PublicDependencyModuleNames 加上：
         "AbilitySystem"$(if ($Plugins -contains 'SkillEditorUI') { ', "SkillEditorUI"' })
  b) 目標專案若用 git：在它的 .gitignore 加上
         Plugins/AbilitySystem/
         Plugins/SkillEditorUI/
     （連結本身不要進版本控制；別人要用時各自執行這支腳本）
  c) 遊戲端要接線：技能執行需要的查詢（實體、投射物、狀態、扣 MP…）是 FExecutionContext 的注入點，
     見 repo 的 docs\spell-host-interface.md。
  d) 建議在目標專案的 CLAUDE.md（或 AGENTS.md）加一行：「使用技能系統前先讀 技能系統使用規則.md」，AI 才會自動去讀。
  e) 接好後：產生專案檔 → 編譯。改了外掛的 .h 要關 Editor 完整 Rebuild。
"@
}
