# diff-G4：槽位、拖放與規則層常數（原型規格 vs C++ 逐項對照）

任務：UI-REF-G4。比對對象：docs/網頁原型/index.html（簡稱「原型」）與其規格 spec-P1～P6，對 Plugins/SkillEditorUI/Source/SkillEditorUI/Private 下的 C++。
C++ 路徑簡寫：UI/＝Private/UI/、Model/＝Private/Model/。
條目格式：項目｜原型規格（spec 檔:行號；原型行號）｜C++ 現況（檔案:行號）｜狀態｜需要素材嗎｜建議修法
狀態只有四種：一致、漏做、做錯、近似（刻意簡化）。
現有材質：M_UI_RoundGlow、M_UI_Halo、M_UI_InnerShadow、M_UI_SoftGlow（SSkEdNode.cpp:972–978 已有 HaloMat 的用法）。

---

## 一、使用者特別指出的問題：拖曳時原型拖面板虛影，UE 簡化成拖曳文字框

結論先講：這句話只對一半，而且對的那一半比使用者想的更嚴重。

原型有兩種拖曳，跟著游標的東西完全不同：
1. 拖圖騰（從清單拖「如果」「重複」等，或拖畫布上已放好的節點）：游標跟著的是真的節點本體（.node，有徽記、標題、內容），不是文字框。節點被加上 class dragging（pointer-events:none、z-index:50，原型第 79 行）。靠近可連的接點時，才在「放開後會落的位置」多畫一個 .ghost 虛影（260 寬或節點實寬、節點實高、白色半透明、標題字）加一條半透明預覽線（原型 1240–1246、1313–1316）。
2. 拖刻印（行動、修飾、運算，以及已放好的刻印）：游標跟著的才是 .floatchip 文字籤（原型第 78 行、1308、1313），內容就是名稱文字。

C++ 現況：
- 已放在畫布上的節點拖曳：SSkEdCanvas.cpp:1089–1153 讓節點本體跟著游標、1148 做磁吸、806–825 畫 .ghost 虛影與預覽線，行為與原型一致，只有虛影外觀細節差異（見 A3）。
- 從清單拖圖騰：SSkEdPanel.cpp:528 建 FSkEdDragOp（Totem），裝飾（SkEdDragDrop.cpp:46–62）是文字籤，畫布 OnDragOver（SSkEdCanvas.cpp:1308–1334）沒有磁吸也沒有虛影，OnDrop（1503–1506）直接 PlaceNode 放在游標處，不連線。也就是「拖面板虛影→文字框」的簡化確實發生在「從清單拖圖騰」這一條，而且連磁吸、連線、虛影、放開自動連線都一起沒有（原型 1332–1335 放開會自動連線並播連線特效）。
- 刻印的文字籤：原型本來就是文字籤，UE 的做法一致（缺外暈與游標偏移，見 A10、A11）。

補法不需要美術素材，程式即可：拖圖騰開始時在畫布內臨時加節點（同原型 created 旗標，1303–1307），沿用已有的節點拖曳與 FindMagnet，放開在畫布外則取消（原型 1331）。

---

## A. 拖放與游標虛影

A1｜清單拖圖騰時游標跟著的東西｜spec-P5:160（beginDrag pal:totem）、spec-P1:79（.node.dragging）；原型 1303–1307、1292（拖動門檻 5px）｜SSkEdPanel.cpp:528、SkEdDragDrop.cpp:46–62、SSkEdCanvas.cpp:1503–1506｜漏做｜程式即可｜開始拖時臨時建節點跟著游標（偏移 NW/2、20），不用文字籤。

A2｜清單拖圖騰的磁吸與放開自動連線｜spec-P5:168（moveDrag node 的 findMagnet／showGhost）、spec-P5:179–180（endDrag：磁吸成立則 connect＋toast「已磁吸連線」＋connectFx）；原型 1314–1316、1332–1335｜磁吸只在 EDrag::Node（SSkEdCanvas.cpp:806、1148、1166–1175）；清單拖入走 OnDragOver（1308–1334）與 OnDrop（1503–1506），都沒有磁吸｜漏做｜程式即可（FindMagnet 已在 Model/SkEdLayout.cpp:98）｜隨 A1 一起改成「先建節點、再走既有的節點拖曳流程」。

A3｜磁吸虛影 .ghost 外觀｜spec-P1:134（.ghost：寬 260、2px solid rgba(255,255,255,.55)、radius 14、底 rgba(255,255,255,.16)、白字、padding 8px 12px、粗體、box-shadow 0 0 24px #fff6）、原型 1241（寬 wOf、高 dh、內容 title(dn)）｜SSkEdCanvas.cpp:806–813：寬高依節點、圓角 14、底 .16、框 2px .55 都對；文字置中於上方 y+18、字級 14*Z 粗體；沒有 24px 白色外暈｜近似（刻意簡化）｜程式即可（疊三層半透明圓角，或用 M_UI_SoftGlow）｜文字改左上對齊（左 12、上 8），補外暈。

A4｜虛影的落點計算｜spec-P5:112–114、原型 1230、1233–1238（simulate 暫時連線＋排版）；磁吸常數 MAGNET=300、右側一帶 y±100、距離壓到 MAGNET*0.9｜Model/SkEdLayout.h:24、34–46；SkEdLayout.cpp:143–149 的條件與原型 1224、1225 逐項相同；SnapX／SnapY 為模擬排版結果｜一致｜-｜-

A5｜磁吸預覽線｜spec-P5:117–120（orth 正交折線；主流程 #6aa9ff、Gate #e8c24c、其餘 #5fcf8f；stroke-width 2、opacity .45）、原型 1239、1242–1245｜SSkEdCanvas.cpp:819–823：顏色與粗細、透明度都對，路徑用 LinkOf 折線（終點差 1px、正交形狀相同）｜一致｜-｜-

A6｜預覽線與節點的前後層｜原型 1245 用 drawLinks(extra) 把預覽線放進 svg#links（z-index:1，在節點 z-index:2 之下，spec-P1:124、127）｜SSkEdCanvas.cpp:800–826 的 PaintOverlay 畫在節點之上｜近似（刻意簡化）｜程式即可｜若要對齊，把預覽線畫進連線層那一次繪製。

A7｜拖已放好的節點（連同下游整串）｜spec-P5:159（beginDrag node：先從父節點斷開、chain 整串、dragging）；原型 1298–1302｜SSkEdCanvas.cpp:1089–1106（BeginNodeMove：DisconnectChild＋ChainOf 整串）、1132–1149｜一致｜-｜-

A8｜放開節點時的結果與提示文字｜spec-P5:177–180；原型 1330–1335：垃圾桶「已刪除 N 個節點」、磁吸成功「已磁吸連線」＋連線特效、失敗「沒接上：原因」、沒吸到「已移動（連同後面整串）」｜SSkEdCanvas.cpp:1155–1183：刪除與兩句提示文字都對；失敗時由 Doc->Report 彈出原因（SkEdDocument.cpp:108–118），沒有「沒接上：」前綴｜近似（刻意簡化）｜程式即可｜失敗時在原因前加「沒接上：」。

A9｜拖曳時垃圾桶亮起的條件｜spec-P5:164（moveDrag eng：只有 D.move 才 toggle trash.hot，在 #trash 或 #left 上）、原型 1313、1315｜SSkEdCanvas.cpp:1316：任何拖放物件（含從清單新拖的）經過垃圾桶都亮；左側面板沒有亮的處理（SkEdChrome.cpp:358–363 的 SSkEdDropZone 只回應 Floating／Placed 並可刪除）｜近似（刻意簡化）｜程式即可｜限制只有「已放好的刻印」才亮。

A10｜刻印文字籤 .floatchip 外觀｜spec-P1:139（fixed、padding 5px 10px、border 1px #fff、radius 8、底 rgba(20,44,100,.92)、box-shadow 0 0 14px #8cf、白字）｜SkEdDragDrop.cpp:46–62：1px 白框、圓角 8、底 0x142C64 alpha .92、padding 10／5、字級 13 都對；沒有 14px 淡藍外暈｜近似（刻意簡化）｜程式即可（疊半透明圓角）或 M_UI_SoftGlow｜補外暈。

A11｜文字籤相對游標的位置｜spec-P5:164（left=clientX+12、top=clientY+8）；原型 1313｜沒有自訂位置，用 Slate 預設的拖放視窗位置（SkEdDragDrop.cpp 未覆寫 GetDecoratorPosition 之類）｜近似（刻意簡化，實際偏移待截圖確認）｜程式即可｜Slate 無法在此檔確認偏移量，要實機量。

A12｜文字籤內容｜spec-P5:161、spec-P6:18、spec-P6:68；原型 1308、1358、1399｜Label 由各來源提供：SSkEdPanel.cpp:564、603、639（清單項名稱）、SSkEdNode.cpp:564、647（已放刻印名稱）、SSkEdCanvas.cpp:1281（懸空刻印名稱）｜一致｜-｜-

A13｜縫隙指示線 #gapline｜spec-P1:147、151（3px、底 #ffd76a、box-shadow 0 0 10px #ffc94a,0 0 3px #fff3c4）、spec-P5:151（top=y-1）；原型 1283–1286｜SSkEdCanvas.cpp:907–913：3px 的 #FFD76A，加一條 7px 高 alpha .25 的 #FFC94A 當暈光；線的 y 由 SSkEdNode::GapAt 算（本組未讀）｜近似（刻意簡化）｜程式即可｜暈光已有近似，可不改。

A14｜拖刻印經過可放節點的高亮 .hot｜spec-P1:196（.hot：outline 2px solid var(--warn)，--warn=#e8c24c，spec-P1:19）、spec-P5:164（t.nodeEl 加 hot）；原型 1313｜SSkEdNode.cpp:980–983：畫的是白色 alpha .55 的 4px 外環；SkEdDocument.h:58 註解寫「畫白環」｜做錯（顏色）｜程式即可｜改成 #e8c24c 的 2px 外框。

A15｜修飾格 .mcell 外觀｜spec-P2:92–93（34×28、2px dashed rgba(255,235,170,.55)、radius 16、底 rgba(255,255,255,.06)；hot：實線白框、底 rgba(255,255,255,.28)、box-shadow 0 0 12px #fff）｜SkEdSlotParts.cpp:72–89：尺寸與圓角對；虛線改實線（程式註解寫明）；內底是不透明深藍 0x0F1D4D alpha .9，原型是幾乎透明的白；hot 時白框＋白 .3 底，沒有外暈｜近似（刻意簡化）｜程式即可（虛線可用 SkEdPaint 的 Lines 逐段畫，同 SSkEdCanvas.cpp:854–870 的 DashLine）｜內底改近透明白，補虛線與 hot 外暈。

A16｜修飾格何時出現、放下的規則｜spec-P6:95–96（dragMod 且非流程動作才出格；欄數最多 MAXC+1＝5、至少 2；列數至少 2）、spec-P5:133、171（放開掛到格主人並記 gx／gy）；原型 1261–1263、1321、1423｜SkEdDragDrop.cpp:23–44（Begin 設 bDraggingMod、OnDrop 清旗標）；SSkEdNode.cpp:736–757 出格條件與欄列公式相同、752 用 bDraggingMod 控制顯示；SSkEdNode.cpp:764–798 DropModOnCell 依來源（清單、懸空、已放）處理｜一致｜-｜-

A17｜修飾格接受的拖放類型｜spec-P5:133（gz 只在 mv.kind==='mod' 時才取）｜SkEdSlotParts.cpp:91–107：IsMod() 或 Floating 都亮並接受；懸空「動作」時格子根本不顯示（SkEdDragDrop.cpp:26），且 SSkEdNode.cpp:776 對非 'm' 直接 return，實際無害｜近似（刻意簡化）｜程式即可｜OnDragOver 對懸空動作回 Unhandled。

A18｜拖動門檻與「點一下新增」｜spec-P5:153–154（Math.hypot<5 才算沒拖，沒拖動呼叫 onClick）、spec-P6:18（行動／修飾點一下 clickAdd，其餘用傳入 click）；原型 1289–1296、1358｜SkEdChrome.cpp:318–348：按下 DetectDrag，放開時 OnClickDelegate；拖動門檻由 Slate 預設決定｜一致｜-｜-

A19｜運算刻印拖進運算槽：高亮與提示文字｜spec-P5:166、172（只有 accepts 才亮 .xs.hot；非插槽提示「運算刻印要拖進條件欄位的插槽」；型別不符提示「型別不符：這個插槽要放「X」」）；原型 1313、1322–1323｜SSkEdSlot.cpp:373–414：OnDragOver 以 Accepts 決定 bHot；OnDrop 型別不符的字串完全相同；SSkEdCanvas.cpp:1508–1511 放在畫布空白處的字串相同｜一致｜-｜-

A20｜運算槽 hot 外觀｜spec-P2:82（.xs.hot：clip-path none、radius 6、outline 2px #fff offset 1px、box-shadow 0 0 14px #fff＋inset 0 0 8px rgba(255,255,255,.5)、底 rgba(255,255,255,.22)）｜SSkEdSlot.cpp:154、158：hot 時外框純白、內底白 .3；沒有 outline offset 與外暈｜近似（刻意簡化）｜程式即可｜補一層外暈與外框間距。

A21｜拖刻印到左側面板或垃圾桶即刪除｜spec-P5:131；原型 1258｜SkEdChrome.cpp:358–373 SSkEdDropZone：Floating／PlacedAction／PlacedMod 可放下並呼叫刪除；SSkEdCanvas.cpp:1346–1368 DeleteDraggedEngraving；掛載位置在 SSkEdPanel（本組未讀）｜一致（掛載處未驗證）｜-｜-

---

## B. 運算槽（SSkEdSlot）外觀

B1｜外框顏色（依型別）｜spec-P1:263–266（.xs.b #4dffa0、.n #ffe14d、.v #b58cff、.e #ff7ac8）、spec-P2:81（.xs.m #ffb86a）；原型 P1 第 167 行、P2 第 359 行｜SSkEdSlot.cpp:28–38 BorderRgb：0x4DFFA0、0xFFE14D、0xB58CFF、0xFF7AC8、預設 0xFFB86A｜一致｜-｜-

B2｜已填槽的結果型別換色｜spec-P3:122（type==='m' 且有值時，class 改為 asVal(typeOf(x)) 的 n 或 v）；原型 622–626｜SSkEdSlot.cpp:128–137 同規則（只取 n 或 v）｜一致｜-｜-

B3｜外框粗細與透明度｜spec-P1:148（border 1px solid 實色）、spec-P1:86 空槽 border-style dashed、padding 0｜SSkEdSlot.cpp:153–154：Padding 1 代表 1px；alpha 已填 .8、空槽 .5，空槽是實線而非虛線｜近似（刻意簡化）｜程式即可（虛線同 A15）｜外框改不透明；空槽畫虛線。

B4｜內底色｜spec-P1:263–266（b、n 為 rgba(…,.08)，v、e 為 .1）、spec-P2:81（m .1）｜SSkEdSlot.cpp:158：一律 alpha .1，且式子 Rgb(Edge,0.1f).CopyWithNewOpacity(0.1f) 的第二次呼叫多餘｜近似（刻意簡化）｜程式即可｜b、n 改 .08；清掉多餘的 CopyWithNewOpacity。

B5｜斜切角 clip-path｜spec-P1:261（polygon：左上與右下各切 6px，border-radius 0）｜SSkEdSlot.cpp:150 註解：Slate 做不到，改用小圓角 5｜近似（刻意簡化）｜程式即可（FSlateDrawElement 的 MakeCustomVerts 畫八邊形，或 SkEdPaint 多邊形填色）；不需貼圖｜若在意再做。

B6｜掃描線 repeating-linear-gradient｜spec-P1:262（0deg、rgba(255,255,255,.05) 0 1px、transparent 1px 3px）｜SSkEdSlot.cpp:162 用 SSkEdInsetFx（斜面陰影，M_UI_InnerShadow 類效果）取代，沒有掃描線｜漏做｜程式即可（每 3px 畫一條 1px 白 alpha .05 的橫線）｜補在 SSkEdInsetFx 之上。

B7｜等寬字型｜spec-P1:261（font-family ui-monospace,Consolas,monospace）｜SSkEdSlot.cpp:370 與 SkEdSlotParts.cpp:27 用 SkEdPaint.h:111 的 Font()（預設 Roboto）；沒有等寬字｜漏做｜需其他：字型（引擎有內建等寬字型，是否含中文要實機確認；中文會走備援字型）｜非必要，視覺風格項。

B8｜字級｜spec-P1:143（.node select,.node input：font-size 11px；.xl 11px）｜SkEdSlotParts.cpp:27 輸入框 Font(12)；SSkEdSlot.cpp:370 Font(12)｜近似（刻意簡化）｜程式即可｜改 11；Slate 字級與 CSS px 的換算沒驗證，需截圖比對。

B9｜子欄位間距與邊距｜spec-P1:148（.xs gap 4px、padding 2px 5px、margin 2px 0）｜SSkEdSlot.cpp:159（外框內邊距 4／1，加外層 1）、267（Row 子項左右各 1，共 2px）、276（Col 上下各 1）｜近似（刻意簡化）｜程式即可｜Row 改左右各 2。

B10｜空槽：數值與運算槽｜spec-P3:123（type 為 n 或 m：只放數字輸入框，placeholder「數字」，tip「直接填數字，或把運算刻印拖進來」；非 n、m 才放 ＋ 圖示；輸入非空時 set({k:'const',v:+v||0})）；原型 625｜SSkEdSlot.cpp:178–192：n、m 只回傳 SSkEdNumBox（寬 52，Hint「數字」，tip 同字），提交時 MakeConst(Atod)；空字串不處理｜一致｜-｜-

B11｜空槽：條件、座標、實體槽｜spec-P3:123（plus 圖示 .ic.sel.xs2，tip「＋ 型別名…」；選單項：CALC 依 accepts 篩選、type==='m' 時排除布林、同型別排前、label 去掉「（…）」後綴、非同型別 sub 寫「自動轉換」）；原型 624–625｜SSkEdSlot.cpp:193–215：SkEd::ChoicesFor 取得選單、Label 截斷「（」、bConvert 顯示「自動轉換」、Size 22、Tip 為「＋ 」＋型別名＋「…」；排序與 'm' 排除布林的規則在 Model（ChoicesFor，本組未讀）｜一致（排序規則未驗證）｜-｜-

B12｜已填槽各種運算式的子欄位排列與提示｜spec-P3:129–144（cmp、bin、vop：sub a、運算子圖示選單、sub b；and／or／xor：直排 a、op、b；not：op 加 a；hurt、st、const、attr、var、near、coord、epos、dist、comp、selfent／nearest）｜SSkEdSlot.cpp:283–368：每個 K 都有對應分支，排列順序、圖示 key（calc:hurt、calc:st、calc:var、calc:nen／npr、radius、calc:coord、calc:epos、calc:dist、calc:comp）、提示字串（「本幀受到傷害」「狀態剛施加／解除」「變數」「附近X數量」「半徑」「座標（x、y、z）」「實體位置」「距離」「座標分量」）與原型逐字相同；nearest 的「第幾近」顯示 Index+1（SSkEdSlot.cpp:354–367）符合原型 645–647｜一致｜-｜-

B13｜邏輯運算子選單的提示｜spec-P3:130（op.dataset.tip＝「邏輯運算：」＋所選名稱去掉「（…）」）｜SSkEdSlot.cpp:253–254 的選單沒有傳 Tip，圖示按鈕無此 tooltip｜漏做｜程式即可｜Fld() 的 Option 分支傳 Tip；and／or／xor／not 時用「邏輯運算：」前綴。

B14｜舊資料 txt 運算式｜spec-P3:144（可編輯的「條件文字」輸入框）｜SSkEdSlot.cpp:369–370：只顯示文字，不能編輯｜近似（刻意簡化）｜程式即可｜若仍要支援舊資料，改成 SSkEdNumBox；否則可保持唯讀。

B15｜已填槽內的數字輸入寬度｜spec-P1:86（.xs input.num width 52px，覆寫 .node input.num 46px）、spec-P1:86（input.xin 72px）｜SSkEdSlot.cpp:258 Number 寬 46、260 文字寬 80｜做錯（寬度）｜程式即可｜const 與 near 半徑改 52，文字改 72。

B16｜✕ 移除鈕外觀｜spec-P2:79–80（.xs>.xbtn：寬 20、右上下貼齊、背景 linear-gradient(90deg,transparent,rgba(20,0,10,.6))、色 #ffd0d0、字 11px、radius 0 6px 6px 0、opacity 0→hover 1，transition .15s）、spec-P2:78（.xs:has(>.xbtn) padding-right 20px）｜SkEdSlotParts.cpp:42–70：寬 18（SSkEdSlot.cpp:141 傳入）、底色 0x14000A alpha .55 實色（沒有漸層）、色 #FFD0D0、字 11、圓角 6；沒有淡入｜近似（刻意簡化）｜程式即可（漸層用 FSlateDrawElement::MakeGradient）｜寬改 20，補漸層。

B17｜✕ 何時顯示｜spec-P2:79–80（opacity 預設 0，只有游標在 ✕ 那 20px 上才 1）、原型 P2 第 357 行｜SkEdSlotParts.cpp:56：游標在整個容器上就顯示；巢狀槽時外層與內層同時出現 ✕｜做錯（顯示範圍）｜程式即可｜讓可見性由 ✕ 這塊自己的 hover 決定，平常用透明但可命中的方式放著。

B18｜資料寫回與「槽用路徑定位」｜spec-P3:122（set 直接寫 holder[key]，之後 after()）、spec-P3:146（condSlot：改動後把 c.cond 同步為 exprText 並 commit）｜SSkEdSlot.cpp:62–98 Resolve 以根＋路徑定位；各處寫入後呼叫 Doc->Commit()；條件文字（c.cond）的同步不在這兩個檔，在 Model（本組未讀）｜一致（cond 同步未驗證）｜-｜-

B19｜數字輸入框的提交時機與外觀｜spec-P6:62（onchange＝失去焦點或 Enter）、spec-P1:63（基底：底 rgba(255,255,255,.08)、border 1px solid rgba(190,215,255,.3)、radius 5、padding 3px 8px；.node 內 padding 1px 4px）｜SkEdSlotParts.cpp:15–40：Enter 或失去焦點才提交；底 alpha .1、圓角 5、內邊距 5／1，沒有 1px 邊框｜近似（刻意簡化）｜程式即可（疊一層 rgba(190,215,255,.3) 的邊框）｜補邊框。

---

## C. 提示框（SkEdTip.cpp）

C1｜提示框樣式｜spec-P2:27（#tip：max-width 260、padding 4px 10px、radius 8、font 12px、color #ffeec4、底 rgba(10,18,50,.96)、border 1px #c9a24a、box-shadow 0 4px 14px rgba(0,0,20,.6)、white-space pre-wrap）、spec-P2:194（.msg 同風格）｜SkEdTip.cpp:39–67（MakeTip）與 14–31（BuildTip）：金邊 0xC9A24A、底 0x0A1232 alpha .96（＝10,18,50）、內邊距 10／4、最寬 260、字 12、色 0xFFEEC4、自動換行｜近似（刻意簡化，只缺陰影）｜程式即可｜補 0 4px 14px 的暗色陰影。

C2｜提示框位置與出現時機｜spec-P4:257（mouseover 立即顯示，置中於目標上方 8px，左右留 6px、頂端留 4px；mousedown 時關閉）｜用 Slate SToolTip，位置與延遲由引擎決定（本檔沒有自訂）｜近似（刻意簡化）｜程式即可｜若要完全一致需自建提示視窗；一般可不改。

C3｜提示內容的換行｜spec-P6:17（名稱＋「\n」＋右側資訊＋鎖定提示）｜STextBlock AutoWrapText 會保留「\n」｜一致｜-｜-

---

## D. 繪製工具（SkEdPaint.h）

D1｜顏色轉換｜原型色碼為 sRGB｜SkEdPaint.h:21–24 Rgb 以 FromSRGBColor 轉線性色，並可指定 alpha｜一致｜-｜-

D2｜圓角、邊框、文字、折線的繪製基礎｜-｜SkEdPaint.h:40–109 FPainter 有 Round、Rect、Disc、Frame、Image、Text、TextCentered、Lines；Frame 以疊兩層圓角矩形做出邊框｜一致（作為工具）｜-｜-

D3｜缺少的繪製手段｜原型使用：linear-gradient（spec-P1:54、100、225、245 等）、box-shadow 外暈與 inset 陰影（spec-P1:128、315）、conic-gradient 光環（spec-P1:298）、clip-path 多邊形（spec-P1:261）、虛線（spec-P1:86）、backdrop-filter blur（spec-P2:196）｜SkEdPaint.h 沒有漸層、外暈、多邊形填色、虛線，只有純色圓角；漸層、外暈與光環要靠 M_UI_* 材質（SSkEdNode.cpp:972–978 已用 M_UI_Halo）｜漏做｜漸層、虛線、多邊形：程式即可（MakeGradient、MakeCustomVerts）；外暈：M_UI_SoftGlow 或 M_UI_RoundGlow 可用；光環：M_UI_Halo 可用；inset 陰影：M_UI_InnerShadow 可用；backdrop blur：需其他（SBackgroundBlur 或後處理，未驗證）｜依需求逐項補；這是 A3、A10、A15、B3、B5、B16 的共同缺口。

D4｜字型｜spec-P1:10（Noto Sans TC、Microsoft JhengHei、system-ui）｜SkEdPaint.h:111–114 Font(Size, bBold) 用 FCoreStyle 預設 Regular／Bold 與最小 6｜近似（刻意簡化）｜需其他：若要與原型相同字型，需匯入 Noto Sans TC 字型資產｜非必要。

---

## E. 文件狀態（SkEdDocument）

E1｜提示訊息顯示 2 秒｜spec-P3:165（2000ms 後 out，400ms 後移除）｜SkEdDocument.cpp:120–132：Expire = Now()+2.0；同時最多 5 則（原型無上限）；退場動畫由面板處理（本組未讀）｜近似（刻意簡化）｜程式即可｜-

E2｜驗證問題只彈「新出現」的｜spec-P3:166（key=sev+msg；前綴「錯誤：」「警告：」；靜音時只更新記錄）｜SkEdDocument.cpp:64–78：key 為 e／w＋訊息、前綴相同、bSilent 時只更新；載入時靜音（182）｜一致｜-｜-

E3｜復原／重做沒有更多步驟的提示｜spec-P6:200–201（「沒有更早的步驟」「沒有可重做的步驟」）｜SkEdDocument.cpp:85–89 兩者都顯示「沒有更多步驟了」｜做錯（文字）｜程式即可｜依 Undo／Redo 分別用原文。

E4｜復原上限與 Commit 行為｜spec-P3:159（undo 上限 100，commit 清 redo、標記未儲存、重繪）｜SkEdDocument.cpp:24–31 Commit 呼叫 History.Commit、dirty、Revision；Model/SkEdHistory.h:13 註解為最多 100 步｜一致｜-｜-

E5｜儲存的驗證與提示｜spec-P6:186–190（錯誤＝驗證 e 級訊息＋名稱必填放最前；失敗彈「⚠ 儲存失敗」；成功提示「✓ 槽位 N「名稱」已存」）｜SkEdDocument.cpp:191–246：名稱必填放最前（203）、錯誤清單回傳給面板；成功提示「已儲存「名稱」」（244）；另外多了引擎格式驗證與 OnSave｜近似（刻意簡化）｜程式即可｜-

E6｜清空整張圖｜spec-P5:184（長按 0.8 秒、對話框「⚠ 清空整張圖」、確定後 G=fresh、sel=null、commit、提示「已清空」）｜SkEdDocument.cpp:248–254 ClearAll；SSkEdCanvas.cpp:1232–1245 長按 0.8 秒與提早放開的提示「長按垃圾桶 0.8 秒才會清空」；SSkEdPanel.cpp:1095 對話框同字｜一致｜-｜-

E7｜五個技能組｜spec-P3:155（groups 五份、各自名稱與圖、cur、dirty）；spec-P6:197、193（renderDots、switchGroup）｜FSkEdDocument 只有單一 Graph（SkEdDocument.h:43）；SSkEdPanel.cpp:710–711 小珠按了只彈「技能組切換還沒做」｜漏做｜程式即可｜之後把 FSkEdDocument 改成持有五份。

E8｜玩家等級｜spec-P3:156、spec-P6:214（settings.level 預設 30，設定對話框可改 1～100）｜SkEdDocument.h:51、SkEdDocument.cpp:15 PlayerLevel 由遊戲端提供，面板不能改（SSkEdPanel.cpp:240）｜近似（刻意簡化）｜程式即可｜-

E9｜MP 光暈沿鏈傳色｜spec-P4:281（chainGlow：每個 Energy 取第一個 MP 色，對 chainOf 每個節點收集「不重複的所有顏色」，用於 --mc、--gc（取第 0 個）與火花（依序取色））｜SkEdDocument.cpp:50–60 ChainColor 是單色 map，emplace 只留第一個傳到的顏色｜近似（刻意簡化）｜程式即可｜改成每節點保存顏色陣列；光暈仍取第 0 個，火花輪流取色。

E10｜載入時根節點排列｜spec-P6:172（沒有父的根節點 x=80+i*520、y=60）｜SkEdDocument.cpp:154–163 同公式｜一致｜-｜-

E11｜其他快取｜spec-P4:282（bad：驗證 e 級且 id 非空；act：activeSet）｜SkEdDocument.cpp:33–48 EnsureCaches 同規則｜一致｜-｜-

---

## F. 樣式常數（SkEdStyle.h）

F1｜版面尺寸｜spec-P1:26（左 272、右 340）、spec-P1:11（頂列 50px）｜SkEdStyle.h:16–18：272、340、50｜一致｜-｜-

F2｜MP 18 色｜spec-P4:26（MCOL 18 筆 RGB 字串）｜SkEdStyle.h:76–96：逐筆換算十六進位，18 筆與找不到時預設 255,220,140（0xFFDC8C）全部相符｜一致｜-｜-

F3｜刻印分組 14 色｜spec-P5:190（GCOL）｜SkEdStyle.h:41–56：行動、流程、運算、白、分析、橙、藍、紅、綠、紫、黃、黑、元素、法則 14 筆全部相符｜一致｜-｜-

F4｜修飾顏色｜spec-P6:13（GCOL[group 前綴]，找不到 #8d93a6）｜SkEdStyle.h:61–71 依 id 前綴決定（attach_ 與 red_ 同紅）；找不到時給黃色，原型給 #8d93a6｜近似（刻意簡化）｜程式即可｜-

F5｜連線顏色｜spec-P5:38、41（主流程 #6ab4ff；細節 #5fe6a0；Gate #ffd84a）｜SkEdStyle.h:27–29：0x6AB4FF、0x5FE6A0、0xFFD84A｜一致｜-｜-

F6｜門檻與「成立／不成立」埠圖示色｜spec-P1:265–266（#8df0b0、#ff9a9a）｜SkEdStyle.h:30–31：0x8DF0B0、0xFF9A9A｜一致｜-｜-

F7｜節點底色漸層｜spec-P1:225（background：linear-gradient(rgba(16,30,72,.9),rgba(16,30,72,.9))，等於單色）｜SkEdStyle.h:23–24：0x2A3A70→0x141E4C 的上下漸層；且 grep 顯示 UI 沒有使用這兩個常數｜做錯（與原型不符；實際未使用）｜程式即可｜刪掉常數或改成單色 0x101E48 alpha .9。

F8｜節點外光暈色｜spec-P1:125（預設 --g＝150,190,255）、spec-P1:182–185 與 195（依種類不同）｜SkEdStyle.h:26 GlowInactive=0x96BEFF（相符）；GlowActive=0xFF69EB（255,105,235）在 spec-P1～P6 都查無對應；UI 也沒有使用這兩個常數｜近似（刻意簡化）｜程式即可｜依種類用 --g 表（spec-P1:182–185、195、229），並刪除沒用到的常數。

F9｜Gold、GoldLight｜spec-P1:76、199（#d8b868、#f9e7b0）｜SkEdStyle.h:21–22 相符，但 UI 未引用｜一致｜-｜-

---

## G. 動畫公式（SkEdAnim）

G1｜出場動畫總長與緩動｜spec-P1:320（.85s，cubic-bezier(.2,.9,.3,1.15)）｜SkEdAnim.h:11、SkEdAnim.cpp:60：0.85、(0.2,0.9,0.3,1.15)｜一致｜-｜-

G2｜Repeat 出場｜spec-P1:329（rotate(-200deg) scale(.15) opacity 0；70%：rotate(10deg) scale(1.05) opacity 1；100% none）｜SkEdAnim.cpp:74–77 完全相同｜一致｜-｜-

G3｜Branch 出場｜spec-P1:330（origin 50% 100%，rotate(-45deg) scaleY(.25) opacity 0 → none）｜SkEdAnim.cpp:78–83：旋轉 -45、Sy 0.25、軸心 Pivot=1｜一致｜-｜-

G4｜Execute 出場｜spec-P1:331（0%：translateY(-70px) scale(1.12) opacity 0；50%：translateY(8px) opacity 1；68%：box-shadow 0 0 70px rgba(255,120,60,.95),0 0 120px rgba(255,170,80,.5)；100% none）｜SkEdAnim.cpp:84–87：位移與透明度相同，50% 多了 scale 1.04（原型該格沒有 scale，應為 1）；68% 的橘色外暈完全沒有（SSkEdNode.cpp、SSkEdCanvas.cpp 都查無對應色）｜漏做（外暈）；縮放為近似｜外暈：M_UI_SoftGlow 或 M_UI_RoundGlow 可用｜補一個 68% 的橘色外暈脈衝；50% 的 scale 改 1。

G5｜Choice、Energy／Define 出場｜spec-P1:332、334（scale 0→1.14（60%）→1；translateY(34px) scale(.92) opacity 0 → none）｜SkEdAnim.cpp:88–91、98–101 相同｜一致｜-｜-

G6｜If 出場（由中線向兩側展開）｜spec-P1:328（clip-path inset(-30px 50% -30px 50%)→全開，opacity 55% 到 1）｜SkEdAnim.cpp:67–73 以橫向縮放 .05→.6→1 近似（檔頭註解說明沒有 clip）｜近似（刻意簡化）｜程式即可（Slate 有 clip 或用 render transform 無法逐邊裁切，近似可接受）｜-

G7｜Require 出場（由上往下揭開）｜spec-P1:333（clip-path inset(-30px -30px 100% -30px)、translateY(-14px) → none）｜SkEdAnim.cpp:92–97：縱向縮放 .05→1、位移 -14｜近似（刻意簡化）｜程式即可｜-

G8｜畫布震動｜spec-P1:335–336（.42s linear；0%、15%、30%、45%、60%、80%、100% 的位移，15% 含 rotate(-.12deg)，30% 含 rotate(.1deg)）、spec-P4:274（460ms 後移除 class）｜SkEdAnim.cpp:109–129：七個時間點與位移完全相同、線性內插、0.42 秒；沒有旋轉｜近似（刻意簡化，缺 ±0.1° 旋轉）｜程式即可｜可忽略旋轉。

G9｜擴散環｜spec-P1:318–319（.ring：.9s ease-out，scale .2→1.35、opacity 1→0）、spec-P4:271（兩圈，間隔 160ms，存活 1300ms，寬 260 高 52，邊框 2px rgba(255,220,130,.95)）｜SkEdAnim.cpp:131–144 RingAt 數值相符，但 UI 沒有任何呼叫（grep SSkEdCanvas.cpp、SSkEdNode.cpp 都無 RingAt）｜漏做（規則層有，畫面層沒接）｜程式即可（外暈邊框可疊 M_UI_SoftGlow）｜在節點底部（n.y+h-26）依 RingAt 畫橢圓環。

G10｜MP 換色時徽記旋轉｜spec-P1:421–422（1.1s cubic-bezier(.3,.9,.3,1)；0→45% rotate 360 scale 1.35→100% rotate 720 scale 1）｜SkEdAnim.cpp:146–168 相同；SSkEdNode.cpp:227 已呼叫｜一致｜-｜-

G11｜背景火星｜spec-P5:72–86（圓點 50%、大絮 18%；各參數範圍；壽命、淡入 .6 秒、淡出 1.8 秒、閃爍 0.7＋0.3 sin；飄出上方 20px 或右側 W+20 重生）｜SkEdAnim.cpp:184–216：參數範圍與公式逐項相同，位移用解析積分（驗證了 sin、cos 的積分係數）；SSkEdCanvas.cpp:594–600 跳過 Y<-20、Y>H+20、X>W+20 的顆粒｜近似（刻意簡化）｜程式即可｜差異見 G12、G13。

G12｜火星：圓點／光絮與壽命的對應｜spec-P5:71–73（dot 時壽命 7+rand*9，光絮 4+rand*7，由同一個 dot 旗標決定）｜SkEdAnim.cpp:186 以 Hash01(Index,21) 決定壽命，192 以 Hash01(Index,25) 決定是否圓點，兩個獨立亂數：圓點可能拿到光絮的壽命，反之亦然｜做錯（小）｜程式即可｜改成同一個旗標決定。

G13｜火星：重生位置｜spec-P5:72（dot 重生 y=H+10；光絮 H+8+rand*60）｜SkEdAnim.cpp:202 兩種都用 H+8+rand*60｜近似（刻意簡化）｜程式即可｜-

G14｜連線上的流動光點｜spec-P5:63（f=(t*.35+i*.37+m*.5)%1，兩顆；外暈半徑 10、白芯 3.8／2.6）｜SkEdAnim.cpp:218–227 FlowDistance 沒有被呼叫；SSkEdCanvas.cpp:703–710 自己內嵌了相同公式（0.35、0.37、0.5、半徑 10、3.8／2.6）｜一致（但 FlowDistance 是沒人用的重複程式）｜-｜可刪除 FlowDistance 或改為由畫布呼叫。

---

## H. 視圖座標與連線幾何（SkEdView）

H1｜視角初值與重置｜spec-P3:213–215、219（Z=1、PX=20、PY=20）｜SkEdView.h:20–31 同值｜一致｜-｜-

H2｜縮放公式｜spec-P3:216（範圍 0.2～3、步進 0.12、四捨五入到 0.01、以游標為中心 k=nz/Z）｜SkEdView.h:26–28、SkEdView.cpp:44–54 同公式｜一致｜-｜-

H3｜平移｜spec-P3:218（PX=ox+dx）｜SkEdView.cpp:56–62｜一致｜-｜-

H4｜螢幕與畫布座標｜spec-P3:215（(cx-r.left-PX)/Z）｜SkEdView.cpp:34–42｜一致｜-｜-

H5｜主流程連線折線｜spec-P5:37–38（x1=n.x+MAINX、y1=n.y+h；到 c.x+MAINX、c.y；中段 my；終點 y-1）｜SkEdView.cpp:70–79；MainDotOffsetX=46（SkEdLayout.h:20）＝MAINX 46｜一致｜-｜-

H6｜細節連線折線｜spec-P5:40–41（x1=n.x+w+34、y1=列中心、x2=c.x、y2=c.y+19，終點 x-1）｜SkEdView.cpp:80–89；PortOffsetX=34、19 都相同｜一致｜-｜-

H7｜排版間距｜spec-P5:22（HG=88、VG=40）、spec-P5:9、8（接孔列 top=46+di*38）｜SkEdLayout.h:17–22：HorizontalGap=88、VerticalGap=40、SocketTop=46、SocketStep=38、NodeMinWidth=200（spec-P1:126）｜一致｜-｜-

H8｜節點預設寬高｜spec-P3:93（NW=260）、spec-P5:24（DOM 不在時 w=NW、h=100）、spec-P5:98（nodeH 預設 110）｜SkEdView.cpp:385–390 DefaultMeasure 寬 240（NodeMinWidth+40）、高 max(90, 46+n*38+8)；SSkEdCanvas.cpp:1505 放置時用 240 的一半（120）作偏移，原型 NW/2＝130（spec-P5:160）｜近似（刻意簡化）｜程式即可｜若要完全對齊，把 40 改為 60 並用 NW 當偏移；實際大小由 Slate 量出，影響小。

H9｜節點標題文字｜spec-P4:275（Energy「能量圖騰」、Define「定義圖騰」、結構用 STRUCT_NAME：如果、重複、分流、執行、選擇、使用條件）；原型 1050｜SkEdView.cpp:144–155：「能量」「定義」（有名字時「定義「名稱」」）；結構名稱相同。被 SSkEdCanvas.cpp:813 用在虛影文字｜近似（刻意簡化）｜程式即可｜虛影若要與原型相同，Energy 用「能量圖騰」、Define 用「定義圖騰」。

H10｜埠的顯示名稱｜spec-P3:97（Out 輸出、Gate 門檻、Body 每次、Then 成立、Else 不成立、After 之後；Arm 為「第 N 支」）、spec-P5:6（接孔提示字為 portLabel）｜SkEdView.cpp:157–169：除 Out 回空字串外都相同；Out 在原型只出現在主流程圓點的字（字級 0，不可見，spec-P1:236）｜一致｜-｜-

H11｜節點本體文字行與其他輔助函式｜spec-P4:277（slotsOf：各節點槽列文字，例如「MP：…」「（未選 MP 類型）」「全域刻印 ×N」「如果的觸發方式」「玩家選 1 支・N 支」）、spec-P6:119（mpList）、spec-P6:205–210（隨機名字）｜SkEdView.cpp:191–277 NodeBodyLines 文字與原型不同（「尚未選 MP 類型」「N 選 1」「依序」等）；grep 顯示 NodeBodyLines、MpList、SuggestNames、TruncateUtf8 只被測試呼叫，UI 沒有使用；SuggestNames 的三個詞庫（25、20、18 個字詞）與 spec-P6:205–207 完全相同｜近似（目前沒接到畫面，詞庫一致）｜程式即可｜-

H12｜點擊命中測試｜原型用 elementFromPoint（P3 結構）｜SkEdView.cpp:128–142、352–373、392–403 以幾何算命中（連線容許距離、埠半徑 16、節點矩形）；SSkEdCanvas.cpp:1041–1043 埠命中半徑主流程 14、細節 17（原型圓點為 20px 與 34px）｜近似（刻意簡化）｜程式即可｜-

---

## 本組讀完確認

### 規格（逐段讀完，每份從第 1 行到最後一行）
- spec-P1.md：466 行
- spec-P2.md：314 行
- spec-P3.md：244 行
- spec-P4.md：306 行
- spec-P5.md：204 行
- spec-P6.md：243 行

### 本組 C++ 檔案（每個從第 1 行到最後一行，一次讀完）
- UI/SSkEdSlot.cpp：414 行
- UI/SSkEdSlot.h：55 行
- UI/SkEdSlotParts.cpp：108 行
- UI/SkEdSlotParts.h：58 行
- UI/SkEdDragDrop.cpp：62 行
- UI/SkEdDragDrop.h：41 行
- UI/SkEdTip.cpp：68 行（SkEdTip.h 不在任務清單，未讀）
- UI/SkEdPaint.h：115 行
- UI/SkEdDocument.cpp：254 行
- UI/SkEdDocument.h：104 行
- Model/SkEdStyle.h：111 行
- Model/SkEdAnim.cpp：228 行
- Model/SkEdAnim.h：58 行
- Model/SkEdView.cpp：404 行
- Model/SkEdView.h：108 行

### 為對照另外回讀的原文與檔案
- 原型 index.html 第 622–626 行（slotEl）、第 1196–1340 行（startLink、拖放磁吸、flat／unflat、startMove、finishMove、insertEng、gapAt、dragStart、beginDrag、moveDrag、endDrag、垃圾桶）全部讀完，不是只靠 spec。
- C++ 為判斷拖曳行為補讀：SSkEdCanvas.cpp（500–535、676–735、795–930、1000–1344、1487–1515）、SkEdChrome.cpp（300–374）、SSkEdNode.cpp（730–810、970–992）、Model/SkEdLayout.h（Magnet 常數與結構）；其餘以 grep 確認呼叫關係。這些檔案不在本組清單內，沒有整份讀完。

### 使用者特別指出的問題：結論
問題：拖曳時原型拖面板虛影，UE 簡化成拖曳文字框。
- 原型怎麼做：拖圖騰時，游標跟著的是真的節點本體（加 dragging，原型 1303–1307、第 79 行）；靠近可連接點時，才在放開後的位置另外畫 .ghost 虛影（白色半透明、節點大小、標題字，原型 1240–1246）與預覽線；放開時自動連線並播連線特效（1332–1335）。拖刻印才是文字籤 .floatchip（第 78 行、1308、1313）。
- C++ 怎麼做：已放在畫布上的節點拖曳與原型一致（含虛影與預覽線，SSkEdCanvas.cpp:806–825）。從清單拖圖騰卻只有文字籤（SkEdDragDrop.cpp:46–62），畫布沒有磁吸與虛影，放開直接放在游標處、不連線（SSkEdCanvas.cpp:1503–1506）。刻印的文字籤與原型一致。
- 差在哪：只有「從清單拖圖騰」這一條被簡化，而且漏掉的不只是外觀，連磁吸、自動連線、放開在畫布外取消都沒有。補法為程式即可，不需要素材。

### 數量統計（本檔所有條目；統計方式見最後一行指令結果）
共 93 條：一致 42、漏做 9、做錯 6、近似（刻意簡化）36。（G4 同時含漏做與近似，歸入漏做；後綴括號內的備註不影響分類。）
漏做 9 條：A1、A2、B6、B7、B13、D3、E7、G4、G9。做錯 6 條：A14、B15、B17、E3、F7、G12。

### 沒做到或不確定的事
- SSkEdCanvas、SSkEdNode、SSkEdPanel、SkEdChrome 不在本組清單內，只讀與判斷相關的片段；SSkEdNode::GapAt、Model 的 ChoicesFor、SkEdHistory、SkEdLayout.cpp 其餘部分沒有整份讀。
- Slate 字級與 CSS px 的換算沒有驗證（B8、D4）。
- Slate 拖放視窗相對游標的實際偏移沒有量過（A11）。
- 與動畫相關的視覺結果（出場、震動、火星）只比對了公式與常數，沒有實際執行畫面確認。
