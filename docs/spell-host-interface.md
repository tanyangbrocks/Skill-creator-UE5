# 技能核心的注入介面（SpellHost）

*建立：2026-12-22 ｜ 狀態：S6 已實作，Build 與 15 個測試通過（`35c279a`）；**轉接層行為尚未進遊戲實機驗證**（自動化測試不涵蓋 `USpellCaster`） ｜ 上層：`docs/plan-skill-module-split.md` S6、S7*

其他遊戲複製 `Plugins/AbilitySystem` 後，技能核心本身不知道世界、角色、戰鬥。
它只透過 **26 個注入函式**（2026-12-24 起；第 24～26 個見下表「自己／投射物／狀態事件」）（`TFunction`）和外界溝通；這些函式不設，核心就沒有對應能力。
本遊戲把它們集中在 `Source/SkillCreatorRuntime/Private/SpellHost/`；換遊戲時**逐組重寫**即可。

## 一、26 個注入函式與本遊戲的實作

| 分組 | 注入函式（所在） | 作用 | 本遊戲實作位置 |
|---|---|---|---|
| 實體 | `EntityQuery(Radius)`（Context） | 回傳半徑內實體（Id、位置、HP、MP），須依距離由近到遠排序 | `SpellHostEntity.cpp` |
| | `EntityByIdFn(Id)`（Context） | 依 Id 取單一實體；已死亡或不存在回傳空值，不受半徑限制（P1.5 新增，第 21 個注入點；實體變數用） | 同上 |
| | `OnEntityDamage(Id, Damage)`（Runner） | 對實體造成傷害 | 同上 `DamageEntity` |
| | `OnEntityMove(Id, FVector)`（Runner） | 移動實體 | 同上 `MoveEntity` |
| 空間 | `RaycastQuery(Start, Dir, Dist)` | 射線；回傳是否命中、命中位置、命中種類 | `SpellHostSpatial.cpp` |
| | `FocalPointQuery()` | 施法者前方焦點位置 | 同上 |
| | `AnchorAction(Radius)` / `RollbackAction()` | 記錄世界快照／還原（錨點回溯） | 同上 |
| | `MoveSelfToFn(Target)` | 把施法者瞬移到座標（P1.5 新增，第 20 個注入點）；目標格不可站立時由遊戲端決定是否忽略。本遊戲：目標格不是空氣就忽略，並保持角色目前的 Y | 同上 |
| 扣款 | `SpendMpFn(Cost)` | 被動形態每次執行到效果時扣 MP（P1.5 新增，第 23 個注入點）；回傳 false＝MP 不足，該技能執行失敗、被動關閉。沒有注入時視為成功。本遊戲：**尚未接線**（被動形態的遊戲端機制待 P3） | — |
| 自己 | `SelfEntityIdFn()` | 施法者自己的實體 Id（須能被 `EntityByIdFn` 查到；2026-12-24 新增，第 24 個）。沒注入＝-1 | — |
| 投射物 | `ProjectileCountFn(Radius)` | 半徑內投射物數量（第 25 個）。沒注入＝0 | — |
| 狀態事件 | `StatusEventFn(StatusId, bApplied)` | 本幀該狀態剛施加（true）／剛解除（false）（第 26 個）。沒注入＝false | — |
| 選擇 | `RequestChoiceFn(OptionCount)` | 〔選擇〕圖騰執行到時呼叫（P1.5 新增，第 22 個注入點）；遊戲端顯示選擇介面，玩家選定後呼叫 `Ctx.ResolveChoice(Index)`（或 `FSpellRunner::ResolveChoice`）。沒有注入時不等待，直接走第 1 支。本遊戲：**尚未實作選擇介面**，目前走第 1 支 | — |
| 數值 | `PlayerStatsQuery(Key)` | 施法者數值：`hp`、`mp`、`hpPct`、`mpPct` | `SpellHostStats.cpp` |
| | `BattleStatFn(Key)` | 戰鬥統計：`castCount`、`damageDealt`、`killCount`、`battleId` | 同上 |
| | `TookDamageThisTickFn()` | 本幀是否受傷 | 同上 |
| | `OnMpRefund(Amount)`（Runner） | 技能被中斷時退還 MP | 同上 `RefundMp` |
| 訊號 | `HasSignalFn(Name)` / `BroadcastFn(Name)` | 訊號集合；每幀開頭須清空一次 | `SpellHostSignals.cpp` |
| 狀態 | `ApplyStatusFn(StatusId, Level, EntityId)` | 施加狀態（本遊戲以 GAS 實作；目前只支援對自己，`EntityId < 0`） | `SpellHostStatus.cpp` |
| | `RegisterFilterFn(...)` | 登錄傷害篩選器 | 同上 |
| | `SetActivationModeFn(Mode)` | 本遊戲未使用（空實作） | 同上 |
| 技能呼叫 | `InvokeTotemFn(Ctx, Name)` | 執行圖騰；**依賴本遊戲的圖騰執行器**，不放通用分組 | `USpellCaster.cpp` `BuildContext` |
| | `OnBuildComboContext(SpellName)`（Runner） | 連段：依名稱找技能並編譯成新的執行環境 | `USpellCaster.cpp` `BeginPlay` |
| | `OnInvokeTotem(Ctx, Name)`（Runner） | 後備（空實作；`InvokeTotemFn` 優先） | 同上 |

> 核心對各函式多半「未設定就略過」，但每個函式的缺省行為**尚未逐一驗證**；移植時請先把全部分組都綁上，再逐步精簡。

## 二、換遊戲時要做的事

1. 複製 `Plugins/AbilitySystem`（只依賴 `Core, CoreUObject, Engine, StructUtils`）。
2. 在遊戲端寫一個類似 `USpellCaster` 的元件：持有 `FSpellRunner`，施放時建立 `FExecutionContext`，把上表的函式逐組綁上。
3. 啟動時登錄遊戲內容：MP 類型（`FManaTypeRegistry`，本遊戲的 18 種在 `SkillCreatorSkillContent.cpp`）、需要時追加圖騰／刻印（`FTotemLibrary::Register…`）。
4. 位置單位由遊戲決定：核心用 `FVector`；本遊戲的格座標轉換在 `SpellHost.h` 的 `GridToVec/VecToGrid`（轉回格座標以 `(int32)` 截斷，與拆分前行為一致）。
5. 全域狀態（變數、列表、計數器）由遊戲持有並注入 `Ctx.Globals`（`FSpellGlobalState`）。

## 三、這次整理的內容與已知限制

- 原本全部在 `USpellCaster::BuildContext`（約 170 行）與 `BeginPlay` 的注入函式，搬到上述 5 個檔案；`USpellCaster.cpp` 由 1184 行降為約 1010 行，`BuildContext` 只剩呼叫五個 `Bind…` 與圖騰呼叫。
- 行為刻意維持不變，差異只有一點：轉接層改以 `TWeakObjectPtr` 持有角色與世界，物件已銷毀時改為安全略過（原本是直接使用原始指標）。
- `USpellCaster.cpp` 剩下的主要是本遊戲專用的圖騰執行（`ExecuteArea`、`ExecuteProjectileTotem`…），屬於「遊戲內容」而非通用轉接層，不在 S6 範圍；節點化計畫（`plan-skill-node-graph.md`）會再改動它。
- 新增 `.cpp`／`.h` 檔案；`SpellHost.h` 的位置在 `Private/`，不對外公開。

## 四、施法者契約（2026-12-27，施法器解耦 步驟 1～2 之後）

- 轉接層與 `USpellCaster` 不再認識玩家類別：`FSpellHostEnv` 持有 `TWeakObjectPtr<AActor> Actor` 與 `ISpellCasterHost* Host`（`GetHost()` 以 Actor 有效性判斷，已銷毀時回 nullptr）。
- `ISpellCasterHost`（`Source/SkillCreatorRuntime/Public/ISpellCasterHost.h`，純 C++ 介面）包含：Actor／戰鬥者、朝向與瞄準、等級、能量封印、原子扣法力與退還、HP／MP 查詢、自損、傳送與設位置、ActionBus、武器元素、背包、GAS 元件。玩家 `ASkillCreatorCharacter` 與 NPC `ANPCCharacter` 各自實作；換遊戲時只要替自己的角色實作這個介面。
- 敵人不再由 `AEnemyManager` 遍歷，一律是 `UCombatantRegistrySubsystem::GetAllHostileTo(施法者)`；敵對判定是 `ICombatant::IsHostileTo`（勢力關係表優先，其次玩家／敵對標記的預設規則）。
- 戰鬥統計（`UCombatStateSubsystem`）只算玩家施法者。
- 已知限制：`SpellHost::ClearSignalsForNewFrame` 是全域的，多個施法者同幀 tick 會多次清除。
