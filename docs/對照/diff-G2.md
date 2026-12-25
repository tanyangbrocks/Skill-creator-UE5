# diff-G2：畫布（SSkEdCanvas）原型規格 vs C++ 逐項對照

任務 UI-REF-G2。對照對象：`Plugins/SkillEditorUI/Source/SkillEditorUI/Private/UI/SSkEdCanvas.cpp`（1515 行）與 `SSkEdCanvas.h`（137 行）。
原型規格：`docs/對照/spec-P1.md`～`spec-P6.md`；拖曳與虛影一段另外回讀了 `docs/網頁原型/index.html` 第 1196–1342 行原文。
為了判斷根因，另外只讀（沒有修改）了 `SkEdPaint.h`、`SkEdDragDrop.cpp`、`Model/SkEdLayout.cpp`（FindMagnet）、`Model/SkEdView.cpp`（LinkOf）、`Model/SkEdAnim.cpp`（EmberAt、QuakeOffset）、`SSkEdNode.cpp` 第 925–970 行（節點外暈）、`SkEdDocument.cpp` 第 40–61 行（ChainColor），以及引擎 `SlateCore/Private/Rendering/ElementBatcher.cpp` 第 1725–1814 行（漸層方向）。

格式：項目｜原型規格（spec 檔與行號、原文行號）｜C++ 現況（檔案:行號）｜狀態｜需要素材嗎｜建議修法。
「spec-Pn Lx」的 Lx 是 spec 檔的行號；「原文 Lx」是 `index.html` 的行號。C++ 未標檔名的行號都指 `SSkEdCanvas.cpp`。

## 使用者特別指出的三個問題（結論先寫）

問題 1：磁吸虛影在 C++ 變成整片白。
- 原型怎麼做：`.ghost`（spec-P1 L134、原文 L75）是一個空心半透明框：底 rgba(255,255,255,.16)、邊框 2px rgba(255,255,255,.55)、圓角 14、外暈 0 0 24px #fff6、字是標題粗體白字。`showGhost`（spec-P5 L116、原文 L1240–1246）把寬設成被拖節點寬、高設成被拖節點高、位置放在模擬排版後的落點，另外畫一條 2px、透明度 .45 的正交預覽線。邊框是 CSS 邊框，所以中間只有 .16 的淡白。
- C++ 怎麼做：第 811 行先畫整個圓角矩形 α0.16，第 812 行呼叫 `P.Frame(..., Fill=Rgb(白, 0.0), Border=Rgb(白, 0.55), 2)`。`FPainter::Frame`（SkEdPaint.h:70–74）的做法是「先把整個矩形用邊框色填滿，再用 Fill 色蓋一個縮小的內矩形」；而 `Round` 在 Alpha≤0.001 時直接 return（SkEdPaint.h:54–57），所以 Fill=透明時內矩形根本沒畫，整個矩形就留著 α0.55 的白。0.16 加 0.55 疊起來約 0.62 的白，就是使用者看到的「整片白」。
- 差在哪：邊框的畫法錯了（把「框」畫成「實心」）。位置、尺寸、預覽線的算法都和原型一致。
- 補救是否需要素材：不需要，程式即可（見 F5）。

問題 2：背景沒有洋紅大光團。
- 原型怎麼做：那不是背景。原型的背景只有藍色三光團（spec-P1 L28–30）。洋紅光暈是「MP 專屬色」：`MCOL.mo_fa = '255,150,255'`（魔法，spec-P4 L26、原文 L820）。時機：能量圖騰的 `n.mana` 非空時，`chainGlow`（spec-P4 L281、原文 L1075）以第一種 MP 的顏色，替「這個能量圖騰＋沿連線往下所有節點」（`chainOf`）各算一個顏色；`render` 尾段（spec-P5 L12–13、原文 L1107–1108）對這些節點設 `--mc`、加 class `mglow`、在節點最前面插入 `<i class="gl">` 並設 `--gc`。範圍與顏色：`.gl` 是 inset:0（和節點同大）、radius 14、z-index -1，三層外擴陰影 `0 0 22px 4px rgba(gc,.85)`、`0 0 60px 22px rgba(gc,.6)`、`0 0 130px 50px rgba(gc,.38)`（spec-P1 L445–446、原文 L294–295），所以光暈約往外延伸 130～180px。每種 MP 顏色不同，洋紅只是 mo_fa。換 MP 時還有 1.3 秒的 `glburst`（spec-P1 L448、原文 L297）：30% 時三層陰影加大加亮到 34px12／90px34／170px70、α 1／.75／.4。
- C++ 怎麼做：畫布背景（PaintBackdrop，539–631）完全沒有洋紅，這點與原型一致。節點外暈在 `SSkEdNode.cpp:939–952`：有 MP 的鏈上節點用 `M_UI_RoundGlow`，Pad=64、Blur=26、Intensity=0.5×呼吸（0.85～1.0），顏色用 `Doc->ChainColor`（SkEdDocument.cpp:50–60，取第一種 MP，與原型一致）。沒有材質時退回三層疊圓（SSkEdNode.cpp:954–962，α .10/.16/.30、最大外擴 44px）。
- 差在哪：顏色來源與傳遞範圍一致，但強度與範圍明顯偏弱偏小：原型最內層 α0.85、外延約 130～180px，C++ 強度 0.5、外延 64px，所以看起來沒有「大光團」。再加上 MP 換色的 glburst 爆亮（原型 L297）C++ 沒有（SSkEdNode.cpp 內搜尋不到 burst，只有 Spin 與火花）。是否被父控件裁掉（Pad 超出節點幾何）我沒有在畫面上驗證，標「不確定」。
- 補救是否需要素材：不需要新素材。現有 `M_UI_RoundGlow`（參數 GlowColor、Intensity、SizeX/SizeY、Radius、Inset、Blur、InsideAlpha，見 scripts/make_ui_materials.py:4–5、130 行附近）就能做：疊三張（Pad 約 180、Blur 依序約 12／30／65、Intensity 依序約 .85／.6／.38）或把 Pad、Blur、Intensity 調大；爆亮用 Intensity 短暫乘 1.3。屬 SSkEdNode.cpp，不在本組檔案，但依據來自本組要求的「洋紅光團」查證。

問題 3：從左面板拖東西時，原型會拖面板虛影，C++ 簡化成文字框。
- 原型怎麼做（原文 L1289–1311、spec-P5 L153–163）：沒有「面板虛影」。兩種情況：
  - 拖圖騰（`pal:totem:`）：`dragStart` 位移超過 5px 後 `beginDrag` 直接 `addNode` 建出真的節點（游標在節點上緣中央：ox=NW/2=130、oy=20），`render`＋`applyLayout` 之後這張真節點卡片整張（含徽記、發光）跟著游標，加 class `dragging`（pointer-events:none、z-index:50，原文 L79），移動時一樣跑 `findMagnet`、顯示磁吸虛影＋預覽線。放開時：不在 `#wrap` 上就刪掉並 toast「已取消」；在垃圾桶上刪掉；否則有磁吸就連線（「已磁吸連線」＋連上特效），沒有就 toast「已放下；沒接在執行流上就不會執行」，並設 `pendingFx` 播出場動畫（原文 L1329–1335）。
  - 拖刻印（`pal:act:`／`pal:mod:`）：只有 `.floatchip` 文字小標籤（深藍底、白邊、圓角 8、白字、外暈 0 0 14px #8cf，spec-P1 L139、原文 L78），位置在游標 +12、+8。
- C++ 怎麼做：兩種都走 Slate 拖放，裝飾物是同一個文字框（SkEdDragDrop.cpp:44–62，底 0x142C64 α.92、白邊、圓角 8，缺外暈）。圖騰只在 `OnDrop`（1503–1507）才 `PlaceNode`：放在游標往左上偏 (120, 20) 處，沒有任何磁吸（OnDrop 從頭到尾沒有呼叫 FindMagnet／ConnectNodes）、沒有拖動中的節點卡片、沒有磁吸虛影、沒有「已放下…」提示、沒有連上特效。
- 差在哪：刻印那一半，C++ 的文字框和原型 `.floatchip` 本來就是同一種東西，只差外暈；真正缺的是圖騰那一半：原型是「真節點跟手＋即時磁吸虛影＋放開磁吸連線」，C++ 是「文字框跟手、放開才出現、永遠不磁吸」。
- 補救是否需要素材：不需要，程式即可（見 H1～H3）。Slate 拖放期間 `OnMouseMove` 收不到，要改在 `OnDragOver`（1308）裡做；真節點跟手可以在畫布 OnPaint 畫「節點縮圖」或在 OnDragOver 時先建好節點、用 `Doc->Graph` 的座標跟著游標，並把拖放裝飾物換成空控件。

## A 背景（PaintBackdrop 539–631）

A1 底色三色縱向漸層｜spec-P1 L31（原文 L12）linear-gradient(#061230,#0b2763 60%,#07194a)｜541–548，三個色標 Y=0／0.6H／H，Orient_Horizontal（已對照引擎 ElementBatcher.cpp:1799–1814：Orient_Horizontal 才是由上到下，用 Y 座標當色標位置，用法正確）｜一致｜程式即可｜不用改

A2 三個藍色大光團｜spec-P1 L28–30（原文 L11–12）radial-gradient(ellipse at 50% 95%,#2a63c8 0%,transparent 55%)、(15% 25%,#1a3f94 0%,transparent 50%)、(85% 45%,#143486 0%,transparent 55%)；ellipse 預設 farthest-corner，中心完全不透明、到 55% 漸到透明｜550–560，五圈同心「圓角矩形」每圈 α .12／.1／.1，疊起來中心約 α .47、有 5 階層次、形狀是圓角矩形不是橢圓、半徑取 0.5W×0.5H 左右（原型約 0.39W×0.74H）｜近似（刻意簡化）｜程式即可，更好看可用 `M_UI_SoftGlow`（Tint、Intensity、Falloff 的徑向漸層，generate_vfx_assets.py:89–112；中心亮向外漸隱，可用非正方形筆刷拉成橢圓），不用新素材｜把圈數加到 12～16 圈並依橢圓畫、中心 α 提到 0.9～1；或三塊各用一張 SoftGlow 材質，Tint 用 #2a63c8／#1a3f94／#143486、尺寸用上面算出的橢圓半徑

A3 星點｜spec-P1 L32–34（原文 L13–15）五層 radial-gradient：1.6px@(40,60) #fffc、1.2px@(130,150) #bfd8ffcc、2px@(210,40) #ffffffaa、1px@(90,210) #fff9、1.4px@(260,190) #9cc4ffcc；平鋪尺寸 300×260、220×240、340×280、170×200、310×230（spec-P1 L34）｜562–576，座標、尺寸、顏色、α（.8／.8／.67／.6／.8）都與原型一致，但每顆畫成半徑×0.8 的實心圓，原型是中心 α 往邊緣淡出到 0｜近似（只差邊緣柔化）｜程式即可｜可在每顆外面再加一圈 α 0.35 的大圓假裝淡出，或維持現狀

A4 頂部天光｜spec-P1 L348–349（原文 L222）#app::after：高 150px、z-index 20（蓋在節點與頂列之上）、四個色標 0%／32%／68%／100%｜577–586，色標、位置、α 完全一致；但畫在背景層，節點會蓋住它（原型蓋住節點）｜近似（層序不同）｜程式即可｜若要完全一致，把這段移到 PaintOverlay（Top 層）；原型有蓋住節點，視覺差異很小，可不改

A5 底部白霧｜spec-P5 L78（原文 L1186）canvas：由底 α .07 往上到 45% 高度線性漸到 0，fillRect(0,H×.45,W,H×.55)｜589–593，8 條色帶 α .009×(i+1)，由上往下遞增（最上條 .009、最下條 .072）｜近似（階梯狀）｜程式即可｜改成一張 `MakeGradient` 兩色標，或把色帶加到 24 條

A6 白色火星（240 顆）｜spec-P5 L69–86（原文 L1179–1194）：240 顆、一半圓點（r .9～3.9、水平 8～30、垂直 −14～−48、壽命 7～16s）、另一半光絮（r .5～1.6 或大絮 1.5～3.1、速度較快、尾長係數 .05～.12、壽命 4～11s）；淡入 .6s、淡出最後 1.8s、閃爍 .7+.3sin(4ph+i)；圓點 shadowBlur r×7、光絮尾線寬 r×1.5｜595–610＋SkEdAnim.cpp:184–216（EmberAt 以雜湊重現同一組參數，用閉式解代替逐幀積分）；數量 240 一致（EmberCount，52 行）；尾線 α 乘 0.8（原型沒乘）、外暈用半徑 size×2.2 的 α 0.12 圓代替 shadowBlur、圓點頭半徑用 size×0.9（原型圓點用 r）；壽命類別與圓點／光絮由兩個獨立雜湊決定（原型是同一組）｜近似（數值逼近、外暈代替 shadowBlur）｜程式即可｜可將外暈改成 `M_UI_SoftGlow` 小圖；非必要

A7 格線（可由設定開關）｜spec-P1 L122（原文 L67）#wrap.grid：radial-gradient(circle,#ffffff22 1px,transparent 1px)、24px 平鋪，貼在 #wrap 上，不隨縮放平移｜614–630，24×Zoom 的點、α .13、**隨鏡頭平移縮放**，Step<8 就不畫｜近似（行為不同：原型格線固定在畫面，C++ 隨畫布）｜程式即可｜想與原型一致就固定 24px、不乘 Zoom 也不加 Pan；但隨畫布移動其實更合理，建議保留並記入刻意簡化

A8 重置視角鈕與縮放比例｜spec-P2 L209、L212（原文 #reset 與 #zoomLbl，spec-P1 L209、L212）：#reset left10 bottom10；#zoomLbl left108 bottom14、color inherit；按鈕基底樣式 spec-P1 L63（底 rgba(255,255,255,.08)、邊 rgba(190,215,255,.3)、圓角 5、padding 3px 8px）｜155–172，SOverlay 左下角、padding 10＋左面板寬、SButton＋字「⌖ 重置視角」＋「%d%%」白字；按鈕用 Slate 預設外觀｜近似（位置、字一致；按鈕外觀是 Slate 預設而非原型的半透明藍白邊）｜程式即可｜給 SButton 一個自訂 FButtonStyle（RoundBrush 8 半透明白底＋淡藍邊）

## B 鏡頭操作

B1 滾輪縮放｜spec-P3 L216（原文 L778–779）：範圍 0.2～3、步進 0.12、取整到 0.01、以游標為中心 PX=mx−(mx−PX)×k｜1252–1262＋SkEdView.cpp:44–54（ZoomMin 0.2、ZoomMax 3、ZoomStep 0.12、round(x×100)/100、同樣的以游標為中心公式）｜一致｜程式即可｜不用改

B2 平移｜spec-P3 L217–218（原文 L780–788）：中鍵、或 Ctrl＋左鍵（不管點在哪），或左鍵點背景（target 為 wrap／view／svg）；點背景同時取消選取｜987–1004（中鍵、Ctrl＋左鍵）、1079–1084（點空白：SelectedNode=0 後平移）、1126（PanFrom）｜一致｜程式即可｜不用改

B3 重置視角｜spec-P3 L214（原文 L776）resetView：Z=1、PX=20、PY=20｜187–192＋194–224：ResetCamera() 之後多了 `bPendingFit`，下一次繪製會把所有節點置中到「扣掉左右面板與頂列」的可見區，Zoom 夾在 0.5～1｜近似（刻意增強：多了自動置中與縮小，原型只回 20,20,1）｜程式即可｜若要與原型完全一致就移除 FitViewIfPending；因為 C++ 面板疊在畫布上，保留較合理，建議記為刻意簡化

B4 畫面震動｜spec-P1 L335–336（原文 L212–213）#wrap.quake 0.42s：位移 (−2.5,1.5)→(2.5,−1.5)→(−1.8,−1)→(1.8,1.2)→(−0.8,0.5)，另有 rotate −.12deg／.1deg；整個 #wrap（含背景、火星、垃圾桶）一起晃；spec-P4 L274（原文 L1040）持續 460ms｜455＋SkEdAnim.cpp:109–127（同樣的位移表，不含旋轉）；位移套用在 `V()`（131–135）與節點層 RenderTransform（149），背景、火星、垃圾桶、按鈕不晃｜近似（缺旋轉、背景與 UI 不晃）｜程式即可｜非必要；若要補，PaintBackdrop 也加上 QuakeX／QuakeY

## C 連線（PaintLinks 633–732）

C1 連線幾何｜spec-P5 L36–43（原文 L1145–1150）：主流程 [(x1,y1),(x1,my),(x2,my),(x2,y2−1)]，x＝節點左緣+46、y1＝父底；細節 [(x1,y1),(mx,y1),(mx,y2),(x2−1,y2)]，x1＝節點右緣+34、y1＝接孔列中心、x2＝子左緣、y2＝子上緣+19｜639–645 用 `SkEd::AllLinks`，其內 SkEdView.cpp:64–89（LinkOf）常數與公式逐點相同（MainDotOffsetX 46、PortOffsetX 34、+19、−1）｜一致｜程式即可｜不用改

C2 連線顏色｜spec-P5 L38、L41：主流程 #6ab4ff、Gate #ffd84a、其餘 #5fe6a0｜644＋SkEdStyle.h:27–29（LinkMain 0x6AB4FF、LinkGate 0xFFD84A、LinkDetail 0x5FE6A0）｜一致｜程式即可｜不用改

C3 外暈層｜spec-P5 L59（原文 L1170）jagged(振幅 6.5) 路徑、寬 15、α .5×fl、round；另外 spec-P1 L179（原文 L101）`svg#links .glow{filter:blur(3px)}` 把整層糊掉｜658–664，同樣的 jagged 路徑、寬 15×Z、α 0.5×fl，但**沒有模糊**，會是一條邊緣銳利的寬色帶｜近似（缺 blur 3px）｜程式即可（不需要材質）｜同一路徑再疊 3 條：寬 21／17／13、α 0.12／0.18／0.25，模擬柔邊

C4 底線、主閃電、白芯｜spec-P5 L60–61（原文 L1171–1172）：底 pathOf(sg.pts) 寬 3 α .35；主閃電 jag A 寬 5.5 α fl；白芯 jag B（振幅 3.5）寬 2.3 α fl｜665–678（底 3×Z α.35、A 5.5×Z α fl、B 2.3×Z α fl，圖層順序與原型相同）｜一致｜程式即可｜不用改

C5 抖動演算法 jagged｜spec-P5 L49–51（原文 L1159–1161）：每步 7+隨機×13、法線偏移 ±amp×sin(π d/L)^0.5、兩端不動｜100–121 逐式相同；亂數用雜湊種子，每 80ms 換一組（636、651、684 行；原型 setInterval 80ms，spec-P5 L65）｜一致｜程式即可｜不用改

C6 分岔火花｜spec-P5 L53–55、L62（原文 L1163–1165、1173）：每條線 50% 一條、25% 兩條、25% 零條；從閃電中段點長出；3～5 段、每段角度 ±0.65、長 6～18；**第 2 段 50% 機率再分岔一層（寬 ×0.6，深度上限 1）**；彩色寬暈（寬 w×2.2、α .45）＋白芯（寬 w、α .9）；w=1.4｜684–702：一條／兩條／零條機率一致、段數、角度、長度一致、寬度 3.1×Z／1.4×Z 一致；**沒有遞迴的第二層分岔**｜近似（漏二層分岔）｜程式即可｜在迴圈第 1 段後以 50% 機率再產生一條寬度×0.6 的小分岔

C7 流動光點｜spec-P5 L63（原文 L1174）：每條線兩顆、速度 0.35 圈/秒、相位 i×0.37＋m×0.5；外暈 r10 fill-opacity .75（class glow，同樣吃 blur 3px）、白芯 r 3.8／2.6｜703–710，速度、相位、白芯半徑一致；外暈用 r10×Z、α 0.75×0.5（用降低 α 假裝被 blur 吃掉）｜近似（外暈無 blur）｜程式即可（或 `M_UI_SoftGlow`）｜外暈改成 2～3 層漸淡圓

C8 端點轉動光環｜spec-P1 L301–304（原文 L191–194）、spec-P5 L42（原文 L1153）：每條線首尾各兩個 r=11 圓：`.orb` 寬 2.6、dasharray 16 53（約 83° 的弧）、2.2s 轉一圈、drop-shadow 0 0 4px #fff8；`.orb2` 寬 1、α .35、scale 1.35（完整圓）｜711–729：弧 83°（1.45 rad）、2.2s 一圈、寬 2.6×Z、整圈 r×1.35 寬 1 α.35，全部對得上；沒有 drop-shadow 光暈｜近似（只缺 drop-shadow）｜程式即可｜弧線外再畫一條寬 6、α .25 的同路徑

C9 重畫頻率｜spec-P5 L65（原文 L1177）每 80ms、頁面隱藏或無連線不畫｜AnimTick（434–476）每幀 Invalidate，抖動以 80ms 為單位換種子｜一致（光點更滑順）｜程式即可｜不用改

## D 拖線預覽與接孔互動

D1 拉線預覽｜spec-P5 L90–92（原文 L1197–1200）：由接孔錨點到游標一條直線，#e8c24c、寬 2、dasharray 5 4；座標在畫布座標系，所以寬度與虛線長度會隨縮放變化｜828–842：用 PortAnchor 起點、游標終點，虛線 5/4（每 9 畫 5）、顏色 0xE8C24C、寬 2；**寬度與虛線長度沒有乘 Zoom**｜近似（縮放時粗細不同）｜程式即可｜寬度改 2×Z、虛線 5×Z／4×Z

D2 拉線起點｜spec-P5 L91（原文 L1199）：主流程 (p.x+46, p.y+h)；細節 (p.x+w+34, p.y+接孔列中心)｜832＋SkEdView.cpp:343–349（PortAnchor 同一公式）｜一致｜程式即可｜不用改

D3 放開連線與提示｜spec-P5 L93（原文 L1201–1204）：放開在節點上 connect；失敗 toast「不能連：…」；成功 commit、toast「已連線」、connectFx｜1211–1231：HitTestNode 後 ConnectNodes；失敗 PushToast("不能連：…")；成功 Relayout、ConnectFx、PushToast("已連線")、Commit｜一致｜程式即可｜不用改

D4 點已連接的接孔＝斷線｜spec-P5 L19（原文 L1116）：delete 連線、commit、toast「已斷線」｜1054–1061｜一致｜程式即可｜不用改

D5 接孔命中半徑｜spec-P2 L102（原文 L377）：細節 `.dot` 34px（半徑 17）；spec-P1 L197／spec-P2 L374：主流程 `.mdot` 20px（半徑 10）｜1041–1043：主流程 R=14、細節 R=17｜近似（主流程命中略大）｜程式即可｜可維持，利於點擊

D6 拉線時是否選取該節點｜原文 L1116：`portDown` 只 stopPropagation，不會選取｜1066：`Doc->SelectedNode = PortNode`｜近似｜程式即可｜非必要

D7 接孔浮動提示｜spec-P5 L6、L10、L292（原文 L1091–1103）：細節接孔符號有 data-tip＝portLabel、圓點 tip「按一下斷開」或「按住拖到要連的節點」；主流程接點 title 同義｜接孔是在 `PaintPorts` 自繪，沒有任何 hover 偵測（OnMouseMove 在沒有拖曳時直接 Unhandled，1110）｜漏做｜程式即可（已有 `SkEdTip` 可用）｜在 OnMouseMove 裡對接孔做命中，呼叫既有 tooltip 元件

## E 接孔繪製（PaintPorts 734–798）

E1 主流程接點（球）｜spec-P1 L197、spec-P2 L374–376、L192（原文 L115、L236–237、L443）：20px 圓，radial-gradient(circle at 35% 30%,#bcd6ff,#3c6ec8 65%)、光暈 0 0 10px rgba(110,170,255,.9)；已連線 #fff3c4→#d9a93a、光暈 0 0 12px rgba(255,210,100,.9)；中心在節點下緣、離左緣 46｜745–750：中心 (N.X+46, N.Y+N.H) 正確；用外暈圓 α.22＋實心 #3C6EC8／#D9A93A＋左上亮點圓 α.8 疊出｜近似（漸層、光暈用疊圓）｜程式即可（光暈也可用 `M_UI_SoftGlow`）｜亮點多疊兩圈；外暈改兩層

E2 細節接孔圓（金邊）｜spec-P2 L97–106、L175–181（原文 L373–380、L427–432）：30px、`left:100%+4px`；內 radial-gradient(circle at 35% 30%,#2c4d3f,#0e1f1a 75%)（Gate 為 #5a4a1c→#201a08）；3px 邊框為金屬金漸層（--gold，spec-P1 L224）；外暈 0 0 8px rgba(255,214,120,.35)、內陰影｜752–762：中心 (N.X+N.W+4+15, 列中心)、半徑 15 正確；金邊用兩層純色圓（#E9CF86、#A8812F）、內底純色＋高光圓｜近似（金屬漸層用兩色近似）｜程式即可（想更像可用 `M_UI_Halo`？不建議，那是旋轉環）｜金邊加到四層漸變色（#6e5220→#e9cf86→#a8812f→#f4e2a6）

E3 接孔左側小金箭頭｜spec-P2 L177（原文 L429）：.prow::before 13×10、clip-path 箭頭多邊形、金漸層＋drop-shadow｜763–765：9×2 的矩形細線｜近似（形狀不同：原型是箭頭三角、C++ 是細橫線）｜程式即可｜用 MakeLines 畫 13×10 的實心三角（或四點多邊形）

E4 接孔符號｜spec-P4 L295（原文 L1100）、spec-P2 L100–101、spec-P1 L414–416：Then 圓（綠 #8df0b0）、Else 叉（#ff9a9a）、Gate 三角（#ffd84a）、Body 循環箭頭、Arm 數字（#8df0b0）｜766–795，五種符號都有，顏色對得上（SkEdStyle PortThen／PortElse）｜一致（形狀為手繪近似）｜程式即可｜不用改

E5 接孔使用中與 hover 狀態｜spec-P2 L179–181（原文 L430–432）：未用時 dot 邊框透明；已用 border rgba(255,235,170,.55)＋光暈 12px；hover 白邊＋光暈 14px｜758 已用：外圈 α.3 的光暈圓；**hover 白邊沒有做**（沒有 hover 偵測）｜漏做（hover 部分）｜程式即可｜隨 D7 的 hover 偵測，hover 時多畫一圈白環

## F 拖動節點、磁吸與虛影

F1 拖動門檻｜spec-P5 L154（原文 L1292）：位移 hypot<5 不算拖動，單擊只選取｜1116：|dx|+|dy|>4 才算拖動；單擊只選取（1075）｜近似（Manhattan 距離、4px 而非歐氏 5px）｜程式即可｜改成 hypot≥5

F2 斷開父節點、整串跟隨｜spec-P5 L159（原文 L1300–1302）：拖動時刪除舊父連線，整條鏈 `chainOf` 一起移動｜1089–1106、1132–1144（DisconnectChild＋ChainOf，用世界座標差值移動整串）｜一致｜程式即可｜不用改

F3 被拖節點置頂且不擋滑鼠｜spec-P1 L140（原文 L79）：`.node.dragging{pointer-events:none;z-index:50}`｜SyncNodeWidgets（228–282）的 ZOrder 只在建立時以陣列順序設定；拖動時沒有調高被拖鏈的 ZOrder，被拖節點可能被排在後面的節點底下；滑鼠是整個畫布捕捉，沒有 hit-test 干擾問題｜漏做（置頂）｜程式即可｜BeginNodeMove 時把鏈上節點的 slot ZOrder 設為 50＋，放開還原

F4 磁吸演算法 findMagnet／simulate｜spec-P5 L103–114（原文 L1213–1238）：MAGNET=300；child 候選（主流程：T.x, T.y+th+VG；細節：T.x+tw+HG, T.y+接孔列中心−18）；單一可右連孔與主流程孔的「放寬區」距離壓到 270；parent 候選；最後 simulate 暫時接上並排版求落點｜SkEdLayout.cpp:98–225（FindMagnet，同樣的 300／88／40／放寬區／雙向候選／模擬排版後還原），呼叫處 1148（`SkEd::MeasureFn()` 為空→沿用 Node.W／H，由 MeasureNodes 量得，309 行）｜一致｜程式即可｜不用改

F5 磁吸虛影（使用者問題 1）｜spec-P1 L134（原文 L75）.ghost：底 rgba(255,255,255,.16)、邊 2px rgba(255,255,255,.55)、圓角 14、外暈 0 0 24px #fff6、標題字粗體白字、padding 8px 12px；spec-P5 L116（原文 L1241）寬＝wOf(dn)、高＝dh、位置 (tx,ty)｜806–826：Round(…, α0.16) 後 `P.Frame(…, Fill=α0.0, Border α0.55, 2)`；SkEdPaint.h:70–74 的 Frame 先填滿邊框色再蓋內矩形，而 Fill α=0 時 Round 直接 return（SkEdPaint.h:54–57），內矩形沒畫，結果整塊是 α0.55 白＋α0.16 白，即「整片白」｜做錯｜不需要素材，程式即可｜新增 `FPainter::Outline`（四條邊用細矩形，或用 `FSlateRoundedBoxBrush(透明填色, 14, 邊框色, 2)` 並把 tint 設白）取代 Frame，只畫 2px 邊；外暈 24px 可用 `M_UI_RoundGlow`（GlowColor 白、Intensity 約 0.25、Blur 約 12、InsideAlpha 0）或疊 2 層 α 0.08 的放大圓角矩形

F6 虛影預覽連線｜spec-P5 L117–120（原文 L1242–1245）：正交折線（主流程 V-H-V、細節 H-V-H）、寬 2、α .45，顏色主流程 #6aa9ff、Gate #e8c24c、其餘 #5fcf8f｜814–825：用 LinkOf 算出同一組折線（child 用 Target→Ghost、parent 用 Ghost→Target），顏色三色一致、寬 2、α .45｜一致（原型終點沒有 −1px 微差，C++ 有，可忽略）｜程式即可｜不用改

F7 虛影文字與位置細節｜spec-P1 L134：字粗體 13px、左上對齊、padding 8px 12px；spec-P5 L116：文字＝`title(m.dn)`｜813：標題粗體 14×Z、水平置中、離頂 18×Z｜近似｜程式即可｜改為左上對齊（P.Text 於 TL+(12,8)×Z、13×Z 粗體）

F8 放開節點的結果與提示｜spec-P5 L179–180（原文 L1329–1335）：在垃圾桶＝刪整串並 toast「已刪除 N 個節點」；有磁吸＝移到落點＋connect＋「已磁吸連線」＋連上特效；失敗「沒接上：…」；沒磁吸「已移動（連同後面整串）」｜1155–1183（RemoveWithChain＋「已刪除 %d 個節點」；有磁吸 ConnectNodes＋Report＋ConnectFx＋「已磁吸連線」；沒磁吸「已移動（連同後面整串）」）；失敗訊息由 `Doc->Report` 決定（未逐行確認是否為「沒接上：…」）｜一致（失敗字樣不確定）｜程式即可｜確認 Report 的失敗訊息是否帶「沒接上：」

F9 垃圾桶 hot 與節點鏈｜spec-P5 L168（原文 L1315）：拖動時 `trash.hot` 依游標是否在 #trash 上｜1145、1148（bTrashHot＝IsOverTrash，在垃圾桶上時不算磁吸）｜一致｜程式即可｜不用改

## G 垃圾桶（940–957、480–490）

G1 外觀｜spec-P1 L210–211（原文 L128–129）：64×64、右 12 下 12（spec-P2 L171 右 352）、2px dashed #7a4040、圓角 12、字 26px #c77、底 #241a1a；hot：底 #4a2020、邊 #ef6a6a｜480–490、936–957：位置右＝RightInset（由面板設）、64×64、圓角 12、底 0x241A1A／hot 0x4A2020、虛線四邊（每 8px 一段 4×2）、邊 0x7A4040／hot 0xEF6A6A、字「🗑」26px 0xCC7777｜近似（虛線樣式略不同）；「🗑」在 Slate 預設字型可能缺字（顯示方框），**不確定，需看畫面**｜程式即可；若缺字則需貼圖（一張 26px 垃圾桶線稿）或改用 MakeLines 畫桶身｜截圖確認；缺字就用線條畫桶蓋與桶身

G2 長按清空｜spec-P5 L184–185（原文 L1338–1342）：按下 0.8 秒後自動彈出確認框（不用放開）；底色 0.8s linear 由 #241a1a 變 #b33（spec-P1 L137–138）；提早放開或離開 toast「長按垃圾桶 0.8 秒才會清空」｜941–945（由下往上填滿紅色 α.8，不是整格變色）、1232–1244（**必須放開**且已按滿 0.8 秒才呼叫 OnRequestClearAll；沒按滿 toast 同字樣）；離開桶子不會取消｜近似（動畫形式不同、確認框觸發時機不同）｜程式即可｜改成整格由 #241A1A 漸變到 #B33333；在 AnimTick 判斷按滿 0.8 秒就直接觸發確認框

G3 節點丟垃圾桶｜F8 已列｜1158–1165｜一致｜程式即可｜不用改

G4 刻印丟垃圾桶或左面板｜spec-P5 L131（原文 L1258）：丟到 #trash 或 #left 都刪除，且拖動時兩者都讓桶子亮起（hot）｜1375–1381 丟垃圾桶刪除、DeleteDraggedEngraving（1346–1368，面板放下區呼叫）；桶子只在游標於桶上時亮（1316）｜近似（原型游標在左面板上時桶子也亮）｜程式即可｜面板的 OnDragOver 可把 `bTrashHot` 設為真（要加一個 setter），非必要

## H 從左面板拖曳到畫布（使用者問題 3，原文 L1289–1336）

H1 拖圖騰：真節點跟手｜spec-P5 L153–161（原文 L1289–1307）：位移>5px 後 addNode 建出真節點，游標在節點上緣中央（偏移 130,20），整張卡片跟手，並加 `dragging`；放開才決定去留｜1503–1507 只在 OnDrop 才 PlaceNode；拖動中只有文字框（SkEdDragDrop.cpp:44–62）｜漏做｜程式即可｜OnDragOver 第一次進入畫布時就 `AddNode`（記為 created），之後每次 OnDragOver 更新 X、Y（游標−(130,20)）；裝飾物換成空控件（`GetDefaultDecorator` 回傳 SNullWidget）；離開畫布或在面板上放開就 RemoveNode

H2 放開時磁吸連線與磁吸虛影｜spec-P5 L168、L179（原文 L1314–1316、1332–1335）：移動時 findMagnet＋showGhost；放開時有磁吸就 connect｜完全沒有（OnDrop 1503–1507 沒有 FindMagnet／ConnectNodes；OnDragOver 1308–1334 只處理刻印縫隙）｜漏做｜程式即可｜H1 之後，OnDragOver 對該節點呼叫與 OnMouseMove 相同的 `FindMagnet`（1146–1149）並存進 Magnet；OnDrop 呼叫 ApplyNodeDrop(View)（含連線、磁吸成功提示與連上特效）

H3 放開後提示與取消｜spec-P5 L177–180（原文 L1330–1335）：垃圾桶或不在畫布上＝刪除並「已取消」；無磁吸「已放下；沒接在執行流上就不會執行」；並設 `pendingFx` 播出場動畫｜PlaceNode（506–522）有 MarkSpawn（出場動畫）與選取，沒有任何 toast，也沒有「拖出畫布取消」流程（因為放在畫布外根本不會呼叫 OnDrop）｜漏做（提示）；出場動畫一致｜程式即可｜OnDrop 結束時依有無磁吸給 toast；OnDragLeave 時若節點是 created 就移除並 toast「已取消」

H4 刻印拖曳的文字標籤 `.floatchip`｜spec-P1 L139（原文 L78）：fixed、pointer-events:none、padding 5px 10px、1px #fff 邊、圓角 8、底 rgba(20,44,100,.92)、外暈 0 0 14px #8cf、白字，位置游標+12／+8｜SkEdDragDrop.cpp:44–62：白邊、圓角 8、底 0x142C64 α.92、padding(10,5)、13px 白字，缺外暈；位置由 Slate 預設（游標右下偏移）｜近似｜程式即可（外暈可用 `M_UI_RoundGlow`，但 DragDrop 裝飾物是控件，簡單做法是外層再包一圈 α .3 的淡藍 SBorder）｜外層多包一層淡藍 SBorder 當暈；非必要

H5 刻印放進節點縫隙｜spec-P5 L132–137、L143–147、L175（原文 L1264–1281、1324–1328）：engTarget 判斷可放的節點、gapAt 找縫隙索引、insertEng 插入；動作只能放執行節點、修飾放執行或能量圖騰｜1308–1334（OnDragOver：EngravingOpTarget→SSkEdNode::GapAt）、1370–1441（DropEngraving：InsertAction／InsertMod／TransferFlatRange／浮動轉入）；動作或修飾放錯節點時的 toast 文字與原型一致（1446）｜一致（內部以 Model 函式實作）｜程式即可｜不用改

H6 縫隙線｜spec-P1 L147、L234（原文 L85、L151）#gapline：fixed、高 3px、#ffd76a、外暈 0 0 10px #ffc94a 與 0 0 3px #fff3c4、z-index 60；spec-P5 L151（原文 L1286）top＝y−1｜907–913：3px 的 #FFD76A 矩形＋7px 的 α.25 #FFC94A 光帶（模擬外暈），位置 y−1.5｜近似（外暈用 α 光帶代替）｜程式即可｜非必要

H7 放在空白處＝懸空｜spec-P5 L135、L173（原文 L1265–1267、1325）：座標＝游標−16，putFloat｜1450–1483：World−16；從節點移出來的也轉成懸空（Copy→RemoveActionAt→AddFloating）｜一致｜程式即可｜不用改

H8 放在不可收的節點上的提示｜spec-P5 L174（原文 L1326）：動作「動作與流程刻印要拖進「執行」節點的縫隙」、修飾「修飾刻印要拖進「執行」或「能量圖騰」節點的縫隙」；搬移已放好的刻印失敗時（原文 L1268）的字不同｜1443–1449：前兩句一致；搬移失敗時沒有原文 L1268 的第三種提示｜近似｜程式即可｜非必要

H9 運算刻印拖到畫布｜spec-P5 L172（原文 L1322）：要拖進條件欄位的插槽，否則 toast「運算刻印要拖進條件欄位的插槽」｜1508–1512（畫布層一律 toast 同字樣；真正的插槽放下由 SSkEdSlot 處理）｜一致｜程式即可｜不用改

H10 點一下新增節點的位置｜spec-P3 L175（原文 L700）spawnPos：視窗中央水平減 NW/2（260/2＝130）、距頂 1/3，每次節點數 mod 6 錯開 24｜524–529：中央減 (200+40)×0.5×Zoom、高度 1/3、mod 6 × 24 同｜近似（水平偏移 120×Zoom 對 130 螢幕像素）｜程式即可｜改成 130 螢幕像素

## I 懸空刻印（843–905）

I1 外觀｜spec-P2 L182（原文 L434）.float：底 rgba(16,30,72,.45)、1px dashed rgba(255,235,170,.5)、外暈 0 0 14px rgba(150,190,255,.35)、圓角 14（k-mod 20）、z-index 3（高於節點）；內容是和節點裡一模一樣的刻印列（圖示＋名稱＋選項下拉＋加點輸入＋✕）｜843–905：底 0x102048 α.6、虛線 α.55、外暈 α .10–.16 且做呼吸脈動（原型固定）、圓角 16、內容只有圖示＋名稱文字（`FloatSize` 37–51 估算寬度）｜近似（外觀近似、內容簡化）｜程式即可｜非必要

I2 懸空刻印可操作的內容｜spec-P4 L279（原文 L1065–1072）、spec-P6 L83–92、L66–73：動作列有選項下拉、設定變數文字、目的地插槽、✕ 刪除；修飾列有選項、加點輸入、✕；動作塊（ablock）還能放修飾格｜C++ 懸空刻印只繪製、不能互動；沒有選項、加點、✕；刪除只能拖到垃圾桶或左面板｜漏做｜程式即可（可直接複用節點內的刻印列控件）｜把懸空刻印改成真控件（放進 NodeLayer 的 slot），複用 SSkEdNode 的刻印列元件

I3 出場動畫 floatin｜spec-P2 L185（原文 L437）：0.3s，scale .7→1、opacity 0→1｜無｜漏做｜程式即可｜Doc 記錄懸空的建立時間，用 scale＋α 補間

I4 拖動方式｜spec-P4 L279（原文 L1072）：整塊跟手，座標隨縮放換算，放開才 commit｜1266–1284（OnDragDetected→Slate DragDrop，原位不動，游標旁出現文字標籤）、1451–1454 在放開時才更新座標｜近似（拖動過程中原位置不會跟著動）｜程式即可｜可在拖動期間隱藏原懸空刻印並讓標籤取代，或維持現狀

I5 命中與疊層順序｜spec-P5 L135、spec-P2 L182｜492–504（HitFloating，倒序）、1023–1029 先於接孔與節點判斷｜一致｜程式即可｜不用改

## J 特效粒子與連上特效

J1 火花 sparkAt｜spec-P4 L273（原文 L1032–1039）：只在有鏈色（dataset.mcs）的節點上噴；一般連線 26 顆、換 MP 44 顆；起點 x＝n.x+w×(.1+.8r)、y＝n.y 或 n.y+h×.2；角度 −π/2±1.3、速度 70～260、長 3～12、粗 1.5～3；顏色循環取鏈上顏色；底色漸層 transparent→顏色→白、發光；時長 650～1500ms、延遲 0～220ms；軌跡含重力 60～180｜359–385＋SkEdDocument Spark：數量、起點、角度、速度、長度、粗細、重力、時長、延遲都對得上；顏色只取 ChainColor 單一色；**沒有鏈色時仍用預設 0xFFDC8C 噴火花（原型直接 return）**；繪製是順著速度方向的細線（外層 α.5、寬 3×、白芯寬 1×）而非旋轉的漸層長條｜近似（沒有鏈色時多噴；顏色單色；形狀近似）｜程式即可｜找不到 ChainColor 時 return；非必要

J2 連上時掉落碎石｜spec-P4 L274（原文 L1040–1049）：24 顆；起點三種邊（上方 55%、左 23%、右 22%）；大小 3～10、不規則 5 邊形、亮度 .7～1.3 的灰褐漸層；掉落 H×(.2～.8)、時長 700～1500ms、延遲 0～180ms、旋轉到 540°、先慢後快｜387–408：24 顆、三種邊與比例一致、大小、時長、延遲一致；形狀用圓角矩形（無旋轉、無多邊形）、單一灰色用亮度係數近似；落下用重力模擬｜近似（形狀與旋轉）｜程式即可（`MakeRotatedBox` 可旋轉）｜用 MakeRotatedBox 讓碎石旋轉；多邊形可略

J3 連上時震動｜與 B4 同｜455｜近似｜程式即可｜見 B4

J4 節點生成漣漪 spawnRing｜spec-P4 L271（原文 L1030）、spec-P1 L318–319（原文 L201–202）：節點底部，延遲 0／160ms 兩圈，260×52 的橢圓環，2px 金邊 rgba(255,220,130,.95)＋外暈，scale .2→1.35、opacity 1→0，0.9s ease-out，存活 1300ms｜FxQueue 只有 Connect、Spark、Spin 三種（SkEdDocument.h:25）；ConsumeFx（410–432）沒有環；全專案搜尋 spawnRing／Ring 沒有對應實作｜漏做｜程式即可（用 P.Frame 的修正版 Outline 畫橢圓環，或 `M_UI_Halo` 不適用，因為是擴散環不是旋轉環；`M_UI_RoundGlow` 可做柔邊外暈）｜新增 FSkEdFx::EKind::Ring，ConsumeFx 產生兩個延遲 0／0.16s 的環粒子，PaintOverlay 依時間畫橢圓線

J5 出場動畫（If／Repeat／Branch／Execute／Choice／Require／Energy／Define）｜spec-P1 L320–334（原文 L203–211）｜ApplySpawnPoses（313–341）呼叫 `SkEd::SpawnPose`（持續時間 0.85s 對得上原型 .85s）；曲線在 SkEdAnim.cpp，本次沒有逐行核對｜不確定｜程式即可｜逐一核對 SkEdAnim.cpp 的 SpawnPose 與 spec-P1 L328–334 的 keyframes

## 本組讀完確認

讀完的 spec（每份都分段讀到最後一行）：
- spec-P1.md：466 行（最後一行為「本段讀完確認」的第 4 項）
- spec-P2.md：314 行
- spec-P3.md：244 行
- spec-P4.md：306 行
- spec-P5.md：204 行
- spec-P6.md：243 行

讀完的 C++ 檔案（第 1 行到最後一行，分 200～260 行一段）：
- SSkEdCanvas.h：137 行
- SSkEdCanvas.cpp：1515 行（1–200、200–400、400–600、600–800、800–1000、1000–1260、1260–1515）

為了查證另外讀過（不在任務要求的檔案清單內，全部只讀不改）：SkEdPaint.h 全 116 行、SkEdDragDrop.cpp 全 62 行、SkEdLayout.cpp 第 79–235 行、SkEdView.cpp 第 32–100 與 343–360 行、SkEdAnim.cpp 第 109–127 與 184–216 行、SSkEdNode.cpp 第 925–970 行、SkEdDocument.cpp 第 40–79 行、`Plugins/SkillEditorUI/generate_vfx_assets.py` 與 `scripts/make_ui_materials.py` 的材質參數段、引擎 ElementBatcher.cpp 第 1725–1814 行。

回讀的原型原文：`docs/網頁原型/index.html` 第 1196–1342 行（select、startLink、nodeH／rowOff、findMagnet、simulate、orth、showGhost、flatOf／unflat、startMove、finishMove、ownerOfCell、emptyCanvas、putFloat、insertEng、clickAdd、gapAt、showGap、engTarget、dragStart、nodeDown、beginDrag、moveDrag、endDrag、垃圾桶）；`.ghost`（原文 L75）、`.floatchip`（L78）、`.node.dragging`（L79）以 spec-P1 L134、L139、L140 的轉錄為依據，沒有再讀原文 CSS 那幾行。

使用者特別指出的問題結論（詳見本檔前面的三段）：
1. 磁吸虛影整片白：根因是 `FPainter::Frame` 在 Fill 透明時沒有挖空，811–812 行畫成實心 α0.55 白。程式即可修，不需素材。
2. 背景沒有洋紅大光團：洋紅是 MP 專屬色（mo_fa 255,150,255）的節點外暈 `.gl`，不是背景；C++ 有同色但強度（0.5 對 0.85）與範圍（64px 對約 150px）偏小，也沒有換 MP 的爆亮。現有 `M_UI_RoundGlow` 可用，不需新素材。
3. 從左面板拖曳：原型的圖騰是「真節點跟手＋即時磁吸虛影＋放開磁吸連線」，刻印是 `.floatchip` 文字標籤（與 C++ 一致）；C++ 圖騰只剩文字標籤、放開才出現、完全不磁吸。程式即可補，不需素材。

統計（條目編號 A1～J5，共 66 條；J5 為不確定，不列入四類）：
- 一致：A1、B1、B2、C1、C2、C4、C5、C9、D2、D3、D4、E4、F2、F4、F6、F8、F9、G3、H5、H7、H9、I5 → 22 條
- 漏做：D7、E5、F3、H1、H2、H3、I2、I3、J4 → 9 條
- 做錯：F5 → 1 條
- 近似（刻意簡化或差異輕微）：A2、A3、A4、A5、A6、A7、A8、B3、B4、C3、C6、C7、C8、D1、D5、D6、E1、E2、E3、F1、F7、G1、G2、G4、H4、H6、H8、H10、I1、I4、J1、J2、J3 → 33 條
- 不確定：J5 → 1 條
