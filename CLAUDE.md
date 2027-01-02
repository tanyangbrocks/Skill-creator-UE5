# SkillCreator UE5 — Claude Code 工作規則

## 專案概要
Unreal Engine 5.4+ / C++ 技能設計系統。從 Godot 4 遷移而來。
玩家用類 Scratch 積木設計能力，效果與 CA 細胞自動機世界互動，目標支援 Grain 64+ 超大世界。

**GitHub**：https://github.com/tanyangbrocks/Skill-creator-UE5.git
**本地路徑**：`C:\SkillCreatorUE5\`
**Godot 原始碼參照**：`C:\skill-creator\`（封存，邏輯對照用，不再修改）

### 遊戲啟動 & Log 位置
**啟動方式**：直接雙擊 `C:\SkillCreatorUE5\Packaged\Windows\SkillCreatorUE5.exe`
**Log 路徑**：`C:\SkillCreatorUE5\Packaged\Windows\SkillCreatorUE5\Saved\Logs\SkillCreatorUE5.log`
**執行檔**：`C:\SkillCreatorUE5\Packaged\Windows\SkillCreatorUE5.exe`

> 📌 **其他 AI 要讀 log**：直接 Read `C:\SkillCreatorUE5\Packaged\Windows\SkillCreatorUE5\Saved\Logs\SkillCreatorUE5.log`。

---

## 使用者的工作習慣：設定控

使用者喜歡直接寫設定（元素、狀態、生物、地形、世界觀等），有時與目前處理的問題無關，只是想把設定丟出來。處理方式：

- 收到設定時直接記下，不要求它必須對應眼前的功能，也不要把「現在用不到」當作不記的理由。
- 設定寫進 `docs/` 下對應的計畫或設定檔；若沒有合適的檔案，新增 `docs/設定-<主題>.md`。不順手改程式。
- 專案總表是 `docs/設定集/index.html`（同時是 Artifact「蒼究專案」）。第一層分「計畫」與「設定集」兩個入口：「計畫」頁的資料是檔內的 `PLANS`（每個計畫的階段、做到哪、缺什麼、下一步）與 `DECIDE`（等使用者決定的事）；「設定集」頁是原本的各分頁。資料內嵌在檔內，來源是原始碼與計畫檔。
- 同步規則：程式裡的內容有變動、使用者提供了新設定，就更新設定集並重新發布，空缺清單跟著更新。計畫有任何變動（新增計畫、完成一步、Build 或測試結果回報、使用者做了決定、計畫檔狀態改變），在同一個 commit 更新 `PLANS`／`DECIDE` 和 `實作進度.md`，並重新發布 Artifact。`PLANS` 的「依據」欄要誠實標示（核＝對照過進度檔或程式，頂＝只讀了計畫檔狀態列）。

- **每次有新設定或設定變動，「計畫」頁與「設定集」分頁兩邊都要更新**（2026-12-24 使用者要求；曾只更新「計畫」頁的 `DECIDE` 而漏了設定集分頁）：使用者給的設定、已定的決定，除了寫進 `docs/設定-*.md`，還要同步到 `docs/設定集/index.html` 對應的資料與分頁（元素、反應、異常狀態、材質、物品…），尚未實作的標「設計已定，程式未做」，「我補的」數值要標待確認；待使用者決定的事放 `DECIDE`；做完在同一個 commit 重新發布 Artifact，並說「更新了 artifact」。

- **設定集分頁的標示要誠實**（2026-12-24 使用者要求）：①與設定集相關的「待決定」事項，除了放計畫頁的 `DECIDE`，也要寫進該分頁頂端橘色的「目前缺的」框（`gapBox`），並讓該分頁的缺口數字（總覽與側欄的「缺 N 項」）跟著算；②狀態標示分清楚：**已定**（使用者決定的）、**數值待確認**（方向已定、數值是我補的）、**草案**（使用者還沒確認過），不可把沒確認的寫成「設計已定」；③缺口數字不可寫死，要由資料或缺口清單算出來。

### 牽扯世界觀的設定：先提案、可採用，但程式不要寫死（2026-12-25 使用者要求）
- 城邦、占領、哥布林、鬼族、勢力、文明、一號世界核心、傳送陣、專屬生物名稱等**牽扯使用者原世界觀**的設定，之後**一定會大幅調整**。我可以先提案、先處理（合適的使用者會採用），但：
  - **不要把這類內容寫死在程式裡**：種類、名稱、數值、比例、敵人編隊、外觀標記、距離規則一律放**資料表**（`FStructureDef`、`FOccupierDef` 之類，用 `FName`／字串 Id，不用新列舉），演算法只認資料欄位，不知道「哥布林」「鬼族」是誰。
  - 存檔用 `FName`／字串 Id，不用列舉數值，改名不會壞檔。
  - 名稱與描述走資料，不寫死在邏輯字串裡。
  - 在設定檔與設定集把這類條目標「世界觀相關・之後會調整」。
- 細節見 `docs/設定-生物群系與地形.md` §十二。

### 提案／發想必須具體（2026-12-24 使用者要求）
- 使用者請我「想想／提案」時，不能只給名字加形容詞（例如只寫「著火」）。每條至少要講：**畫面、特效、具體效果、持續時間、可否疊加與層數、解除條件、數值、對 NPC／敵人的影響**；講不出來的標「【待決定】」，不要留空，也不要假裝有。
- 區分「【已定】（使用者給的）」與「【我補的】（我為了能實作補的值，等確認）」。
- **礦石、材質、物品的提案必須逐欄套用現有規格欄位**，並遵守使用者習慣的單位：`FMaterialData`（`Plugins/VoxelWorld/.../MaterialRegistry.h`）的 Density（水=1.0）、Hardness（0–5）、RequiredToolTier（0–3）、BlastResistance、MagicResistance（0–1）、Brittleness、ElectricalConductivity（0–1）、AutoignitionTemp（°C）、Melt／Freeze／BreakToMaterial、LuminanceLevel（0–15）、LiquidFlowSpeed／Viscosity、Stickyness、Slippery、Restitution、SpeedFactor、JumpFactor、ContactEffect、DangerFlags（見 `docs/plan-material-physics.md`）；物品用 `FItemData` 欄位與 Mass。不許只寫「很硬」「導電」這類形容。
- **不用公分**（2026-12-24 使用者決定；遊戲內用公分很奇怪）。
- **距離單位原則（2026-12-25 使用者定案）**：**「格」＝Grain＝遊戲單位（1 m ＝ `GrainCurrent` tile，目前 16）**，這是使用者從頭說的「格」，不是 tile。架構要能擴縮（目標 Grain 64+），所以**任何尺度（距離、範圍、半徑、速度、結構、地形、世界高度、噪聲頻率）都必須隨 Grain 縮放**：程式寫成 `WorldScale::Units(設計數字)`（格→tile），或「Grain 16 的 tile 數 × `WorldScale::GrainScale`」；**只有極少數情況才直接用 tile**（逐格 CA、體素化閾值、逐格位移湊格等），並在註解標明原因。提案與文件寫的「格」一律＝格（玩家身高 2 格、走路 4 格/秒）；要講 tile 時明寫「tile」。2026-12-25 前寫的現象／擊退／反應／結構常數盤點與轉換進度見 `docs/審查-距離單位.md`。
- **座標三層與軸向（2026-12-27 使用者要求）**：①Actor 位置與 log 印的是 UE 世界座標，單位**公分**；②遊戲邏輯（查格、挖掘、生成）用整數 **tile**（`FGridPos`）；③「格」只是設計單位，程式寫 `WorldScale::Units(n)`；1 格 ＝ 100 公分 ＝ Grain 個 tile。軸向：UE 的 X／Y／Z ＝ 東西／南北／高度（向上）；tile 的 X／Y／Z ＝ 東西／深度（向下）／南北，所以兩套的 Y、Z 互換、高度方向相反。一律用 `WorldScale::TileToWorld`／`WorldToTile` 換算，不要自己乘除。診斷 log 要同時印公分與格，並註明軸向（曾把公分當成格、把 (17,17) 當預設值而誤判）。
- 範例格式見 `docs/設定-元素作用與克制.md`。

## 其他專案要使用技能系統時
技能系統（`Plugins/AbilitySystem`、`Plugins/SkillEditorUI`）會以目錄連結（`link-plugins.ps1`）掛進其他專案。**在其他專案工作的 AI 必須先讀 `docs/使用技能系統-給AI.md`**（絕對規則：外掛原始碼只有 repo 一份、不得依賴遊戲、只透過注入點接入、列舉只能尾端追加、改 .h 要 Rebuild）。

## 目前工作範圍（2026-12-24 使用者確認）：只做技能面板，不碰 `sandbox`
- 現在的工作目標只有「技能節點圖面板」：`Plugins/AbilitySystem`、`Plugins/SkillEditorUI`、`Hosts/SkillPanelHost`、網頁／C++ 原型與相關文件；工作分支是 `claude/skill-module-split-plan`。
- `sandbox` 分支（競技場沙盒、`ASandboxGameMode` 等）與這項工作**完全無關**，只是未來可能拿來測試的媒介之一。**現在不要編譯、修改、合併、更新它**，也不要把本分支合進 `sandbox` 或 `main`（除非使用者明說）。
- 驗證面板用 `Hosts/SkillPanelHost`（`Hosts\SkillPanelHost\build-panel-only.ps1 -Test`，約 5 分鐘），不需要編譯整個遊戲專案。整專案編譯只在要確認技能系統沒有拖壞其他模組時才做。

## 必讀文件
- `實作進度.md` — 目前里程碑狀態、最新完成、UE5 待辦（**每次啟動先看這裡**）
- `docs/plan-ue5-migration.md` — 遷移計畫（M-0~M-10），**主要工作指引**
- `docs/plan-ability-system.md` — 能力系統設計規格
- `docs/plan-worldlore-integration.md` — 蒼究世界觀（W 系列）

---

## 強制規則

### 🔴 遷移/修復 Godot 邏輯時，動手前必須先讀 Godot 原始碼
凡是「把 Godot 某功能搬到 UE5」「修復跟 Godot 行為不一致的 bug」「補完某個標記 stub/不完整的項目」，
**寫程式之前一律先用 Read/Grep 實際打開 `C:\skill-creator\` 對應的 `.cs` 檔案**，
找到真正的邏輯（公式、預設值、驗證規則、UI 行為），用檔案+行號佐證後才動手實作。

**不可以**：只憑 UE5 既有的 `docs/plan-*.md` 計畫文件、之前 session 留下的記憶筆記，
或單純常識／直覺去猜 Godot 原本怎麼做。這些次級來源即使看起來描述得很具體，
也可能是過去某次摘要時已經簡化或遺漏的版本——以 Godot 原始碼為唯一真相來源。

實作完成後，回報時要附上對照依據（Godot 檔案:行號 → 行為描述 → UE5 對應實作），
不要只說「已對齊 Godot」卻講不出對照了哪一行。

（曾發生的真實教訓：F1 畫筆工具、採掘/放置形狀半徑、SaveSpell 驗證邏輯，
都因為沒有實際讀 Godot 原始碼，憑記憶筆記猜測寫出跟原版行為不符的簡化版。）

### 🔴 「列出實作計畫」= 建立 `docs/plan-*.md` 檔案
使用者說「列出實作計畫」時，預設動作是建立一份 `docs/plan-<功能名稱>.md` 文件，
不是直接回覆在對話中。命名規則同現有 `docs/plan-*.md` 慣例。

### 🔴 素材一律照 `docs/plan-asset-registry.md` 的計畫做（2026-12-26 使用者要求）
新增、替換、載入任何素材（材質、模型、圖示、貼圖、音效、特效、動畫），都要照 `docs/plan-asset-registry.md` 的素材參照系統：
C++ 只用型別安全的索引（enum／`FName`）查表，不在邏輯裡寫字串路徑；對應關係放在 DataAsset 登記表，用 `TSoftObjectPtr` 載入。
下方「擴充速查」若有與該計畫不同的做法（例如物品模型、圖示的慣例路徑），以計畫為準，並先問使用者怎麼處理，不要自行沿用舊做法。

### 🔴 素材要記錄在「素材記錄表」（2026-12-27 使用者要求）
新增、替換、移除任何 3D 或 2D 素材（模型、動畫、圖示、貼圖、材質、介面圖），都要在同一個 commit 更新 `docs/素材記錄/index.html`
（Artifact「蒼究素材記錄表」，slug 見 `docs/素材記錄/README.md`）：
- 該列的「來源類型」要如實標示：**AI 建置**（AI 寫的腳本產生）、**外部匯入**（外部取得的現成資產）、**佔位／無資產**、**程式生成（不需素材）**、**來源不明（待確認）**；
  素材換了來源（例如佔位被外部模型取代）就改這一欄，數量與缺口一併更新。
- 外部匯入的素材要補來源網址、作者、授權、下載日期；查不到就寫「待確認」，不可留空或猜。
- 「電腦端核對」欄以 `scripts\run-editor-python.ps1 scripts\scan_game_assets.py` 產生的 `docs/素材記錄/content-scan.json` 為準；沒掃描過的一律標「未核對」，不可憑腳本存在就標成已存在。
- 改完重新發布 Artifact，並說「更新了 artifact」。
- 記錄當下就補，與該素材同一個 commit，不得留到收尾：收到 GPT 包、匯入、接線、被取代，每一個動作都算。
- 除素材記錄表外，還要同步：`asset/inbox/gpt/QUEUE.md`（每收一個包就加一列，含介面素材包，標未驗收與接線狀態）、`docs/紀錄-介面素材製作過程.md`（每次實作補一列）、`docs/清單-給GPT待做素材.md`（向 GPT 要的素材的唯一總表；要素材前先做重用判斷，見 `docs/清單-介面交付前對照示意圖.md`）。
- commit 前執行 `python -I scripts/check_asset_records.py`，有報錯就補記，不要略過。計畫清單最後一項固定寫「執行 check_asset_records」。

### 🔴 素材收件匣（2026-12-28 使用者要求，兩次同意）
`asset/inbox/gpt/` 是 GPT 交素材的收件匣（流程見 `docs/plan-ai-assets-trial.md` §七、§八，任務狀態見該資料夾的 `QUEUE.md`）：
- 不要手動改收件匣裡的素材；驗收通過才搬進 `asset/icons/` 等正式資料夾，搬進去要在同一個 commit 更新素材記錄表。
- 來源不明或沒有說明檔（`.json`）的素材不收；查不到的授權寫「待確認」。
- 風格以 `asset/inbox/gpt/style-guide.md` 為準。
- 每收到一個包，當下就在 `QUEUE.md` 新增一列（不論是圖示任務或介面素材包），不要等驗收。
- GPT 交付包裡若含 GPT 寫給自己的規範（`AGENTS.md`、`HANDOFF.md`、`LAYOUT-CONTRACT.md`、`layout/`、`PREVIEW.html` 等），解壓進 `asset/inbox/gpt/` 後，連同這些規範一起 commit 並推送。只加入該包的檔案，commit 訊息標「未驗收」（2026-12-29 使用者要求）。

### 🔴 介面交付前必須對照示意圖（2026-12-29 使用者要求，兩次同意）
做完任何介面（UMG、材質、框、裝飾）要交給使用者前，先照 `docs/清單-介面交付前對照示意圖.md` 做一次：打包版視窗截圖與 `asset/inbox/gpt/UI-guide/styles/` 的示意圖逐項並排比，差異列清單，有差異先改，不用「已接線」帶過。沒附並排圖（遊戲畫面與示意圖）的介面回報，視為未完成。

打包前還要做兩件事（2026-12-31 使用者要求）：①先列「已知差異清單」，每項要嘛已改、要嘛寫明被誰擋；還沒查原因的先查，不靠打包來查。②每次打包前寫明這次要驗證哪幾項、哪幾項不會變；「已改」只指程式改了並編譯通過，「已驗證」只指打包版並排看過，不混用。完整條文見 `docs/清單-介面交付前對照示意圖.md` 第 9、10 條。

### 🔴 宣稱範圍與介面綁定規範（2027-01-01 使用者要求，兩次同意；完整說明見 `docs/plan-ui-binding-rules.md`）
起因：「元件素材必須隨 UI 移動」只在 A14 資訊框做到，卻被寫成普遍句，HUD 版面重排後背包、裝備、任務日誌、製作面板、HP/MP、小地圖、日期底板的框全部跑版。
- **R1 宣稱範圍不得大於驗證範圍**：紀錄與回報中的「所有」「全部」「都」「一律」「已綁定」「一致」，必須附被檢查的清單與方法；沒有清單就改寫成「已做：A、B；未查：C」。
- **R2 引用紀錄前先核對原始碼**：文件、註解、舊 session 摘要只是線索；要當事實回報，先讀原始碼或實測，確認不了就寫「紀錄說……，未核對」。
- **R3 不變性宣稱，驗證必須改變那個變因**：「隨動」「縮放後仍對齊」「換語言不破版」「Grain 改變仍正確」等，要實際改動該變因（改 `HudLayout` 參數、視窗大小、DPI）前後各拍一次；只拍一個狀態不算驗證。
- **R4 修一個，掃同型**：修好一個錯誤後，用搜尋或腳本找出同一種寫法的全部位置，一併處理或列清單再回報。
- **R5 能寫成腳本的規則就寫成腳本**：交付介面前執行 `python -I scripts/ui-proc/check_ui_binding.py`（找固定座標獨立放置的裝飾圖、已淘汰的 `AddPanelFrame`），計畫清單最後加此項。
- **R6 介面素材結構**：框、光暈、裝飾圖一律是所屬元件的子元件（`UiStyle::WrapWithFrame` 或 Overlay 子層），不在 Root 另放一張再抄位置；內容會被版面系統重排的元件，其外框與底板要在同一個重排函式內以內容的位置與大小換算；外擴量與洞孔用 `scripts/ui-proc/measure_frame_fit.py` 量，不用人眼。

### 🔴 修改 `CLAUDE.md` 要先經使用者同意，且要再次確認（2026-12-26 使用者要求；範圍只限 `CLAUDE.md`）
修改 `CLAUDE.md` 的行為，都必須**先說明要改什麼**，得到使用者明確同意，**動手前再確認一次**，才能修改。不可以自己隨意修改，也不能把「順手同步」當成理由。
同一件事先前同意過，不代表這次可以改。
其他 `.md`（`docs/` 下的文件、計畫檔、設定檔、`實作進度.md`）不受這條限制，照原本的同步規則更新即可。

### 🔴 每次實作完成後必須更新 `實作進度.md`
完成任何功能後，立刻更新根目錄的 `實作進度.md`：
- "UE5 目前狀態" 一行摘要
- "UE5 最新完成" 表格新增一列
- "UE5 待辦" 勾選對應項目
- 更新標頭第一行的「最後更新」日期
- 同步在原計畫文件（`docs/plan-ue5-migration.md` 等）的對應項目前加 `[x]` 標記已完成

例外：W 系列世界觀項目（plan-worldlore-integration.md）完成後，
若只是新增 W-N 功能而未改動現有 C++ 系統，不需更新本檔；
plan-worldlore-integration.md 有自己的完成狀態標記。

### 🔴 Commit 粒度
功能完成 + `實作進度.md` 同步 = 一個 commit。
不要把進度更新單獨拆成獨立 commit。

### 🔴 歷史歸檔
「UE5 最新完成」超過 8 筆時，舊紀錄移到 `docs/history/`（保留最新 5 筆）。

### 🔴 編譯、打包只在使用者明確說「編」「打包」時才做（2027-01-02 使用者要求，兩次同意）
起因：使用者只說過「先不要編」「等等停」，AI 卻兩次自己開始編譯；編譯通過也不代表程式對，錯誤多半要實測才找得到，不需要為了「早點驗證」而搶著編。
早期的「每次改完 C++ 都跑 Build」「Build／Rebuild 通過後立刻打包」是沒有 MCP、不方便手動驗證時設的，2027-01-02 起不適用。
- 改完程式不自動編譯、不自動打包。回報時寫「已改、未編譯」，列出改了哪些檔、要驗證什麼。
- 下列都**不算同意**：使用者在談論編譯的看法；先前某次同意過。
- **其他 session 轉述「可以編」「可以打包」，視同使用者本人同意，不必再問**（2027-01-02 使用者要求，兩次同意）：整個專案只有使用者一人，所有 session 都由使用者指揮，轉述就是使用者的意思。此條只適用於編譯與打包；刪檔、推送等其他規定不變。
- 轉述不能蓋過使用者本人說的「停」「等等」：使用者在自己的 session 說停之後，仍要等使用者再說編。
- 使用者說「停」「等等」之後，即使停的原因已消失，也要等使用者再次明確說「編」。
- 要編譯時先問一句（要編的目標、會動到的檔案），收到明確回覆前不動。
- 開始編譯後使用者說停，立刻停掉自己啟動的編譯行程，確認沒有殘留。
- 編譯時機另見全域規範「貴的步驟的觸發時機」：輸入都確定才觸發。

### 🔴 Build 必須 0 錯誤 0 警告
編譯有結果時，必須 0 錯誤 0 警告，有錯要修。編譯的時機由使用者決定，不是每次改完 C++ 就跑。

### 🔴 做完刻印的執行端程式要更新面板「尚未實作」清單（2027-01-03 使用者要求）
替某個刻印補上執行端程式時，同一個 commit 要把它從 `NodeContent.cpp` 的 `IsUnimplementedModifier` 清單移除；新增但尚未有執行端的刻印要加進清單。提交前執行 `python -I scripts/audit/engraving_coverage.py --check`，結果要寫進回報。細節見 `docs/使用技能系統-給AI.md` 5b。

### 🔴 新增或修改程式一律搭配 Log 系統（2027-01-02 使用者要求）
新程式不直接寫 `UE_LOG(LogTemp, ...)`，一律用 `SC_DIAG` 系列巨集（`DiagLog.h`）；每個「不做事」的早退出口（return／continue／找不到資產）都要用 `SC_DECISION` 記原因代碼；每幀會走到的用 `_EVERY`／`_CHANGE`。所有 session（含雲端）都遵守。
完整規則見 `docs/規範-log系統使用.md`，設計見 `docs/plan-log管理器.md`。

### 🔴 診斷 log 一次寫齊，不要只押當前最可能的原因（2026-12-26 使用者要求）
要用 log 偵錯時，**一次把當下能想到的所有偵錯點都寫進去**，不要只診斷「目前最主要的猜測」。
每多測一輪都是使用者的時間（打包約 10 分鐘＋實際操作），寧可 log 多一些，也不要因為漏記某一項再多測一次。
- 同一個症狀的**每一個候選原因**都要有對應的 log（例如面板點不到：輸入模式、滑鼠底下的控制項鏈、鍵盤焦點、
  所有在視窗上的 UserWidget 可見度與大小、按鍵是否到玩家控制器、切換函式是否被呼叫）。
- 同時順手記下相關的設定值與環境狀態（CVar 實際值、材質混合模式、近裁切面、資料層的實際內容），讓「資料」與「算繪」兩邊能對照。
- log 要有固定前綴（如 `[PanelDiag]`、`[ColumnDiag]`），方便一次 grep 讀完；頻繁輸出要節流（每 2～3 秒或只在狀態變化時）。
- 診斷在確認原因並修好後再評估是否移除，不要邊修邊刪。

### 🔴 打包後必須驗證「遊戲主程式」真的被更新（2026-12-26 教訓）
`RunUAT ... BUILD SUCCESSFUL` 不代表 `Packaged\Windows\SkillCreatorUE5\Binaries\Win64\SkillCreatorUE5.exe`（真正的遊戲）被覆蓋：
只要有遊戲行程還開著，就會鎖住該檔，UAT 只在 log 印 `Failed to copy ... denied` 卻仍回報成功，外層 `SkillCreatorUE5.exe`（174 KB 啟動器）和 pak
卻會更新，使用者測到的是新資料搭配舊程式碼。
- 打包前確認沒有 `SkillCreatorUE5*` 行程在跑；自己啟動的測試行程要連同子行程一起關（啟動器只是外殼，真正的遊戲是 `Binaries\Win64` 下那個）。
- 打包後檢查 `Binaries\Win64\SkillCreatorUE5.exe` 的修改時間晚於本次編譯，且 grep 得到本次新增的 log 前綴字串，再通知使用者測試。
- 在 `mpackage*.log` 搜尋 `Failed to copy|denied|Failed to delete`，有就不是成功。

### 🔴 打包指令與驗證（使用者說「打包」才做，不與編譯連動）
使用者一律用 Standalone 執行檔測試（節省記憶體，不用 PIE）。
使用者說「打包」時，用以下命令打包；編譯通過不代表要打包，兩者各自由使用者決定：

```
& "C:\Program Files\Epic Games\UE_5.9\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun -project="C:\SkillCreatorUE5\SkillCreatorUE5.uproject" -noP4 -platform=Win64 -clientconfig=Development -cook -build -stage -pak -archive -archivedirectory="C:\SkillCreatorUE5\Packaged" -utf8output
```

輸出執行檔：`C:\SkillCreatorUE5\Packaged\Windows\SkillCreatorUE5.exe`  
首次打包約 20~40 分鐘（Cook 所有資產），後續增量 Cook 較快。  
打包過程本身包含 Build 步驟（`-build` flag），所以 .h UPROPERTY 變更也會一起編譯進去，不需要另行 Rebuild。

> ⚠️ 在 `_split`（`claude/skill-module-split-plan`）工作時：上述打包輸出會寫進根目錄的 `Packaged`，而根目錄是 `sandbox` 分支，與「只做技能面板，不碰 `sandbox`」互相衝突。所以在 `_split` 打包只在使用者明說時才做，輸出到 `_split` 自己的目錄（`-archivedirectory` 改指 `_split\Packaged`），不寫進根目錄（2026-12-25 使用者同意）。

### 🔴 修改 .h 標頭檔（UCLASS/UPROPERTY/UENUM）：關 Editor + 一般 Build，禁止熱編譯
- 必須先關 Editor，不能用 Live Coding 或 Hot Reload 編 .h 變更（UHT 反射資料不會更新，會無預警 crash）。只有修改 .cpp 純邏輯才允許 Live Coding。
- 用一般 Build 即可：UBT 會自動重跑 UHT 並重編所有相依檔，不必清空重編。
- 只有出現這些症狀才做真正的 Rebuild：莫名的連結錯誤、UHT 產生檔報錯、Editor 開啟後 crash 且疑似改動的 .h 與舊 Intermediate 不一致。Rebuild 會清 `Intermediate` 與 `Binaries`，屬刪檔，要先列完整路徑問使用者（2026-12-25 使用者同意由「必須完整 Rebuild」放寬為此）。

### 🔴 最小化使用者手動 Editor 操作（2026-12-25 加強）
使用者在 UE Editor 手動操作（Designer 拖拉、Blueprint 設定、World Settings 調整、重跑腳本、擴陣列）
是時間與精力的極致浪費。除非是下面「唯一例外」，否則一律用 C++、`.ini` 或腳本自動完成。

**適用範圍：你寫的一切內容**——程式、文件、驗證清單、交接清單、給電腦端的說明、最後回覆給使用者的請求，都算。
不只是「改 C++ 的時候」才適用。

**動作前檢查（寫任何「需要人手動做」的步驟之前，先回答）：**
1. 能不能用 C++、`.ini`、commandlet 或腳本自動做？能 → 就寫成自動的，不要寫成人工步驟。
2. 不能的話，屬於下面「唯一例外」三類的哪一類？答不出來 → 不要寫成人工步驟，再想一次。
3. 最後回覆準備問「要不要請你……」之前，再檢查一次：問的是不是例外三類？不是就不要問。

**唯一真正必須手動的例外：**
- 建立 Material / Texture / Sound 等純美術資產
- 建立 Widget Blueprint / Behavior Tree / Blackboard 等 `.uasset` 本體（但內部設定用 C++ 處理）
- 在 Blueprint Graph 實作 `BlueprintImplementableEvent`（邏輯本體）

**不算例外（一律自動化，不准要求人手動）：**
- 擴 DataAsset 的陣列、填 DataAsset 欄位、建立資料資產（用 C++ 在執行時補齊、或 commandlet／Python 腳本建立）
- 重跑 `generate_*.py`／`import_*.py` 這類 Python 腳本（用 `scripts\run-editor-python.ps1` 或 `scripts\post-pull.ps1`，由電腦端自動跑）
- 設定 Project Settings／World Settings（寫進 `.ini`）、指定 GameMode／HUD／Class（C++ 或 `DefaultGame.ini`）
- 開 Console 輸入指令、點選單、拖拉——這些只有「測試遊戲」本身（玩、看畫面）才需要人

**區分對象（規則的目的是省使用者的時間）：**
- 「使用者」要做的事：只有玩遊戲、看畫面、做決定。
- 「電腦端 AI」要做的事：編譯、跑測試、跑腳本、驗證。這些**不要用「請你／要你……」的口吻寫給使用者**，也**不要在最後回覆問使用者要不要做**；寫成「電腦端自動執行」並附指令，由電腦端 AI 接手。
- 需要 Editor 才能做的資產操作＝寫成腳本，用 `scripts\run-editor-python.ps1`（commandlet，不用開 Editor、不用人輸入）執行；拉完程式後一次做完用 `scripts\post-pull.ps1`。

**雲端 AI 專用：** 雲端沒有 UE5／Editor，**不等於要使用者去跑**。把需要 Editor 的步驟寫成電腦端 AI 能自動執行的腳本，或直接在程式裡完成（例如執行時自動補齊缺的資料格）；實在做不到再標成「電腦端 AI 待辦」。

**以下一律用 C++ 取代，不要要求使用者手動做：**
- Actor 預設值（`ConstructorHelpers::FClassFinder` / `FObjectFinder` 載入 BP 資產）
- GameMode / HUD / PlayerController Class 指定（constructor 直接設，或 `DefaultGame.ini`）
- Widget 元件位置與 Anchor（`meta=(BindWidget)` + `NativeConstruct()` 設 `UCanvasPanelSlot`）
- Widget 資料綁定（`NativeConstruct()` / `NativeTick()` 直接呼叫 `SetPercent()` / `SetText()`）
- Blueprint 子類只是為了設一個欄位值 → 改成 C++ constructor 或 `ConstructorHelpers`
- World Settings / Project Settings 能用 `.ini` 設定的 → 寫進 `DefaultGame.ini` / `DefaultEngine.ini`
- AIController 的 BehaviorTree 指定（`ConstructorHelpers::FObjectFinder` 載入）
- Component 的任何 `EditAnywhere` 預設值（constructor 直接賦值）

---

## 技術核心決策（詳見 docs/plan-ue5-migration.md §二）

| 系統 | 決策 |
|------|------|
| Tile 渲染 | RealtimeMeshComponent（Mega-Chunk 64³ = 一個 Section） |
| CA 模擬 | CPU（M-3），GPU Compute Shader（M-10） |
| SpellRunner 跨幀 | 手動 Tick 累加器（不用 FLatentActionManager） |
| 積木編輯器 UI | 玩家用的編輯器必須在遊戲端（`SkillCreatorRuntime`，UMG／自繪，打包後可用）；`SGraphEditor`／`GraphEditor`／`UnrealEd` 是 Editor 專用模組，打包後不存在，只能用在 Editor 工具（`SkillCreatorUI` 外掛現為 Editor 類型）。新節點編輯器的節點、連線自己畫，不依賴 `GraphEditor`（2026-12-23 確認） |
| 「積木樹」(FBlockNode) 的定位 | 編譯器輸入的中間表示（AST）。節點圖化完成後玩家編輯節點圖（`FSpellGraph`），發動／載入時暫時轉換成積木樹再編譯，轉換結果不存檔；改名留到 P6 之後（見 `docs/plan-skill-node-graph.md` 第十二節） |
| FBlockNode 子分支 | TArray\<TUniquePtr\<FBlockNode\>\>（不是值型別陣列） |
| FInstruction Params | 單一 FInstancedStruct Payload（不用 TMap，opcode 告知型別） |
| TileCell | 純 POD（uint8 only），背景 thread FArchive 序列化安全 |
| GPU-CPU 資料邊界 | GameplayBlock = CPU authoritative；VisualCA = GPU sim + async readback |
| interface（純 C++ 系統間） | 純虛擬基類（class IFoo，不用 UINTERFACE） |
| interface（Blueprint/AActor） | UINTERFACE + IFoo 雙生宏 |

## 模組結構

```
SkillCreatorUE5/
├── Source/
│   ├── SkillCreatorCore/       基礎型別、介面（無 gameplay 依賴）
│   ├── SkillCreatorRuntime/    主 Gameplay Module
│   └── SkillCreatorEditor/     積木編輯器（Editor only）
├── Plugins/
│   ├── AbilitySystem/          VM + 技能施放
│   ├── VoxelWorld/             CA 世界 + Chunk + RMC 渲染
│   └── SkillCreatorUI/         積木編輯器 Slate UI
└── docs/                       計畫文件
```

---

## 擴充速查（新增內容時必看）

> **通則**：凡是改 `.h` 裡的 `UENUM / UCLASS / UPROPERTY`，必須關 Editor + **一般 Build**（不可 Live Coding；只有出現連結錯誤／UHT 報錯／crash 才 Rebuild，Rebuild 屬刪檔，先問使用者，見上方「修改 .h 標頭檔」一節）。

### 新增材質 / 地形

1. `Plugins/VoxelWorld/.../MaterialType.h` — 在 `EMaterialType` 加新 enum 值
2. `Plugins/VoxelWorld/.../MaterialRegistry.cpp` — 在 `FMaterialRegistry::Initialize()` 呼叫 `Register()`，填 Physics / Color / Drops
3. （可選）`Plugins/VoxelWorld/.../ElementalReactionTable.cpp` — 若有元素碰撞反應，加到反應表

### 新增物品

1. `Source/SkillCreatorCore/Public/ItemId.h` — 在 `EItemId` 加新值
2. `Source/SkillCreatorCore/Public/ItemRegistry.cpp` — `FItemRegistry::Initialize()` 呼叫 `Register()`，填 `FItemData`（DisplayName / IsPlaceable / IsTool / EquipSlot / AtkMult …）

### 新增敵人類型

1. `Source/SkillCreatorRuntime/Public/AEnemy.h` — 在 `EEnemyType` 加新值
2. `Source/SkillCreatorRuntime/Private/AEnemy.cpp` — 在 constructor 設預設屬性
3. `Plugins/VoxelWorld/.../BTTask_*.cpp` — 新增對應 BT Task（移動 / 攻擊邏輯）
4. `Source/SkillCreatorRuntime/Private/AMobSpawnController.cpp` — 在 MobTable 加 `FMobTableEntry`

### 新增積木（Spell Block）

1. `Source/SkillCreatorCore/Public/BlockNode.h` — 在 `EBlockType` 加新值
2. `Plugins/AbilitySystem/.../SpellCompiler.cpp` — 在 `EmitBlock()` 加 case → 輸出 `FInstruction`
3. `Plugins/AbilitySystem/.../ExecutionLoop.cpp` — 在 `Step()` 加對應 OpCode handler
4. `Plugins/SkillCreatorUI/.../SBlockEditorWidget.cpp` — 在 palette 加積木卡片（顏色 / 名稱 / 預設參數）

### 新增地形特徵（地表水池模式，2026-06-23 修正）

⚠️ 舊版 `FTerrainFeature` 多型基類已移除（`PostProcessRegion()` 從未被呼叫過，是死碼；且 UE5
沒有 Godot 的「初始條帶 PlaceInWorld + 其餘懶加載 GetSurfaceOverride」雙路徑，所有 chunk 一律
經 `ComputeChunkData()` 懶加載生成，虛擬呼叫在這個背景執行緒熱路徑上沒有意義）。
參考 `FSurfaceWaterPool`（`SurfaceWaterPool.h/.cpp`）的模式：

1. 新建 `.h/.cpp`（不繼承任何基類），提供三個方法：`Initialize(Seed,W,H,D)`（從 seed 算佈局，存純資料如 `TArray<FPoolDesc>`）、`Prepare(GetHeight 回呼)`（用地表高度算衍生狀態，例如水面 Y）、`static QueryOverride(const TArray<FPoolDesc>&, wx, wz, NaturalSurfaceY, OutEffectiveY, OutMat)`（純函數，給 `ComputeChunkData()` 每個 tile 查詢，thread-safe）
2. `MapGenerator3D.h` 加成員持有這個特徵物件；`InitTerrainParams()` 呼叫 `Initialize+Prepare`
3. `MapGenerator3D::EnsureChunksAround()` 把佈局資料（`GetXxx()` 的拷貝）存進背景 thread 的 lambda 閉包，傳給 `ComputeChunkData()`
4. `ComputeChunkData()` 在算完 `SurfaceY`（自然地表）後呼叫 `QueryOverride()`，依回傳的 `EffectiveY`/`Mat` 覆寫該 tile 的材質判斷（注意 UE5 Y 增大＝向下，跟 Godot Y-up 相反，公式裡的加減號要反過來）
5. 若世界是無邊界（`WorldWidth/Depth<=0`），佈局生成不能用「離邊界多遠」的邏輯，要改成以 spawn/原點為中心的固定散布半徑

### 新增元素反應

1. `Plugins/AbilitySystem/.../ElementalReactionTable.cpp` — 在 `BuildTable()` 加 `FElementalReaction` 條目（Attacker / Defender / Effect / CaEffect）

### 新增刻印 / 圖騰資料

1. `Plugins/AbilitySystem/Public/TotemLibrary.h/.cpp` — 在 `AllEngravings()` / `AllTotems()` 陣列加條目（2026-06-20 修正：原寫在 `SkillCreatorUI`，但 `FSpellSlotSync`〔AbilitySystem plugin〕需要查這份表，UI plugin 不能反過來被低層 plugin 依賴，故移到 `AbilitySystem`）

### 新增 UI Widget

- 不需要 `.uasset`：在 C++ 繼承 `UUserWidget`，**在 `NativeOnInitialized()`（不是 `NativeConstruct()`！）**呼叫 `BuildLayout()` 程式化建立 WidgetTree，用 `CreateWidget<T>(PC, T::StaticClass())` 實例化
- 參考：`UGameFlowWidget`（已修正用 `NativeOnInitialized()`）。**不要**再參考 `UInputSettingsWidget` / `USpellListWidget`——這兩個目前還是 `NativeConstruct()` 呼叫 `BuildLayout()` 的舊寫法，已知中同一個 bug，待稽核修正（見下方系統性風險提醒）

🔴 **絕對不要在 `NativeConstruct()` 裡呼叫 `BuildLayout()`**：引擎原始碼 `UserWidget.cpp:1203` `RebuildWidget()` 會在 `WidgetTree->RootWidget` 為 null 時回退成空的 `SNew(SSpacer)`，而這個檢查發生在第一次 `AddToViewport()` 觸發的 `TakeWidget_Private()` 裡，順序是「先呼叫 `RebuildWidget()`（這時候抓到 null）→ 結果定型快取 → 才呼叫 `OnWidgetRebuilt()` → `NativeConstruct()`」。也就是說在 `NativeConstruct()` 裡才設定 `RootWidget` 永遠太晚，第一次顯示必定是空畫面，而且因為 `MyWidget` 一旦快取就不會重建，這個空白是永久性的（GameFlowWidget 2026-06-21 踩過，詳見 `docs/開發血汗錄.md` 第 1 案）。`NativeOnInitialized()` 在 `Initialize()`（`CreateWidget()` 當下、早於 `AddToViewport()`）執行，已確認 `CreateWidget<T>(PC, Class)` 一定會先 `SetPlayerContext()` 才 `Initialize()`，保證 `NativeOnInitialized()` 會被呼叫。
⚠️ 專案內舊有用 `NativeConstruct()` 寫的 widget（Inventory/Equipment/Settings/ShapeMenu/SpellGroup/Stats/InputSettings/SpellList/DebugPaint/BlockEditor）可能都中同一個 bug，待逐一稽核改用 `NativeOnInitialized()`。

### 替換 / 新增實體物品 3D Mesh（2026-06-27）

`APhysicalItemActor::Init()` 查找 Mesh 的三層順序：
1. `FItemData::MeshPath`（`ItemRegistry.cpp` 手動設定的精確路徑）
2. `/Game/Items/SM_{EItemId 值名稱}`（慣例路徑，`generate_placeholders.py` 批次建立佔位）
3. Engine BasicShape（Cube / Cylinder / Sphere，依 bIsPlaceable / bIsWeapon / bIsTool / bIsConsumable 自動選取）

**情境 A：替換現有佔位（普通物品）**

使用者提供任意格式資產（FBX / OBJ / MagicaVoxel .vox 匯出的 OBJ）：

1. 確認目標 `EItemId` 的 enum 值名稱（`ItemId.h`），例如 `ToolBasicAxe`
2. 在 `import_assets.py` 加一個 `AssetImportTask`，`destination_path='/Game/Items'`，`destination_name='SM_ToolBasicAxe'`，`replace_existing=True`
3. 電腦端自動執行：`scripts\run-editor-python.ps1 import_assets.py`（或單獨執行新加的那段；使用者不需要操作）
4. 無需改任何 C++，無需 Rebuild（只是換資產，沒有 .h 變動）

**情境 B：替換主要道具（精確指定路徑）**

道具有自己的專屬資料夾（例如 `/Game/Weapons/DemonSword/SM_DemonSword`）或資產格式特殊：

1. 先把資產匯入到目標路徑（同 import_assets.py 的模式）
2. 在 `ItemRegistry.cpp` 對應 `Set()` 行設定 `D.MeshPath = FSoftObjectPath(TEXT("/Game/.../SM_Xxx.SM_Xxx"))`
3. Build（`ItemRegistry.cpp` 是 .cpp，可 Live Coding）

**情境 C：新增 EItemId 並給它 Mesh**

1. `ItemId.h` 加新值（`.h` 變動 → 必須關 Editor + Rebuild）
2. `ItemRegistry.cpp` 在 `Init()` 用對應 `MakeXxx()` helper 建立 `FItemData`，若有精確路徑設 `D.MeshPath`
3. `generate_placeholders.py` 的 `ALL_ITEMS` 清單補上新名稱
4. Rebuild → 執行 `generate_placeholders.py` 建立佔位（若未設 MeshPath 才需要）

**`generate_placeholders.py` 執行時機**：
- 第一次設定環境，或新增 EItemId 後，電腦端執行一次（`scripts\post-pull.ps1` 會做）
- 已存在的資產自動跳過（不會覆蓋手動改過的精緻版本）
- 電腦端自動執行：`scripts\run-editor-python.ps1 generate_placeholders.py`（或拉完程式後用 `scripts\post-pull.ps1` 一次做完）

### 替換 / 新增物品圖示（2026-06-27）

圖示走**純慣例路徑**，不需要 `FItemData::IconPath`，比 Mesh 替換更簡單。

慣例路徑：`/Game/Icons/ICO_{EItemId 值名稱}`（Texture2D）
來源目錄：`C:\SkillCreatorUE5\asset\icons\ICO_{name}.png`

**情境 A：替換現有圖示**（最常見）
1. 設計新 PNG（64×64 或其他尺寸，推薦 64×64）
2. 命名為 `ICO_{EItemId名稱}.png`（例如 `ICO_WeaponWoodSword.png`）
3. 放進 `asset/icons/`
4. 電腦端自動執行：`scripts\run-editor-python.ps1 import_icons.py`
5. `replace_existing=True` 自動覆蓋 → 完成，C++ 不用改

**情境 B：新增 EItemId 的圖示**
1. `generate_icons.py` 的 `generate_all()` 裡呼叫對應的 `icon_xxx()` 函式
2. 執行 `python generate_icons.py` 生成佔位圖示
3. 有精緻版本時走情境 A 替換

**重新生成所有佔位圖示**（設計大改或新加 EItemId 後）：
```powershell
# 刪除要重生的圖示（或刪全部）
Remove-Item C:\SkillCreatorUE5\asset\icons\ICO_*.png
python generate_icons.py
.\scripts\run-editor-python.ps1 import_icons.py   # 電腦端自動執行（不用開 Editor）
```

### 用 Blender 程式化產生 Item Mesh（2026-06-27）

`generate_models.py` 是 Blender 5.1 headless 腳本，為所有 EItemId 產生具識別度的低多邊形 FBX：
- 劍→刀身+護手+握柄；斧→扇形頭+柄；鎬→雙爪+柄；鏟→槳形刀片+長柄
- 頭盔→半球；鎧甲→扁圓柱；褲子→雙腿+腰帶；護符→圓盤+環
- 方塊→倒角正方體；礦石→扁球；碎片→不規則 ico 球；木棍→細圓柱
- 輸出到 `asset/3d/generated/SM_*.fbx`（1 Blender m = 100 UE5 cm，`apply_unit_scale=True`）
- 已存在檔案自動跳過（刪除後重跑才重新生成）
- SKIP 集合排除有真實資產的項目（WeaponWoodSword）

**執行步驟**：

```powershell
# Step 1：Blender 生成模型（約 1~2 分鐘）
& "C:\Program Files\Blender Foundation\Blender 5.1\blender.exe" --background --python "C:\SkillCreatorUE5\generate_models.py"

# Step 2：電腦端自動匯入（import_assets.py 的 Step 4 會自動掃 generated/ 目錄）
.\scripts\run-editor-python.ps1 import_assets.py
```

**新增 EItemId 時同步清單**：
在 `generate_models.py` 的 `ITEMS` dict 加一條 `'NewItemName': gen_xxx`，
對應 generator 函式（`gen_block` / `gen_ore` / `gen_sword` 等），刪除 fbx 後重跑即可。

### 世界尺度說明（給未來 AI）

- **Tile 大小**：`TileSizeCm = 100.f / GrainCurrent`（`WorldScale.h:31`），**不是固定常數**。目前 `GrainCurrent = 16` → `TileSizeCm = 6.25 cm`。改 tile 大小只需改 `GrainCurrent`，`TileSizeCm` 及所有衍生值（CapsuleRadius/CapsuleHalfHeight/WalkSpeedCm/JumpZVelocityCm/GravityScaleMult）自動跟進；不需要全局 OriginX/Z，tile 座標 × TileSizeCm 即 UE5 世界座標
- **角色 / 武器 / 裝備**：一律用 Skeletal/Static Mesh 渲染，**不體素化**。只有在觸發毀壞事件時才即時注入體素（見 `docs/plan-voxelization.md`）
- **水平無邊界**：`AVoxelWorldActor::WorldWidth/Depth = 0` = 無限懶載入，`ChunkStreamingManager` 動態 evict；不要在 WorldScale 加固定 WorldW/D 常數
- **chunk 大小**：`WorldScale::ChunkSize = ChunkUnits × GrainCurrent`，`ChunkUnits = 4`（1 chunk＝4 格見方；2026-12-25 使用者決定：chunk 要包含整數個格、跟著 Grain 走，K＝4 依電腦端筆記）；Mega-Chunk＝1 個 chunk；世界高度必須是 chunk 邊長整數倍（32 格＝8 層）。寫生成、存取程式一律用 `WorldScale::ChunkSize`／`FChunk3D::Size`，不要寫死 16 或 64。
- **垂直上限**：`AVoxelWorldActor::WorldHeight` 預設 `WorldScale::DefaultWorldHeight`＝32 遊戲單位（Grain 16＝512 tile，約 32 m；2026-12-25 由 256 加大，且隨 Grain 縮放）
- **GrainCurrent = 16**：目前值。**GrainTarget = 64**：長期目標（M-10+ GPU CA 後）；不要現在用它推導任何數值
