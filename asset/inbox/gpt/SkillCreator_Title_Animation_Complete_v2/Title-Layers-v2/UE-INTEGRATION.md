# UE接入：資源、UV與材質 v2

## 先完成靜態

依layout.json的draw_rect、anchor_canvas與Z畫22個實例；基礎圖用UI Texture、sRGB開、一般透明混合。所有層AlphaMultiplier=1，神祇54%淡化已烘入，不能再乘.54。裁圖按LAYERS.md實際尺寸，不再按自動裁切框置中。父容器2048×1024等比縮放；不九宮格，不攔截操作。

## 遮罩匯入與座標

所有masks均1944×809，對齊原生母版；父畫布內位置(52,108)。對父畫布像素P，Native=P-(52,108)，UV=Native/(1944,809)。基礎裁圖的局部UV不能直接用來採樣全幅遮罩；若效果貼在裁圖Widget，先由局部UV換成Native，再採樣全幅遮罩。效果畫布須有完整原生尺寸；外側透明Clamp，不Wrap。

|檔案|通道/用途|匯入|
|---|---|---|
|M01_highlights.png|灰階值為舊亮脊遮罩，無需把其Alpha當遮罩|sRGB關、線性、Clamp|
|M01_highlights_overlay.png|已著色掃光來源，RGB增益上限1.15，Alpha為舊亮脊限制|sRGB開、Clamp|
|M02_glitch_bands.png|灰階故障區域參考；實際預覽依ANIMATION的精確矩形裁切|sRGB關、線性|
|M03_stroke_progress.png|R為0..1路徑進度，A為有效亮脊；G/B不用|sRGB關；保留RGBA，避免會刪Alpha的壓縮|
|M04_ink_interior.png|A為字身內部暗墨有效區；RGB白|線性、sRGB關，讀A|
|M05_circuit.png|A為技左電路範圍；RGB白|線性、sRGB關，讀A|
|M06_circuit_terminals.png|A為電路末端；RGB白|線性、sRGB關，讀A|
|M07_deity_interior.png|A為神祇內部安全區；RGB白|線性、sRGB關，讀A|
|M08_fissure_core.png|RGB青色核心、A限制縱裂|sRGB開，局部加法|
|M09_puncture_core.png|RGB青色核心、A限制刺穿裂口|sRGB開，局部加法|

M04/M07透過向內取樣收縮Alpha範圍，讓位移不拖動輪廓；M04另以暗度限制，避免亮白筆畫整體重影。兩者是本包的技術近似，不是新增雲霧圖。

## 公式與混合

1. 內紋：保留BaseRGBA，ShiftX=A sin(2πu/14+.018NativeY)；NativeX取樣原母版時偏移ShiftX；Canvas以每8px橫條近似，UE可連續取樣。用M04/M07限制，把位移來源以.14/.18低透明度疊合於原層內；外輪廓仍來自固定Base。若以RGB lerp實作，目標為同樣的輕微內部游移，不能同步偏移整個Widget。神祇效果在其圖層Z處，不能疊到字上。
2. 掃光：q=u%14，9<=q<=10.2時，z=((q-9)/1.2)*(1+.19)-.19/2；w=max(0,1-abs(M03.R-z)/(.19/2))。M03.A*w裁切M01_overlay的RGBA，一般Alpha合成在G01之上。PNG進度只8bit，預覽的短時筆勢可能有細階梯；UE可做小幅平滑，不能跨出M03.A。五段路徑在effects.json。
3. 電路：q=u%11-2，0.. .2秒有效；中心x=300*(1-q/.2)，局部亮帶三角權重max(0,1-abs(NativeX-x)/90)，乘M05.A與.65sin(πq/.2)。用G01母版的電路RGB加法，僅這些像素發光。
4. 末端：同一事件前.06秒，以M06移除G01原末端，再把遮罩後末端向右3px補上；其他字與電路固定。Canvas用destination-out再source-over；UE用遮罩混合原位置與偏移取樣，避免只多畫一份造成雙影。
5. 支故障：先清除原矩形條帶，再按ANIMATION.md位移原條帶；紅#FF243B、青#00EFFF各偏3px，Alpha .35，最後原色條帶覆上。M02只參考，實際範圍依矩形。電路與支故障在同一G01渲染中先後處理，不能互相把整張圖覆回去。
6. 裂口：Base不變；q=u%8-3，0.. .8秒有效，M08/M09局部加法Gain=.35sin(πq/.8)。不對整個裂口降透明度。

圖層平移、呼吸、旋轉及出場公式見runtime.js；新增參數見effects.json和effects.js。RGB發光觀感受UE材質與色調映射影響，須在目標UI管線校正；別以增加整圖Bloom取代局部增亮。

## 對位驗收

先只接基礎22實例，對照proofs/canvas_static.png。然後一次開啟一類效果：內環→漂浮/呼吸→內紋→筆勢→電路→支故障→裂口。截圖尺寸及父縮放固定。以ANIMATION.md指定時間重現；靜態備案和分層不能同時顯示。
