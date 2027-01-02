<#
.SYNOPSIS
  啟動／查看／關閉「帶 MCP 伺服器的 Editor」，讓各 session 能透過 MCP（mcp__unreal-editor__*）操作 Editor，
  包括查詢使用者的 Fab 庫、把 Fab 素材加進專案。

.DESCRIPTION
  Action=start（預設）：
    1. 已經有這個專案的 Editor 在跑 → 不重開，只確認 MCP 埠是否通，印出狀態。
    2. 有編譯在跑（UnrealBuildTool／MSBuild）→ 拒絕啟動（會互搶 Intermediate／Binaries），要加 -Force 才硬開。
    3. 啟動 Editor，帶 -ModelContextProtocolStartServer -ModelContextProtocolPort=<Port>，等 MCP 埠連得上才回報成功。
    4. 把 pid、埠、log 路徑寫到 <專案>\Saved\mcp-editor.json（資訊用；判斷以實際行程為準）。
  Action=status：印出 Editor 與 MCP 埠狀態（不啟動任何東西）。
  Action=stop：正常關閉「這個專案的」Editor（送關閉視窗訊息，等最多 90 秒；沒關掉不會硬砍，加 -Kill 才砍）。

  MCP 埠預設 8000（使用者的 ~/.claude.json 的 unreal-editor 伺服器指向 http://localhost:8000/mcp）。
  同一時間只能有一個 Editor 佔 8000；要同時開兩個專案就要改 -Port，那個 Editor 只有改過 MCP 設定的 session 才連得到。

.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File scripts\start-editor.ps1
  powershell -NoProfile -ExecutionPolicy Bypass -File scripts\start-editor.ps1 -Action status
  powershell -NoProfile -ExecutionPolicy Bypass -File scripts\start-editor.ps1 -Action stop
  powershell -NoProfile -ExecutionPolicy Bypass -File scripts\start-editor.ps1 -NullRhi     # 不開畫面（沒有 GPU 算圖；Fab 素材匯入、查庫夠用，材質編譯不行）

.NOTES
  使用說明與規則見 docs/指南-Editor與Fab素材.md。
  2027-01-02 由 Claude 寫成。
#>
param(
    [ValidateSet("start", "status", "stop")][string]$Action = "start",
    [string]$UProject = (Join-Path (Split-Path -Parent $PSScriptRoot) "SkillCreatorUE5.uproject"),
    [string]$UERoot = "C:\Program Files\Epic Games\UE_5.9",
    [int]$Port = 8000,
    [int]$TimeoutSec = 300,
    [switch]$NullRhi,
    [switch]$Force,
    [switch]$Kill,
    [string[]]$ExtraArgs = @()
)
$ErrorActionPreference = "Stop"
$UProject = (Resolve-Path $UProject).Path
$ProjDir = Split-Path -Parent $UProject
$ProjName = [System.IO.Path]::GetFileNameWithoutExtension($UProject)
$StateFile = Join-Path $ProjDir "Saved\mcp-editor.json"
$LogFile = Join-Path $ProjDir ("Saved\Logs\" + $ProjName + ".log")
$Exe = Join-Path $UERoot "Engine\Binaries\Win64\UnrealEditor.exe"

function Norm([string]$s) { return ($s -replace '/', '\').ToLowerInvariant() }

# 這個專案的 Editor 行程（UnrealEditor.exe，不含 -Cmd 的 commandlet）；用命令列裡的 .uproject 路徑比對
function Get-ProjectEditors {
    $me = Norm $UProject
    $list = @()
    foreach ($p in (Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe'")) {
        if ($p.CommandLine -and (Norm $p.CommandLine).Contains($me)) { $list += $p }
    }
    return $list
}

function Test-PortOpen([int]$P) {
    $c = New-Object System.Net.Sockets.TcpClient
    try {
        $iar = $c.BeginConnect("127.0.0.1", $P, $null, $null)
        if ($iar.AsyncWaitHandle.WaitOne(800) -and $c.Connected) { $c.EndConnect($iar); return $true }
        return $false
    } catch { return $false } finally { $c.Close() }
}

function Get-Builds {
    $hit = @()
    foreach ($p in (Get-CimInstance Win32_Process)) {
        if (-not $p.CommandLine) { continue }
        if ($p.Name -match '^(UnrealBuildTool|MSBuild)' -or ($p.Name -eq 'dotnet.exe' -and $p.CommandLine -match 'UnrealBuildTool') -or $p.Name -eq 'UnrealEditor-Cmd.exe' -or $p.Name -eq 'RunUAT.exe') { $hit += $p }
    }
    return $hit
}

function Show-Status($eds) {
    if ($eds.Count -eq 0) { Write-Host "Editor：沒有在跑（專案 $ProjName）"; return }
    foreach ($e in $eds) { Write-Host ("Editor：pid {0}，啟動於 {1}" -f $e.ProcessId, $e.CreationDate) }
    $open = Test-PortOpen $Port
    Write-Host ("MCP 埠 {0}：{1}" -f $Port, $(if ($open) { "可連線 → http://127.0.0.1:$Port/mcp" } else { "還連不上（Editor 可能還在載入，或沒帶 -ModelContextProtocolStartServer）" }))
    Write-Host "Log：$LogFile"
}

$editors = Get-ProjectEditors

if ($Action -eq "status") { Show-Status $editors; exit 0 }

if ($Action -eq "stop") {
    if ($editors.Count -eq 0) { Write-Host "沒有這個專案的 Editor 在跑"; exit 0 }
    foreach ($e in $editors) {
        $proc = Get-Process -Id $e.ProcessId -ErrorAction SilentlyContinue
        if (-not $proc) { continue }
        Write-Host "關閉 Editor pid $($e.ProcessId)…"
        [void]$proc.CloseMainWindow()
        if (-not $proc.WaitForExit(90000)) {
            if ($Kill) { Write-Host "90 秒沒關掉，依 -Kill 強制結束"; $proc.Kill() }
            else { Write-Host "90 秒內沒關掉（可能在等存檔對話框，請看畫面）；不會硬砍，要砍請加 -Kill"; exit 2 }
        }
    }
    Write-Host "已關閉"
    exit 0
}

# ---- start ----
if ($editors.Count -gt 0) {
    Write-Host "這個專案的 Editor 已經在跑，不重開。"
    Show-Status $editors
    exit 0
}
if (-not (Test-Path $Exe)) { throw "找不到 $Exe（UE 路徑不同請用 -UERoot）" }
if (Test-PortOpen $Port) { throw "埠 $Port 已被別的程式占用（可能是別的專案的 Editor）。換埠用 -Port，或先關掉那個 Editor。" }
$builds = Get-Builds
if ($builds.Count -gt 0 -and -not $Force) {
    Write-Host "偵測到編譯／commandlet／打包行程在跑，拒絕啟動 Editor（會互搶 Intermediate 與 Binaries）："
    foreach ($b in $builds) { Write-Host ("  {0} pid {1}" -f $b.Name, $b.ProcessId) }
    Write-Host "等它們結束，或確定不衝突時加 -Force。"
    exit 3
}

$EdArgs = @("`"$UProject`"", "-ModelContextProtocolStartServer", "-ModelContextProtocolPort=$Port", "-log")
if ($NullRhi) { $EdArgs += @("-nullrhi", "-nosplash") }
$EdArgs += $ExtraArgs
Write-Host "啟動 Editor：$Exe $($EdArgs -join ' ')"
$proc = Start-Process -FilePath $Exe -ArgumentList $EdArgs -PassThru
New-Item -ItemType Directory -Force (Split-Path $StateFile) | Out-Null
(@{ pid = $proc.Id; port = $Port; uproject = $UProject; log = $LogFile; started = (Get-Date).ToString("s"); nullrhi = [bool]$NullRhi } | ConvertTo-Json) | Set-Content -Encoding UTF8 $StateFile

$sw = [Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt $TimeoutSec) {
    Start-Sleep -Seconds 3
    $p = Get-Process -Id $proc.Id -ErrorAction SilentlyContinue
    if (-not $p) {
        Write-Host "Editor 在載入途中結束了。Log 最後幾行："
        if (Test-Path $LogFile) { Get-Content $LogFile -Tail 25 }
        exit 4
    }
    if (Test-PortOpen $Port) {
        Write-Host ("MCP 已就緒（{0:N0} 秒）→ http://127.0.0.1:{1}/mcp ；Editor pid {2}" -f $sw.Elapsed.TotalSeconds, $Port, $proc.Id)
        Write-Host "Log：$LogFile"
        Write-Host "Session 裡用 mcp__unreal-editor__*（list_toolsets／describe_tools／call_tool）；Fab 工具見 docs/指南-Editor與Fab素材.md"
        exit 0
    }
}
Write-Host "等了 $TimeoutSec 秒 MCP 埠還是連不上。Editor 還活著（pid $($proc.Id)），可能還在載入；稍後用 -Action status 再看。Log：$LogFile"
exit 5
