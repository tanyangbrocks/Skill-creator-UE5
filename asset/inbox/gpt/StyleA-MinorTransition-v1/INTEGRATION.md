# Claude接入規格

## 1. 匯入與基準
只匯assets/五件PNG。sRGB開、保留Alpha、先用UI/可保Alpha壓縮；參考材質以Unlit/Translucent（或UI Domain）RGB→FinalColor、A→Opacity。PNG為直通Alpha，不要再預乘；若自行做合成材質，先轉premult處理加權，再只在輸出合成一次。
用Clamp採樣，非循環、不Wrap、不九宮格。畫布外透明，透明RGB=0；需要mip時在UE看細絲/圖集是否變弱或滲邊。圖集每格至少38px內留白，先以格內Clamp或獨立UV子範圍採樣。此設定待現行UE管線確認，未聲稱實機已通過。

## 2. 註冊座標（防止又鋪不準）
共同平面2048×1024，左上原點、+Y向下。ST_03/ST_04整張放(0,0)，ST_01/ST_02整張放(0,128)。不要因為後兩張高768就另縮成1024；也不要以可見bbox取代PNG畫布。四層pivot共同為(1024,512)；因此煙帶/亮絲自身pivot=(1024,384)，墨層=(1024,512)。
精確公式：pCommon=pTexture+offset；pScreen=clipCenter+N*d+k*J*(pCommon-pivot)。正向J=I，N=(.4061384661,.9138115486)。k、d見下節。圖片左上draw座標需要先帶offset再減pivot，不能每層各用中央錨點。
圖層從後往前：黑墨ST03→飛白ST04→彩煙ST01→亮絲ST02→幾何ST05。正向靜態四層同位置同gain1的SourceOver可重建母圖，誤差見QA；這不是說任意移動/改gain也會維持相同像素。

## 3. 尺度與覆蓋（不是丟給Claude自由放大）
本包示範基準1586×992；實際畫面W,H一律先用UI邏輯尺寸，避免Slate/UMG DPI再乘第二次。
內容版裁切=(.045W,.19H,.91W,.61H)；整頁版=(0,0,W,H)。這是展示用新增起始範圍，不是既有創角Widget的已量測範圍。接入時內容版改綁真正內容Widget的Geometry，並在實機對照確認；整頁綁頁面根層，不含視窗系統UI。
令cw,ch為裁切寬高，T=(.9138115486,-.4061384661)，N如上。長向投影L=|Tx|cw+|Ty|ch；k=overscan*L/1536。1536是本次母圖配準後的長向覆蓋設計基準，非PNG總寬。內容overscan1.16、整頁1.22。保持等比，不把墨霧垂直硬拉寬。
法向半跨度Q=(|Nx|cw+|Ny|ch)/2，dStart=-Q-210k-24，dEnd=Q+300k+24。[-300,+210]是本次圖形相對pivot的法向保守包圍值；24為額外畫面px安全距離。
時間u=t/duration，f=smoothstep(clamp((u-.035)/.93))，d=lerp(dStart,dEnd,f)。使用同一份距離函數控制遮罩與煙前緣。不同長寬比會重算k、行程、中心、遮罩，不只是改整張Scale。已離線測4種比例，容器真正布局仍須UE測。

## 4. 舊/新內容顯隱遮罩
開動畫前，兩個View已準備好；舊View在底、新View在上。p為畫面點，q=dot(p-clipCenter,N)。新View權重R=1-smoothstep(d-feather/2,d+feather/2,q)。feather=profile.coverage_softness_fraction*min(cw,ch)。q<d（左上、已掃過）露新內容，q>d（右下、未掃過）留舊內容。
內容版只在內容clip內替換View，標題/步驟列/底部仍舊View；整頁版全區切換。這能讓薄煙維持透明，不要求用濃黑墨完全蓋住文字才偷換。
參考實作內控制項**不額外平移**，位移=0；此前8–12px微移只是提案，這次為避免UI/效果方向混淆未啟用，亦未偷偷視為已實作。未來要加，需分別定舊/新View變換和靜止區，不能直接動整頁父層。

## 5. 特效材質與延遲
靜態註冊檢查：四層gain1、lag0。動畫則用layout.json各profile數值。黑墨/白飛白使用各自time-lag計算d，保留在前緣左上側；延遲只輕微拉開，不做任意長尾拉伸。
全體fadeIn=smoothstep(u/.09)，fadeOut=1-smoothstep((u-.86)/.14)。亮絲另乘.90+.10*sin(pi*u)，一個柔和亮起，不頻閃。所有層最終globalAlpha=profileGain*fadeIn*fadeOut。參考實作採普通SourceOver，沒有依賴額外Bloom；UE若加Bloom需重新檢查白底亮度與畫布裁切，不能把加光當已批准參數。
內容版特效在clip內有12*(W/1586)px內緣羽化，遮罩顯隱與裝飾羽化分開：前者替換內容、後者避免煙在矩形邊硬切。整頁版由畫面邊裁切。

## 6. 幾何圖集與粒子
四格各256×256，512×512全圖的UV四象限，pivot(128,128)，線寬4原生px。Cell索引 i%4。幾何全格顯示內容22–32畫面px、整頁26–42，再乘W/1000；可見線框約格寬65%，不是整格都填滿。
固定seed241231，LCG: seed=(1664525*seed+1013904223) mod2^32，rand=seed/2^32。每粒依序抽birth=.16+.33r、life=.25+.22r、along=r-.5、sign、speed=28+48r、size、spin=sign*(.45+.8r)、phase=2pi*r。
出生點在當時前緣沿T的[-.45L,+.45L]，法向比前緣後退18px；沿T正/負方向漂移speed*age*(W/1000)，另往-N移26*age，旋轉phase+spin*age。Alpha=.7*smoothstep(age/.13)*(1-smoothstep((age-.35)/.65))。age=(u-birth)/life。6或9粒，無實心填色、不加巨大星芒。
完整逐行實作runtime/renderer.js是上述公式的機器可讀對照，不需猜散射角。參考幾何是2D投影，不宣稱3D真實物理旋轉。

## 7. 反向、狀態與整合
返回時令N'=-N；圖形相對共同pivot鏡射J=I-2NN^T，保留長向T但把墨影換到新方向後方。不是只反播時間，也不是單純水平翻圖。Demo同時鏡射全部四層，原生細節朝向會反轉；如果將來不接受此差異，再另做對應變體，這批不擴圖。
View資料須在開始前Ready。動畫中鎖住本次轉換範圍的互動；導覽請求只保留最後目標，完成當次後再處理，避免多個轉場疊加。內容版範圍外可保持顯示，但會導航的按鈕同樣走此佇列。完成只Commit一次，移除舊View與特效並解除鎖定。
取消/關閉頁面時取消排程、清空粒子、移除Overlay及舊View快照，不留下攔截輸入的透明Widget。若新View未Ready，先保持舊View；真正需loading時改走大轉場，勿在小轉場中途停住。
降低動態用120ms範圍內純crossfade，不移動煙、不放粒子；無障礙/效能降級皆可用。runtime提供reduced_motion並支援系統偏好。
若PNG載入失敗，使用同範圍120ms純淡換，記錄錯誤，不顯示破圖，也不把輸入鎖住。

## 8. UE建議結構（尚非已提交的遊戲程式）
TransitionController管理old/new、scope、time、queue；ViewOverlay內先合成old/new的方向遮罩，再於更高層畫4張材質和幾何粒子。共同parent承擔一次k與移動，child只用offset/pivot；不要重複DPI。
可用自訂Slate繪製或UMG Canvas+UI材質；粒子可用同一Canvas算點或Niagara UI可用管線，不能因此更改已定位置/Alpha。實際專案版本與既有程式未提供，本包不聲稱某API可直接編譯。先照離線影格做UE等尺寸組裝，通過再接正式導覽。

## 9. 可執行生命週期參考

runtime/controller.js提供引擎無關Controller：prepare/commit/draw/lock/cleanup/onError由接手端接到現行遊戲。request忙碌時只留最後目標；tick以毫秒推進；skip完成當次；cancel使尚未返回的prepare失效、清Overlay與解鎖。assetsReady=false或reducedMotion=true走120ms淡換。它不含UE呼叫、不假稱已整合正式導覽；tools/validate.cjs已離線測佇列、commit一次、非同步取消及資源失敗降級。
