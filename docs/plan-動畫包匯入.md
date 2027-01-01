# 動畫包匯入計畫（點擊特效、小轉場、大轉場、技能轉場）

> 建立日期：2027-01-01
> 狀態：規劃完成，尚未動工。第一包做點擊特效。
> 來源：`C:\Users\譚揚勳\Downloads\要匯入的動畫\` 內的 zip（外部下載內容，一律當不可信資料，解壓進各自的空資料夾，用 `python -I` 讀）。
> 已匯入、不在本計畫內：游標四態（`UStyleACursorWidget`）、標題動畫 v2。

## 一、分工與界線
- 本 session（待命接手）：解壓與讀文件、放進 `asset/inbox/gpt/` 標「未驗收」、素材紀錄、匯入腳本、接線程式碼。
- 編譯、打包、拍圖驗證：全部由 `ui-wiring-r4` 統一做（使用者決定）。本 session 不編譯、不打包、不拍圖；改完只回報「改了哪些檔、要驗證什麼」，由它排進同一輪。
- commit 只 stage 自己改的檔，不碰 `_main59` 內別人未提交的修改；不 push。

## 二、有無腳本可做
是。重複的人工判斷都改用腳本：
1. 解壓＋SHA256 核對包內 `SHA256SUMS.txt`／`INVENTORY.json`（一支 Python，四包共用）。
2. PNG 匯入 UE：仿 `scripts/ui-proc/import_cursor.py`，用 `scripts/run-editor-python.ps1` 執行。
3. 動畫曲線核對：用 Node 跑包內 `runtime.js`，在固定時間點（0／30／60／100／140／230／400／600／650 ms）輸出每層 alpha／scale／角度／位置成 JSON，當 C++ 曲線的對照標準，不靠肉眼比。
4. 素材紀錄：`python -I scripts/check_asset_records.py`。

## 三、第一包：點擊特效（`StyleA_ClickFX_Claude_v1.zip`）
讀過的文件：`README`、`HANDOFF`、`UE-INTEGRATION`、`ANIMATION`、`ACCEPTANCE`、`config.json` 開頭。尚未讀：`ASSET-CARDS`、`REFERENCE-MAP`、`AGENTS`、`rules/`。

### 內容
- 13 張 RGBA（C01–C11、C12 水波剖面、C13 月白斜軌）＋3 張筆絲進度遮罩（C04／C05／C06）。
- 一般左鍵按下觸發一次，650 ms 結束；沒有聲音，沒有右鍵、長按版本。
- 三種小幅變化（序號 % 3），低動態只顯示 C01。
- 水波分兩層：輪廓水波（一般 UI 即可）、真折射（要可採樣的底層畫面）。

### 步驟
1. 解壓到空資料夾、核對雜湊、讀完 `ASSET-CARDS`／`REFERENCE-MAP`；包自帶規範放 `asset/inbox/gpt/StyleA-click-v1/`，QUEUE 標「未驗收」。
2. 匯入腳本：13 張彩圖用 sRGB＋Straight Alpha＋Clamp＋雙線性＋不產生 mip；C12 與 3 張遮罩用線性資料（sRGB 關閉、不做有損壓縮）。
3. 素材登記：照 `docs/plan-asset-registry.md`，C++ 只用列舉或 `FName` 查表，用 `TSoftObjectPtr` 載入，不在邏輯裡寫字串路徑。圖層清單與矩形、pivot 放資料（登記表），不寫死在程式。
4. 新增 `UStyleAClickFXWidget`（全螢幕最上層、`HitTestInvisible`），仿 `UStyleACursorWidget`：在 `NativeOnInitialized()` 建立、不在 `NativeConstruct()`。用 `NativePaint` 以 `FSlateDrawElement` 逐層繪製（不為每層建 `UImage`），事件池上限 6。
5. 曲線：依 `ANIMATION.md` 實作 `sm`／`out`、每層 alpha／scale／角度、四枚幾何、兩隻精靈三次 Bezier 與細尾、五枚飛墨、三道水波；筆絲用遮罩公式 `clamp((q−R+.035)/.07)` 與回捲位移，這一項需要材質或自訂繪製，細節讀完 `ASSET-CARDS` 再定。
6. 輸入：全域只註冊一次左鍵按下。候選是 `ASkillCreatorHUD` 裡既有的 Slate 輸入預處理器（`ASkillCreatorHUD.cpp` 約 351 行），不攔截、不改按鈕行為；以事件 ID 去重。
7. 低動態開關：先做「整體關閉」，動態設定介面由專案之後決定。
8. 同一個 commit 更新 `實作進度.md`、`docs/素材記錄/index.html`、`asset/inbox/gpt/QUEUE.md`、`docs/紀錄-介面素材製作過程.md`、`docs/清單-給GPT待做素材.md`，commit 前先跑 `check_asset_records.py`（檢查與 commit 分開下指令）。
9. 回報 `ui-wiring-r4`：改了哪些檔、要驗證哪幾項（見下）。

### 要請 `ui-wiring-r4` 驗證的項目（來自 `ACCEPTANCE.md`）
- 亮核中心對準點擊尖端，偏差 ≤1 設計 px；放開、長按、右鍵不再觸發；不擋原按鈕。
- 80 px 前景與 220 px 最大水波在 DPI=1 對得上；再測 64 px、125%／150%／200%。
- 定格比對 0／30／60／100／140／230／400／600／650 ms；650 ms 無殘光、無殘留 Widget。
- 8 次間隔 80 ms 連點：不延遲、不閃白、事件池不超過 6。
- 明底與暗底都看黑墨灰邊、精靈，沒有矩形底或洋紅底。
- 低動態：只剩淡核，100 ms 消失。
- 效能：記錄解析度、DPI、幀率。

### 第一階段不做、明列為待接
- **真折射**：UI 材質不能直接取 SceneTexture，需要可採樣的底層畫面（離屏目標或後製）。第一階段只做輪廓水波，並在紀錄標「折射待接」，不能當完整通過。`shaders/WaterRipple.ush` 是純像素位移函數，留到第二階段。
- 包內 `UE_tested` 保持 false，要等實機回報才改。

## 四、其餘三包（待讀文件後再補細節）
僅依 zip 檔案清單，尚未讀 `HANDOFF`、`INTEGRATION`：
- **小轉場** `StyleA_MinorTransition_Claude_v1.zip`：34 張 PNG、5 份 `ST_0x.layout.json`、2 支預覽 mp4。
- **大轉場** `StyleA_GrandTransition_Claude_v1.zip`：59 張 PNG、`GrandReveal.ush`、2 支 mp4、1 張 jpg。
- **技能轉場** `StyleA_SkillTransition_v1_Claude.zip`：21 張 PNG、2 支 mp4（`enter`／`exit`）。這包原先不在交接清單，是新出現的。

三包共通待確認：
- 轉場會遮蔽整個畫面，要先確認掛在哪些場景切換上（標題→遊戲、開技能面板、載入世界…）。
- 轉場期間輸入如何處理、與載入時機如何對齊。
- `GrandReveal.ush` 需不需要可採樣的底層畫面（同點擊折射的限制）。
- 每包做完仍交 `ui-wiring-r4` 驗證，順序：點擊特效 → 小轉場 → 技能轉場 → 大轉場（暫定，讀完文件可調）。

## 四之一、小轉場（`StyleA-MinorTransition-v1`）細節（2027-01-01 讀完 START_HERE／HANDOFF／INTEGRATION）
- 內容：5 張正式素材（ST_01 橘紫煙帶、ST_02 前緣亮絲、ST_03 黑墨、ST_04 白色飛白、ST_05 幾何圖集），各附 layout.json；另有引擎無關的 `runtime/controller.js`（佇列、一次 commit、取消、降級）與 `renderer.js`（公式的機器可讀對照）。
- 用途：包內以「創角步驟」為情境，兩種範圍：內容版（只換內容區，裁切 `(.045W,.19H,.91W,.61H)`，350ms）、整頁版（450ms）。內容區範圍是 GPT 的展示起始值，不是專案實測，接入時要綁真正的內容 Widget 幾何。
- 專案現況：`UGameFlowWidget`（畫面堆疊：角色選擇、世界選擇、世界創建）、`UPlayerCreateWidget`（11 步創角精靈）。這兩處是最直接的掛點。
- 機制：舊 View 在底、新 View 在上，用沿 N 方向的行程 d 做遮罩露出新內容；煙與墨沿同一個 d 掃過；返回時 N 反向並鏡射。共同平面 2048×1024，四層共用 pivot (1024,512)；幾何粒子固定種子 241231（LCG）。
- 與點擊特效的差異：這包要做「新舊兩個畫面的遮罩合成」，需要把舊畫面先留著（快照或雙 Widget）；不是單純疊一層圖。這會動到 `UGameFlowWidget`／`UPlayerCreateWidget` 的切換流程，與 `ui-wiring-r4` 正在改的檔可能重疊，要先確認它沒在改這兩個檔再動。
- 降級：低動態或圖載入失敗走 120ms 純淡換。
- 待使用者決定：小轉場掛在哪些切換（創角 11 步每一步？角色選擇↔世界選擇？面板頁籤？）。

## 四之二、技能轉場（`StyleA-SkillTransition-v1`）細節（2027-01-01 讀完 README／HANDOFF／INTEGRATION／DESIGN／ANIMATION／ASSET-CARDS）
- 內容：技能面板進出場「靈圖展界」。5 張素材：SK01 紫膜 1536×1024、SK02 前緣亮脊 1536×512、SK03 收筆墨絲 1024×342、SK04 圓球環 600×600、SK05 圓球內部 600×600（SK04／SK05 沿用既有球）。進入 700ms、退出 550ms。
- 機制：從點選的圓球中心 O 展開一片 32×16 的程序曲面膜（公式見 DESIGN.md：`X=Ox+uL`、`Y=Oy+(2v−1)·Hc·sin(πu)^0.72·…`），上面疊經緯線、前緣亮脊、6 片幾何、沿真實連線回流的亮點、圓球與末尾收筆。目標頁先建好但 alpha 0，300–540ms 淡入；舊頁同步淡出。
- 專案現況：遊戲開技能面板是 `ASkillCreatorPlayerController::OpenBlockEditorForSlot`，內部呼叫 `USkEdPanelWidget::OpenWith`／`Open`（外掛 SkillEditorUI，新節點圖面板）；關閉走 `USkEdPanelWidget::Close` 與 `FSkEdHost::OnClosed`。圓球在 T 面板「技能創建空間」頁的 `USpellListWidget`，點擊透過 `OnSlotClicked(SlotIndex)` 只傳槽位，沒有圓球位置。
- 需要的技術：曲面要用自訂 Slate 頂點（`FSlateDrawElement::MakeCustomVerts`）或 Ribbon Mesh；`NativePaint` 路線與點擊特效、小轉場同一套，但要自己組三角形與 UV。
- 難點與風險：
  - **節點回流**要現有節點位置與連線資料；`SkEdPanelWidget` 目前沒有公開這份資料的介面，要請外掛提供（外掛目前是另一條工作線的範圍）。第一階段用規格內的退路：3 條由可見節點到 O 的細弧線，並在紀錄標「fallback」。
  - **退出場**要在面板真正關閉之前播收膜，等於要攔截 `USkEdPanelWidget::Close`（含未存確認的順序：先確認再收膜），要改外掛的關閉流程。
  - 圓球位置要從 `USpellListWidget` 取（點擊時把圓球的 absolute 座標一起帶出），目前沒有。
- 建議分段：(1) 進入場：控制器開面板時，目標面板 render opacity 0、播進入動畫、淡入面板；回流用 fallback。(2) 退出場：等外掛提供「關閉前」掛點再接。(3) 節點回流：等外掛提供節點與連線資料再接。
- 掛點進度（2027-01-01）：外掛已加「關閉前」掛點 `FSkEdHost::OnBeforeClose()`（參數是 `Proceed` 函式；遊戲端綁定後可播退出動畫，播完呼叫 Proceed 才真的關；沒綁就照舊立刻關；未存確認在這之前已經走完）。未編譯，改了兩個 .h。遊戲端綁定、進出場動畫與圓球座標（`USpellListWidget::LastOrbCenterAbs`）已寫（2027-01-01，未編譯）；節點資料掛點仍未做，回流用 fallback 弧線。
- 待使用者決定：節點回流要外掛另外公開節點位置與連線資料，是否現在做。

## 待辦清單
- [ ] **點擊特效的真折射層**（使用者 2027-01-01 決定列待辦、先不做）：需要「不含特效自己」的可採樣底層畫面，再接 `shaders/WaterRipple.ush`；路徑二選一（離屏背景，或畫面後製／畫面拷貝），要先查專案現有渲染路徑。位移最大 2 設計 px，多事件先加總再限制。做完前紀錄一律標「折射待接」。
- [ ] 點擊特效：編輯器匯入貼圖與材質、編譯、打包驗證（由 `ui-wiring-r4` 排）。
- [x] 小轉場已寫、未編譯（2027-01-01）：整頁版掛創角每一步（`UPlayerCreateWidget::ShowStep`），內容版掛 T 面板切頁（`UPlayerPanelWidget::SwitchPage`，內容區改成 `ContentStack`）。實作：舊 View 留底、新 View 進 `URetainerBox`，`M_UI_MinorWipe` 沿前緣掃出。未做：內容版邊緣 12px 羽化、降低動態 120ms 淡換、動畫中導覽排隊（改為整區擋輸入）。
- [ ] 小轉場：編輯器跑 `import_minortransition.py`、`make_minortransition_material.py`，編譯（改了兩個 `.h`）、打包驗證（由 `ui-wiring-r4` 排）；驗證項：創角每一步前進／返回方向相反、T 面板四個頁籤與三個子頁、轉場期間點擊被擋、轉場後新頁面可正常操作、600ms 內無殘留 retainer。
- [x] 技能轉場已寫、未編譯（見四之二）。
- [x] 大轉場已寫、未編譯（2027-01-01）：`UStyleAGrandTransitionWidget`／`Subsystem`，已掛 T 面板開關（標準版，`ui.GrandTransition.TPanel`）。進入世界（創世神版，`UGameFlowWidget::EnterWorld`）與人物存好回列表（標準版，`PlayerCreateScreen->OnFinished`）已掛（未編譯）。世界 ready 已接真實訊號：`AVoxelWorldActor::IsTerrainReady()`（開局凍結玩家流程解除＝腳下地形就緒或該流程自己的逾時）加 commit 後至少 5 幀；找不到世界物件 300 幀後放行。未做：失敗／重試。
- [ ] 大轉場：編輯器跑 `import_grandtransition.py`；編譯（`ASkillCreatorHUD.h` 有變動）；驗證 T 面板開關約 1.25 秒、遮滿時整頁不露底、揭幕後無殘留覆層、轉場中再按 T 被忽略。

## 五、待使用者決定
- 轉場各自要掛在哪些畫面切換上。
- 折射要不要做，以及要走離屏目標還是後製（等第一階段看完輪廓水波效果再問）。
