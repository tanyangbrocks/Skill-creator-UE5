# 技能系統拆分記錄（遊戲本體 ⇄ 獨立技能系統）

*建立：2026-12-22 ｜ 拆分基準：`Skill-creator-UE5` `main` @ `dcacff4` ｜ 狀態：**拆分尚未執行，本表為「預定對應」***

## 用途

技能系統拆出去之後會各自演進。這份記錄讓你之後把改動帶回遊戲本體（或反過來）時，
知道「當初哪個東西對應哪個東西」。

- **同一份檔案在兩邊各存一份**：遊戲本體 `docs/split-record-skill-system.md`，以及拆分出的技能系統專案的同名檔案。
- 拆分完成前，以遊戲本體這份為準；拆分完成後，兩邊每次改動都要同步更新「第六節 分離後變更紀錄」。
- 「預定對應」會隨實際拆分調整，執行時請同步改表並把狀態改成「已拆」。
- 搭配閱讀：`docs/plan-skill-module-split.md`（為什麼這樣拆、執行順序）。

名詞：

| 名詞 | 意思 |
|------|------|
| 遊戲本體 | 現在的 `Skill-creator-UE5` 專案（世界、角色、物品、元素反應都在這） |
| 技能核心 | 拆出去的技能系統，對應現在的 `Plugins/AbilitySystem` |
| 適配層 | 遊戲本體裡把世界／角色接上技能核心的程式，現為 `USpellCaster.cpp` |

---

## 一、檔案對應

路徑縮寫：`AS` = `Plugins/AbilitySystem/Source/AbilitySystem`，`RT` = `Source/SkillCreatorRuntime`，`CORE` = `Source/SkillCreatorCore`。

### 1-A　隨技能核心帶走（拆分後原樣存在於技能核心）

| 現在位置 | 內容 | 拆分時的改動 |
|----------|------|--------------|
| `AS/Public/FBlockNode.h` | 積木節點（編輯期） | 無 |
| `AS/Public/BlockType.h` | `EBlockType`（積木種類） | 無（積木型別已叫 `ApplyStatus`，`BlockType.h:137`） |
| `AS/Public/OpCode.h` | `EOpCode`（指令碼） | `ApplyGasEffect`（`:97`）改名 `ApplyStatus`（S3） |
| `AS/Public/Instruction.h` | `FInstruction` 與各 Args | `FApplyGasEffectArgs`（`:407`）改名（S3）；`FRaycastArgs` 等若含座標型別需檢查（S1） |
| `AS/Private/SpellCompiler.cpp`、`Public/SpellCompiler.h` | 積木 → 指令 | `SpellCompiler.cpp:281-286` 的 `ApplyStatus → ApplyGasEffect` 對應改為 `ApplyStatus → ApplyStatus`（S3） |
| `AS/Private/ExecutionLoop.cpp`、`Public/ExecutionLoop.h` | 指令執行（1114 行） | S1 座標、S3 改名、S5 全域狀態 |
| `AS/Private/ExecutionContext.cpp`、`Public/ExecutionContext.h` | 單次施放的執行狀態與注入點 | S1、S3、S5 |
| `AS/Private/SpellRunner.cpp`、`Public/SpellRunner.h` | 跨幀執行容器 | S1（`OnEntityMove`） |
| `AS/Public/SafetyGuard.h` | 執行安全上限 | 無 |
| `AS/Public/SpellArray.h` | 技能資料、刻印欄位 | S2：元素欄位改 `FName` |
| `AS/Public/SpellGroup.h`、`SpellLoadout.h` | 技能方案／整構 | 無 |
| `AS/Public/SpellSlotSync.h` | 技能槽同步、能力點計算入口 | 無 |
| `AS/Public/AbilityPointCalculator.h` | 能力點與縮放公式 | S4：發動類型係數改可覆寫 |
| `AS/Private/FBlockNodeSaveData.cpp`、`Public/FBlockNodeSaveData.h` | 積木樹 JSON 存檔格式 | S8：加 `FormatVersion` |
| `AS/Public/ManaType.h`、`ManaSlot.h` | MP 類型／槽位資料結構 | 無 |
| `AS/Public/ManaTypeRegistry.h` + `Private/ManaTypeRegistry.cpp` | MP 類型登錄表**介面與機制** | S4：內容見 1-B |
| `AS/Public/TotemLibrary.h` + `Private/TotemLibrary.cpp` | 圖騰／刻印資料表**介面與機制** | S4：內容見 1-B |
| `AS/Private/AbilitySystemModule.cpp`、`AbilitySystem.Build.cs`、`AbilitySystem.uplugin` | 模組宣告 | 依賴縮減，見第四節 |
| `AS/Private/Tests/AbilitySystemTests.cpp` | 14 個自動化測試 | 隨核心帶走，拆分前後各跑一次 |

### 1-B　搬到遊戲本體（核心只留介面）

| 現在位置 | 拆分後位置（預定） | 原因 |
|----------|--------------------|------|
| `AS/Public/UGasEffectRegistry.h`、`Private/UGasEffectRegistry.cpp` | `RT/` 下新檔（路徑待定） | GAS 狀態註冊表，含 24 個寫死狀態與 `/Game/Abilities/GE_*` 路徑（S3） |
| `ManaTypeRegistry.cpp` 建構子內的 **18 種 MP 類型登錄** | 遊戲端啟動時呼叫 `Register()`（路徑待定） | 遊戲內容（S4）。**18 種為準** |
| `TotemLibrary.cpp` 內的**圖騰與刻印資料** | 遊戲端啟動時註冊，或改為 DataTable／JSON（路徑待定） | 遊戲內容（S4） |

### 1-C　留在遊戲本體（技能核心不帶走）

| 位置 | 內容 |
|------|------|
| `RT/Private/USpellCaster.cpp`、`RT/Public/USpellCaster.h` | **適配層**：把世界、角色接成技能核心的注入函式（1012–1158 行） |
| `RT/Public/SpellSaveSystem.h` 與其實作 | 技能存讀檔（呼叫核心的 JSON 格式） |
| `CORE/Public/GridPos.h` | 格座標（S1 之後技能核心不再引用） |
| `CORE/Public/ElementType.h`、`ElementalReactionTable.h`、`CORE/Private/ElementalReactionTable.cpp` | 元素列舉與反應表（S2 之後技能核心不再引用） |
| `CORE/` 其餘（物品、種族、材質、世界、ActionBus 等） | 遊戲內容 |
| `Plugins/VoxelWorld/`、`Plugins/NPCBrain/` | 世界與 NPC |

### 1-D　獨立成編輯器套件

| 現在位置 | 拆分後 |
|----------|--------|
| `Plugins/SkillCreatorUI/`（`SBlockEditorWidget`、`UBlockEdGraph*` 等） | 獨立的 Editor-only plugin，依賴技能核心；不進技能核心（S7） |

---

## 二、符號對應（改名／改型別）

「舊」是現在程式碼裡的寫法，「新」是拆分後預定寫法。回併時，兩邊程式碼若出現其中一邊，用這張表換成另一邊。

| 編號 | 舊 | 新 | 位置（舊） |
|------|----|----|------------|
| S1 | `FGridPos`（實體位置） | `FVector` | `ExecutionContext.h:24`（`FEntityInfo.Position`） |
| S1 | `FGridPos HitPos` | `FVector HitPos` | `ExecutionContext.h:39`（`FRaycastResult`） |
| S1 | `int32 MatId` | `int32 HitKind` | `ExecutionContext.h:40`（`FRaycastResult`） |
| S1 | 積木變數名 `<向量名>.mat` | `<向量名>.kind` | `ExecutionLoop.cpp:940`（Raycast）；**舊存檔需讀入時轉換** |
| S1 | `RaycastQuery(FGridPos Start, FVector Dir, float Dist)` | `RaycastQuery(FVector Start, FVector Dir, float Dist)` | `ExecutionContext.h:69` |
| S1 | `TFunction<FGridPos()> FocalPointQuery` | `TFunction<FVector()> FocalPointQuery` | `ExecutionContext.h:70` |
| S1 | `FGridPos PendingEntityMovePos` | `FVector PendingEntityMovePos` | `ExecutionContext.h:94` |
| S1 | `TOptional<FGridPos> FixedOrigin` | `TOptional<FVector> FixedOrigin` | `ExecutionContext.h:127` |
| S1 | `OnEntityMove(int32, FGridPos)` | `OnEntityMove(int32, FVector)` | `SpellRunner.h:40` |
| S1 | 向量 ↔ 格座標轉換 | 轉換移到適配層 | 新增於 `USpellCaster.cpp:83`、`:1035`、`:1047` 附近 |
| S2 | `ESkillElementType Element` | `FName ElementId`（`None` = 空名） | `SpellArray.h:111` |
| S2 | `ESkillElementType PrimaryElement()` | `FName PrimaryElement()` | `SpellArray.h:233-240` |
| S2 | `ESET` 列舉用法 | `FName` 常數（遊戲端定義名稱） | `TotemLibrary.cpp:3,71` |
| S3 | `EOpCode::ApplyGasEffect` | `EOpCode::ApplyStatus` | `OpCode.h:97`；處理於 `ExecutionLoop.cpp:1094` |
| S3 | `FApplyGasEffectArgs`（含欄位 `StatusTagLeaf`） | `FApplyStatusArgs`（欄位 `StatusId`） | `Instruction.h:407` |
| S3 | `EBlockType::ApplyStatus` | **不變**（已是通用名稱） | `BlockType.h:137` |
| S3 | `ApplyGasEffectFn(FName StatusTagLeaf, float Level, int32 EntityId)` | `ApplyStatusFn(FName StatusId, float Level, int32 EntityId)`，簽名同 | `ExecutionContext.h:84` |
| S3 | `UGasEffectRegistry` | 遊戲端自有註冊表 | 見 1-B |
| S5 | `FExecutionContext::GlobalVars` 等 5 個 `static` 成員 | `FSpellGlobalState`（由遊戲端持有並注入） | `ExecutionContext.h:110-114` |
| S5 | `static TSet<FName> GEventBusSignals` | 收進適配層／全域狀態 | `USpellCaster.cpp:38` |

> 提醒：改 `.h` 內的 `UENUM／USTRUCT／UPROPERTY` 必須關 Editor 完整 Rebuild（見 `CLAUDE.md`）。

---

## 三、遊戲端必須提供的東西（技能核心的「合約」）

換一個遊戲使用技能核心時，遊戲端要實作下面這些。左欄是現在的名稱；有「→」的是拆分後的新名稱／新簽名。

### 3-A　注入到 `FExecutionContext` 的 14 個函式（`ExecutionContext.h:68-84`）

| 現在名稱 | 簽名（拆分後） | 說明 |
|----------|----------------|------|
| `EntityQuery` | `TArray<FEntityInfo>(float Radius)` | 取得半徑內實體；`FEntityInfo.Position` → `FVector` |
| `RaycastQuery` | `FRaycastResult(FVector Start, FVector Dir, float Dist)` | 射線；結果含 `HitPos`、`HitKind`、`bHit` |
| `FocalPointQuery` | `FVector()` | 焦點位置 |
| `PlayerStatsQuery` | `float(FName Key)` | 施法者數值 |
| `HasSignalFn` | `bool(FName Signal)` | 訊號是否存在 |
| `BroadcastFn` | `void(FName Signal)` | 發送訊號 |
| `BattleStatFn` | `float(FName StatKey)` | 戰鬥統計 |
| `TookDamageThisTickFn` | `bool()` | 本幀是否受傷 |
| `AnchorAction` | `void(int32 Radius)` | 設錨點（時間回溯用） |
| `RollbackAction` | `void()` | 回溯到錨點 |
| `SetActivationModeFn` | `void(int32 Mode)` | 切換發動類型 |
| `RegisterFilterFn` | `void(FName FilterType, FName Mode, bool bOneShot, float Threshold, float CapValue)` | 註冊篩選規則 |
| `InvokeTotemFn` | `void(FExecutionContext&, FName TotemName)` | 呼叫圖騰 |
| `ApplyGasEffectFn` → `ApplyStatusFn` | `void(FName StatusId, float Level, int32 EntityId)` | 套用狀態；`EntityId == -1` 為施法者 |

### 3-B　`FSpellRunner` 的 5 個回呼（`SpellRunner.h:36-42`）

| 名稱 | 簽名（拆分後） |
|------|----------------|
| `OnMpRefund` | `void(float MpToRefund)` |
| `OnInvokeTotem` | `void(FExecutionContext&, FName TotemName)` |
| `OnEntityDamage` | `void(int32 EntityId, float Damage)` |
| `OnEntityMove` | `void(int32 EntityId, FVector NewPos)` |
| `OnBuildComboContext` | `TUniquePtr<FExecutionContext>(FName SpellName)` |

### 3-C　遊戲端還需要提供的資料

| 項目 | 現況 | 拆分後 |
|------|------|--------|
| MP 類型 | `ManaTypeRegistry.cpp` 寫死 18 種 | 遊戲端 `Register()`，**18 種** |
| 圖騰／刻印資料 | `TotemLibrary.cpp` 寫死 | 遊戲端註冊 |
| 元素 ID 名稱 | `ESkillElementType` 列舉 | 遊戲端自行定義 `FName` 清單與反應規則 |
| 狀態 ID 清單與效果 | `UGasEffectRegistry`（24 種） | 遊戲端自行定義 |

---

## 四、模組依賴對應

| 項目 | 現在（`AbilitySystem.Build.cs`） | 拆分後（預定） |
|------|----------------------------------|----------------|
| `Core`、`CoreUObject`、`Engine` | ✔ | ✔ |
| `StructUtils` | ✔ | ✔ |
| `GameplayAbilities` | ✔ | ✘（S3 後移除） |
| `GameplayTasks` | ✔ | ✘（S3 後移除） |
| `GameplayTags` | ✔ | ✘（S2 用 `FName`，S3 後不再使用；確認無其他引用才移除） |
| `SkillCreatorCore` | ✔（實際只引用 `GridPos.h`、`ElementType.h`） | ✘（S1、S2 後移除） |

`SkillCreatorUI` 依賴 `GraphEditor`、`UnrealEd`、`EditorStyle`、`ToolMenus`、`Slate`、`SlateCore`，拆分後仍依賴技能核心與這些 Editor 模組，不併入核心。

---

## 五、拆分執行狀態

| 編號 | 項目 | 狀態 |
|------|------|------|
| S9 | 基準：現有 14 個測試通過 | 未執行（使用者決定先不從 UE5 專案測試，拆分完成前再跑） |
| S3 | GAS 移到遊戲端 | 未開始 |
| S2 | 元素改 `FName` | 未開始 |
| S1 | 座標改 `FVector` | 未開始 |
| S4 | MP／圖騰內容資料移出 | 未開始 |
| S6 | 適配層整理 | 未開始 |
| S5 | 全域狀態 | 未開始 |
| S7、S8 | 編輯器套件、存檔版本 | 未開始 |

---

## 六、分離後變更紀錄

> 拆分完成後，技能核心與遊戲本體各自改動時，在這裡追加一列。兩邊的這份檔案要保持一致。
> 「回併狀態」填：`待回併` / `已回併到遊戲本體` / `已回併到技能核心` / `不需回併`。

| 日期 | 改動所在 | 改動內容 | 技能核心位置 | 遊戲本體對應位置 | 回併狀態 |
|------|----------|----------|--------------|------------------|----------|
| — | — | （尚無） | — | — | — |

## 七、回併檢查清單

把一邊的改動帶到另一邊時，依序確認：

1. 到第一、二節查對應：這個檔案／符號在另一邊叫什麼、在哪。
2. 這個改動有沒有動到第三節的「合約」（注入函式、回呼、遊戲端資料）？有的話兩邊都要改。
3. 有沒有改到存檔格式（`FBlockNodeSaveData`、`BlocksJson`）？有的話要升 `FormatVersion` 並處理舊存檔。
4. 有沒有動 `.h` 的反射巨集？有的話兩邊都要關 Editor 完整 Rebuild。
5. 跑技能核心的 14 個測試，再跑遊戲本體的 Build（0 錯誤 0 警告）。
6. 在第六節追加一列。
