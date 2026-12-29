param([string]$Out,[string]$ExtraArgs="",[int]$Wait=30,[string[]]$Keys=@())
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;using System.Runtime.InteropServices;
public class W{[DllImport("user32.dll")]public static extern bool GetWindowRect(IntPtr h,out R r);[DllImport("user32.dll")]public static extern bool SetProcessDPIAware();[DllImport("user32.dll")]public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint f);public struct R{public int L,T,Rr,B;}}
"@
[W]::SetProcessDPIAware() | Out-Null
$exe="C:\SkillCreatorUE5\_main59\Packaged\Windows\SkillCreatorUE5.exe"
$p=Start-Process $exe -ArgumentList "-windowed -ResX=1184 -ResY=740 -WinX=20 -WinY=60 $ExtraArgs" -PassThru
Start-Sleep $Wait
$game=Get-Process SkillCreatorUE5 | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
$r=New-Object W+R; [W]::GetWindowRect($game.MainWindowHandle,[ref]$r) | Out-Null
$w=$r.Rr-$r.L; $h=$r.B-$r.T
$b=New-Object System.Drawing.Bitmap $w,$h
$g=[System.Drawing.Graphics]::FromImage($b); $dc=$g.GetHdc()
[W]::PrintWindow($game.MainWindowHandle,$dc,2) | Out-Null
$g.ReleaseHdc($dc)
# 高 DPI 螢幕：PrintWindow 只畫左上 1/縮放 的範圍，其餘為黑；內容區＝(8,31,ResX,ResY)。裁成純遊戲內容，才能與示意圖（1.6:1）並排
$cw=1184;$ch=740
if($w -gt $cw+40){ $b=$b.Clone((New-Object System.Drawing.Rectangle 8,31,$cw,$ch),$b.PixelFormat); $w=$cw; $h=$ch }
$b.Save($Out)
$ws=New-Object -ComObject WScript.Shell
$i=0
foreach($k in $Keys){
  $ws.AppActivate($game.Id) | Out-Null; Start-Sleep 1
  $ws.SendKeys($k); Start-Sleep 4
  $i++
  $b2=New-Object System.Drawing.Bitmap $w,$h; $g2=[System.Drawing.Graphics]::FromImage($b2); $dc2=$g2.GetHdc()
  [W]::PrintWindow($game.MainWindowHandle,$dc2,2) | Out-Null; $g2.ReleaseHdc($dc2)
  if($b2.Width -gt $cw+40){ $b2=$b2.Clone((New-Object System.Drawing.Rectangle 8,31,$cw,$ch),$b2.PixelFormat) }
  $b2.Save($Out.Replace('.png',"_k$i.png"))
}
"game=$($game.Id) $($game.MainWindowTitle) $w x $h"
