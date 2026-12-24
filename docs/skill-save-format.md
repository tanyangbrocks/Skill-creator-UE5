# 技能存檔格式（積木樹 JSON）

*建立：2026-12-22 ｜ 對應拆分計畫 S8（`docs/plan-skill-module-split.md`）｜ 目前格式版本：`FormatVersion = 1`*

技能的積木樹存在 `FSpellArray.BlocksJson`（字串），內容是 `FBlockTreeSaveData` 經 `FJsonObjectConverter` 轉成的 JSON。
讀寫程式：`AbilitySystem/Private/FBlockNodeSaveData.cpp`（轉換）、`SkillCreatorRuntime/Private/SpellSaveSystem.cpp`（存讀檔）。

## 結構

```
FBlockTreeSaveData
├─ FormatVersion : int32        格式版本（舊存檔沒有此欄位，讀入視為 1）
├─ Roots         : int32[]      根節點在 Pool 的索引
└─ Pool          : FBlockNodeSaveData[]   所有節點攤平存放
     ├─ TypeOrdinal      : uint8          EBlockType 的序號（見下表）
     ├─ ParamsSerialized : {FName: "結構路徑|ExportText"}   積木參數
     ├─ ThenBranch / ElseBranch / LoopBody : int32[]       子節點在 Pool 的索引
```

`ParamsSerialized` 的值是 `<UScriptStruct 路徑>|<ExportText 文字>`，例如 `/Script/AbilitySystem.WaitArgs|(...)`。

## 相容性規則（改程式前必讀）

| 項目 | 規則 | 原因 |
|------|------|------|
| `EBlockType` 順序 | **只能在尾端追加**；不可插入、刪除、調整順序 | 存檔記的是序號；順序一變，舊技能的積木會變成別種積木 |
| `EBlockType` 名稱 | 可改名 | 存檔不記名稱 |
| 參數結構（`F…Args`）的**結構名** | **不可直接改名** | 存檔記結構路徑；載入時找不到結構會**略過該參數**（`FBlockNodeSaveData.cpp` 的 `if (!SS) continue;`），積木的參數會無聲消失 |
| 參數結構的**欄位名** | **不可直接改名** | `ImportText` 找不到欄位會忽略該值，欄位變回預設值 |
| 參數結構新增欄位 | 可以 | 舊存檔缺欄位時維持預設值 |
| 參數結構所屬模組 | 不可搬到別的模組 | 路徑含模組名（`/Script/AbilitySystem.…`） |
| `EOpCode`（指令碼） | 可改名、可調整 | 指令由編譯器即時產生，不寫進存檔 |
| `FEngraveData.Element` | 值為元素 ID 字串（`Fire`、`Ice`…），`None`＝無元素 | 元素已由列舉改為 `FName`，字串值與舊列舉項目同名，舊存檔直接相容 |

**`FSpellArray::GraphDocJson`（2026-12-23 新增）**：新模型（節點圖＋刻印內容，`FSpellGraphDocSaveData`）的 JSON 字串。空字串＝舊模型，舊存檔沒有此欄位，讀入視為空。目前只是存放處，編譯與施放尚未讀取它。

需要改名或搬移結構時，必須同時做**遷移**：提高 `CurrentFormatVersion`，並在 `FBlockTreeSaveData::BuildNode` 讀入時，依 `FormatVersion` 把舊結構路徑／舊欄位名轉成新的。
目前已知待遷移項目：`FApplyGasEffectArgs`（欄位 `StatusTagLeaf`）計畫改為 `FApplyStatusArgs`（欄位 `StatusId`），尚未執行。

## 升版流程

1. `CurrentFormatVersion` +1（`FBlockNodeSaveData.h`）。
2. 在 `BuildNode` / `ToBlocks` 加上針對舊版本的轉換（依 `Data.FormatVersion` 判斷）。
3. 在本文件「版本紀錄」追加一列。
4. 用一份舊版本存下的技能讀入，確認積木與參數都還原。

## 版本紀錄

| 版本 | 日期 | 變更 |
|------|------|------|
| 1 | 2026-12-22 | 加入 `FormatVersion` 欄位；格式本身與拆分前相同 |

## `EBlockType` 序號表（目前 104 個）

> 本表由 `BlockType.h` 的宣告順序產生，以原始碼為準；追加新值後請重新核對。

| 序號 | 名稱 |
|------|------|
| 0 | `If` |
| 1 | `Evaluate` |
| 2 | `RepeatN` |
| 3 | `RepeatWhile` |
| 4 | `ForEachNearby` |
| 5 | `Wait` |
| 6 | `Sleep` |
| 7 | `Die` |
| 8 | `RandomChoice` |
| 9 | `SequentialGate` |
| 10 | `RisingEdge` |
| 11 | `FallingEdge` |
| 12 | `AlternateTrigger` |
| 13 | `SinglePulse` |
| 14 | `Discard` |
| 15 | `EffectLabel` |
| 16 | `OnEffectStart` |
| 17 | `OnEffectEnd` |
| 18 | `InvokeSpell` |
| 19 | `InvokeTotem` |
| 20 | `TotemDone` |
| 21 | `TotemHit` |
| 22 | `TotemFizzle` |
| 23 | `SetActivationInstant` |
| 24 | `SetActivationDeclare` |
| 25 | `SetActivationSustained` |
| 26 | `SetVar` |
| 27 | `GetVar` |
| 28 | `Compare` |
| 29 | `SetVarBool` |
| 30 | `GetVarBool` |
| 31 | `ListCreate` |
| 32 | `ListAppend` |
| 33 | `ListPop` |
| 34 | `ListDequeue` |
| 35 | `ListGet` |
| 36 | `ListSet` |
| 37 | `ListLength` |
| 38 | `ListContains` |
| 39 | `ListRemoveAt` |
| 40 | `ListClear` |
| 41 | `TaskCounterSet` |
| 42 | `TaskCounterAdd` |
| 43 | `TaskCounterGet` |
| 44 | `TaskCounterOnReach` |
| 45 | `TaskCounterReset` |
| 46 | `QueryNear` |
| 47 | `QueryNearest` |
| 48 | `GetEntityProp` |
| 49 | `SetEntityProp` |
| 50 | `Broadcast` |
| 51 | `BroadcastAndWait` |
| 52 | `OnReceive` |
| 53 | `LoopcastIndex` |
| 54 | `SuccessCount` |
| 55 | `GetBattleStat` |
| 56 | `GetComboCount` |
| 57 | `VecMake` |
| 58 | `VecGetComp` |
| 59 | `VecAdd` |
| 60 | `VecSub` |
| 61 | `VecScale` |
| 62 | `VecNegate` |
| 63 | `VecNorm` |
| 64 | `VecLength` |
| 65 | `VecDot` |
| 66 | `VecCross` |
| 67 | `VecFromEntity` |
| 68 | `Raycast` |
| 69 | `FocalPoint` |
| 70 | `DetectProjectile` |
| 71 | `DetectAttack` |
| 72 | `DetectHitReceived` |
| 73 | `DetectHpThreshold` |
| 74 | `DetectMpThreshold` |
| 75 | `DetectEntityEnter` |
| 76 | `DetectStatusChange` |
| 77 | `EndOfChain` |
| 78 | `DamageShield` |
| 79 | `DeathGuard` |
| 80 | `Anchor` |
| 81 | `Rollback` |
| 82 | `Totem` |
| 83 | `Engraving` |
| 84 | `ApplyStatus` |
| 85 | `ReadPlayerStat` |
| 86 | `ReadTookDamage` |
| 87 | `MathOp` |
| 88 | `MoveSelfTo` |
| 89 | `EntityStore` |
| 90 | `EntityNearest` |
| 91 | `GetEntityPropOf` |
| 92 | `StoreEntityPropOf` |
| 93 | `VecFromEntityVar` |
| 94 | `ChoiceGate` |
| 95 | `EdgeIf` |
| 96 | `PassiveLoop` |
| 97 | `SpendMp` |
| 98 | `EntitySelf` |
| 99 | `QueryProjectileCount` |
| 100 | `ReadStatusEvent` |
| 101 | `VecFacingFromEntityVar` |
| 102 | `LoopBreak` |
| 103 | `LoopContinue` |

## 參數結構（寫進存檔的 `F…Args`）

以下結構定義於 `Instruction.h`，其路徑與欄位名會出現在存檔中，適用上面的相容性規則：

- `FAlternateJumpArgs`
- `FApplyGasEffectArgs`
- `FBroadcastArgs`
- `FConditionArgs`
- `FEdgeArgs`
- `FEngravingBlockArgs`
- `FEntityPropArgs`
- `FForEachStepArgs`
- `FGetFocalPointArgs`
- `FInvokeSpellArgs`
- `FInvokeTotemArgs`
- `FJumpArgs`
- `FJumpIfArgs`
- `FListArgs`
- `FQueryArgs`
- `FRandomJumpArgs`
- `FRaycastArgs`
- `FReadStatArgs`
- `FRegisterFilterArgs`
- `FRepeatPushArgs`
- `FRepeatStepArgs`
- `FSetActivationModeArgs`
- `FSetVarArgs`
- `FSleepArgs`
- `FSnapshotArgs`
- `FStoreCompareArgs`
- `FTaskCounterArgs`
- `FTotemBlockArgs`
- `FVecBinopArgs`
- `FVecFromEntityArgs`
- `FVecMakeArgs`
- `FVecScaleArgs`
- `FVecUnopArgs`
- `FWaitArgs`
- `FLoopBreakArgs`
- `FStatusEventArgs`
- `FWaitConditionArgs`
- `FWhileArgs`

## 節點圖存檔格式（`FSpellGraphSaveData`，2026-12-23 新增）

節點圖（`FSpellGraph`，docs/plan-skill-node-graph.md）有自己的存檔結構，**版本與 `FBlockTreeSaveData` 各自獨立**（目前 `FSpellGraphSaveData::CurrentFormatVersion = 1`）。相容規則與本文件上面相同：

- 列舉以序號存檔，**只能在尾端追加**：`ESpellForm`（即時／宣告／被動）、`EGraphNodeKind`、`EStructureKind`、`EIfTrigger`、`ERepeatMode`、`EBranchMode`。（計畫中會追加 `EStructureKind::Choice`、`EStructureKind::Require`。）
- `FSpellGraphSaveData`、`FGraphNodeSave`、`FGraphLinkSave` 的欄位名稱不可更名。
- 還原時拒絕：版本較新或小於 1、序號超出範圍、節點 Id 重複或非正數。連線指向不存在的節點不拒絕，交給 `FSpellGraph::Validate` 回報。
- 轉換成積木樹後的 `FBlockNode`（含 `Arms`、`SourceNodeId`）與編譯後的 `FInstruction` 都是暫時的，不寫進存檔；`FBlockTreeSaveData` 因此不存 `Arms` 與 `SourceNodeId`。
- 「執行」節點的內容（過渡用的 `FGraphPayload`）目前不在此格式內；刻印完成後以新欄位追加並升版。
