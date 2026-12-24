# diff-G1：節點本體（原型規格 vs SSkEdNode.cpp／.h）

C++ 檔案：`Plugins/SkillEditorUI/Source/SkillEditorUI/Private/UI/SSkEdNode.cpp`、`SSkEdNode.h`（以下簡寫 cpp:行、h:行）。規格簡寫 P1～P6 ＝ docs/對照/spec-P1.md～P6.md；「原:N」＝ docs/網頁原型/index.html 行號（透過 spec 轉述）。

格式：項目｜原型規格｜C++ 現況｜狀態｜需要素材嗎｜建議修法

現有材質：M_UI_RoundGlow（圓角外暈）、M_UI_Halo（旋轉彗尾環）、M_UI_InnerShadow、M_UI_SoftGlow。

## 使用者特別指出的問題（先看這裡）

### 問題一：選 MP 後徽記多轉兩圈
- 原型怎麼做：`.emb.spin` ＝ `embspin 1.1s cubic-bezier(.3,.9,.3,1)`，關鍵影格 0%{rotate(0) scale(1)}、45%{rotate(360deg) scale(1.35)}、100%{rotate(720deg) scale(1)}（P1:271-272，原:271-272）。720 度就是兩整圈，所以「多轉兩圈」是原型本來的設計，不是 bug。觸發時機：render() 時 `prevMana[n.id]!==undefined` 且與 `n.mana.join()` 不同（P4:1085，原:1085），此時徽記加 `spin`、節點加 `mburst`，1400ms 後移除，並在 60ms 後 `sparkAt(n.id,1)` 噴 44 顆大火花。
- C++ 怎麼做：`SkEd::SpinDuration=1.1f`（SkEdAnim.h:13）；`SpinPose` 用 Keys {0,0°,1}、{0.45,360°,1.35}、{1,720°,1}，每段套 cubic-bezier(.3,.9,.3,1)（SkEdAnim.cpp:155-166）；`UpdateEffects` 對徽記整個 widget（含金環）做旋轉＋縮放（cpp:217-230）；選 MP 時 `ToggleManaType` 成功後排入 Spark（大噴發）與 Spin（cpp:828-841）。
- 差在哪：旋轉本身逐項一致（圈數、時間、縮放、緩動都相同）。差別只有兩處：(a) 原型在 MP 內容變動時都會轉（含復原／重做／匯入 JSON），C++ 只有在 MP 選單點選時才轉；(b) 原型同時有 `mburst` 閃光（亮度 1.5＋40px 彩色光暈，1.3 秒），C++ 沒有（見 B5）。結論：若使用者覺得轉兩圈太多，要改的是設計（改 SkEdAnim.cpp 的 720.f 與 Keys），不是修正對照差異。

### 問題二：注入 MP 後的 MP 專屬色光暈
- 原型怎麼做：Energy 有 MP 時，整條鏈（`chainOf`）的節點都得到 `--mc`＝第一種 MP 的色、class `mglow`，並在節點最前面插 `<i class="gl">`（P5:1107-1108，P4:1075）。最終生效的 `.gl`（P1:294-297）：inset 0、圓角 14、三層外擴陰影 `0 0 22px 4px rgba(gc,.85)`、`0 0 60px 22px rgba(gc,.6)`、`0 0 130px 50px rgba(gc,.38)`，z-index -1，動畫被 `none!important` 關掉（P1:290），所以是靜態、不呼吸。節點本身 box-shadow 改成 `inset 1px 金線、0 0 0 2px rgba(mc,.5)、0 8px 26px 暗落影`（P1:278）。Energy 節點自己的 `--g` 也換成 MP 色（P4:1084），影響標題列漸層、編輯盒邊、一般光暈。換 MP 時另有 `glburst` 1.3 秒閃光（P1:297）。
- C++ 怎麼做：`FSkEdDocument` 對每個有 MP 的 Energy 走 `ChainOf`，把第一個傳到的顏色放進 `ChainColor`（SkEdDocument.cpp:50-58，含 Energy 本身，規則與原型的 `cs[0]` 相同）；`OnPaint` 在有鏈色時用 M_UI_RoundGlow 畫外暈：Pad 64、Blur 26、Intensity 0.5×呼吸（cpp:939-953）；Energy 的 `GlowRgb()` 用 MP 色（cpp:166-178）。
- 差在哪：功能有做、顏色來源一致，但視覺偏弱且多了呼吸：原型是三層疊加，最外層延伸約 180px（130 模糊＋50 擴散）、不透明度 .85／.6／.38 且不動；C++ 只有單層 Pad 64、強度 .5 並隨 4.5 秒呼吸（0.85～1.0）。另缺：2px 彩色細環、0 8px 26px 暗落影、`mburst`／`glburst` 換 MP 閃光（見 B2、B3、B4、B5）。素材：M_UI_RoundGlow 疊三次即可，程式即可（Blur 參數上限要實測）。

## A 外框、金邊、標題列、狀態樣式

A1｜節點底色與圓角｜P1:127,225（.node radius 14、bg rgba(16,30,72,.9)、border 3px）｜cpp:995-998（底 0x102048 α.92、圓角 14/11）｜一致｜程式即可｜無
A2｜金邊斜向漸層｜P1:224-225 `--gold: linear-gradient(135deg,#6e5220 0%,#e9cf86 22%,#a8812f 48%,#f4e2a6 74%,#7a5c24 100%)`，3px 邊｜cpp:992-997 三層純色圓角疊出（0x7A5C24／0xE9CF86／0xA8812F），沒有斜向漸層、缺 #f4e2a6 高光｜近似｜需材質：圓角環＋135 度五色漸層（現有四材質沒有）；或程式近似（把邊拆成上下左右四段各自取漸層色）｜新增 M_UI_GoldFrame 材質（SDF 圓角環＋漸層），或接受現狀
A3｜金邊內側細亮線｜P1:226 `inset 0 0 0 1px rgba(255,236,170,.22)`｜cpp 無｜漏做｜程式即可（再疊一層 P.Round 細線 α.22）｜在 cpp:998 之前加一層
A4｜四角 L 形角飾｜P1:227-228,291（10px×2px，位置 inset 4px，節點邊 3px，故距外緣 7px）｜cpp:1002-1008（長 10、粗 2，In=4 距外緣）｜近似（比原型向外 3px，因原型 inset 以 padding box 起算）｜程式即可｜In 改 7.f 再看實際位置
A5｜頂冠形狀｜P1:229-230（34×11，polygon 7 點：兩肩 30% 高、中間尖峰；top -11 以 padding box 起算＝外緣 -8～+3）｜cpp:1010-1014 三段階梯方塊（34×4、22×4、6×3，y -11～0）｜近似（階梯金字塔代替皇冠多邊形）｜程式即可（FSlateDrawElement::MakeCustomVerts 畫 7 點多邊形）｜改用多邊形，y 範圍下移 3px
A6｜頂冠漸層與外光｜P1:230 fill＝var(--gold)、`drop-shadow(0 0 4px rgba(255,214,120,.7))`｜cpp:1011 單色 0xE9CF86，無外光｜漏做｜程式即可（頂點色做漸層；外光疊 M_UI_SoftGlow 或 RoundGlow）｜與 A5 一起做
A7｜選取外觀｜P1:231 `0 0 0 3px rgba(255,214,110,.45), 0 0 38px rgba(255,214,110,.6), 0 0 30px rgba(g,.6)`｜cpp:984-988 兩層圓角面（-5 α.45、-14 α.12）｜近似（無柔邊 38px 暈、缺主題色 30px 暈、環 5px 而非 3px）｜程式即可（用 M_UI_RoundGlow 畫金色 38px 暈＋主題色 30px 暈，環改 3px）｜
A8｜刻印拖過時節點高亮 `.hot`｜P1:196 `outline:2px solid var(--warn)`（#e8c24c）；P5:1313 拖刻印時 nodeEl 加 hot｜cpp:980-983 白色 α.55 的 4px 圓角環｜近似（色與粗細不同）｜程式即可｜改 0xE8C24C、粗 2、不透明
A9｜錯誤節點邊框｜P1:132 border-color＝var(--err)(#ef6a6a)｜cpp:992-994 三層邊改紅｜一致｜程式即可｜無
A10｜錯誤節點的光色｜P1:132 同時 `--g:239,106,106`，使光暈、標題列、編輯盒邊全轉紅｜cpp:166-178 `GlowRgb()` 不看 bad，光暈與編輯盒邊仍是主題色｜漏做｜程式即可｜`GlowRgb()` 在 Doc->BadCache 含本節點時回 0xEF6A6A
A11｜孤兒節點（結構圖騰沒有上游）｜P1:149 `opacity:.55; filter:saturate(.5); border-style:solid`｜cpp:149-157 蓋一層 α.42 暗色圓角面（只蓋內容與框，不含外暈）｜近似（外暈與徽記沒被調暗，沒降飽和）｜程式即可（OnPaint 的所有 alpha 乘 .55；或 SetRenderOpacity）｜
A12｜孤兒徽記灰化｜P1:238 `.node.orphan .emb{filter:grayscale(.8) brightness(.7)}`｜徽記在暗色蓋層之上（cpp:158-161），不受影響｜漏做｜程式即可（給 SSkEdIcon 傳灰化後的色，或在徽記上再蓋暗層）｜
A13｜標題列背景｜P1:311,372；P1:233（.hd.st：90deg 由 rgba(g,.42) 到 rgba(g,.1)；.node .hd 另有 180deg 金白到 g 的漸層與 #fff1c9 字色）｜cpp:131-142 標題列只有入口旗標，沒有背景｜漏做｜需材質或程式：只需一條左右漸層帶，可用 FSlateDrawElement::MakeGradient（直角）近似，上緣圓角 12 要裁；精確版需圓角漸層材質｜OnPaint 在框上方畫 hd 漸層帶（高 14～22）
A14｜標題列高度｜P1:372 `.hd.st{min-height:14px;padding:3px 10px 3px 40px}`（最終值，覆寫了 P1:311 的 24px）｜cpp:133 `MinDesiredHeight(24)`＋padding(40,3,10,3)｜近似（比原型高約 10px，內容往下推）｜程式即可｜MinDesiredHeight 改 14
A15｜入口旗標 ▶｜P1:373 #ffe38a、12px、`text-shadow 0 0 8px #ffc94a`；P4:1082 title="入口"｜cpp:137-139 ▶ 12px 0xFFE38A，無光暈、無 tip｜近似（缺字光與 tooltip）｜程式即可（Slate 文字陰影 `ShadowColorAndOpacity`）｜補 ShadowColorAndOpacity 與 ToolTip
A16｜節點 tooltip｜P4:1083 `title(n)＋(Structure 且無上游 ? '（未連接，不會執行）' : '')`，隨狀態變｜cpp:90 Construct 時設一次 `MakeTip(Title)`，沒有孤兒後綴、不會更新｜漏做｜程式即可（ToolTipText 用 Lambda 動態算）｜

## B 光暈、光環

B1｜一般呼吸光（非鏈）｜P1:128-130 `0 0 22px rgba(g,.38)`、50% 時 `0 0 34px rgba(g,.6)`，4.5s ease-in-out｜cpp:940-953 RoundGlow Pad 32、Blur 11、強度 .34×(0.85～1.0 正弦，4.5s)｜近似（週期一致；原型光暈由 22px/.38 呼吸到 34px/.6，C++ 只調強度、模糊固定 11）｜程式即可（RoundGlow 的 Blur 與 Intensity 同時呼吸）｜Blur 在 18～28、Intensity 在 .38～.6 之間插值
B2｜節點黑色落影｜P1:128,226 `0 8px 26px rgba(0,0,20,.55)`（所有狀態都有；P1:278 鏈節點也保留）｜cpp 無｜漏做｜程式即可（再畫一層暗色 RoundGlow，Y 偏移 8）｜
B3｜MP 鏈光暈 .gl｜P1:294-297 三層外擴陰影（22px+4／60px+22／130px+50，α.85／.6／.38），靜態不呼吸｜cpp:943-951 單層 Pad 64、Blur 26、強度 .5×呼吸｜近似（偏弱、範圍小、會呼吸；見問題二）｜程式即可（M_UI_RoundGlow 疊三層，Pad 約 30／80／180，強度 .85／.6／.38，去掉 Pulse）｜依問題二修
B4｜鏈節點 2px 彩色細環｜P1:278 `0 0 0 2px rgba(mc,.5)`（has-mp 與 mglow 節點）｜cpp 無｜漏做｜程式即可（金邊外再畫一圈 2px P.Round，色＝鏈色 α.5）｜
B5｜換 MP 閃光 mburst／glburst｜P1:275,297（1.3s：亮度 1→1.5→1 加 40px 彩暈；.gl 在 30% 放大到 34/90/170 px）；P4:1085 觸發｜cpp 無（只有旋轉＋火花）｜漏做｜程式即可（StartSpin 時同記 BurstStart；1.3 秒內放大 B3 的 Pad 與強度）｜
B6｜鏈顏色來源｜P4:1075 只取第一種 MP 色，鏈上節點取 `cs[0]`｜SkEdDocument.cpp:50-58 第一個傳到的優先｜一致｜程式即可｜無
B7｜Energy 有 MP 時主題色換成 MP 色｜P4:1084 `--g`＝MCOL[第一種]，徽記圖示換成 MICON｜cpp:166-178 `GlowRgb()`；cpp:97 徽記 key＝`mana:<第一種>`｜一致｜程式即可｜無
B8｜連線後旋轉光環 halo｜P1:297-300 inset -7、radius 21、環寬 3、conic 彗尾 3.6s 線性；P4:1088 條件＝act.has 且（有上游或有任何 port）｜cpp:934,969-979 M_UI_Halo（Pad 7、Radius 21、Width 3、Angle＝T/3.6）；live 條件相同｜一致｜M_UI_Halo 已有；彗尾配色在材質內，未驗證｜無
B9｜光環的點列版本重複畫｜P1:300 只有一個 halo 元素｜cpp:1017-1033 `if (bLive)` 另外沿外緣畫 14 顆圓點拖尾，與 B8 的 M_UI_Halo 同時存在，不是 else 備援｜做錯（連線節點上同時出現兩種光環）｜程式即可｜把 cpp:1017 的條件改成「材質載入失敗時才畫」

## C 徽記與 MP 選單

C1｜徽記位置尺寸｜P1:313 46×46、left/top -15（以 padding box 起算＝外緣 -12）、z-index 6｜cpp:158 Padding(-15,-15)、cpp:100 Size 46｜近似（偏外 3px）｜程式即可｜Padding 改 -12
C2｜徽記環與暗環、光暈、內陰影｜P1:315 `0 0 0 3px #c9a24a, 0 0 0 4px #4a3512, 0 0 16px rgba(g,.8), inset 0 0 9px rgba(0,0,0,.75)`｜cpp:100 傳 RingWidth(3)、Outer(0x0B1640)；環色、外暗環、外暈、內陰影都在 SSkEdIcon（本任務未讀，不下判斷）｜不確定（待 SSkEdIcon 對照組）｜可能需 M_UI_InnerShadow、M_UI_SoftGlow（均已有）｜另一組對照 SSkEdIcon
C3｜徽記內底色｜P1:314 radial(35% 30%) color-mix(g 45%, #1b2f6e)→#0b1640 72%｜cpp:101 `MixRgb(GlowRgb, 0x1B2F6E, .55)`（＝g 占 45%）；外色 0x0B1640｜一致（漸層形狀由 SSkEdIcon 負責）｜程式即可｜無
C4｜徽記圖示對應｜P3:792-800 EMB；P4:1084 Energy 有 MP 用 MICON｜cpp:93-99 key＝`emb:Energy`／`emb:Define`／`emb:<結構>`／`mana:<第一種>`｜一致｜程式即可（圖形在 SSkEdIcon）｜無
C5｜Execute／Choice 徽記圖示填色｜P1:317 `.st-Execute .emb svg,.st-Choice .emb svg{fill:rgba(255,214,120,.35)}`；P1:316 stroke #f9e7b0 寬 1.8、drop-shadow 光｜cpp:92-102 沒有傳填色參數；是否內建在 SSkEdIcon 不明｜不確定｜程式即可（SSkEdIcon 加 fill 參數）｜另一組對照
C6｜MP 換色徽記旋轉｜P1:271-272；見「問題一」｜cpp:217-230、SkEdAnim.cpp:146-168｜一致｜程式即可｜無
C7｜旋轉的觸發時機｜P4:1085 只要 `prevMana` 與目前 `mana.join()` 不同就轉（含復原／重做／JSON 匯入，新建節點不轉）｜cpp:828-841 只在 MP 選單點選成功時排入 Spin｜近似（復原／重做／匯入不轉）｜程式即可（Node 記上次 Mana 簽章，Sync 時比對）｜在 Sync()/Signature 比對 Mana 變化後呼叫 StartSpin
C8｜沒選 MP 的心跳｜P1:401,405 `heart 1.5s`：0%→1、14%→1.16、28%→1、42%→1.1、56%→1，其後靜止｜cpp:238-251 完全同樣的關鍵點｜一致｜程式即可｜無
C9｜沒選 MP 的漣漪｜P1:402-404,404 兩個偽元素：inset -2px、2px 白邊(α.9)的圓環，scale 1→2.5、opacity .9→0，2.4s，第二個延遲 1.2s｜cpp:1036-1043 兩個實心白圓（半徑 23→58，α .28→0）、相位差 .5｜近似（實心淡圓而非圓環；起始 α 低很多；終點半徑 58 對 62.5）｜程式即可（畫圓環：兩個 Disc 疊減，或 MakeLines 圓周；α 起始 .9）｜改成環
C10｜徽記提示｜P4:1087 `em.title='點擊選擇 MP 類型'`，游標 pointer｜cpp:102 `.Tip(FString())` 空字串；SComboButton 無游標設定｜漏做｜程式即可｜Tip 補文字
C11｜MP 選單的位置｜P4:1016-1026 選單掛在節點右緣外：left＝n.x+wOf(n)+14、top＝n.y-6｜cpp:111 `MenuPlacement_MenuRight` 以徽記（在節點左上角）為錨，選單會蓋住節點內容｜做錯（位置錯）｜程式即可（改用 SMenuAnchor＋自訂 Placement，或 FSlateApplication::PushMenu 指定節點右緣座標）｜錨點改為整個節點 widget 的右上角偏移 (14,-6)
C12｜MP 選單面板外觀｜P1:387-389（寬 262、padding 14/12/10、圓角 18、2px #c9a24a 邊、160 度漸層 rgba(40,66,140,.96)→rgba(14,26,74,.97)、金色 22px 外光、`inset 1px rgba(255,236,170,.2)`）｜cpp:865-868（圓角 18 金邊 2px、純色 0x16275F α.98、padding(12,8)）｜近似（無漸層、無外光、上下留白不同）｜外光用 M_UI_RoundGlow；漸層需材質或接受純色｜padding 改 (12,14,12,10)
C13｜MP 選單小箭頭｜P1:390 `#mmenu::before` 14×14 旋轉 45 度、左 -9、上 14、金邊左下｜cpp 無｜漏做｜程式即可（OnPaint 自繪三角）｜隨 C11 改成包 SOverlay 自繪
C14｜MP 選單彈出／收起動畫｜P1:391-392,436 彈出 .22s scale .35→1（origin -8,24）；收起 .2s scale 1→.3｜cpp 無（Slate 選單直接顯示／消失）｜漏做｜程式即可（RenderTransform＋ActiveTimer；收起需攔截關閉）｜低優先
C15｜MP 選單項目｜P1:393-399,P4:1018-1024（3 欄、名稱 11.5px #e8eeff、圖示 44px；選中環 3px #ffe38a＋16px 光；滿 3 種時未選者 opacity .35；再點未選且已滿 toast；選完不關選單）｜cpp:806-848（3 欄 Uniform、名稱 11 #E8EEFF、圖示 44、bOn／bDim Lambda、滿時 toast、不關選單）｜一致｜程式即可｜無
C16｜MP 選單「設為入口」列｜P1:400 `.mentry` 全寬、置中、上框線 1px rgba(255,214,120,.25)、#ffe38a 12px；P4:1024 僅在非入口時出現｜cpp:851-864（同樣條件、同色同字）；沒有上框線、沒有 padding 5｜近似（缺分隔線）｜程式即可｜加 SBorder 上線

## D 內容區（各節點類型）

D1｜編輯盒 .edit｜P1:141（margin 6 12 0、padding 4 6、邊 1px rgba(g,.35)、圓角 8、底 rgba(5,12,34,.55)；P1:378 margin-top 6）；`.cap` 被 P1:370 隱藏｜cpp:283-293（margin 12/6、padding 6/4、邊 α.35 隨 GlowRgb、底 0x050C22 α.7）｜近似（底色 α .7 對 .55）｜程式即可｜α 改 .55
D2｜Energy：MP 晶片列｜P6:1428、P1:384-386（.mrow gap 10、padding 8 6 2；.mchip 10px #ffe9b0）｜cpp:450-466（圖示 34、間距 5、字 10 0xFFE9B0、Padding(0,8,0,2)）｜一致｜程式即可｜無
D3｜Energy：全域刻印盒｜P6:1430（cap 被隱藏；修飾列 modRowEl）｜cpp:467-484（盒內放 MakeModChip(-1,…)；盒有 MinDesiredHeight 26 當空盒的放置目標）｜一致｜程式即可｜無
D4｜Define 名稱輸入｜P6:1431、P1:145（txt 寬 100%、11px）｜cpp:329-333 寬固定 180｜近似（固定寬）｜程式即可｜Width 改隨節點寬（SNew(SBox) 取消 Width 或 FillWidth）
D5｜If：觸發＋條件｜P6:1433（iconSel IF_TRIGGER＋condSlot('b')）；P3:577 文字｜cpp:340-359（四項標籤相同，icon `tr:*`）；另加「非被動形態鎖定邊緣觸發」（cpp:348，註明原型沒有）｜一致（C++ 多一條 D11 規則）｜程式即可｜無
D6｜Repeat：模式、次數、條件｜P6:1435-1438（換模式清 cx／cond；Count 圖示 count＋數字最小 1，`Math.floor||0`；ForEachNearby 加半徑圖示且槽型 n，其餘槽 b）；P3:578 文字｜cpp:360-407（同；Count 以 `Max(0,Atoi)` 與原型一致）｜一致｜程式即可｜無
D7｜Branch／Choice：模式與支數｜P6:1439-1442（Branch 才有模式；arms 2～8，超出 toast 並還原，縮減時刪多餘 Arm 連線）；P3:579｜cpp:408-438（同；驗證與刪線交給 `SkEd::SetArms`，其內部本任務未讀）｜一致（SetArms 內容未核對）｜程式即可｜無
D8｜Require｜P6:1443｜cpp:439-442｜一致｜程式即可｜無
D9｜Execute 刻印盒與前置修飾灰顯｜P6:1445-1450（exbox、前置修飾 inert＋提示、動作列＋ablock、fi 序號）｜cpp:488-512、cpp:873-916 GapAt（縫隙線位置：列頂 -2、末端列底 +1、空盒盒底 -6，與 P5:1285 相同）｜一致｜程式即可｜無
D10｜動作列底色（行動）｜P1:236-238 135 度漸層 #7d1620→#c2432b 55%→#e08a2c，邊 1px #fff4dc，圓角 8，`inset 0 1px 0 白 .35／inset 0 -2px 4px 暗紅`，外光 10px｜cpp:713-721 純色 0xB63C28、外框 0xFFF4DC，圓角 8/7｜近似（無漸層、無內陰影、無外光）｜漸層需材質（圓角漸層面板）；內陰影可用 M_UI_InnerShadow；外光 M_UI_RoundGlow｜新增圓角漸層面板材質，或接受純色
D11｜動作列呼吸光（行動）｜P1:239-241 `breathe 3.2s`，外光 `0 0 10px rgba(255,240,215,.45)`→`0 0 18px .75`｜cpp 無｜漏做｜程式即可（RoundGlow 放在動作列背後，3.2 秒呼吸）｜
D12｜動作圖示環色｜P2:304-306（行動：紅漸層#ffb78a→#7d1620、環 #fff4dc；流程：#6fe0c8→#0f4a58、環 #d8b868）｜cpp:638-643 ring/inner/outer 同色｜一致｜程式即可｜無
D13｜動作選項下拉的顏色｜P6:1414 `iconSel(…, '', …)`，class 為 `ic sel sm`（沒有 `ei`）→ 預設藍底金環（P1:453；P2:304-306 只套在 `.ic.ei`）｜cpp:668 對選項下拉也傳 Ring/Inner/Outer（紅或青），與動作圖示同色｜做錯（低，也可能是刻意）｜程式即可｜拿掉 .Ring/.Inner/.Outer 回預設色；flow_call 下拉（cpp:705）同理
D14｜動作列控件順序｜P6:1413-1418 順序：flow_setprop 的實體槽→選項下拉→flow_call 下拉→文字參數→設值槽→瞬移目的地｜cpp:654-711 先放選項下拉，之後才放 setprop 實體槽（cpp:685）｜做錯（低：setprop 的實體槽與選項下拉對調）｜程式即可｜cpp:685 移到 cpp:654 之前
D15｜anchor／rewind 的文字框提示｜P3:67-68 `flow_anchor ph「錨點名稱」`、`flow_rewind ph「錨點名稱」`；P6:1416｜cpp:689 兩者都用 `TextParam(TEXT("半徑"), 60)`｜做錯（提示字與寬度錯）｜程式即可｜改成「錨點名稱」，寬 100
D16｜其他動作參數（setvar／wait／broadcast／cast／值槽／dest）｜P6:1416-1418；P3:63-72（setvar 寬 9em；值槽 n；瞬移 dest 槽 v）｜cpp:686-690,710-711（setvar 100 寬、wait 60、broadcast 100、cast 100；值槽 n；dest v）｜一致（寬度細節略有差，不影響功能）｜程式即可｜無
D17｜flow_call 定義選單｜P6:1415（無定義時顯示「尚無定義圖騰」，有則下拉含「（未選）」）｜cpp:691-709｜一致｜程式即可｜無
D18｜修飾二維格｜P6:1406-1425；P5:1261（MAXC 4、autoCell、格尺寸、拖修飾時才顯示空格、cols＝min(MAXC+1,…)、rows）｜cpp:724-757、`SkEd::LayoutMods`｜一致（格內 SSkEdModCell 外觀 P2:369-370 虛線 34×28 未讀）｜程式即可｜無
D19｜修飾 chip 底色｜P1:289（90 度漸層，由 color-mix(c 46%) 到 16%）；P2:365（padding 2 17 2 4、圓角 16）；邊 1px c α.55｜cpp:584-596 單一純色（c 30%）、邊 α.6、圓角 16、padding(4,2,2,2)｜近似（無漸層）｜圓角漸層需材質；純色已接近平均值｜與 D10 共用漸層面板材質
D20｜修飾圖示提示｜P6:1399 `名稱（分類）　(restr?'':'+')點數pt\n說明(MODTIP)`｜cpp:561 `名稱　Npt\n` ＋ inert 提示；缺分類、缺 `+` 號、缺 MODTIP 說明｜漏做｜程式即可（MODTIP 在 P4:991，需放進 Catalog）｜補分類、說明
D21｜修飾灰顯 inert｜P1:164 `.eng.mod.inert{opacity:.38;filter:grayscale(1)}`｜cpp:597-603 蓋 α.6 暗層，不去色｜近似｜程式即可（對 chip 套去色色彩，或把 Rgb 全轉灰）｜

## E 其他

E1｜節點尺寸與細節接孔留高｜P1:126,127（min 200、max 600、padding-bottom 12）；P5:1102（minHeight＝max(既有, 46+(di+1)×38+8)）｜cpp:117-118,125,144（SocketTop 46、SocketStep 38、底部 12px）；SkEdLayout.h:15-22｜一致｜程式即可｜無

不在 SSkEdNode.cpp 內、本組未判定（須由對應檔案的組別處理）：
- 細節接孔（.prow、30×30 金邊圓、箭頭把手、dot）與主流程接點 .mdot：P2:373-380、426-432、443；P1:236-237；P5:1091-1104。C++ 在 SSkEdCanvas.cpp:743、1041 一帶，不在 SSkEdNode.cpp。
- 節點出場動畫（spIf 等）、spawnRing、連線火花與碎石：P1:203-214；P4:1030-1049。C++ 在 SSkEdCanvas.cpp（ApplySpawnPoses:313、SpawnSparks:359、SpawnPebbles:387）與 SkEdAnim.cpp。
- 徽記圖形、金環、內陰影、`bGlowHover`：SSkEdIcon。
- 修飾格 SSkEdModCell、插槽 SSkEdSlot、圖示選單 SSkEdIconSelect 的外觀。

## 統計

共 63 條：一致 22、漏做 14、做錯 5、近似 20、不確定 2。
- 漏做：A3、A6、A10、A12、A13、A16、B2、B4、B5、C10、C13、C14、D11、D20。
- 做錯：B9、C11、D13、D14、D15。
- 近似：A2、A4、A5、A7、A8、A11、A14、A15、B1、B3、C1、C7、C9、C12、C16、D1、D4、D10、D19、D21。
- 不確定：C2、C5（取決於 SSkEdIcon，未在本組範圍內）。

需要美術素材的項目：僅 A2（金邊斜向漸層）、A13（標題列圓角漸層）、D10／D19（圓角漸層面板）、C12（選單漸層）。其餘皆程式即可，且 RoundGlow／Halo／InnerShadow／SoftGlow 四個現有材質已足夠做光暈、落影、呼吸光、鏈光暈三層。

## 本組讀完確認

規格（逐段讀完）：
- spec-P1.md：466 行
- spec-P2.md：314 行
- spec-P3.md：244 行
- spec-P4.md：306 行
- spec-P5.md：204 行
- spec-P6.md：243 行

C++（第 1 行到最後一行，分段讀完）：
- SSkEdNode.h：73 行
- SSkEdNode.cpp：1045 行（1–260、261–460、461–660、661–860、861–1045）

輔助查證（用 Grep／Read 取片段，非本組必讀）：SkEdAnim.cpp:146-168（SpinPose）、SkEdAnim.h:11-13、SkEdDocument.cpp:40-60（ChainColor）、SkEdLayout.h:15-22、SSkEdCanvas.cpp:359-435（ConsumeFx）。未讀原型 index.html 原文，全部原型行號取自 spec 內標示。

使用者特別指出的問題結論：
- 選 MP 後徽記多轉兩圈：原型本來如此（embspin 720 度、1.1 秒、45% 處 scale 1.35），C++ 的 SpinPose 逐項相同；差別只在觸發時機（C7）與缺少同步的 mburst 閃光（B5）。
- MP 專屬色光暈：C++ 有做（ChainColor＋M_UI_RoundGlow），顏色來源一致；但原型是靜態三層 .85／.6／.38 大範圍外暈加 2px 彩環加暗落影加換 MP 閃光，C++ 是單層較弱且會呼吸的版本，缺 B2、B4、B5。

沒做到或不確定：SSkEdIcon、SSkEdModCell、SSkEdSlot、SkEd::SetArms 內容未讀，相關項目（C2、C5、D7、D18 的格內外觀）已標註；M_UI_RoundGlow 的 Blur 與 Pad 上限、M_UI_Halo 彗尾配色未實測；未在畫面上驗證任何一項（只做原始碼對照）。
