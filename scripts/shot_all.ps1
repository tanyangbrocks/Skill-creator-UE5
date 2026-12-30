# 一次拍齊所有介面畫面並排上示意圖（2026-12-29：避免「沒拍到＝不知道」）。
# 用法：powershell -ExecutionPolicy Bypass -File scripts\shot_all.ps1 [-OutDir shots_all]
# 輸出：<OutDir>\<名稱>.png（遊戲截圖）、<名稱>_cmp.png（左遊戲／右示意圖）、report.txt（有拍／沒拍清單）。
# 啟動前要先打包好；開頭會關掉殘留的遊戲行程（只關 SkillCreatorUE5）。
param([string]$OutDir="shots_all",[string]$Only="")   # -Only "title,charselect" 只拍指定畫面（逗號分隔），省時間
Set-Location (Split-Path $PSScriptRoot)
New-Item -ItemType Directory -Force $OutDir | Out-Null
Add-Type -AssemblyName System.Drawing
$ref="asset\inbox\gpt\UI-guide\styles"
# 名稱, 啟動參數, 等待秒, 按鍵序列, 示意圖
$list=@(
 @("title","-Screen=title",25,@(),"A\A_01_title.png"),
 @("charselect","-Screen=charselect",25,@(),"A\A_02_character-select.png"),
 @("charcreate","-Screen=charcreate",25,@(),"A\A_05_character-review.png"),
 @("worldselect","-Screen=worldselect",25,@(),""),
 @("panel0","-AutoStart -OpenPanel=t -PanelPage=0",140,@(),"A\A_14_personal-panel.png"),
 @("panel2","-AutoStart -OpenPanel=t -PanelPage=2",140,@(),"A\A_15_skill-space.png"),
 @("worldcreate","-Screen=worldcreate",25,@(),"A\A_07_world-create.png"),
 @("hud","-AutoStart",120,@(),"B\B_10_hud-explore_v2.png"),
 @("inventory","-AutoStart -OpenPanel=r",140,@(),""),
 @("shape","-AutoStart -OpenPanel=n",140,@(),"B\B_12_shape.png"),
 @("map","-AutoStart -OpenPanel=m",140,@(),"B\B_13_map.png"),
 @("spellgroup","-AutoStart -OpenPanel=v",140,@(),""),
 @("crafting","-AutoStart -OpenPanel=crafting",140,@(),""),
 @("potion","-AutoStart -OpenPanel=y",140,@(),"")
)
$rep=@()
function Cmp($game,$refp,$out){
  if(-not (Test-Path $game) -or -not $refp -or -not (Test-Path $refp)){ return }
  $a=[System.Drawing.Image]::FromFile((Resolve-Path $game)); $b=[System.Drawing.Image]::FromFile((Resolve-Path $refp))
  $h=700; $wa=[int]($a.Width*$h/$a.Height); $wb=[int]($b.Width*$h/$b.Height)
  $bm=New-Object System.Drawing.Bitmap ($wa+$wb+10),$h; $g=[System.Drawing.Graphics]::FromImage($bm)
  $g.DrawImage($a,0,0,$wa,$h); $g.DrawImage($b,$wa+10,0,$wb,$h); $bm.Save($out); $a.Dispose(); $b.Dispose()
}
$sel=@(); if($Only){ $sel=$Only.Split(",") }
foreach($it in $list){
  if($sel.Count -gt 0 -and ($sel -notcontains $it[0])){ continue }
  Get-Process SkillCreatorUE5 -ErrorAction SilentlyContinue | Stop-Process; Start-Sleep 2
  $png=Join-Path $OutDir ($it[0]+".png")
  $full=Join-Path (Resolve-Path $OutDir).Path ($it[0]+".png")
  & "$PSScriptRoot\_shot.ps1" -Out $full -ExtraArgs $it[1] -Wait $it[2] -Keys $it[3] | Out-Null
  Get-Process SkillCreatorUE5 -ErrorAction SilentlyContinue | Stop-Process
  $ok=Test-Path $png
  $refp= if($it[4]){ Join-Path $ref $it[4] } else { "" }
  if($ok){ Cmp $png $refp (Join-Path $OutDir ($it[0]+"_cmp.png")) }
  $rep += ("{0}: {1}  示意圖={2}" -f $it[0], $(if($ok){"有拍"}else{"沒拍到"}), $(if($refp){$it[4]}else{"無（只比風格範本）"}))
}
# 技能創建空間與 T 面板各頁
foreach($pg in $(if($sel.Count -gt 0){@()}else{0..3})){
  Get-Process SkillCreatorUE5 -ErrorAction SilentlyContinue | Stop-Process; Start-Sleep 2
  $n="panel$pg"; $png=Join-Path $OutDir "$n.png"
  $full=Join-Path (Resolve-Path $OutDir).Path "$n.png"
  & "$PSScriptRoot\_shot.ps1" -Out $full -ExtraArgs "-AutoStart -PanelPage=$pg -OpenPanel=t" -Wait 140 -Keys @() | Out-Null
  Get-Process SkillCreatorUE5 -ErrorAction SilentlyContinue | Stop-Process
  $refp= if($pg -eq 0){"A\A_14_personal-panel.png"}elseif($pg -eq 2){"A\A_15_skill-space.png"}else{""}
  $ok=Test-Path (Join-Path $OutDir "$n.png")
  if($ok -and $refp){ Cmp (Join-Path $OutDir "$n.png") (Join-Path $ref $refp) (Join-Path $OutDir "${n}_cmp.png") }
  $rep += ("{0}: {1}  示意圖={2}" -f $n, $(if($ok){"有拍"}else{"沒拍到"}), $(if($refp){$refp}else{"無"}))
}
$rep | Set-Content (Join-Path $OutDir "report.txt") -Encoding UTF8
$rep
