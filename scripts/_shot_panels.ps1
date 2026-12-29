Set-Location (Split-Path $PSScriptRoot)
Add-Type -AssemblyName System.Drawing
New-Item -ItemType Directory -Force shots_all | Out-Null
$ref="asset\inbox\gpt\UI-guide\styles\A"
foreach($it in @(@("panel0","-AutoStart -OpenPanel=t -PanelPage=0","A_14_personal-panel.png"),@("panel2","-AutoStart -OpenPanel=t -PanelPage=2","A_15_skill-space.png"))){
  Get-Process SkillCreatorUE5 -ErrorAction SilentlyContinue | Stop-Process; Start-Sleep 2
  $full=Join-Path (Resolve-Path shots_all).Path ($it[0]+".png")
  & "$PSScriptRoot\_shot.ps1" -Out $full -ExtraArgs $it[1] -Wait 140 -Keys @() | Out-Null
  Get-Process SkillCreatorUE5 -ErrorAction SilentlyContinue | Stop-Process
  $a=[System.Drawing.Image]::FromFile($full); $b=[System.Drawing.Image]::FromFile((Resolve-Path (Join-Path $ref $it[2])))
  $h=700; $wa=[int]($a.Width*$h/$a.Height); $wb=[int]($b.Width*$h/$b.Height)
  $bm=New-Object System.Drawing.Bitmap ($wa+$wb+10),$h; $g=[System.Drawing.Graphics]::FromImage($bm)
  $g.DrawImage($a,0,0,$wa,$h); $g.DrawImage($b,$wa+10,0,$wb,$h); $bm.Save((Join-Path (Resolve-Path shots_all).Path ($it[0]+"_cmp.png"))); $a.Dispose(); $b.Dispose()
}
"done" | Out-File shots_all\panels_done.txt
