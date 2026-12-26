# 把 Insights 追蹤檔匯出成 CSV（遊戲執行緒、算繪執行緒、GPU 的時間事件＋計時器名稱表）。只讀追蹤檔、寫新 CSV。
# 用法：scripts\export-insights.ps1 -Trace <.utrace 完整路徑>   輸出在追蹤檔同資料夾
param([Parameter(Mandatory)][string]$Trace)
$exe = 'C:\Program Files\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealInsights.exe'
$dir = (Split-Path $Trace) -replace '\\','/'; $tr = $Trace -replace '\\','/'
$rsp = Join-Path (Split-Path $Trace) 'export_auto.rsp'
@"
TimingInsights.ExportTimers $dir/timers.csv
TimingInsights.ExportTimingEvents $dir/ev_render.csv -threads=RenderThread* -columns=ThreadId,TimerId,StartTime,EndTime,Duration,Depth
TimingInsights.ExportTimingEvents $dir/ev_game.csv -threads=GameThread -columns=ThreadId,TimerId,StartTime,EndTime,Duration,Depth
TimingInsights.ExportTimingEvents $dir/ev_gpu.csv -threads=GPU0-Graphics0 -columns=ThreadId,TimerId,StartTime,EndTime,Duration,Depth
"@ | Out-File $rsp -Encoding ascii
& $exe "-OpenTraceFile=$tr" -AutoQuit -NoUI "-ExecOnAnalysisCompleteCmd=@=$($rsp -replace '\\','/')" | Out-Null
Get-ChildItem $dir -Filter 'ev_*.csv' | Select-Object Name, Length
