# 素材任務佇列（GPT ↔ 我們）

> 建立：2026-12-28。規則見 `docs/plan-ai-assets-trial.md` §七、§八，GPT 的工作說明見 `docs/給GPT-素材任務.md`。
> 誰改這個檔案：**GPT 領任務、交件時改自己的那幾行狀態；使用者寫「回饋」；電腦端／雲端 AI 驗收後改狀態**。不要改別人的欄位。
> 一個任務一行，不要刪行（歷史要留著）。

## 狀態

`待做` → `進行中`（GPT 領了）→ `已交付`（檔案在收件匣）→ `已驗收`（腳本通過）→ `已採用`（你選定、已放進正式資料夾）
另外：`退回`（驗收沒過或你不滿意，要寫原因）。

## 版本

重生成同一個東西時不覆蓋：收件匣存成 `_v2`、`_v3`…；你選定哪一版，在「採用版本」欄寫，腳本才會換成正式版，舊版移到 `asset/inbox/gpt/_archive/`。

## 回饋怎麼寫（使用者填，一句話，要具體）

- 好的寫法：`太亮，在深色背包背景會刺眼，壓低飽和度`、`太細，縮到 64×64 看不出是鎬`
- 不好的寫法：`不好看`

## 佇列

| 任務 | 項目 | 狀態 | 採用版本 | 交付日 | 驗收 | 使用者回饋 |
|---|---|---|---|---|---|---|
| S-1 | 風格樣本：手繪質感低多邊形（OreIronRaw） | 待做 | — | — | — | — |
| S-2 | 風格樣本：乾淨平塗低多邊形（OreIronRaw） | 待做 | — | — | — | — |
| S-3 | 風格樣本：半寫實（OreIronRaw） | 待做 | — | — | — | — |
| S-4 | 整理 `style-guide.md`（你選定風格後才做） | 待做 | — | — | — | — |
| A-01 | 圖示 OreIronRaw | 待做 | — | — | — | — |
| A-02 | 圖示 OreGoldRaw | 待做 | — | — | — | — |
| A-03 | 圖示 OreDiamond | 待做 | — | — | — | — |
| A-04 | 圖示 IngotIron | 待做 | — | — | — | — |
| A-05 | 圖示 ConsumableBerry | 待做 | — | — | — | — |
| A-06 | 圖示 ConsumableTorch | 待做 | — | — | — | — |
| A-07 | 圖示 ToolIronPick | 待做 | — | — | — | — |
| A-08 | 圖示 EquipBasicSword | 待做 | — | — | — | — |
| A-09 | 圖示 PlaceableWoodChest | 待做 | — | — | — | — |
| A-10 | 圖示 PlaceableFurnace | 待做 | — | — | — | — |
| B-01 | 概念圖 PlaceableWoodChest（front／side／three_quarter） | 待做 | — | — | — | — |
| B-02 | 概念圖 PlaceableWoodWorkbench | 待做 | — | — | — | — |
| B-03 | 概念圖 PlaceableFurnace | 待做 | — | — | — | — |
| B-04 | 概念圖 PlaceableAnvil | 待做 | — | — | — | — |
| B-05 | 概念圖 ConsumableTorch | 待做 | — | — | — | — |

## 介面素材包（Style A，2026-12-30 補登）

狀態欄同上；「接線」欄記錄遊戲內有沒有用。這些包都含 GPT 自己的規範（AGENTS／HANDOFF），已隨包入庫。

| 包 | 內容 | 狀態 | 接線 | 備註 |
|---|---|---|---|---|
| `StyleA-three-supplements-v1` | 圓球細網與四星、頁籤小捲、按鈕收筆、外側小雲、膜／網格／輪廓 | 已交付、未驗收 | 部分已被 v2／v3 取代 | 與示意圖不符（依文字描述重生成） |
| `StyleA-A14-A15-effects-v1`、`StyleA-A14-A15-effects-addendum-v1` | A14／A15 幾何與動態的數值規格 | 已交付（規格，無圖） | 數值已用於霧遮罩與特效 | |
| `A14-A15-reference-correction-v2` | 下緣墨帶×2、A14 頂筆、薄紫外框（從示意圖分離） | 已交付、未驗收 | 已接 T 面板，並暫借用在創世畫面右下 | A14 頂筆有硬切邊、下緣平底 |
| `StyleA-reference-rework-v3` | 四小捲、球環、球內帶、經緯網、四星、A15 背景橢球三層 | 已交付、未驗收 | 小捲與球體已接；橢球三層未接（仍用程式特效） | 內帶與經緯投影為近似 |
| `StyleA-ribbon-kit-v1` | 流帶系統零件：身條 3、捲頭 3、紫紗 2、按鈕火焰筆勢 3、頁籤小捲（沿用 A18 v3）共 12 件，附 layout.json、proofs、A07 組裝證據 | 已交付、未驗收（2026-12-31 收到） | 驗收與接線中 | GPT 自述：未在 UE 驗證；身條／捲頭為重繪非精確分層；按鈕 1:1 略有像素邊 |
| `StyleA-ribbon-kit-r2-v1` | 第二輪：身條重做×3、左右紫霧×2、按鈕筆勢 2 倍×2、火焰筋、A14 頁籤一體筆觸、A15 頁籤膠囊輪廓、球內波帶共 11 張（捲頭三件沿用 v1） | 已交付、未驗收（2026-12-31 收到） | 匯入與接線中 | GPT 自述：新件美術與 UE 均待驗收，未宣稱 2 倍無差；波帶與外環半徑需實測映射 |
| `StyleA-cursor-states-v1` | 游標四態（待機／移動／懸停／按下）48×48，熱點 (3,3) | 已交付、未驗收 | 已接（軟體游標 widget，`UStyleACursorWidget`）；打包版已看到待機與移動，懸停與按下待使用者實測 | GPT 標 UE_tested=false；匯入腳本 `scripts/ui-proc/import_cursor.py` |
| `SkillCreator_Title_Animation_Complete_v2` | 標題「技能創造者」書法字：17 張執行貼圖（22 個圖層實例）、10 張遮罩、layout.json、動畫規格與備援靜態圖 | 已交付、未驗收 | 靜態圖層與不需遮罩的動態已接（`UStyleATitleArtWidget`）；遮罩類效果（內紋、筆勢掃光、電路、支故障、裂口亮紋）未接 | GPT 標 UE 未實測；匯入 `scripts/ui-proc/import_title.py`，配置由 `gen_title_layers.py` 轉成 `TitleArtLayers.inc` |
| `StyleA-ribbon-kit-r3-v1` | 第三輪 R3-1～R3-5 共 7 張：確認鈕火焰環、A15 標題開放框、三件絲帶霧、進入遊戲灰綠薄膜細脈、輸入欄絲網 | 已交付、未驗收 | 已接線（確認鈕、A15 標題框、進入遊戲與四顆標題按鈕、輸入框、A14／A15 三件霧）；待打包並排驗收 | GPT 自述視覺無差與 UE 實機未驗收；匯入 `scripts/ui-proc/import_r3.py`；需求見 `docs/給GPT-第三輪素材需求.md` |
| `StyleA-click-v1`（`StyleA_ClickFX_Claude_v1.zip`） | 一般左鍵點擊特效：13 張 RGBA（C01–C11、C12 水波剖面、C13 月白斜軌）＋3 張筆絲進度遮罩，650ms 分層動畫、三變化、低動態；附 `WaterRipple.ush`（折射函數） | 已交付、未驗收（2026-12-31 收到，2027-01-01 進專案；87 項雜湊核對相符） | 匯入腳本已寫（`scripts/ui-proc/import_clickfx.py`，未執行）；接線規劃見 `docs/plan-動畫包匯入.md`；真折射第一階段不做 | GPT 自述：瀏覽器互動與 UE 實機未驗收（UE_tested=false）；C04／C09／C10 為生成重建非原圖抽出；折射需可採樣底層畫面 |
| `StyleA-MinorTransition-v1`（`StyleA_MinorTransition_Claude_v1.zip`） | 小轉場「靈墨輕拂」：5 張素材（橘紫煙帶、前緣亮絲、黑墨、白色飛白、幾何圖集）＋layout.json、controller.js／renderer.js 參考實作；內容版 350ms、整頁版 450ms，沿 +N 前緣把新內容掃出 | 已交付、未驗收（2027-01-01 進專案；78 項雜湊核對相符） | 已寫未編譯：`UStyleAMinorTransitionWidget`，整頁版掛創角每一步（`UPlayerCreateWidget::ShowStep`），內容版掛 T 面板切頁（`UPlayerPanelWidget::SwitchPage`）；匯入腳本 `import_minortransition.py`、材質腳本 `make_minortransition_material.py` 未執行 | GPT 自述：UE 與瀏覽器未驗收；煙墨為單張母圖拆層非獨立原生層；內容區裁切範圍是展示起始值，改綁實際內容區 |
| `StyleA-SkillTransition-v1`（`StyleA_SkillTransition_v1_Claude.zip`） | 技能面板進出場「靈圖展界」：3 張新生成（SK01 紫膜、SK02 前緣亮脊、SK03 收筆墨絲）＋2 張沿用圓球（SK04 環、SK05 內部），進入 700ms／退出 550ms；曲面 32×16 程序網格、沿真實連線的節點回流 | 已交付、未驗收（2027-01-01 進專案；47 項雜湊核對相符） | 已寫未編譯：`UStyleASkillTransitionWidget`（自訂頂點曲面膜）；進入掛 `ASkillCreatorPlayerController::OpenBlockEditorForSlot`，退出綁外掛新掛點 `FSkEdHost::OnBeforeClose`；匯入腳本 `import_skilltransition.py` 未執行；節點回流用 fallback 弧線 | GPT 自述：UE 未接入、節點回流只是直線示範；新膜比母圖柔霧、SK03 收筆較寬 |
| `StyleA-grand-transition-v1`（`StyleA_GrandTransition_Claude_v1.zip`） | 大轉場「雲渡・靈墨開界」：14 張素材（左右雲、底膜、左右神手、光縫核與暈、三種幾何、星芒、網格、兩種如意收筆）＋config、runtime.js／renderer.js、遮罩 HLSL；標準版與創世神版共用時間引擎，遮滿→等 ready／commit→光縫→（神手）→左右拉開 | 已交付、未驗收（2027-01-01 進專案；103 檔雜湊全部相符） | 已寫未編譯：`UStyleAGrandTransitionWidget`／`UStyleAGrandTransitionSubsystem`；已掛 T 面板開關（`ASkillCreatorHUD::TogglePlayerPanel`，標準版）；進入世界（創世神版）與人物存好回列表（標準版）已掛在 `UGameFlowWidget`；匯入腳本 `import_grandtransition.py` 未執行 | GPT 自述：UE 與瀏覽器未驗收；手形為重建、動態為固定握姿平移 |
| `StyleA-R5-SourceSeparated-v1`（`SkillCreator_StyleA_R5_SourceSeparated_v1.zip`，解壓在 `UI-StyleA-R5-SourceSeparated/StyleA_R5/`） | 第五輪「原圖分離」：41 張 PNG（背景上／下緣與左右下角 4、圖騰 8 種×常態與選中 16、衝刺風流 1、小圖示 12、頁籤選中與細線 2、幾何線面與軌道 5、儲存箭頭 1）＋同名 JSON、layout.json、reuse/ 既有 R3 環；尺寸為內容畫布外加 16px 透明邊 | 已交付、未驗收（2027-01-01 進專案；尚未接線；VALIDATION.md 列未決 U01～：圖示 2x 來源不足 70%、幾何細節受來源限制、火雲遮擋處留缺口、未選中頁籤只有細線補件） | 尚未寫匯入腳本與接線 |
| `StyleA-FrameKit-R6-Phase1-v1`（`SkillCreator_StyleA_FrameKit_R6_Phase1_v1.zip`，解壓在 `UI-StyleA-FrameKit-R6-Phase1/StyleA_FrameKit_R6_Phase1_v1/`） | 第六輪外框零件組第一批（A 批）：28 件（矩形角 r12／r24／r48 各含光暈、邊 3 變體加收尾件、填色與內陰影、標題牌、中點菱形、如意與火焰尾、圓環粗細各一加光暈與掛點菱形），`kit.json` 為母表；線寬固定 8px（粗環 16px）、2 倍貼圖、四周 16px 透明邊；GPT 只交離線組裝證明（5 矩形與 3 圓），UE 與視覺核准未成立；**未驗收**；已匯入 `/Game/UI/StyleA/Parts/A_R6_*`（28/28，`scripts/ui-proc/import_r6.py`），已寫 `UFrameKitBox` 並由 `UiStyle::WrapWithFrame` 優先使用（背包、裝備、任務日誌三處），已編譯、未打包、未並排驗證（2027-01-01） |
| CEL-0 | 天體系統風格提案（赤曜＋瑟爾芙洛娜星座＋映月；三種風格）——說明見 `docs/給GPT-天體系統美術.md` | 待做 | — | — | — | — |
| CEL-1 | 七顆太陽（CEL_SUN_<Id>）：7 主圖＋7 外光層 | 已交付、未驗收（2027-01-02 收到，包 `SkillCreator_Celestial_Full_v1`） | 未接線（計畫 `docs/plan-天體素材接線.md`） | — | — | — |
| CEL-2 | 13 個神明星座圖騰（CEL_CON_<Id>）：完整圖、金色星點層、藍色投影層（alpha 上限 77 已烘焙）共 39 張 | 已交付、未驗收（2027-01-02 收到，包 `SkillCreator_Celestial_Full_v1`） | 未接線 | — | — | — |
| CEL-3 | 映月 8 月相＋魔神夜暗色樣本＋共用外飾，共 10 張 | 已交付、未驗收（2027-01-02 收到，包 `SkillCreator_Celestial_Full_v1`） | 未接線 | — | — | — |
| CEL-4 | 概念全景 4 張（七曜連珠、魔神夜、垂象夜、一般夜；帶地景的離線合成，不是天空貼圖，不進執行期） | 已交付、未驗收（2027-01-02 收到，包 `SkillCreator_Celestial_Full_v1`） | 不接線（僅排版參考） | — | — | — |
