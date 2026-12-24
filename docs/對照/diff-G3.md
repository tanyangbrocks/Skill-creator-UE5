# diff-G3：面板與頂列，原型規格與 C++ 逐項對照（UI-REF-G3）

寫於 2026-12-25。範圍：頂列、左面板、右面板、對話框、提示框、圖示控件。依據是 spec-P1～P6（引用格式「spec-Pn.md:行（原文 index.html 行）」）與 C++ 原始碼（`Plugins/SkillEditorUI/Source/SkillEditorUI/Private/UI/` 下，以下簡稱 UI/）。需要查原型原文時另外讀了 index.html 534–548、474–475 行。

格式：項目｜原型規格｜C++ 現況｜狀態｜需要素材嗎｜建議修法。狀態只有四種：一致、漏做、做錯、近似（刻意簡化或差異很小）。

先講結論（使用者特別指出的三件事，細節在最後一節）：

1. 縱向比例：結構上沒有錯，左面板在 UE 也是從頂列下緣一路填到螢幕底。真正的差別有兩個：(a) 原型用真實 CSS 像素，UE 經引擎預設 DPI 曲線，邏輯高度永遠是 1080，所以視窗矮於 1080 時 UE 看起來相對偏空；(b) 清單磚每列比原型矮 5px、頂部多 8px。我無法確定使用者看原型時的視窗高度，標「不確定」。
2. 頂列按鈕位置：確定有三處做錯，上一步／小珠／重做的順序、形態鈕水平位置（約偏右 80px）、麵包屑漏做。
3. 形態鈕：確定是舊樣式（金環藍盤），原型是淡藍玻璃發光無金環，且提示文字不會更新。已確認 DLL（00:47）比原始檔（00:45）新，所以看到的就是目前原始碼，不是舊建置。

---

## A. 頂列

- A1 頂列容器｜spec-P1.md:342（原文 217：絕對定位、寬 calc(100%-340px)、高 50、無底、text-shadow）；spec-P2.md:296（原文 536）｜SSkEdPanel.cpp:722（SBox 高 TopHeight=50、右側 Padding 340、SelfHitTestInvisible）｜一致（text-shadow 沒做，影響極小）｜程式即可｜不用改。
- A2 返回鈕｜spec-P2.md:224-225、297（原文 474-475、537：.iconbtn 34×30，內含 U 形回轉箭頭 SVG 18px）｜SSkEdPanel.cpp:731（SSkEdGlassButton 34×30，內容是文字符號「↩」18pt）｜近似｜需貼圖：UI/SkEdIconManifest.inc 沒有返回箭頭的 key（只有 dest、emb:*、form:*、mana:*、plus、sub:* 等），要用 scripts/gen-skill-icons.js 依原文 path 多產生一張白線透明底 128px（腳本產出，不是美術）；不想做貼圖就維持文字符號｜新增圖示 key（例如 ui:back）後把 Glyph 換成 SSkEdIcon。
- A3 名稱框｜spec-P2.md:280、spec-P6.md:195（原文 521、1559：寬 218，alignName 讓右緣對到 x=272）；spec-P1.md:63（原文 37：底 rgba(255,255,255,.08)、邊 1px rgba(190,215,255,.3)、圓角 5、內距 3×8）｜SSkEdPanel.cpp:735-757（寬 218、外框 BED7FF .3、內底白 .1、圓角 5/4、內距 8×4、字 13）｜一致（底色 .1 對 .08，肉眼看不出）｜程式即可｜不用改。
- A4 骰子鈕位置｜spec-P2.md:298（原文 538）；原文 539 flex gap 8（spec-P1.md:36，原文 17）：名稱框右緣 272，骰子左緣 280｜SSkEdPanel.cpp:733-761（名稱槽右 Padding 4，骰子左緣 276）｜近似，差 4px｜程式即可｜名稱槽 Padding 右側改 8。
- A5 隨機名字對話框｜spec-P6.md:209-211（原文 1572-1575：標題「🎲 隨機名字」、12 個去重取 5 個、5 個名字＋再抽一次＋取消，按鈕 flex-wrap）｜SSkEdPanel.cpp:207-225（標題「隨機名字」無表情符號、按鈕排在 SHorizontalBox 不換行）｜近似；可能溢出（不確定）：名字可能 4 個字（兩字前綴＋一字＋一字），5 個名字按鈕＋再抽一次＋取消約 460px，對話框內寬只有 408px，沒有換行｜程式即可｜名字按鈕改用 SWrapBox 或 SUniformWrapPanel，標題補回 🎲。
- A6 形態鈕水平位置｜spec-P6.md:224（原文 1591 alignForm：left＝(骰子右緣＋tmid 左緣)/2－寬/2）；spec-P2.md:221（原文 471：tmid 在頂列寬度內置中，頂列寬＝總寬－340）｜SSkEdPanel.cpp:765-772：公式用 TopBarHolder 的 GetLocalSize().X，這個 SBox 的幾何含右側 340 的 Padding，所以 W 比實際頂列寬多 340；而且 MidLeft 假設中央群組寬 170（實際約 186）｜做錯｜程式即可｜推算 1920 寬、左面板展開：原型形態鈕中心約 x＝582；UE 約 x＝660，偏右約 80px。修法：W 改用 (W－RightWidth)，中央群組寬度用實際幾何（或固定 186 重算）。
- A7 形態鈕外觀（舊樣式）｜spec-P2.md:285-287（原文 528-530：34px 圓、radial-gradient(rgba(210,230,255,.75), rgba(96,140,235,.7) 65%, rgba(60,90,200,.7))、box-shadow 0 0 16px rgba(150,200,255,.75) 加內亮、hover 放大 1.06 且光暈 22px、svg 白 20px，完全沒有金環）｜SSkEdPanel.cpp:774：SSkEdIconSelect.Size(34).Inner(0x6A8CEB).Outer(0x3C5AC8)，沒指定 Ring，用預設金環 0xC9A24A，SSkEdIcon.cpp:60-63 畫金環加深藍盤；沒有常駐光暈、沒有 hover 放大｜做錯（這就是使用者說的「還是舊版」）｜程式即可。常駐光暈可用現有 M_UI_SoftGlow／M_UI_RoundGlow（UI/SkEdMaterial.h 的材質筆刷）；不用也可以用 SSkEdIcon 的 Disc 疊兩圈半透明淡藍近似｜SSkEdIconSelect 加參數（Ring 淡藍或 RingWidth 0、常駐 glow、hover 縮放 1.06），Inner 0xD2E6FF、Outer 0x6088EB。
- A8 形態選單｜spec-P4.md:261（原文 1000-1006 openPick：欄數≤3 取項數、寬 cols*78+24、右側 12px、放不下改左側）；spec-P6.md:223（原文 1590：subOf 傳 ()=>''，所以選單只顯示「瞬發／宣告／被動」，不顯示副標）；spec-P2.md:28-35（原文 315-319：#pmenu 圓角 18、金邊 2px、160deg 漸層、pop 動畫 .22s）｜SSkEdPanel.cpp:696-705 給了 Sub（「立刻結算，MP ×0.8」等）；SSkEdIconSelect.cpp:70-116（欄數規則、格寬 72＋3×2＝78、目前值亮金環、圓角 18/16 金邊深藍單色、無 pop 動畫）｜近似（多了副標、漸層變單色、沒有彈出動畫）｜程式即可｜若要完全照原型，形態選單不給 Sub；彈出動畫可用 SMenuAnchor 加縮放動畫，非必要。
- A9 形態鈕提示文字｜spec-P6.md:223（原文 1590：每次 renderForm 重設 dataset.tip＝「形態：…（點擊切換）」，隨目前值更新）｜SSkEdPanel.cpp:775：Tip(FString::Printf(…Doc->Graph.Form…)) 在 BuildTopBar 建構當下算一次，之後切換形態不會更新｜做錯｜程式即可｜改用 SSkEdIconSelect 現成的 MakeTipDynamic 路徑（Tip 參數給空字串、動態文字由外部提供），或新增 TAttribute<FString> Tip。
- A10 上一步／小珠／重做的順序｜spec-P2.md:301（原文 540：#tmid 內依序是 #undo、#redo、#dots）；spec-P2.md:222、230-231（原文 472、481-482：gap 2px、dots margin-left 8）｜SSkEdPanel.cpp:779-797 依序是上一步、五顆小珠、重做（小珠夾在中間）｜做錯｜程式即可｜改成「上一步、重做、小珠（左側加 8）」。
- A11 上一步／重做外觀｜spec-P1.md:63（原文 37：一般 button 樣式，非 iconbtn）；spec-P2.md:275（原文 517：disabled 仍 opacity 1）｜SSkEdPanel.cpp:785、795（SSkEdGlassButton 34×30、字 18pt）｜近似（原型文字 13px，鈕約 30×28；UE 稍大）｜程式即可｜不影響使用，可把字縮到 15 即可。
- A12 技能組小珠外觀｜spec-P2.md:281-283（原文 522-524：11px、白→#a9d4ff→#4f86d6 放射漸層、opacity .45、縮 .85；選中 opacity 1、放大 1.2、光暈 8px／14px）；spec-P1.md:44-45（原文 23-24）｜SSkEdPanel.cpp:707-720（14px 按鈕、選中純白、其餘 A9D4FF 單色 45%，無漸層、無光暈；是否選中寫死 Index==0）｜近似｜程式即可（Disc 疊層）；光暈可用 M_UI_SoftGlow｜小珠選中狀態改讀目前技能組索引，加光暈。
- A13 技能組切換功能｜spec-P6.md:192-197（原文 1554-1561：5 組各自圖與名稱、switchGroup 有「尚未儲存」對話框「儲存並切換／捨棄變更並切換／取消」、切換後重設視角）；spec-P3.md:153-155（原文 659-662）｜SSkEdPanel.cpp:711：點小珠只跳提示「技能組切換還沒做」｜漏做｜程式即可｜FSkEdDocument 要持有 5 組 Graph 與名稱；需要和遊戲端存檔介面一起設計，不是單純 UI 問題。
- A14 範例／設定鈕｜spec-P3.md:7（原文 541：#tright 內依序是 button#sample「範例」、button#gear「⚙」）；spec-P2.md:223（原文 473：right 14px、gap 6）｜SSkEdPanel.cpp:799-810（右緣 14、間距 6、範例 52px 寬、⚙）｜一致｜程式即可｜不用改。
- A15 麵包屑｜spec-P3.md:10（原文 543：span#crumb）；spec-P1.md:40（原文 19：視窗寬度 ≤1700 才隱藏）；spec-P6.md:139（原文 1483：內容「（技能名或（未命名））› 主圖」）；原文 534-548：#status 被 display:none，但 #crumb 在 flex 流內，寬螢幕（>1700）會顯示在骰子右側｜UI/ 下沒有任何對應元件｜漏做（只在寬度超過 1700 時才看得到）｜程式即可｜頂列左側群組在骰子後加一段淡色文字；視窗寬 ≤1700 時隱藏。
- A16 設定對話框｜spec-P6.md:214-215（原文 1579-1580：勾選「顯示格線」＋玩家等級輸入 1～100 可改，改了清單鎖定狀態即時更新）｜SSkEdPanel.cpp:227-243：格線勾選有；玩家等級改成唯讀文字「由遊戲提供，這裡不能改」，另外多顯示 MP 種類上限｜近似（刻意：等級由遊戲提供）｜程式即可｜測試階段若要看鎖定效果，可在 SkillPanelHost 另提供一個除錯用等級輸入，正式遊戲維持唯讀。

## B. 左面板

- B1 尺寸、位置、背景｜spec-P1.md:51-55、47（原文 30-32、26：寬 272、頂列下 margin-top 50、三色垂直漸層 rgba(70,112,205,.62)→(36,68,158,.62) 45%→(18,40,110,.7)、右緣 1px rgba(170,205,255,.3)）｜SSkEdPanel.cpp:1123-1127、673-682；SkEdChrome.cpp:215-226（SSkEdVGradient 三個停點完全相同）、SSkEdPanel.cpp:679（右緣線）｜一致。漸層方向已查引擎 SlateCore/Private/Rendering/ElementBatcher.cpp:1739-1805：Orient_Horizontal＝由上往下，停點用 Y 座標，程式用法正確｜程式即可｜不用改（內縮 1px 亮線沒做，可略）。
- B2 圖騰／刻印開關｜spec-P1.md:73-90（原文 43-51：高 40、圓角 9、雜訊紋＋#232a3c→#394259 漸層、5 層陰影含金外框、兩端金菱形、旋鈕 145deg 灰藍漸層加雜訊、旋鈕移動 .24s 帶回彈、字 15px 粗體 letter-spacing 3、選中字色 #fff1c9 帶光暈）；spec-P3.md:13（原文 547）｜SkEdChrome.cpp:83-141（高 40、金外框環、兩端 ◆、旋鈕灰藍多層圓角、字 15 粗；無雜訊、無字距、移動用指數趨近約 0.24 秒、無回彈）；寬度因外層 SBox Padding(4) 為 244，原型 252｜近似｜雜訊紋要「需貼圖」（可無縫平鋪的小雜訊 PNG，原型用 SVG feTurbulence 產生；可用 Python 產生，不需美術）；不做雜訊也可接受｜字距與選中字光暈可程式補；寬度把外層 Padding 改 0、環線改內縮即可。
- B3 收合鈕｜spec-P2.md:253-255、227-229（原文 498-500、479-480：fixed、top 58、left var(--lw)、20×48、右側圓角 12、rgba(255,255,255,.18)＋內框 .35、backdrop blur 6、svg 雙箭頭 14px，收合時旋轉 180）｜SSkEdPanel.cpp:1136-1141（左緣 LeftEff、頂 58）；SkEdChrome.cpp:230-264（20×48、右圓角、文字「«」「»」16pt，無 blur）｜近似（位置尺寸一致）｜需貼圖：雙箭頭圖示（同 A2 辦法）；blur 可用 SBackgroundBlur（SSkEdPanel.cpp:975 已有用法）｜把文字符號換成圖示並旋轉，非必要。
- B4 收合動畫｜spec-P2.md:206-209（原文 459-462：#left translateX(-100%)＋opacity→0，.32s／.25s）；spec-P6.md:45-49（原文 1380）｜SSkEdPanel.cpp:325-339、311-315（約 0.3s、三次緩動位移，位移一致）；沒有透明度淡出；收合後 LeftSlide≤0.001 才 Collapsed（1125）｜近似｜程式即可｜RenderOpacity 跟著 LeftSlide。
- B5 子分頁圓鈕位置｜spec-P2.md:226（原文 476：.chips top:68px !important）；spec-P1.md:51、95（原文 30、54：#left 是 position:relative，且 margin-top 50；chips 以 #left 為定位基準，left:100%）→ 實際螢幕 y＝50＋68＝118；x＝272＋margin-left 6＝278｜SSkEdPanel.cpp:1129-1134：FMargin(LeftEff, 68, 0, 0)，相對整個畫面頂端（沒有加頂列 50）→ y＝68；與收合鈕（頂 58～106，寬 20）重疊，第一顆圓鈕（x 278～312、y 68～102）蓋住收合鈕右半部｜做錯｜程式即可｜頂距改 118（TopHeight＋68）。
- B6 子分頁圓鈕外觀｜spec-P2.md:122-128（原文 391-395：34px 圓、2px 邊 var(--c)、radial-gradient(c 28% 混 #1b2f66→#0b1640)、選中改為 c 70% 混白→c 40% 混深、光暈 0 0 14px c、圖示白、hover 放大 1.1）；顏色 spec-P6.md:34（原文 1373：GCOL[行動/流程/修飾/分析]＝#66d9ff／#ff7ab8／預設 #8d93a6／#c9ff7a）｜SSkEdPanel.cpp:1099-1113：顏色四個相同；選中改成金環 0xFFE38A，不是用 c 色光暈，圖示不變白，無 hover 放大；底色用 SSkEdIcon 同心圓近似｜近似｜程式即可（光暈用 M_UI_SoftGlow／RoundGlow 更像）｜選中時 Ring 用 c、加 c 色光暈、IconRgb 白。
- B7 清單切換動畫｜spec-P2.md:129-133（原文 397-401：translateX ±70px＋opacity，.2s）；spec-P6.md:51-55（原文 1383-1385）｜SSkEdPanel.cpp:340-357、300-307、317-323（±40px、0.1s 出＋0.1s 入）；子分頁鈕列（chips）不跟著滑動（原型 #chips 也一起滑）｜近似｜程式即可｜距離改 70；chips 同步滑動，非必要。
- B8 圖騰磚外觀｜spec-P1.md:105-117、354-359（原文 58-64、225-229：.pitem 是灰藍金屬牌 150deg #8c96ac→#667189→#465069、雜訊、金外框 1px rgba(216,184,104,.35)、字 #f4ecd6；圖騰磚用 .emb 圓章，--g 各自光色）；spec-P2.md:42-47（原文 323-328：磚 padding 12 4 8、min-height 92）｜SkEdChrome.cpp:288：Totem 磚（default 分支）Fill＝0x2A3D78（深藍）、Edge＝0xD8B868（金），Fill 與原型的灰藍金屬不同；SSkEdPanel.cpp:506-531 各磚帶光色 Group｜做錯（磚底色是藍，原型是金屬灰；其餘近似）｜雜訊「需貼圖」（同 B2，可選）｜Totem 磚 Fill 改為 0x667189 偏灰藍漸層（上 #8c96ac、下 #465069）。
- B9 行動磚｜spec-P2.md:50（原文 331：160deg rgba(125,22,32,.6)→rgba(40,16,30,.7)、邊 #fff4dc99）；圖示 spec-P2.md:15-17（原文 304：#ffb78a→#7d1620、2px #fff4dc）｜SkEdChrome.cpp:282（Fill 0x4A1A26 單色、邊 FFF4DC .6、圖示 Inner FFB78A／Outer 7D1620／Ring FFF4DC）｜近似（無漸層）｜程式即可｜Fill 改上下兩色。
- B10 流程磚｜spec-P2.md:51（原文 332：rgba(15,74,88,.65)→(10,30,44,.7)、邊 #d8b86899）｜SkEdChrome.cpp:283（單色 0x0C3844、邊 D8B868）｜近似｜程式即可｜同 B9。
- B11 修飾磚｜spec-P2.md:52、54、62（原文 333、335、343：Fill＝c 40% 混 rgba(10,20,50,.8)、邊 c 60%；圖示 radial c 32%／18% 混深）｜SkEdChrome.cpp:285-287：Fill 公式 c 40%＋(0A,14,32) 60%，與原型相同；邊 c .6 相同；圖示 Inner＝c 滿色疊 .45／.5，比原型的 32%／18% 亮｜近似｜程式即可｜Inner 疊層 alpha 降到約 .25／.3。
- B12 分析磚｜spec-P2.md:53、55（原文 334、336：rgba(20,70,100,.7)→(8,24,50,.75)、邊 #4de2ff88；圖示 #2f8fb5→#0a2a4a、2px #4de2ff）｜SkEdChrome.cpp:284（Fill 0x0C2A44、Edge 4DE2FF、Inner 2F8FB5、Outer 0A2A4A、Ring 4DE2FF）｜一致｜程式即可｜不用改。
- B13 磚尺寸與間距｜spec-P2.md:40-42（原文 321、323：grid 兩欄 gap 10、padding 6 2 12；磚 padding 12 4 8、min-height 92、gap 6）｜SSkEdPanel.cpp:445-453（SGridPanel 每格 Padding 5，磚寬 116、列距 97）；SkEdChrome.cpp:297（磚內距上 10 下 8，外框各 1），無 min-height｜做錯：磚高 87（原型 92）、列距 97（原型 102）、寬 116（原型 119）、上內距 10（原型 12）｜程式即可｜磚外層加 MinDesiredHeight(92)，內距上 12，格距改 gap 10（兩欄 padding 2＋5）。
- B14 鎖定磚｜spec-P2.md:57（原文 338：opacity .5、grayscale .5）｜SkEdChrome.cpp:290、297-310（整體 alpha ×0.5；圖示另 ×0.35）；沒有去色｜近似｜程式即可｜可不改。
- B15 磚提示文字｜spec-P6.md:16-17、36、40（原文 1357、1374、1376：名稱去掉「（選單）」＋換行＋「點數pt」＋「 需要 LV」＋鎖定時換行「玩家等級不足（右上 ⚙ 可改玩家等級）」；流程顯示「0pt」；圖騰磚只顯示名稱，沒有說明）｜SSkEdPanel.cpp:553-556、593-595、524：提示含「（選單）」；流程磚不顯示 0pt；圖騰磚多顯示說明文字（Desc）；鎖定提示少了後半句（因為等級不可改）｜近似｜程式即可｜提示拿掉「（選單）」，流程磚補「0pt」；圖騰磚的說明留著也無妨。
- B16 手風琴標題｜spec-P1.md:98-103（原文 56：邊 c 55%、底 linear-gradient(180deg, c 34% 混 rgba(30,55,130,.5) → c 18% 混 rgba(18,36,100,.6))、圓角 14、箭頭 ▸ 轉 90 度）｜SSkEdPanel.cpp:464-466：內層底色 Rgb(Col,0.3).CopyWithNewOpacity(0.78)：Rgb() 的 alpha 參數被 CopyWithNewOpacity 蓋掉，結果是群組原色以 78% 不透明度，亮度和飽和度遠高於原型（例如傷害組變成鮮粉紅）；箭頭用 ▾／▸ 換字，不是旋轉｜做錯（顏色過亮）｜程式即可｜底色改為「Col×0.34 ＋ (30,55,130)×0.66，alpha .5～.6」的預先混合色（上下兩段）。
- B17 手風琴展開收合｜spec-P2.md:110-115（原文 382-386：grid-template-rows 0fr→1fr，.32s）；spec-P6.md:26-29（原文 1366-1369；預設展開只有「分析:運算」「分析:對象」，原文 1348）｜SSkEdPanel.cpp:481-502（MaxDesiredHeight 隨 0.32s 三次緩動，ClipToBounds）；預設展開 1085-1086｜一致｜程式即可｜不用改。
- B18 修飾分組｜spec-P6.md:41-42（原文 1377-1378：依 DATA.mods 的 group 分組，順序傷害／控制／改造／侵略／輔助／額外操作／限制；attach_* 歸侵略）｜SSkEdPanel.cpp:69-80、573-614（前綴分組，attach_ 歸 3＝侵略；七組顏色 FF4F9A／FF9A3C／5A8DFF／FF5A5A／5FCF8F／B07AFF／FFD84A，與 spec-P6.md:190 的 GCOL 相同）｜一致｜程式即可｜不用改。
- B19 行動／流程清單內容｜spec-P6.md:36、40（原文 1374、1376：流程用 DATA.flow；行動用 DATA.actions；等級不足上鎖）｜SSkEdPanel.cpp:535-571（Catalog 依 bFlow 分流；ActionNeedLevel 取選項最低等級；IsLocked）｜一致｜程式即可｜不用改。
- B20 分析清單｜spec-P6.md:37-39（原文 1375、1349：運算＝cmp／logic／bin／dist／comp／coord＋「列表取值」鎖定；對象＝ent／eattr／epos／var／nen／npr／hurt／st）｜SSkEdPanel.cpp:617-649（6＋鎖定「列表取值」；8 項，色 C9FF7A／7AF0D8，與 spec-P5.md:193 的 CALCG 相同）｜一致｜程式即可｜不用改。
- B21 磚點擊與拖曳｜spec-P6.md:18（原文 1358：行動與修飾單擊＝clickAdd，圖騰單擊＝直接新增節點並播出場特效，拖動門檻 5px）｜SSkEdPanel.cpp:418-437、524-529、561-567（單擊 ClickAdd／AddNodeNearCenter，拖曳 FSkEdDragOp）；出場特效是否同原型未驗證（在 SSkEdCanvas，不在本組）｜一致（行為）；特效不確定｜程式即可｜不用改。
- B22 拖回左面板刪除｜spec-P5.md:131（原文 1258：已放好的刻印拖到 #trash 或 #left 上即刪除）｜SSkEdPanel.cpp:675（SSkEdDropZone.OnDelete）；SkEdChrome.cpp:352-373｜一致｜程式即可｜不用改。

## C. 右面板

- C1 位置與外框｜spec-P2.md:139-141、197（原文 406-407、451：absolute 右側、寬 340、padding 6 18 14（485 覆寫上側）、pointer-events:none 但子元素可點）｜SSkEdPanel.cpp:971-980、1037（寬 340、SelfHitTestInvisible、徽記頂 6、內容左右 18、儲存鈕下 14）｜一致｜程式即可｜不用改。
- C2 霧底｜spec-P2.md:195-196（原文 450：blur(10px) saturate(1.15)＋漸層 rgba(235,244,255,0)→(220,234,255,.3) 28%→(210,228,255,.42)，再用左側 30% 漸隱遮罩）；spec-P1.md:56（原文 33：白字加陰影）｜SSkEdPanel.cpp:975-976；SkEdChrome.cpp:178-191（漸層停點相同，另加一個 14% 的中間停點）；SBackgroundBlur 只蓋右側 70%（沒有遮罩）；無文字陰影｜近似｜程式即可；SBackgroundBlur 已有｜不用改。
- C3 能力點徽記｜spec-P2.md:236-240（原文 486-489：67px、b 23px、small 9px、apring inset -5、aplv 11px、margin 6 0 10）；spec-P6.md:131（原文 1474）｜SkEdChrome.cpp:145-174（半徑 33.5＝67px、虛線環半徑 R+5、24 秒轉一圈、數字 23、小字 9、「最高解鎖 LV」11px）；位置 SSkEdPanel.cpp:980（頂 6）｜一致｜程式即可｜不用改。
- C4 MP 消耗列｜spec-P2.md:241-244、154-157（原文 490-491、418：.mpsum、.mi 30px、輸入寬 82 靠右）；spec-P6.md:120-121（原文 1455-1456）｜SSkEdPanel.cpp:866-912（最大消耗 MP 圖示 30、文字「MP 消耗」13、輸入 82 寬 0～9999；Hint 文字）｜一致｜程式即可｜不用改。
- C5 MP 彈窗｜spec-P2.md:245、259-266（原文 492、503-508：fixed、左側 10px、上移 6、pop .24s、項目依序淡入）；spec-P6.md:122-127（原文 1457-1462）｜SSkEdPanel.cpp:874-898（SComboButton MenuLeft、金邊深藍框、項目圖示 28、名稱 13、數值粗體）；沒有 pop 與逐項淡入動畫，也沒有上移 6｜近似｜程式即可｜動畫非必要。
- C6 未指定 MP 警告｜spec-P6.md:132（原文 1475：.stline 內放 22px 警告三角 SVG＋「有能量圖騰未指定 MP」）｜SSkEdPanel.cpp:914-922（文字符號「△」＋文字，黃色）｜近似｜需貼圖：警告三角、錯誤叉圈、勾圈三個圖示（新增 key，同 A2 辦法）｜非必要。
- C7 狀態列｜spec-P2.md:158-165（原文 419-421：.sti 22px 描邊圖示，ok #6ff0a0、e #ff8a8a、w #ffd84a；計數 b.err #ff9a9a／b.warn #ffe07a；文字 #cfe0ff）；spec-P6.md:133（原文 1476）｜SSkEdPanel.cpp:924-938（文字符號 ✓／✗／△ 18pt，顏色 6FF0A0／FF8A8A／FFD84A，計數與文字「有錯誤／有警告／沒有錯誤」一致）；計數數字顏色用圖示色，原型用 ff9a9a／ffe07a，差距小｜近似｜需貼圖（同 C6）｜非必要。
- C8 摘要標題與 JSON 鈕｜spec-P3.md:28（原文 562：h4「技能整構摘要」、#jsonBtn 30px，svg 括號加叉）；spec-P2.md:267-271（原文 510-513：.jbtn 圓、rgba(255,255,255,.16)、內框 .35、blur 6）｜SSkEdPanel.cpp:941-951（標題色 9FB8EE 12 粗；30px 玻璃圓鈕，內容是文字「{ }」）｜近似｜需貼圖：括號叉圖示（同 A2 辦法）｜非必要。
- C9 摘要內容｜spec-P6.md:143-157（原文 1486-1504：每層縮排 14px，字 12、色 #cfd3e0）；沒內容顯示「（還沒有內容）」｜SSkEdPanel.cpp:952-963（縮排 14×層、12、CFD3E0、「（還沒有內容）」）｜一致｜程式即可｜不用改。
- C10 JSON 區｜spec-P6.md:216-218、159（原文 1581-1583、1507：按鈕「匯出」「套用上面的 JSON」，匯出整份 FSpellGraphDocSaveData；textarea 110px、等寬字、11px；展開用 grid-template-rows .3s）｜SSkEdPanel.cpp:989-1033（110px 輸入框、非等寬、按鈕文字「匯出版面」「套用上面的 JSON」，內容是版面 JSON（SerializeLayout），提示文字不同；展開無動畫）｜近似（刻意：UE 端只匯出版面）｜程式即可｜非必要。
- C11 儲存鈕｜spec-P1.md:61-62（原文 36：sticky 底、圓角 20、#ece5d8、字 #4a4a58 粗、padding 7）；spec-P6.md:186-190（原文 1545-1551）｜SSkEdPanel.cpp:1037-1047（圓角 20、ECE5D8、4A4A58、粗 14、padding 8）｜一致｜程式即可｜不用改。
- C12 右面板淡入｜spec-P2.md:142-143（原文 409-410：rfade .45s、由下 8px）；spec-P6.md:134（原文 1477）｜SSkEdPanel.cpp:358-380（選取節點改變時，0.45s，8px，二次緩動）｜一致｜程式即可｜不用改。

## D. 對話框

- D1 離開編輯器｜spec-P6.md:212-213（原文 1577-1578：「離開編輯器」「有未儲存的變更。」按鈕「儲存並離開／捨棄變更／取消」；未修改時直接離開）｜SSkEdPanel.cpp:173-186｜一致（沒有修改時，原型是跳提示「原型：沒有上一層可返回」，UE 直接關閉，是刻意的）｜程式即可｜不用改。
- D2 儲存失敗｜spec-P6.md:187（原文 1548：標題「⚠ 儲存失敗」、每行「• 訊息」、按鈕「關閉」）｜SSkEdPanel.cpp:188-205｜一致｜程式即可｜不用改。
- D3 清空整張圖｜spec-P5.md:184（原文 1338-1341：標題「⚠ 清空整張圖」、按鈕「取消」、「確定清空」紅字紅邊）｜SSkEdPanel.cpp:1093-1097（文字一致，確定清空沒有紅色樣式）｜近似｜程式即可｜MakeButton 加紅色選項。
- D4 對話框外觀｜spec-P1.md:216-219（原文 134-136：背景 #000a、盒 rgba(12,28,70,.97)、1px 線框、圓角 10、padding 16 18、最小寬 320 最大 480、h3 標題、按鈕靠右 flex-wrap gap 8）；按鈕樣式為一般 button（P1 原文 37）｜SSkEdPanel.cpp:108-143、1150-1160（遮罩 .55、盒 SBorder 方角、無邊線、固定寬 440、標題金色、按鈕靠左、不換行、橘／藍實心按鈕）｜近似（圓角、邊線、對齊、按鈕樣式不同）｜程式即可｜盒改圓角 10＋1px 邊、按鈕靠右、換行；可選。

## E. 提示框與吐司

- E1 浮動提示框｜spec-P4.md:256-257（原文 995-996：#tip 置中於目標上方 8px，左右留 6、上留 4；樣式見 spec-P2.md:27（原文 314）：最大寬 260、padding 4 10、圓角 8、字 12、#ffeec4、底 rgba(10,18,50,.96)、邊 #c9a24a、pre-wrap）｜UI/SkEdTip.cpp:10-68（樣式一致：金邊、深藍底、260 寬、字 12、FFEEC4）；位置由 Slate 預設 SToolTip 跟隨游標，不是置中於目標上方｜近似｜程式即可｜非必要。
- E2 吐司訊息｜spec-P1.md:172-178（原文 96-100）；spec-P2.md:194（原文 447：覆寫成金邊深藍、字 12.5、padding 5 12）；spec-P3.md:165（原文 671-675：停留 2000ms，淡出 400ms，右側滑入）｜SSkEdPanel.cpp:248-279、145-148（位置頂 62、右 340＋12、寬 ≤340、金邊深藍、字 13、右側滑入 0.3s）；SkEdDocument.cpp:125 到期＝2.0 秒，到期就移除，沒有 400ms 淡出｜近似｜程式即可｜非必要。

## F. 圖示控件與宿主

- F1 圓形圖示 SSkEdIcon｜spec-P1.md:452-454、spec-P2.md:8-19（原文 299-306：圓徽記、金環 2px、radial-gradient(35% 30%)、圖示 stroke #f9e7b0、hover 外光暈）；spec-P4.md:255（原文 992-994：缺圖示以文字頂替）｜UI/SSkEdIcon.cpp:33-79（金環、深色盤，放射漸層用三個偏移同心圓近似；圖示佔 62%；hover 兩圈外暈；選中亮金環；無貼圖時文字符號）｜近似｜程式即可；想要真正放射漸層與柔邊光暈，可用現有 M_UI_RoundGlow／M_UI_SoftGlow｜非必要。
- F2 圖示選單 SSkEdIconSelect｜spec-P4.md:261-263（原文 1000-1012：欄數規則、寬 cols*78+24、右側 12px 放不下改左側、當前值亮、鎖住項變暗、副標＝名稱中全形括號內文字、pop 動畫）｜UI/SSkEdIconSelect.cpp:15-117（欄數同規則；格寬 72＋2×3；當前值亮金環；鎖住項 IsEnabled(false)；MenuPlacement_MenuRight（引擎自動翻轉）；無 pop 動畫）｜近似｜程式即可｜動畫非必要。
- F3 缺貼圖時文字頂替｜spec-P4.md:255（原文 992：字級 1 字 15px、2 字 11px、其餘 9px）｜UI/SkEdIcons.cpp:69-81、SSkEdIcon.cpp:73-77（取第一個字，字級依盤徑 0.5／0.38）｜一致（字級比例）｜程式即可｜不用改。
- F4 缺少的圖示 key｜原型有 svg 的：返回箭頭（原文 537）、JSON 括號叉（原文 562）、收合雙箭頭（原文 535）、狀態勾圈／叉圈／警告三角（spec-P6.md:130-133，原文 1473-1476）；UI/SkEdIconManifest.inc（229 行）不含這些 key｜目前都以文字符號頂替（見 A2、B3、C6-C8）｜漏做｜需貼圖：六張簡單圖示，由 scripts/gen-skill-icons.js 依原文 path 產生，不需美術｜非必要，視使用者要求精細度。
- F5 宿主與 DPI／視窗大小｜USkEdPanelWidget::Open（UI/SkEdPanelWidget.cpp:50-62）建立 UMG 並 AddToViewport(1000)；USkEdSlateHostWidget（SkEdSlateHostWidget.cpp:5-9）只回傳 SSkEdPanel，沒有 SScaleBox、SDPIScaler、也沒有指定視窗大小；SkEdConsole.cpp、SkEdHostApi.cpp 與版面無關（主控台指令與委派）｜專案與 Hosts/SkillPanelHost 的 Config/DefaultEngine.ini 都沒有 UIScale 設定，等於走引擎預設：Engine/Config/BaseEngine.ini:1483-1484，UIScaleRule＝ShortestSide，曲線 (480,0.444)(720,0.666)(1080,1.0)(8640,8.0)，即縮放＝短邊／1080，面板邏輯高度恆為 1080｜近似（沒有做是設計決定，不是錯）｜程式即可｜見最後一節「縱向比例」。
- F6 快捷鍵｜spec-P6.md:219-221（原文 1584-1587：Ctrl+Z 復原、Ctrl+Y 或 Ctrl+Shift+Z 重做；輸入框中忽略）｜SSkEdPanel.cpp:1052-1070（相同；另加 Esc＝返回）｜一致（Esc 為額外）｜程式即可｜不用改。

---

## 使用者特別指出的問題（明確結論）

### 1. 面板縱向比例

原型怎麼做：#app 是 100vh 的單格 grid（spec-P2.md:218-219 原文 216 的單列，spec-P1.md:341）；#left 的 margin-top 50（spec-P1.md:345 原文 220），所以左面板 y＝50 到螢幕底，高度 H－50；#lscroll 高度 100%、padding 10、隱藏捲軸。內容由上而下：padding 10、開關區 48（開關 40＋.tabs 下距 8，spec-P1.md:70、73）、#plist 上內距 6（spec-P2.md:40）、磚 92 高、列距 10。

C++ 怎麼做：左面板同樣是從頂列下緣（Padding 頂 50）一路填滿（SSkEdPanel.cpp:1123-1127）；SSkEdVGradient 填滿整個高度，所以左面板底色在 UE 也是整條，不是只畫到內容結束。內容由上而下：10＋（Padding 4＋開關 40＋Padding 4）＋8＝66（原型 58，多 8）、磚高 87、列距 97（SSkEdPanel.cpp:445-453、SkEdChrome.cpp:297）。

1920×1080 時推算（單位 px；左面板可用高 1030）：
- 圖騰頁（8 顆磚、4 列）：原型內容到 10＋48＋6＋(4×92＋3×10＝398)＋12＝474，空白 556（54%）；UE 是 66＋4×97＝454，空白 576（56%）。兩邊在 1080 高時下半部都是空的，差距只有 20px。
- 行動頁（20 顆、10 列）：原型 1086（超出 1010 可視內高，需捲動）；UE 約 66＋970＝1036，也需捲動。兩邊都填滿。
- 流程頁（10 顆、5 列）：原型 576，UE 551。
- 修飾頁（七組全收合）：原型每組約 66（標題 46＋兩個 grid gap 10 共 20），七組約 465＋58，約一半空；UE 只有七個標題條，約 7×43＋66。兩邊都留大約一半以上空白。

DPI 縮放是否造成整體偏小：面板本身沒有縮放處理；走引擎預設 DPI 曲線（見 F5），縮放＝短邊／1080，所以不論螢幕大小，UE 面板的邏輯高度都是 1080。原型用真實 CSS 像素，沒有縮放。因此：視窗高度等於 1080 時兩邊相同；視窗高度小於 1080（例如 Claude 內建瀏覽器窗格、筆電瀏覽器）時，原型的磚與留白佔比變大。以圖騰頁為例，原型內容 474，所以視窗高 H 時填滿比例＝474／(H－50)：H＝900 約 56%、H＝768 約 66%、H＝650 約 79%、H＝600 約 86%。UE 一直是 454／1030＝44%。

結論：
(a) 不是結構錯誤。使用者描述的「原型幾乎不留空、UE 留一半空」最可能來自視窗高度不同（不確定：我不知道使用者看原型時的視窗高度，也沒看過 UE 畫面）。
(b) 確定的差異：磚高 87 對 92、列距 97 對 102、上方 8px，使 UE 內容比原型短約 4%（B13）。
(c) 若使用者希望 UE 在小螢幕上也像原型那樣「填滿」，要做的是整體放大面板（例如 SScaleBox 或自訂 DPI 規則讓邏輯高度降到約 700），這屬設計決定，要使用者定一個基準解析度；程式即可，不需要素材。

### 2. 頂列按鈕位置

差在哪（都有行號依據）：
- 上一步、重做、小珠順序（A10）：原型是「↶ ↷ ●●●●●」，UE 是「↶ ●●●●● ↷」。
- 形態鈕位置（A6）：UE 公式把右側 340px 算進頂列寬度，推算在 1920 寬約偏右 80px。
- 骰子左緣差 4px（A4）。
- 麵包屑漏做（A15，只在寬度 >1700 時看得到）。
- 返回、名稱、範例、設定的位置一致（A1、A3、A14），大小與圖示類型有些近似（A2、A11）。

### 3. 切換形態的按鈕

原型：單顆 34px 淡藍玻璃圓鈕，帶常駐光暈，無金環，svg 白色 20px；點開是圖示選單，只顯示三個名稱（無副標）；提示文字隨目前值更新。
C++：單顆 34px 圓鈕（結構對），但外觀是金環＋藍盤（SSkEdIcon 預設的 Ring），選單多了副標，提示文字只在建構時算一次（A7、A8、A9）。
結論：這是「樣式沒更新到最新原型」，不是舊建置。已查 `Plugins/SkillEditorUI/Binaries/Win64/UnrealEditor-SkillEditorUI.dll`（2026-12-25 00:47）晚於 SSkEdPanel.cpp（2026-12-24 23:43）與 SkEdChrome.cpp（00:45），所以使用者看到的就是目前原始碼的樣子。
需要素材：不需要，程式即可；光暈可選用現有 M_UI_SoftGlow／M_UI_RoundGlow。

---

## 本組讀完確認

規格（每份從第 1 行讀到最後一行）：
- spec-P1.md 466 行、spec-P2.md 314 行、spec-P3.md 244 行、spec-P4.md 306 行、spec-P5.md 204 行、spec-P6.md 243 行（共 1777 行）。

C++（每個檔案從第 1 行讀到最後一行；SSkEdPanel.cpp 分五段）：
- SSkEdPanel.cpp 1165 行、SSkEdPanel.h 100 行
- SkEdChrome.cpp 373 行、SkEdChrome.h 198 行
- SSkEdIcon.cpp 130 行、SSkEdIcon.h 64 行
- SSkEdIconSelect.cpp 117 行、SSkEdIconSelect.h 51 行
- SkEdPanelWidget.cpp 102 行、SkEdSlateHostWidget.cpp 20 行
- SkEdIcons.cpp 82 行、SkEdIcons.h 16 行、SkEdMaterial.h 45 行
- SkEdConsole.cpp 20 行、SkEdHostApi.cpp 25 行

另外補讀（用來求證，不在清單內）：docs/網頁原型/index.html 534–548、474–475 行；UI/SkEdTip.h／SkEdTip.cpp（83 行）；SkEdPaint.h 的 Rgb、RoundBrush、Font（21-33、111-114 行）；SkEdDocument.cpp 的 Toast 到期（125 行）；UE_5.9 的 BaseEngine.ini:1483-1484、UserInterfaceSettings.cpp:140-162、ElementBatcher.cpp:1739-1805；專案與 Hosts/SkillPanelHost 的 Config（無 UIScale 設定）；DLL 與原始檔時間。

判定總數 62 條：一致 21、漏做 3、做錯 8、近似 30。
- 做錯 8 條：A6、A7、A9、A10（頂列／形態鈕）、B5（子分頁鈕 y 位置）、B8（圖騰磚底色）、B13（磚尺寸）、B16（手風琴標題過亮）。
- 漏做 3 條：A13（技能組切換）、A15（麵包屑）、F4（六個圖示 key）。

沒做到或不確定：
- 沒有看到實際畫面（本組只讀原始碼與規格，沒有啟動 SkillPanelHost），所以「縱向比例」的使用者視窗高度不確定，A5 的對話框溢出也只是推算。
- 本組沒讀 SSkEdCanvas.cpp、SkEdDocument.cpp 的全部、SkEdSlotParts 等不在清單的檔案，所以節點出場特效（B21）、儲存流程（TrySave）、頂部天光（在 SSkEdCanvas.cpp:577）未對照。
- 雜訊貼圖（B2、B8）是否值得做，視使用者要求精細度而定。
