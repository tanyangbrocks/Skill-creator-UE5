# 元素與狀態獨立計畫

*建立：2026-12-22 ｜ 狀態：**盤點完成，尚未動工**（等使用者決定 §六 的待決定事項，且 S9 驗證完成）｜ 上層：`docs/plan-skill-module-split.md` ｜ 同系列：`docs/plan-skill-ui-split.md`*

## 一、目標

把「元素」和「狀態」從遊戲本體整理成可獨立重用的兩個模組，與已拆出的技能核心（`AbilitySystem`）一樣遵守「機制與內容分離」：
模組提供機制，遊戲決定有哪些元素、哪些狀態、對世界造成什麼影響。

> 盤點方法：搜尋 `#include` 與型別名稱、讀標頭。未逐行審查；動工前每個檔案需開啟確認。
> 全部數字取自 2026-12-22 的 `claude/skill-module-split-plan` 分支。

## 二、現況盤點

### 元素

| 項目 | 位置 | 行數 | 說明 |
|---|---|---:|---|
| 元素列舉 `ESkillElementType`（11 種＋None） | `SkillCreatorCore/ElementType.h` | 63 | 另有 S2 新增的 `SkillElement::ToId/FromId`（FName ↔ 列舉轉換） |
| 反應表 `FElementalReactionTable` | `SkillCreatorCore/ElementalReactionTable.h/.cpp` | 21＋64 | 靜態查表，22 條反應；結果以工廠函式產生 `FElementalStatusEffect` |
| 元素狀態效果 `FElementalStatusEffect`（含濕、感電等） | `SkillCreatorCore/ElementalStatusEffect.h` | 104 | 純 C++ |
| 被作用對象介面 `IElementalTarget` | `SkillCreatorCore/IElementalTarget.h` | 24 | 簽名含 `ESkillElementType`、`FCharacterStats` |
| 光環元件 `UElementalAuraComponent` | `SkillCreatorRuntime` | 84＋222 | 掛在角色身上，管理光環並觸發反應 |
| 11 個元素刻印（`elem_*`） | `AbilitySystem/TotemLibrary.cpp` | — | 技能核心內，名稱以 `FName` 寫死 |

**`ESkillElementType` 被 28 個檔案使用**：`SkillCreatorCore` 7、`SkillCreatorRuntime` 15、`VoxelWorld` 6（`MaterialRegistry`、`TileWorld3D`、`AVoxelWorldActor` 等）；`AbilitySystem`、`NPCBrain`、`SkillCreatorUI` 為 0。
也就是說元素列舉已滲入物品（`ItemData.h`）、角色數值（`CharacterStats.h`）、快照（`SnapshotTypes.h`）與世界材質。

### 狀態：三套機制並存

| 機制 | 位置 | 規模 | 特色 |
|---|---|---|---|
| ① 元素狀態（`FElementalStatusEffect`） | `SkillCreatorCore` | 104 行 | 由元素反應產生，經 `UElementalAuraComponent` 管理 |
| ② 異常狀態（`FAbnormalStatusEffect` 及子類） | 基底在 `SkillCreatorCore/SpecialStatusTypes.h`（87 行）；實作 `SkillCreatorRuntime/AbnormalStatusEffects.h`（387 行）；管理 `USpecialStatusComponent`（91＋366 行） | — | 純 C++；有疊層、持續時間、速度／防禦／攻擊修正、禁止施放等聚合數值；介面是 `IElementalTarget` |
| ③ GAS 效果資產（`UGameplayEffect`） | `SkillCreatorRuntime/UGasEffectRegistry`（34＋82 行） | 24 個名稱 | 載入 `/Game/Abilities/GE_<名稱>`；技能的「施加狀態」積木走這條；目前只支援對施法者自己（`USpellCaster.cpp:1145` 註記「ForEach 實體待 GAS-5.5」） |

另有 `ESpecialStatusCategory`（Elemental／Abnormal／Other）把前兩套視為同一個「特殊狀態」大類；
`UAbnormalStatusBarWidget`（44 行）是狀態列 UI。

⚠ **②與③的內容重疊**（例如窒息、麻痺、石化兩邊都有），且彼此不知道對方存在。獨立成模組前必須先決定誰留下，否則新模組內部仍是兩套。

### 與技能核心的接觸點

- 技能核心對元素：只有 `FEngraveData::Element`（`FName`）。
- 技能核心對狀態：「施加狀態」「狀態變化時」積木傳 `FName`；實際施加由遊戲端注入的 `ApplyStatusFn` 完成（`USpellCaster.cpp:1133`）。
- 編輯器 UI（`BlockUIDescriptor`）直接引用 `UGasEffectRegistry::GetAllStatusLeaves()` 做下拉；UI 獨立時要改成由遊戲註冊清單（已記入 `plan-skill-ui-split.md`）。

## 三、建議的邊界

```
技能核心（AbilitySystem）   只認元素 / 狀態的名稱（FName）；不依賴下面兩者
        │
        ├── 狀態模組（StatusSystem）
        │     資料：狀態定義（Id、顯示名、極性、可否疊層、持續、數值修正、封鎖旗標）
        │     機制：登錄表、施加／移除／查詢介面（IStatusHost）、疊層與計時
        │     實作：「C++ 狀態」與「GAS 效果」都只是 IStatusHost 的後端之一
        │
        └── 元素模組（ElementSystem）
              資料：元素登錄表（Id、顯示名、顏色）
              機制：反應規則表（A＋B → 結果）、光環邏輯
              輸出：「發生了反應 X」；結果用狀態 Id 指向狀態模組，對世界的影響由遊戲端接
遊戲端                      註冊有哪些元素與狀態；實作 IElementalTarget；決定對世界的影響
```

原則：
- 元素依賴狀態（反應的結果是施加狀態），狀態不依賴元素。
- 世界影響（CA 地形反應等）不放進任一模組，與先前「元素反應對世界的影響不放技能模組」的決定一致。
- 模組間只傳 `FName` Id，不傳列舉，以便遊戲自訂元素與狀態。

## 四、步驟（動工順序）

| 步驟 | 內容 | 風險 |
|---|---|---|
| E0 | 前置：S9 通過；§六 決定完成 | — |
| E1 | **狀態兩套合一的決策與盤點**：逐一列出 ②③的狀態（對照表：Id、行為、哪邊較完整），決定保留的實作 | 中：涉及遊戲行為取捨 |
| E2 | 定義狀態介面（`IStatusHost`）與資料結構；把 ③ 的 GAS 路徑包成其中一個後端；`USpellCaster` 的 `ApplyStatusFn` 改走介面 | 中 |
| E3 | 狀態模組成形：搬 `SpecialStatusTypes.h`、`AbnormalStatusEffects`、`USpecialStatusComponent`、`UGasEffectRegistry`；狀態清單改為遊戲註冊；`BlockUIDescriptor` 的下拉改讀註冊表 | 高：`.h` 與 UCLASS 搬模組 |
| E4 | 元素登錄表：新增以 `FName` 為鍵的元素註冊；先與列舉並存（轉換函式 `SkillElement::ToId/FromId` 繼續使用） | 低 |
| E5 | 反應表資料化：`FElementalReactionTable` 改查登錄的元素 Id，結果指向狀態 Id；11 個元素刻印改由遊戲端 `RegisterEngraving` 追加（或維持核心內建，視 §六 決定） | 中 |
| E6 | 逐步把 28 個檔案的 `ESkillElementType` 改成 Id（或保留列舉當遊戲端別名）；`VoxelWorld` 的 6 個檔案需評估是否要依賴元素模組 | **高**：改面最大，建議最後做或不做 |
| E7 | 在 `split-record-skill-system.md` 補元素與狀態的對應表 | 低 |

**存檔相容**：技能存檔裡的元素是字串（`"Fire"` 等），狀態是 `FApplyGasEffectArgs.StatusTagLeaf`（見 `docs/skill-save-format.md`）。
Id 字串不可更動；若要改名需存檔遷移。角色／世界存檔是否含 `ESkillElementType` 數值，動工前需另查（`CharacterSaveData`、`WorldSaveData`）。

## 五、風險

- 列舉 → Id 的替換面廣（28 個檔案，含世界與物品），且每次改 `.h` 都須關 Editor 完整 Rebuild。可行的折衷：**列舉保留在遊戲端當便利型別，模組邊界只用 Id**（S2 已為技能核心這樣做）。
- 狀態合一會改變遊戲行為，需實機測試；不是純重構。
- 目前所有拆分（S1~S8）只經過一次電腦實測；本計畫不應在更多驗證前動工。

## 六、待決定事項（請使用者決定）

1. **模組要自帶預設內容，還是只提供機制？** 技能核心的圖騰與刻印已決定「內建預設、遊戲可追加」；元素（火、水…）與狀態（燃燒、凍結…）是否照同一原則，或完全由遊戲註冊？
2. **狀態兩套（C++ 狀態類別 vs GAS 效果資產）保留哪一套？** 或兩者並存、由 `IStatusHost` 包裝？（這是 E1 的前提。）
3. **元素列舉要不要整個換成 Id？** 或採折衷：模組邊界用 Id，遊戲內部保留列舉。
4. **11 個元素刻印**（目前在技能核心）要移到遊戲端，還是維持內建？
5. **獨立成一個還是兩個 plugin？** 元素依賴狀態，也可以先合為一個「狀態與元素」plugin、內部分開。

## 七、限制

- 尚未驗證，所有結論來自靜態閱讀。
- `ElementalStatusEffect.h`、`AbnormalStatusEffects.h`、`UElementalAuraComponent.cpp` 只讀了介面與開頭，行為細節（疊層規則、反應結果）待 E1 逐一確認。
