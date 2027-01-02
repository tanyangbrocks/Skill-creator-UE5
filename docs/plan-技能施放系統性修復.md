# 計畫：技能施放的系統性修復（動作編號對不上、容器路徑繞過虛擬機）

建立日期：2027-01-02　狀態：**調查完成、修法待使用者決定，尚未改任何程式碼**
起因：使用者回報「技能掛〔可破壞地形〕的劍技＋投射物，攻擊樹木沒被破壞」，並要求「先看完整個技能面板外掛再來計劃怎麼修，這應該是某個嚴重的系統性錯誤，不要只看一部份就直接修」。

## 一、這份調查讀了什麼（與沒讀什麼）

讀過並用程式碼行號佐證：
- 設計文件：`docs/使用技能系統-給AI.md`、`docs/plan-skill-node-graph.md`（第一、二、五、六、十三之十二、十三之十四節）、`docs/plan-臨時-技能爆炸與地形開關.md`、`docs/engraving-mapping.md`（重點結論與第六節）。
- 資料流：節點圖（`FSpellGraph`＋內容）→ `FNodeContentLowering` 降階成積木樹 → `FSpellSlotSync::SyncSlotsFromBlocks` 重建 `FSpellArray`（含 `Container`）→ `USpellCaster::ExecuteCastEffects`／`ResolveTotem`／`DispatchAction`。
- 資料庫：`TotemLibrary.cpp` 的刻印與動作編號；用新腳本 `scripts/audit/engraving_coverage.py` 比對執行端引用。
- 存檔實物：使用者的技能「111」與遊戲 log（`[CastDiag]`）。

**沒有讀完**：`SkillEditorUI` 外掛約 1.4 萬行（面板畫面、畫布、節點元件）。我只確認了它「存檔→降階」這一段的出口，沒有逐檔讀 UI 層。本次問題的根因都在面板**下游**（降階之後的施放端），所以面板 UI 本身不是嫌疑，但「面板允許玩家放什麼」與「執行端實際支援什麼」的落差（第二節第 4 點）屬於面板的責任邊界，需要一併處理。

## 二、根因（全部是讀程式碼的結論，尚未在遊戲內實測）

### 1. 兩套施放並存，而且舊的那套在虛擬機之前就結束了
- `USpellCaster::ExecuteCastEffects`（`USpellCaster.cpp` 約 530 行起）：`Spell.Container == Projectile` 時，生成一顆 `ASpellProjectile`、設定命中敵人的傷害，然後 `return true`。
- 這個 `return` 在 `BuildContext`、`Runner.Submit` **之前**，所以技能裡**其他圖騰的指令從來沒送去虛擬機**。log 的「指令數=3」只是編譯出來的數量，沒有被執行。
- `Spell.Container` 由 `FSpellSlotSync::TotemToContainer` 推導（`SpellSlotSync.h`），規則是「投射物 ＞ 召喚 ＞ 其他」，照搬 Godot「一個技能一個主圖騰」的想法。節點圖模型允許一串圖騰，兩者衝突：只要圖裡有投射物圖騰，其餘圖騰（例如劍技）整個被略過。

### 2. 動作編號對不上，現代的投射物與幾個動作整段不可達
`DispatchAction` 比對的 4 個編號，資料庫裡沒有，整個專案也沒有任何地方會產生：
- `act_fire_projectile` → `ExecuteProjectileTotem`（多重射擊、陣型、追蹤三級、路徑、定義圖騰、`GatedBlast`…2026-12 新做的整套投射物功能都在這裡）。
- `act_morph_apply` → `ExecuteMorph`、`act_summon_entity` → `ExecuteSummon`、`act_domain_activate` → `ExecuteDomain`。
- 資料庫實際的編號是 `act_projectile_energy／physical`、`act_morph_speed／flight／invisible／strengthen／possession`、`act_summon_minion／turret／guardian／weapon／building／vehicle`、`act_domain_barrier／terrain／weather`。
- 這不是新發現：`docs/engraving-mapping.md` 第一節第 3 點與第六節第 5 點已經記為「疑似未執行 10 個行動刻印，待遊戲可執行後再查」；當時的結論是「投射物與召喚走容器路徑所以不受影響」。現在看，**走容器路徑的代價就是第 1 點**（其他圖騰被略過，且容器路徑只有舊版功能）。

### 3. 容器路徑的投射物只有舊功能，而且命中地形什麼都不接
- 容器路徑讀 `ReadModsAll`，只套用穿透、反彈、追蹤強度、射程限制；多重射擊、陣型、追蹤等級、路徑、定義圖騰（`HitDefine`）都沒有。
- 命中敵人：只有傷害、元素附著、`ApplyElementalImpact`。
- 命中地形：`ASpellProjectile::OnHitSolidTile` 只 `Destroy()` 加命中特效；`OnEnded` 在容器路徑裡沒有被設定。所以〔可破壞地形〕、〔附加爆炸〕、火元素對地形的交接，全都沒有。
- 另外，投射物沒有任何可見元件，視覺完全靠 `UEffectPlayer::PlayAttached(proj_bolt)`，需要特效登記表有資料（資產剛建好，尚未實測）。

### 4. 面板允許放、執行端沒有引用的編號（靜默無效）
`scripts/audit/engraving_coverage.py`：資料庫定義 192 個編號，執行端完全沒引用（含前綴比對）62 個。其中動作類：`act_morph_*`（5）、`act_domain_*`（3）、`act_summon_*`（6）、`act_passive_*`（2）、`act_attach_mark`；修飾類：`law_*`（14）、`orange_charm／levitate／pos_swap／prop_change／rand_tp`、`blue_track_*`、`purple_*`、`green_shield／observe／dmg_to_heal／call_container` 等。
- 限制：這是字串比對，前綴比對或資料驅動的引用可能被漏判或誤判；需要逐項確認。`act_projectile_*` 在腳本裡被判為「有前綴引用」，但那些引用是吟唱文字與是否造成傷害的判斷，**不是分派**，所以不算可達。
- `docs/engraving-mapping.md` 的決定是「保留，在畫面上灰顯並註明尚未實作」。我沒有確認面板是否真的灰顯了這些項目。

### 5. 診斷上的次要問題（已處理）
過去「不做事」的出口沒有 log，所以這個問題拖到現在才查到。Log 管理器（`docs/plan-log管理器.md`）已補 `SpellExit` 等頻道，下一輪測試可驗證。

## 三、修法選項

**選項 A：讓所有施放都走虛擬機，補齊編號橋接（治本，建議）**
1. 讓 `DispatchAction` 認得資料庫的真實編號：`act_projectile_*` → `ExecuteProjectileTotem`、`act_summon_*` → `ExecuteSummon`、`act_morph_*` → `ExecuteMorph`、`act_domain_*` → `ExecuteDomain`（選單值當參數）。
2. 容器路徑降級為「舊存檔相容」，新圖（有 `GraphDocJson`）一律走虛擬機，不再提前 `return`。
3. 因為 `ExecuteProjectileTotem` 已經有完整的 `GatedBlast` 與各種投射物功能，投射物命中地形的爆破、元素交接一次接齊。
4. 這是改變行為的大改動：所有用容器路徑的既有技能（含 NPC 範本技能 `NPCSpellTemplates.cpp`）都要回歸測試。

**選項 B：最小補丁（只救這次症狀，風險較低但是治標）**
1. 容器路徑拿掉提前 `return`，讓其他圖騰跑。
2. 容器路徑的投射物補 `OnEnded`，命中時呼叫 `GatedBlast`（交接點：命中點＋技能修飾）與 `ApplyElementalImpact`。
3. 不處理編號對不上，現代投射物功能繼續不可達。

**我的建議**：先做「第四節的測試」，再做 A 的第 1 步（編號橋接，純加法、不改既有路徑），確認每個動作至少可達；第 2 步（容器降級）另行決定。B 可以當過渡，但會讓兩套並存更久。

## 四、測試先行（不靠人玩來發現）
新增自動化測試，用腳本從 `TotemLibrary.cpp` 列出全部 `act_*`，逐一呼叫 `DispatchAction`，斷言「至少進到某個 `Execute*` 函式」（用測試替身或計數器）。目前預期有 19 個失敗（4 組共 17 個編號加 `act_passive_*` 2 個），這份失敗清單就是修復的驗收條件。
另外一個測試：同一技能含投射物圖騰與其他圖騰時，其他圖騰的指令必須被執行。

## 五、動手前必須先做
1. 讀 Godot 原始碼（專案規定）：`C:\skill-creator\Scripts\AbilitySystem\SpellCaster.cs` 中 `ExecuteCastEffects` 的容器分支（Projectile／Summon／DirectCast）與 `ContainerEffect` 的處理，確認「容器＋其他圖騰」在原版的語意，再決定 A 的第 2 步。
2. 確認 `FSpellSlotSync` 在新節點圖模型下還有沒有必要推導 `Container`（`ASkillCreatorPlayerController.cpp:478` 存檔後會呼叫）。
3. 用 Full 模式的 log 跑一輪：`SpellExit`、`ProjectileDiag`、`TerrainDiag` 驗證本文的推論。

## 六、待使用者決定
1. 選 A、B，或「先測試＋A 第 1 步」。
2. 容器為投射物時，技能裡的其他圖騰要不要執行（我的理解是要，因為節點圖的意思就是一串圖騰依序執行）。
3. 地形破壞整套由雲端重做；投射物與戰技需要的交接點是「命中點＋技能修飾 → 爆破請求」與「命中點＋元素 → `ApplyElementalImpact`」，介面不應改變，是否同意先固定這兩個介面再交給雲端。
4. 第二節第 4 點的 62 個編號：哪些要做、哪些要在面板灰顯。

## 七、使用者決定與實作紀錄（2027-01-02）

**使用者決定**：①選 A；②容器為投射物時，其他圖騰當然要執行；③地形破壞維持現有路線（不交雲端），命中地形的交接由這次一併做；④62 個未引用編號先列清單給使用者看（見本檔第二節第 4 點與對話），尚未決定哪些要做。

**Godot 對照（`C:\skill-creator\Scripts\AbilitySystem\SpellCaster.cs`）**：
- `TryCast` 52–101 行：`Container == Projectile` 回傳一顆 `SpellProjectile`，投射物命中時（`SpellProjectile.cs:122`）呼叫 `ExecuteEffects(_spell, …, atHitPoint: true)`，也就是**整個技能（所有圖騰）在命中點才執行**。
- `ExecuteProjectileTotem`（612–633 行）只是「命中後放 `act_area_around`」的迷你技能，與容器無關。
- 與現行設計的差異：Godot＝「容器是投射物，整個技能命中才跑」；新節點圖＝「投射物是其中一個動作，其他圖騰依序執行，命中後要做的事寫在〔等待命中〕之後」（`ExecuteProjectileTotem` 2026-12-31 註解）。兩者衝突，**依使用者「大概率採用新版」採新版**。

**已改（未編譯、未實測）**：
1. `Public/SpellActionRoute.h`（新）＋`USpellCaster::DispatchAction`：動作編號依資料庫真實編號分派。`act_projectile_*`→投射物、`act_morph_*`→變幻、`act_summon_*`→召喚、`act_domain_barrier／terrain／weather`→領域；舊編號保留相容；對不上的編號在 log 記 Warn（`SpellExit`）。
2. `USpellCaster.cpp`：新增 `UsesLegacyProjectileContainer`（容器是投射物**且沒有指令**才走舊路徑，例如 NPC 範本）；玩家節點圖的技能一律走虛擬機，不再提前 `return`，其他圖騰照常執行。詠唱前置關卡（gate）同條件。
3. `ASpellProjectile`：新增 `OnHitTerrain` 回調，`OnHitSolidTile` 撞地形消失時呼叫（反彈不算）。`FireOneProjectile` 設定它：元素交給世界（`ApplyElementalImpact`）、爆破請求交給 `GatedBlast`（只在有〔附加爆炸〕或〔可破壞地形〕時才動）。命中敵人時也補上元素交給世界。
4. 測試：`Tests/SpellActionRouteTests.cpp`（`SkillCreatorRuntime.Spell.ActionRoutes`）：資料庫每個 `act_*` 都要有執行器，或明列在「尚未支援」。目前尚未支援：`act_attach_mark`。
5. 外掛獨立：log 核心搬到 `Plugins/SkillDiag`（見 `plan-log管理器.md`）。

**行為改變（請留意）**：
- 玩家的投射物技能，MP 由虛擬機提交時記錄（`Runner.Submit(…, TotalMpCost)`），被打斷退款邏輯現在也適用。
- 投射物的傷害、多重射擊、陣型、追蹤等級、路徑、〔等待命中〕定義圖騰，現在才真正可用（走 `FireOneProjectile`）。
- 召喚武器／建築／載具、變幻附體仍沒有實際效果（`ExecuteSummon`／`ExecuteMorph` 沒有對應分支），只是不再是「完全不可達」。

**驗證計畫**：編譯 0 錯 0 警告；跑 `SkillCreatorRuntime.Spell.ActionRoutes`；遊戲內用技能「111」打樹（開 `DiagSwitch.ini` Preset=Full，看 `[TerrainDiag]` 的「投射物撞地形」與 `GatedBlast` 兩行、`[CastDiag]`）。
