# 基準測試批次：依序用不同旗標啟動打包版遊戲（-Benchmark 會自動走固定路線並關閉），收集 log 與逐幀 CSV，輸出摘要。
# 用法：powershell -ExecutionPolicy Bypass -File scripts\run-benchmark.ps1 [-Sets 'base','noocc','noshadow','lod']
# 只啟動、等待並讀取檔案；不刪除任何東西（舊結果以時間戳另存）。
param(
  [string[]]$Sets = @('base','notsr','noclouds','notransvol','noao','noocc','noshadow','lod'),
  [string]$Exe = 'C:\SkillCreatorUE5\_main59\Packaged\Windows\SkillCreatorUE5\Binaries\Win64\SkillCreatorUE5.exe',
  [int]$TimeoutSec = 420
)
$Sets = @($Sets | ForEach-Object { $_ -split ',' })
$flagMap = @{ notsr='-NoTSR'; noclouds='-NoClouds'; notransvol='-NoTransVol'; noao='-NoAO'; base=''; noocc='-NoOcclusion'; noshadow='-NoShadow'; lod='-LodOn'; nolod='-NoLod'; low='-NoTSR -NoClouds -NoShadow -ExecCmds="r.ScreenPercentage 60"'; sp60='-ExecCmds="r.ScreenPercentage 60"'; ntc='-NoTSR -NoClouds'; jobs3='-MaxJobs=3'; jobs4='-MaxJobs=4'; jobs12='-MaxJobs=12'; cap1='-ApplyCap=1'; cap8='-ApplyCap=8'; landcol='-LandscapeCollision'; nolayer=''; all='-NoOcclusion -NoShadow -LodOn' }
$saved = Join-Path (Split-Path (Split-Path (Split-Path $Exe))) 'Saved'
$logPath = Join-Path $saved 'Logs\SkillCreatorUE5.log'
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$outDir = Join-Path $saved "Bench\runs_$stamp"
New-Item -ItemType Directory -Force $outDir | Out-Null
if (Get-Process -Name 'SkillCreatorUE5*' -ErrorAction SilentlyContinue) { Write-Error '已有 SkillCreatorUE5 行程在執行，請先關閉'; exit 1 }
$summary = @()
foreach ($set in $Sets) {
  $flags = $flagMap[($set -replace '\d+$','')]; if ($null -eq $flags) { $flags = '' }
  Write-Host "== 執行組別 $set（旗標：$flags）"
  $args = "-Benchmark -BenchLabel=$set -windowed -ResX=1280 -ResY=720 -nosplash -unattended $flags"
  $llamaBefore = @(Get-Process llama-server -ErrorAction SilentlyContinue | ForEach-Object { $_.Id })   # 遊戲啟動時會自己啟動 NPC 語言模型伺服器，強制關遊戲會留下它（每個約 4GB 提交記憶體）
  $p = Start-Process -FilePath $Exe -ArgumentList $args -PassThru
  $ok = $p.WaitForExit($TimeoutSec * 1000)
  if (-not $ok) { Write-Warning "$set 逾時，停止我啟動的行程 $($p.Id)"; Stop-Process -Id $p.Id -Force }
  Start-Sleep 2
  Get-Process llama-server -ErrorAction SilentlyContinue | Where-Object { $llamaBefore -notcontains $_.Id } | ForEach-Object { Stop-Process -Id $_.Id -Force; Write-Host "已停止本輪新增的 llama-server $($_.Id)" }
  Start-Sleep -Seconds 3
  if (Test-Path $logPath) { Copy-Item $logPath (Join-Path $outDir "$set.log") -Force }
  $csv = Join-Path $saved "Bench\bench_$set.csv"
  if (Test-Path $csv) { Copy-Item $csv (Join-Path $outDir "$set.csv") -Force }
  if (Test-Path (Join-Path $outDir "$set.log")) {
    $summary += Select-String -Path (Join-Path $outDir "$set.log") -Pattern '\[Bench\] (結果|完成|基準模式失敗)' | ForEach-Object { $_.Line }
  }
}
$sumPath = Join-Path $outDir 'summary.txt'
$summary | Out-File $sumPath -Encoding utf8
Write-Host "摘要：$sumPath"; $summary
