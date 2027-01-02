# 計畫：特效接入（把 Fab 特效包接到動作、元素、打擊、世界、介面、現象與面板外掛）

> 狀態：2027-01-02。P0～P3 的程式與資料**已寫、未編譯、未跑腳本、未看過畫面**（見文末「實作現況」）。
> 關聯：`docs/plan-特效系統.md`（登記表 V0、播放器 V2 的原設計）、`docs/設定-特效素材表.md`（71 個特效 Id）、`docs/評估-Fab庫對照特效素材表.md`（每個 Id 的候選包）、`docs/素材記錄/fab-庫存.html`（你的 Fab 庫存）、`docs/指南-Editor與Fab素材.md`（開 Editor、下載）。
> 這份計畫補上 `plan-特效系統.md` 沒講的：**用現成的 Fab 特效包（而不是自製佔位網格）時要多做什麼**，以及各系統的呼叫點。

## 一、現況（2027-01-02 讀程式確認）
- `UEffectRegistry`／`FEffectEntry`、`EffectIds.h`（71 個 Id）已寫；**沒有任何程式呼叫這些 Id**（grep `EffectId::` 只在測試裡）。
- 播放器 `UEffectPlayer` **還不存在**。`FWorldInterfaceAdapter::SpawnEffect`（`IWorldInterface`）是空實作，註解寫「沒有呼叫端」。
- `SkillCreatorRuntime.Build.cs` 沒有 `Niagara` 相依；`.uproject` 有一項未 commit 的 `NiagaraUIRenderer` 外掛啟用（不是這份計畫加的）。
- Fab 特效包：37 個 UE 5.9 內容包已下載到 `_main59/Content/`（未進 git；清單 `docs/fab-下載清單-特效UE59.txt`）。**我還沒打開過內容**，不知道每包有哪些 Niagara 系統、暴露哪些使用者參數。

## 二、原則
1. 程式只說 Id，不寫包名、不寫資產路徑（`plan-asset-registry.md`）。換素材＝改登記表一列。
2. 牽扯世界觀的對應（哪個元素用哪個包、哪種異常狀態長什麼樣）放**資料**，不寫死（CLAUDE.md「牽扯世界觀的設定」）。
3. 改 `.h`（`FEffectEntry` 新欄位、播放器）＝關 Editor、一般 Build；**編譯與打包只在你說「編」「打包」時才做**。
4. 表演與玩法分離：特效只看事件，不影響判定。
5. 診斷 log 一次寫齊，固定前綴 `[EffectPlayer]`（查表結果、載入資產、參數是否設到、存活數、被裁切原因，節流輸出）。

## 三、階段

### P0　盤點特效包（唯讀，需開 Editor）
寫 `scripts/scan_fab_vfx.py`：用 Editor 的 MCP（`AssetToolset`、`NiagaraToolset_System`）對 `docs/素材記錄/fab-庫存.json` 裡「已下載」的 37 包，列出每包的 Niagara 系統路徑與**使用者參數名稱／型別**（顏色、大小、速度、生命週期、開關），輸出 `docs/設定-特效包內容.json`。沒有 Niagara、只有材質或舊 Cascade 的也標出來。
**做完才知道：** 哪些包有顏色／大小參數（能資料驅動）、哪些只能整包固定顏色（要靠多包湊）。

### P1　登記表加「參數對應」與「變體」
`FEffectEntry` 加（改 `.h`）：
- `FName ColorParam／ScaleParam／DurationParam`：該特效資產暴露的參數名（沒有就留空，播放器略過）。
- **變體鍵**：`Find("elem_aura.fire")` 找不到時退回 `Find("elem_aura")`。元素、異常狀態、爆炸等級用「Id.後綴」區分，後綴來自資料（元素名、狀態 Id、等級），演算法不認得火、冰。
對應資料放 `docs/設定-特效對應.json`（Id → Niagara 資產路徑、參數名、預設大小與時間），由 `make_effect_registry.py` 讀它填 `DA_EffectRegistry`，腳本可重跑。

### P2　播放器 `UEffectPlayer`（`UWorldSubsystem`）
`Play(Id, 位置／旋轉／附著目標＋骨頭, 縮放倍率, 顏色, 時間倍率)` 回傳句柄（持續類可提前 `Stop`）。`Kind` 分派：Niagara → `SpawnSystemAtLocation／Attached`，把顏色、大小、時間寫到 P1 指定的參數；MeshMaterial／Decal／PostProcess 依原設計。查不到或沒素材只記一行 log 不報錯。同時 64 個上限、離鏡頭遠的小特效不播、池化。
測試指令：`Effect.Play <Id>`（在玩家前方播）、`Effect.PlayAll`（依序播 71 個）、`Effect.Dump`（哪些有素材）。這三個讓你「看畫面」時不必等各系統接線。
`Build.cs` 加 `Niagara`，`.uproject` 確認 Niagara 外掛為啟用。

### P3　各系統呼叫點（全部只傳 Id）
- **動作**：`ASkillCreatorCharacter.cpp`、`FCombatResolver.cpp` 的戰技形式與動作事件 → `form_*`、`slash_light／heavy`、翻滾 `roll_afterimage`、滑鏟 `slide_dust`、落地 `land_dust`、疾跑 `sprint_trail`、飛行 `fly_trail`、採掘 `mine_debris`。武器尖端位置沿用現成的 `UHeldItemComponent::GetMeleeSegment`。
- **元素**：`ReactionEffects.cpp` 的 `FReactionEffects::Trigger(反應名…)` → `elem_reaction.<反應名>`；附著在身上的 `elem_aura.<元素>`、命中 `elem_hit.<元素>`。元素色用元素色表。
- **打擊**：`hit_spark`（受擊）、`parry_spark`、投射物 `proj_*`（`ASpellProjectile`／`ABaseProjectile`、`USpellCaster`）、爆炸 `boom_small／large／huge`（`UPhenomenonSubsystem::Explode` 依 `EExplosionTier`）、雷擊（`LightningStrike`）。
- **世界**：`FWorldInterfaceAdapter::SpawnEffect(EffectType, Pos, Params)` 改成呼叫播放器，`EffectType` 當 Id，`Radius`、`Duration` 轉成縮放與時間；方塊破壞碎屑、水花、火焰蔓延走 `world_particles`（接在 `DestroyTile` 與火／水 CA 事件）。
- **現象與異常狀態**：`AbnormalStatusEffects` 的狀態套用／解除 → `status.<狀態 Id>`，附著擁有者、解除時 `Stop`；狀態與特效的對應是資料（`docs/設定-特效對應.json`）。`UPhenomenonSubsystem` 的爆炸／雷／場（`EPhenomenonKind`）同上。
- **介面**：用 `NiagaraUIRenderer` 外掛在 UMG 播 `level_up`、`skill_learned`、`quest_done`、施法前搖；**特效元件當所屬控制項的子層**（R6：不在 Root 另放再抄位置）。接在既有升級、學會技能、完成任務的事件上（呼叫點我還沒查，P3 開工時先 grep）。UMG 用的確切元件類別名稱要在 Editor 查過才寫。
- **面板外掛**（`SkillEditorUI`、`AbilitySystem`）：外掛不依賴遊戲，只透過注入點（`docs/使用技能系統-給AI.md`）。`SkEdHostApi` 加一個播特效的注入點（預設空實作、列舉只在尾端追加），遊戲端實作轉給 `UEffectPlayer`；面板預覽與前搖只傳 Id。技能系統一側已有的 `IWorldInterface::SpawnEffect` 是同一條路，不另開。

### P4　驗證（你看畫面）
`Effect.PlayAll` 看 71 個 Id 各自長什麼樣、哪些空白；逐系統實測：揮砍、受擊、元素反應、爆炸、異常狀態、升級。依「介面交付前對照」規則拍前後對照。每換一個素材就更新素材記錄表（`fab-庫存` 已記下載來源、作者、授權）。

### P5　補缺口
P4 後仍空白的 Id：先看 `docs/評估-Fab上架候選特效（未持有）.md` 與付費版清單，再決定買、做或自製網格（`plan-特效系統.md` V1）。

## 四、Id 與候選包的初步對應（先當提案，P0 後修正）
只列重點，完整逐列見 `docs/評估-Fab庫對照特效素材表.md`。
- 斬擊與拖尾：Stylized Sword Trails、EasySlashNoModel、Easy Shockwaves。
- 受擊與彈反：Easy Impact Frames、Anime Stars。
- 火：Perfect Fire、Stylized Fire、Free Flame Vfx Pack；風：Wind；雷：Zap；水：Bubbles；沙：SandStorm。
- 魔法與蓄力：Magic VFX Sampler Vol 1～3、Magic Swirl、[18] Free Spells Niagara、Free Magic Niagara。
- 護盾、領域：Stylized Barrier／Domes／Hologram Shader 系列。
- 爆炸：Realistic Starter VFX Pack Vol 2、Easy Shockwaves。
- 消失、崩解：Invisible VFX、Vertex Collapse VFX。
- 傳送、召喚：PortalFX。升級、學會：Gift Box VFX、Money VFX。
- 血：Free Blood VFX（2027-01-02 第三次才下載成功，要先看內容）。
- 庫內但還沒下載的（舊版本，要時再下載）：見 `docs/素材記錄/fab-庫存.html`（篩「未下載且可裝」，特效類）。

## 五、分工
- 我（雲端或電腦端）：P0 腳本、P1～P3 程式與資料、文件與記錄。
- 你：P4 看畫面、決定風格與是否購買；說「編」時才編譯。
- 開 Editor 做 P0／P4 時，與其他要編譯或合併的 session 排開（見 `docs/指南-Editor與Fab素材.md`）。

## 六、風險與未驗證
- 各特效包是否有顏色／大小參數、參數名是否一致：**未驗證**（P0 才知道）；沒有參數的包只能整包固定外觀。
- 包的 UE 版本：36 個標 5.9、其餘舊版需試開；舊版包可能有棄用節點。
- 風格：庫裡的包多為卡通或寫實，與「幻想光效」是否合，要看畫面。
- 授權：Fab Standard（個人）與 CC BY 混雜；CC BY 要標示作者（已記在庫存表）。
- 素材只在本機 `Content/`（git 不追蹤）：換電腦或別的 worktree 要用 `fab_install.py` 重裝。
- 下載過程曾有 18 項在 Editor 重新登入時被丟掉，Free Blood VFX 重試兩次才成功；批量下載後要核對完成數。

## 七、待你決定
1. 元素／異常狀態：**已定（2027-01-02 使用者）：預設各用不同的包，素材不夠才退回同一個包只調顏色。**
2. 先做哪一個系統當第一條完整路線（建議：動作→打擊→爆炸，因為素材已齊、最容易看到結果）。
3. 要不要補買 `docs/評估-Fab上架候選特效（未持有，付費）.md` 裡的包。

## 八、實作現況（2027-01-02，全部已寫、未編譯、未跑腳本、未看過畫面）
- **P0**：`scripts/scan_fab_vfx.py`（不開 Editor，讀 .uasset 名稱表）→ `docs/設定-特效包內容.json`：921 個 Niagara 系統、53 個資料夾。名稱表只是線索，未驗證；不少包的參數名各自不同，所以顏色參數用登記表的 `ColorParam` 逐條填，沒填就照素材原色。
- **P1**：`FEffectEntry::ColorParam`（`.h` 尾端追加）；變體查表（`Id.後綴`找不到退回基底）；`docs/設定-特效對應.json` 54 列（Id → 包與 Niagara 系統，元素命中 11 種各用不同的包）；`scripts/apply_effect_mapping.py`（Editor Python，填 `DA_EffectRegistry`，不覆蓋已有素材）。
- **P2**：`UEffectPlayer`（`Source/SkillCreatorRuntime`）：`Play／PlayAt／PlayAttached`（Niagara，上限 64、循環型素材依時間停掉、診斷 log `[EffectPlayer]`）、`ShowShape`（採掘框與色塊）；主控台 `Effect.Play <Id> [縮放]`、`Effect.PlayAll [間隔]`、`Effect.Dump`。`Build.cs` 加 `Niagara`。
- **P3 已接的呼叫點**：①受擊與元素命中（`FCombatResolver.cpp` 的 `NotifyDamageTaken`，全部傷害管線共用）②爆炸三級（`UPhenomenonSubsystem::Explode`）③元素反應（`FReactionEffects::Trigger`）④異常狀態附上（`USpecialStatusComponent::ApplyStatus`，同擁有者同狀態 1.5 秒一次）⑤揮砍（`TryBeginSwing`，輕攻／蓄力＝slash_light、重攻＝slash_heavy）⑥世界介面 `SpawnEffect`（Id 與縮放參數）⑦採掘框與進度色塊（`MineShapeDrawer`，需先跑 `make_mine_overlay_materials.py`）。
- **P3 第二批已接（2027-01-02，未編譯）**：`PlayAction` 內的動作對照（翻滾、滑鏟、後撤、疾跑起步、起跳、落地、防禦受擊＝彈反火花、死亡、施法前搖、施法放開、睡覺）、升級（`GainXp`）、學會技能（`OnBlockEditorSave`）、傳送（`MoveSelfToFn`，起終點各一次）、能量彈飛行（`ASpellProjectile::Init`，附著）、蓄力中（`StartChargingAttack`，附著）。
- **P3 第三批已接（2027-01-02，未編譯）**：狀態型特效放在 `ApplyMovementState`（防禦盾、飛行拖尾、疾跑拖尾，狀態改變時換掉，`FPlayParams::bPersistent` 不自動停）；投射物命中爆點（`ASpellProjectile` 命中敵人與撞地形兩處，位置用 `GetActorLocation()`，**尚未確認投射物 Actor 座標單位是公分，請看畫面驗證**）。
- **P3 第四批已接（2027-01-02，未編譯）**：①領域 `domain`：`UZoneSubsystem::SpawnOrToggle` 新生成時播一次（領域容器 `act_zone`，縮放＝半徑格÷8【我補的】，刷新與開關解除不播）；`USpellCaster::ExecuteDomain` 開頭（圖騰領域 `act_domain_activate`，縮放 1）。②召喚 `summon`：`USpellCaster::ExecuteSummon` 開頭，位置＝召喚點 Sp（三種召喚共用；召喚物本體仍是 W-11 佔位）。③完成任務 `quest_done`：`UQuestSubsystem::Complete` 成功結算處，附著玩家。待看畫面：領域特效時間是登記表 duration 5 秒，不隨領域壽命同步；領域縮放是否合適。
- **P3 仍沒接**：失控情緒與後製、介面上的 Niagara、面板外掛注入點（都要先問使用者設計）。
- **驗證順序（編譯後）**：①電腦端跑 `run-editor-python.ps1 make_effect_registry.py`、`make_mine_overlay_materials.py`、`apply_effect_mapping.py` ②遊戲內 `Effect.Dump` 看填了幾列 ③`Effect.PlayAll 1.5` 逐個看 ④再實戰看揮砍、受擊、爆炸。
