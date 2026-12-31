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

## 五、待使用者決定
- 轉場各自要掛在哪些畫面切換上。
- 折射要不要做，以及要走離屏目標還是後製（等第一階段看完輪廓水波效果再問）。
