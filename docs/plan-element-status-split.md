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
| D1~D3 | 資料化（見第七節），可與 E4、E5、E3 併做 | 中 |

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

## 七、資料化（把「清單與數字」從程式碼移到資料）

*2026-12-22 盤點。討論結論：專案目前幾乎沒有資料表，內容大多寫死在 C++；但其中有一部分本質上是純資料，只是被寫成程式碼的形式。*

### 現況

| 內容 | 位置 | 形式 | 本質 |
|---|---|---|---|
| 元素清單（11 種） | `ElementType.h` | 列舉 | 資料 |
| 元素反應（22 條，A＋B 等於 B＋A） | `ElementalReactionTable.cpp` | 程式碼中的查表，結果指向 C++ 效果類別 | 資料（對照表）＋指向行為 |
| 元素狀態、異常狀態的效果 | `ElementalStatusEffect.h`、`AbnormalStatusEffects.h` | 每種狀態一個 C++ 類別 | 行為，但其中的數值（持續時間、倍率、速度懲罰等）是資料 |
| 角色數值（約 40 種） | `CharacterStats.h` | 結構欄位 | 資料（欄位清單） |
| 物品、配方、種族 | `ItemRegistry`、`RecipeRegistry`、`RaceRegistry`（約 500 行） | 程式碼登錄 | 資料 |
| 圖騰、刻印、MP 類型 | `TotemLibrary.cpp`、`SkillCreatorSkillContent.cpp` | 程式碼登錄 | 資料 |
| 方塊材質 | `Content/Data/DA_TileMaterialRegistry.uasset` | **資料資產（唯一已資料化的）** | 資料 |
| 狀態的 GAS 版本 | `UGasEffectRegistry` 列名稱，效果在 `GE_<名稱>.uasset` | 名稱在程式、效果在資產 | 混合 |

### 原則：結構留在程式，組合放進資料

- **程式提供「行為積木」**：降低速度、持續傷害、禁止施放、禁止使用 MP、增減防禦／攻擊／受傷倍率等（即 `FAbnormalStatusEffect` 已有的聚合數值函式：速度懲罰、無法行動、無法施放、傷害加成、防禦懲罰、攻擊懲罰……）。
- **資料決定組合與數值**：每個狀態由哪幾種行為組成、各用什麼數值、持續多久、能否疊層，寫在資料表。新增一個「由既有行為組成」的狀態只要填一列，不必寫程式。
- **真正特殊的行為**（例如感電的連鎖）仍寫成程式，資料表以「行為 Id」引用它。

### 建議的資料化對象（由易到難）

| 順序 | 對象 | 方式 | 難度 |
|---|---|---|---|
| D1 | 元素清單、顯示名稱、顏色 | 元素登錄表（接 E4）；來源可為 DataAsset | 低 |
| D2 | 元素反應對照（A＋B → 反應名稱＋狀態 Id＋世界效果 Id） | 資料表；`FElementalReactionTable` 改為讀表 | 中 |
| D3 | 狀態定義（Id、顯示名、極性、疊層、持續、聚合數值、封鎖旗標） | 資料表；`FAbnormalStatusEffect` 改由「資料驅動的通用狀態」承載，特殊行為留作子類 | 中高（牽動 E1 的兩套取捨） |
| D4 | 角色數值種類 | 暫不動：結構欄位有型別檢查與效能優勢，動它收益低 | — |
| D5 | 圖騰、刻印、MP 類型內容 | 已有登錄 API（S4）；日後可由資料檔載入 | 低，非急迫 |

### 要注意

- **資料來源格式**待決定：UE 的 `DataTable`（CSV／JSON 匯入）、`UDataAsset`，或自訂 JSON。DataTable 適合欄位固定的清單；巢狀結構（一個狀態含多個行為）用 DataAsset 或 JSON 較順。需考慮「模組要能獨立複製」，故資料格式不應綁死特定遊戲的 `/Game/...` 路徑。
- **參照用 `FName` Id**，與前面的邊界原則一致；存檔裡存的是 Id 字串，資料表改動不會破壞存檔，但**不可更動既有 Id**。
- **發現（2026-12-22 已確認）**：`UGasEffectRegistry` 載入的 24 個 `GE_<名稱>.uasset` 確實存在於使用者電腦的 `Content/Abilities/`（共約 152 KB，2026-06-27 建立），但**從未被 git 追蹤**（`git status` 顯示未追蹤；`.gitignore` 沒有排除它們），所以 repo 與雲端 session 都沒有。需由使用者在電腦端提交（建議提交到 `sandbox`）；在那之前，雲端無法檢視或驗證這些資產，「施加狀態」在沒有它們的環境不會作用。若決定狀態改走資料驅動（D3），此依賴會消失。
- **模組與資料的關係**：模組只提供「讀取與驗證資料的機制」＋少量預設資料；遊戲端提供自己的資料表。這對應第六節待決定事項 1（自帶預設內容或完全由遊戲註冊）。

### 新增待決定

6. 資料格式用哪一種（DataTable／DataAsset／JSON）？
7. 狀態是否走資料驅動（D3）？這會取代「兩套狀態保留哪一套」的問題，傾向合併成「資料驅動的通用狀態＋少數特殊行為子類」；GAS 版是否保留為其中一種後端待定。

## 八、限制

- 尚未驗證，所有結論來自靜態閱讀。
- `ElementalStatusEffect.h`、`AbnormalStatusEffects.h`、`UElementalAuraComponent.cpp` 只讀了介面與開頭，行為細節（疊層規則、反應結果）待 E1 逐一確認。
