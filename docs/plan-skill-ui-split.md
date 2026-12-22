# 技能系統 UI 拆分計畫

*建立：2026-12-22 ｜ 狀態：**盤點完成，尚未動工**（等 S9 在電腦 Build 驗證通過，且使用者決定下列「待決定事項」）｜ 上層計畫：`docs/plan-skill-module-split.md`（S7）｜ 對應記錄：`docs/split-record-skill-system.md`*

> **2026-12-22 更新**：使用者決定改用節點圖編輯器（見 `plan-skill-node-graph.md`）。因此**不搬移舊積木編輯器**，新編輯器直接建在獨立 plugin 內；舊編輯器保留作為版面與功能的參考，最後淘汰。本文的盤點（遊戲 ⇄ 編輯器介面、依賴、Content 引用）仍可作為新編輯器接入遊戲的依據。

## 一、為什麼要有這份計畫

`plan-skill-module-split.md` 的 S7 原本只決定「`AbilitySystem`（核心）與 `SkillCreatorUI`（編輯器）分開版本管理」；2026-12-22 已改為「核心可單獨複製、不另開 repo」，編輯器不在 S7 內。
但盤點後發現：**玩家實際用的遊戲內積木編輯器根本不在 `SkillCreatorUI`**，而是在遊戲本體 `SkillCreatorRuntime` 裡。
若只照 S7 做，別的遊戲拿到技能系統後仍然沒有可用的編輯器。

> 盤點方法：讀 `#include` 與關鍵字搜尋（遊戲類別、物品、世界、背包等）。這是「依賴盤點」，不是逐行審查；
> 動工前每個檔案仍須開啟確認。

## 二、現況：UI 在兩個地方

### A. `Plugins/SkillCreatorUI`（Editor 專用，舊版 Slate）

| 項目 | 內容 |
|---|---|
| 檔案 | `SBlockEditorWidget`、`UBlockEdGraph`、`UBlockEdGraphNode`、`UBlockEdGraphSchema`、`SkillCreatorUIModule`（.cpp 合計約 709 行） |
| 模組類型 | `Editor`（`SkillCreatorUI.uplugin`），依賴 `UnrealEd`、`GraphEditor`、`ToolMenus` |
| 誰在用 | `SkillCreatorEditor` 模組（`SkillCreatorEditorModule.cpp:47` 的 Window 選單入口）；`SkillCreatorRuntime.Build.cs:20` 在 Editor 建置時額外依賴它 |
| 狀態 | **疑似已被取代**：`UBlockEditorWidget.h:22` 註解寫「runtime UMG，取代 Editor-only 的 SBlockEditorWidget/SGraphEditor」 |

### B. `Source/SkillCreatorRuntime`（遊戲內，UMG）— 玩家看到的版本

**B1　積木編輯器本體（與技能直接相關，約 2,900 行）**

| 檔案 | 行數（.cpp） | 說明 |
|---|---:|---|
| `UBlockEditorWidget` | 1423 | 編輯器主視窗（用 `NativeOnInitialized` 建 UI，符合規範） |
| `BlockUIDescriptor` | 737 | 每種積木的外觀與參數欄位描述（積木庫的「畫面端」） |
| `UBlockCardWidget` | 433 | 單張積木卡 |
| `UParamControlWidgets` | 142 | 參數輸入控件（數字、勾選、下拉等） |
| `UBlockDropZoneWidget` / `UBlockTrashZoneWidget` / `UCardDragHandleWidget` / `UPaletteItemWidget` / `UBlockDragDropOp` | 73 / 79 / 42 / 71 / 39 | 拖放相關 |

**B2　技能相關但帶遊戲耦合（不建議一起搬）**

| 檔案 | 行數 | 耦合點 |
|---|---:|---|
| `USpellListWidget` | 545 | 引用 `ASkillCreatorCharacter`、`USpellCaster`（遊戲類別） |
| `USpellCircleWidget` / `USpellGroupWidget` | 117 / 122 | 較乾淨，但屬技能槽 HUD，與遊戲排版綁在一起 |
| `UHpMpCircleWidget` | 165 | 用 `ManaSlot`（核心型別），畫面屬遊戲 HUD |
| `UPlayerHUDWidget` | 1261 | 混合技能槽、物品、狀態、時鐘等，明顯是遊戲 HUD |

**B3　與技能無關（留在遊戲）**：背包、裝備、製作、角色建立、世界流程、設定、統計等。

## 三、B1 的依賴盤點結果

**好消息：B1 幾乎只依賴核心與通用工具。**

| 依賴 | 來源 | 判斷 |
|---|---|---|
| `BlockType`、`FBlockNode`、`Instruction`、`SpellArray`、`SpellGroup`、`SpellSlotSync`、`TotemLibrary`、`ManaTypeRegistry`、`SafetyGuard`、`AbilityPointCalculator` | `AbilitySystem` | 本來就屬核心 ✔ |
| `SlateBrushHelpers`（只 include `Styling/SlateTypes.h`） | Runtime | 通用，隨 UI 一起搬 ✔ |
| `SpellDescriptionGenerator` | Runtime | ⚠ 用 `ElementType.h`（Core）做元素名稱，內含遊戲專屬文字；需決定歸屬（見 §五） |
| `UBlockEditorWidget.cpp:693` 的 `GetWorld()` | 引擎 | 僅用於計時器，無遊戲耦合 ✔ |
| 對遊戲類別、物品、背包、世界的引用 | — | 關鍵字搜尋 `ASkillCreatorCharacter`、`UInventoryComponent`、`ItemRegistry`、`ItemId`、`UEquipment`、`MaterialRegistry`、`TileWorld`、`GameMode`、`VoxelWorld`、`RecipeRegistry`：**B1 檔案內無命中** ✔ |

**遊戲端的接入點**（目前直接 new / 呼叫編輯器）：`ASkillCreatorPlayerController`、`ASkillCreatorHUD`。這兩處會變成「遊戲呼叫技能編輯器」的介面，需要定義清楚（開啟、關閉、儲存回呼、輸入模式切換）。

**已稽核（U2 完成）**：B1 全組沒有「在 `NativeConstruct()` 建 UI」的問題。
- `UBlockCardWidget::NativeConstruct()`（`UBlockCardWidget.cpp:162`）是空覆寫（只呼叫 `Super`）；卡片以 `Setup()` 建 `RootWidget`，且 `BuildBlockList` 的順序是 `CreateWidget` → `Setup` → `AddChild`（`:425-428`），父層取用前已建好，安全。
- `UParamControlWidgets`、`UBlockDropZoneWidget`、`UBlockTrashZoneWidget`、`UCardDragHandleWidget`、`UPaletteItemWidget` 皆用 `NativeOnInitialized()`；`UBlockEditorWidget` 同。

### 遊戲 ⇄ 編輯器現有介面（U1 的設計依據）

`ASkillCreatorPlayerController::OpenBlockEditorForSlot()`（`ASkillCreatorPlayerController.cpp:283-312`）目前這樣用編輯器：

| 動作 | 現況 |
|---|---|
| 建立與掛載 | 第一次用時 `CreateWidget<UBlockEditorWidget>`，`AddToViewport(20)`，鋪滿視窗 |
| 餵資料 | `SetSpellGroups(FSpellGroup*)`、`SetActiveSlot(int32)`、`SetEditingSpell(FSpellArray*)`；資料來自 `Char->SpellCasterComp->SpellGroups` |
| 事件 | `OnSaveSpell(FString 名稱, int32 槽位)`、`OnCloseRequested`；另有 `RequestClose()` 走未儲存確認 |
| 遊戲端自己處理 | 顯示／隱藏、滑鼠游標、`SetInputMode`、開啟前隱藏 PlayerPanel 並在關閉後恢復 |

重點：
- 編輯器**吃的全是核心型別**（`FSpellGroup`、`FSpellArray`，皆在 `AbilitySystem`），介面本來就很小，U1 多半只是整理，不是重寫。
- 編輯器持有**指向遊戲資料的裸指標**（`FSpellGroup*`、`FSpellArray*`）。若角色在編輯器開著時被銷毀會懸空；獨立後要在介面文件寫明生命週期，或改成編輯器持有副本、儲存時回傳。
- 遊戲端的 `OnBlockEditorSave` 目前只寫 log（資料已被直接改了），所以「儲存」其實是「驗證通過的通知」，不是資料回傳。
- 備註（不處理）：`UBlockEditorWidget::PlayerLevel` 預設為 1，目前沒有地方設定它，所以需要 LV2 以上的高等刻印會一律鎖住（`UBlockEditorWidget.cpp:557`）。**這是使用者有意先鎖著**（高等刻印尚未開發），要做時再把角色真實等級帶入 `PlayerLevel`；拆分時介面需保留這個欄位。

### Content 引用盤點（U4 搬模組的存檔風險）

在 `Content/` 的 `.uasset` 與 `Config/` 做字串搜尋（`-a` 當文字讀）：
- 編輯器全組類別名（`UBlockEditorWidget`、`UBlockCardWidget`、`UBlockDropZoneWidget`、`UBlockTrashZoneWidget`、`UCardDragHandleWidget`、`UPaletteItemWidget`、`UBlockDragDropOp`、`UParam*Widget`、`SBlockEditorWidget`）：**全部沒有命中**。
- `Content/` 內引用 `/Script/SkillCreatorRuntime.` 的類別只有：`Enemy`、`EnemyAIController`、`PlayerHUDWidget`、`SkillCreatorGameMode`、`SkillCreatorHUD`，都不在要搬的範圍。
- 限制：這是二進位檔的字串搜尋，不是引擎層級的參考檢查；動工前可再用 Editor 的 Reference Viewer 確認一次。

## 四、目標結構（建議）

```
AbilitySystem/        核心（機制、指令碼、存檔格式）— 已由 S1~S8 整理
SkillEditorUI/        新 plugin（Runtime 模組，UMG）— 遊戲內積木編輯器，依賴 AbilitySystem + UMG/Slate
SkillCreatorUI/       舊 Editor 專用 Slate 版 — 見「待決定事項 1」
SkillCreatorRuntime/  遊戲本體 — 技能槽 HUD、技能列表等遊戲 UI，呼叫 SkillEditorUI
```

`SkillEditorUI` 的原則：
- 只依賴 `AbilitySystem` 與引擎 UI 模組，**不依賴 `SkillCreatorCore`、不依賴 `SkillCreatorRuntime`**。
- 遊戲專屬的東西（元素文字、MP 類型清單、樣式）透過註冊或回呼提供，不寫死。
- 對外只有一組小介面：`開啟（初始技能整構）`、`關閉`、`儲存事件（回傳 FSpellGroup）`。

## 五、待決定事項（請使用者決定）

1. **舊 Slate 編輯器（`SkillCreatorUI`）要保留還是淘汰？**
   - 淘汰：刪掉 plugin 與 `SkillCreatorEditorModule` 的選單入口，少維護一套；但要先確認 UMG 版功能完整。
   - 保留：當作 Editor 內的開發用工具。
   - （刪除任何檔案前必須先列完整路徑經你同意，另行處理。）
2. **`SpellDescriptionGenerator`（技能描述文字產生器）歸屬？** 它依賴元素列舉（已在 S2 改 `FName` 轉換）。
   - 選項 A：留在遊戲端，編輯器透過回呼取得描述文字。
   - 選項 B：搬進編輯器 plugin，元素名稱改由註冊表提供。
3. **`USpellListWidget`、`USpellCircleWidget`、`USpellGroupWidget` 要不要一起搬？** 建議不搬（屬遊戲 HUD），但可把其中乾淨的元件日後獨立。

## 六、步驟（動工順序，每步需 Build 0 錯誤 0 警告）

| 步驟 | 內容 | 風險 |
|---|---|---|
| U0 | 等 S9 通過；使用者決定 §五 | — |
| U1 | 把上節的現有介面整理成明確的小介面（含資料生命週期說明），先在 Runtime 內重構（不搬檔），讓 `ASkillCreatorPlayerController` 只透過它使用編輯器 | 中：動到輸入與焦點流程，需實機測 |
| U2 | ✅ 已稽核，B1 無 `NativeConstruct` 建 UI 問題（見上） | — |
| U3 | 解決 `SpellDescriptionGenerator` 歸屬（§五 2） | 中 |
| U4 | 新建 `SkillEditorUI` plugin，搬移 B1 與 `SlateBrushHelpers`；更新各 `Build.cs`；改 `.h`，需關 Editor 完整 Rebuild | 高：UCLASS 搬模組會改類別路徑 |
| U5 | 在拆分記錄新增 UI 對應表（檔案、符號、模組路徑） | 低 |

**UCLASS 搬模組的存檔風險**：UMG widget 類別路徑含模組名（`/Script/SkillCreatorRuntime.UBlockEditorWidget`）。
這些 widget 是 C++ 程式建立、無 `.uasset` 子類別（專案規範不使用 Widget Blueprint），預期不影響存檔；
`Content/` 字串搜尋未發現任何資產引用它們（見上節），動工前再用 Reference Viewer 確認一次。

## 七、限制

- 本計畫尚未在 UE5 驗證；所有依賴結論來自 `#include` 與關鍵字搜尋。
- 動工前須先完成 S9（電腦 Build 與 14 個測試），否則無法分辨 UI 拆分與前面拆分各自造成的問題。
