# 技能系統拆分計畫（AbilitySystem 獨立化）

*建立：2026-12-22 ｜ 狀態：第一階段已動工（S1/S2/S3/S4-MP/S5/S8 程式碼已改，**未編譯、未測試**），進度見 `docs/split-record-skill-system.md` 第五節 ｜ 依據：`Plugins/AbilitySystem` 原始碼實際檢查（行號為檢查當下版本）*

## 一、目標

把 `Plugins/AbilitySystem` 變成**不認識世界、不認識遊戲內容、不依賴 GAS** 的技能核心。
別的遊戲要用時，只需實作「遊戲適配層」，不必改核心。

目標狀態的模組依賴：

```
AbilitySystem（技能核心）  ← 只依賴 Core / CoreUObject / Engine / StructUtils
      ▲
      │ 透過注入的介面溝通
遊戲適配層（USpellCaster 等，留在 SkillCreatorRuntime）
      ▲
      │
世界 / 角色 / 元素反應 / 狀態效果（GAS）/ 物品 / 種族
```

## 二、現況（已查證）

- `AbilitySystem.Build.cs` 依賴：`StructUtils`、`GameplayAbilities`、`GameplayTags`、`GameplayTasks`、`SkillCreatorCore`。
- AbilitySystem 實際引用的 `SkillCreatorCore` 標頭**只有兩個**：`GridPos.h`、`ElementType.h`。其餘 Core 內容（物品、種族、材質、世界）技能端沒用到。
- 技能端沒有引用 `VoxelWorld`、材質、角色、敵人類別。
- 與外界的溝通已經是注入式：`FExecutionContext` 有 14 個 `TFunction`（`ExecutionContext.h:68-84`），`FSpellRunner` 有 5 個回呼（`SpellRunner.h:36-42`）。
- 適配層是 `Source/SkillCreatorRuntime/Private/USpellCaster.cpp`（1170 行），在 1012–1158 行注入各項查詢。
- 已有 14 個自動化測試（`Private/Tests/AbilitySystemTests.cpp`），可用來保護每一步拆分。

## 三、拆分項目

### S1　座標：FGridPos → 通用向量（使用者要求）

技能端不該知道世界是格子。位置只當作「三個數字」。

| 位置 | 現況 | 改法 |
|------|------|------|
| `ExecutionContext.h:24` | `FEntityInfo.Position` 為 `FGridPos` | 改 `FVector` |
| `ExecutionContext.h:39` | `FRaycastResult.HitPos` | 改 `FVector` |
| `ExecutionContext.h:69-70` | `RaycastQuery(FGridPos…)`、`FocalPointQuery→FGridPos` | 參數與回傳改 `FVector` |
| `ExecutionContext.h:94,127` | `PendingEntityMovePos`、`FixedOrigin` | 改 `FVector` |
| `SpellRunner.h:40` | `OnEntityMove(int32, FGridPos)` | 改 `FVector` |
| `ExecutionLoop.cpp:495,500,505` | `StoreEntityProp` 的 x/y/z 組 `FGridPos` | 改組 `FVector` |
| `ExecutionLoop.cpp:918,933` | `GetFocalPoint`、`Raycast` 來回轉換 | 直接用 `FVector`，不再 `(int32)` 轉型 |

連帶：`FRaycastResult.MatId`（材質編號）是世界資訊，改成通用的 `int32 HitKind`（意義由遊戲端定義），積木變數名 `.mat` 同步改 `.kind`（需處理既有存檔，見 S8）。

適配層：`USpellCaster.cpp:83`（OnEntityMove）、`:1035`（RaycastQuery）、`:1047`（FocalPointQuery）在世界端做「向量 ↔ 格座標」轉換。

完成後：`GridPos.h` 不再被技能端引用。

### S2　元素：移出技能核心（使用者要求）

技能端只保留「這個刻印帶著元素 X」的資料；元素清單、反應規則、對世界的影響全留遊戲端。

| 位置 | 現況 | 改法 |
|------|------|------|
| `SpellArray.h:4,111,233-240` | `ESkillElementType Element`、`PrimaryElement()` | 改成 `FName Element`（**欄位名不變**以保存檔 JSON 鍵相容；`NAME_None` 為空）；`PrimaryElement()` 回 `FName` |
| `TotemLibrary.cpp:3,71` | 建構圖騰/刻印資料時用列舉 | 同上，改傳 `FName` |

反應表（`ElementalReactionTable`）技能端本來就沒引用，**不需動**。

**已決定（2026-12-22）：用 `FName`。** 技能核心不需要 GameplayTags 模組；遊戲端自己再對應成 tag 或列舉。

完成後：`ElementType.h` 不再被技能端引用 → 配合 S1，**AbilitySystem 對 `SkillCreatorCore` 的依賴可整個移除**。

### S3　GAS：移到遊戲端

GAS 在技能端只用在「狀態效果」，用得很淺：一個 opcode + 一個註冊表。

- `UGasEffectRegistry`（`.h/.cpp`）整個移到 SkillCreatorRuntime。其中含 24 個狀態的寫死清單（`.cpp` 前 20 行）與 `CanApply` 裡寫死的 `Status.Debuff.Frost`、`Status.Debuff.Fear`（`.cpp:59,64`）——這些是遊戲內容。
- `EOpCode::ApplyGasEffect`（`OpCode.h:97`、`ExecutionLoop.cpp:1094`）、`FApplyGasEffectArgs`（`Instruction.h:407`）與 `ApplyGasEffectFn` 保留功能，但改名為通用的 `ApplyStatus` / `FApplyStatusArgs` / `ApplyStatusFn`（簽名 `FName StatusId, float Level, int32 EntityId` 不變）。積木型別 `EBlockType::ApplyStatus` 已是通用名稱，不用改。逐項對應見 `docs/split-record-skill-system.md`。
- `AbilitySystem.Build.cs` 移除 `GameplayAbilities`、`GameplayTasks`（若 S2 用 `FName`，`GameplayTags` 也可移除）。

完成後：技能核心不再依賴 UE 的 GAS，也不依賴 `/Game/Abilities/GE_*` 資產路徑。

### S4　遊戲內容：從核心移到註冊／資料

核心提供「資料格式＋註冊 API」，內容由遊戲端啟動時註冊。

| 項目 | 現況 | 備註 |
|------|------|------|
| MP 類型 | `ManaTypeRegistry.cpp` 建構子寫死 18 種（修煉六道／支配六法／世界六意） | **已決定（2026-12-22）：以 18 種為準。** 設定文件與 `plan-ability-system.md` §5 仍寫 12 種，需同步修正（見第五節） |
| 圖騰／刻印資料 | `TotemLibrary.cpp`（299 行）以 `static` lambda 寫死，含中文名稱 | 2026-06-20 曾因 `FSpellSlotSync` 需要查表而從 UI 移入 AbilitySystem，拆分時保留查表介面 |
| 能力點公式參數 | `AbilityPointCalculator.h:15-25` 發動類型係數 0.8/1.0/1.5、雙曲線 `1−1/(1+a·x)` | 公式留核心；係數改成可由遊戲端覆寫 |

做法：核心保留 `FTotemLibrary` / `FManaTypeRegistry` 的查詢介面；預設內容搬到遊戲端（或 DataTable／JSON），在遊戲模組啟動時呼叫 `Register()`。

### S5　全域靜態狀態

| 位置 | 內容 |
|------|------|
| `ExecutionContext.h:110-114` | `static GlobalVars`、`GlobalLists`、`TaskCounters`、`TaskCounterReached`、`bTraceMode` |
| `USpellCaster.cpp:38` | `static TSet<FName> GEventBusSignals`（遊戲端，`:45` 才會 Reset） |

問題：多個世界、多個玩家、單元測試、換遊戲時共用同一份狀態，互相汙染。
改法：新增 `FSpellGlobalState`，由遊戲端持有並透過 Context 注入；`FExecutionContext` 不再有 `static` 成員。`GEventBusSignals` 一併收進適配層。
風險：改動面廣（`ExecutionLoop.cpp` 大量使用 `FExecutionContext::GlobalVars`），需搭配測試逐步替換。

### S6　適配層整理：把 14 個散落函式收成介面

目前 `USpellCaster.cpp` 1170 行裡混了：施放流程、MP／技能整構、世界查詢（TileWorld）、GAS、訊號、戰鬥統計。

做法：在技能核心定義一組小介面（或一個 `FSpellHost` 結構），按用途分組：

| 介面 | 對應現有函式 |
|------|--------------|
| 實體查詢 | `EntityQuery`、`OnEntityDamage`、`OnEntityMove` |
| 空間查詢 | `RaycastQuery`、`FocalPointQuery`、`AnchorAction`、`RollbackAction` |
| 數值查詢 | `PlayerStatsQuery`、`BattleStatFn`、`TookDamageThisTickFn` |
| 訊號 | `HasSignalFn`、`BroadcastFn` |
| 狀態 | `ApplyStatusFn`（S3） |
| 技能呼叫 | `InvokeTotemFn`、`OnInvokeTotem`、`OnBuildComboContext`、`OnMpRefund`、`SetActivationModeFn`、註冊篩選函式 |

適配層 `USpellCaster.cpp` 之後依這些分組拆成多個檔案，換遊戲時逐組重寫即可。

> **2026-12-22 已實作，Build 與測試通過（`35c279a`）**：分到 `Source/SkillCreatorRuntime/Private/SpellHost/`（實體、空間、數值、訊號、狀態五個檔案），「技能呼叫」組因依賴本遊戲圖騰執行器而留在 `USpellCaster.cpp`。實際共有 19 個注入函式（Context 14＋Runner 5），完整對照見 `docs/spell-host-interface.md`。

### S7　讓技能核心可單獨複製到其他遊戲（不另開 repo）

> **2026-12-22 已完成**：新增 `check_ability_system_standalone.py`（repo 根目錄，只讀；檢查依賴白名單、`#include` 不指向外掛之外、無專案專屬名稱，並以暫存副本注入違規驗證過它確實會報錯）；目前通過。`.uplugin` 版本升為 2.0。

> **2026-12-22 改訂**：原本的 S7 是「編輯器與核心分開版本管理」。使用者決定**不獨立成另一個 repo**：其他遊戲需要技能系統時，直接從本 repo 抓 `Plugins/AbilitySystem`。編輯器 UI 另依 `docs/plan-skill-node-graph.md`（節點圖，新編輯器建在獨立 plugin）與 `docs/plan-skill-ui-split.md` 處理，不在 S7。

做法：
- **不開新 repo**；技能核心就是本 repo 內的 `Plugins/AbilitySystem` 資料夾。其他遊戲複製該資料夾，或用 git sparse checkout 抓它。
- 驗證「資料夾可單獨複製」：核心的 `.Build.cs` / `.uplugin` 只依賴 `Core, CoreUObject, Engine, StructUtils`（S3 已達成）；原始碼不得 `#include` 核心以外的專案檔案（可用搜尋自動檢查，列為測試步驟）；Content 資源（若有）不被核心引用。
- 配合 S6：轉接層（`USpellCaster` 等）屬遊戲端；整理成「通用部分」與「本遊戲專用部分」，並在文件寫清楚其他遊戲要自己實作哪些注入函式（見 S6 分組表），讓複製後知道要補什麼。
- 將來若真要獨立：`git subtree split --prefix=Plugins/AbilitySystem` 可抽出完整歷史，現在不獨立不會損失任何東西。獨立的時機：第二個遊戲開始用且兩邊會各自改、需要鎖定版本、或要公開給別人。
- 版本號：在 `AbilitySystem.uplugin` 維護 `VersionName`，重大變更（存檔格式、注入介面）時遞增；`docs/skill-save-format.md` 與 `split-record-skill-system.md` 對照記錄。

### S8　存檔格式與版本

- 積木樹已有 JSON 序列化：`FBlockNodeSaveData`（攤平 index pool）、`FSpellArray.BlocksJson`（`SpellArray.h:244`）。
- 拆分時：寫一份格式說明（欄位、opcode／block type 的**字串名**對照），並加 `FormatVersion` 欄位。
- S1 的 `.mat → .kind` 改名需要讀檔相容（舊名稱讀入時轉換）。
- 這份格式同時是將來「換引擎」時最重要的共通資料。

### S9　測試保護網

- 先確認現有 14 個測試目前全數通過（**本次尚未執行，狀態未知**）。
- 每個拆分項目前後各跑一次；S1、S5 這種大改動額外補測試：
  - S1：`Raycast`、`GetFocalPoint`、`StoreEntityProp` 的向量輸入輸出。
  - S5：兩個 Context 同時執行，全域變數互不影響。

## 四、執行順序與風險

| 順序 | 項目 | 風險 | 說明 |
|------|------|------|------|
| 1 | S9 先確認測試 | 低 | 沒有基準就無法確認拆分沒壞 |
| 2 | S3 GAS 移出 | 低 | 單一 opcode＋註冊表，範圍最小 |
| 3 | S2 元素改 FName | 低～中 | 列舉改 `FName`，需處理既有存檔裡的元素值 |
| 4 | S1 座標改向量 | 中 | 約 12 處簽名與轉型；世界端轉換邏輯需對照 |
| 5 | S4 內容資料移出 | 中 | MP 已定 18 種，直接搬移現有登錄內容 |
| 6 | S6 適配層整理 | 中 | 檔案搬移為主，行為不變 |
| 7 | S5 全域狀態 | 高 | 影響 `ExecutionLoop.cpp` 大量引用，最後做 |
| 8 | S7、S8 | 低 | S7 為「核心可單獨複製」的檢查與文件（不另開 repo）；S8 為版本管理 |

**修改 `.h`（UCLASS／UPROPERTY／UENUM／USTRUCT）必須關 Editor + 完整 Rebuild**（見專案 `CLAUDE.md`）。S1、S2、S3、S4 都會動到標頭。每次 Build 須 0 錯誤 0 警告，並依專案規定重新打包 Standalone。

## 五、未確認事項

1. ~~MP 類型數量~~ ✅ 已決定 18 種，且 `plan-ability-system.md` §5／§11、`plan-roadmap.md`、設定文件「技能」頁的 12 種已改為 18 種。「MP 欄位同時承受 3 種（特殊 5 種）」的上限在 18 種下維持不變。設定文件「世界」頁的「12MP天賦」、「第十二種能量」兩句與 `plan-w6-mp-multitype.md` 比較表的「12 種」是舊世界觀遺留，已保留原文並加註「以 18 種為主」。
2. ~~元素 ID 型別~~ ✅ 已決定 `FName`。
3. `FSpellGlobalState` 的生命週期由誰持有（GameInstance subsystem？每個施法者？）。
4. 是否要在拆分完成後，把 `AbilitySystem` 搬成獨立 git repo（子模組／Plugin 版本）。第二個遊戲出現後再決定較合理。
5. 本次只檢查依賴方向、include 與介面，**未逐行審查 `ExecutionLoop.cpp` 的 1114 行**，可能還有未發現的世界假設（例如 `AnchorAction`／`RollbackAction` 的語意）。

## 六、不在本計畫範圍

- 換引擎（Godot／Unity）的重新實作。
- 設計文件中尚未實作的刻印（法則、碰撞結算等）。
- 遊戲玩法的最小版本設計。
