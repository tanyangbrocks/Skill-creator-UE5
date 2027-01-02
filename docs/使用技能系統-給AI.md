# 在其他專案使用技能系統——給 AI 的規則

> 讀者：被叫去在**另一個 UE 專案**裡使用、接入或修改「技能系統」的 AI。
> 技能系統的唯一原始碼在 repo `tanyangbrocks/Skill-creator-UE5`（本機通常是 `C:\SkillCreatorUE5\`）。其他專案是用目錄連結（junction）掛進去的，**不是複製**。
> 一鍵掛載：repo 根目錄的 `link-plugins.ps1`。

## 1. 先認清兩個外掛

| 外掛 | 內容 | 依賴 | 模組類型 |
|---|---|---|---|
| `AbilitySystem` | 技能的資料、編譯與執行：節點圖 `FSpellGraph`／內容 `FSpellGraphContents`、刻印庫（`Engraving.h`）、編譯器 `FSpellCompiler`、虛擬機 `FExecutionLoop`、排程 `FSpellRunner`、存檔 `FSpellGraphSaveData` | 引擎 Core／CoreUObject／Engine／StructUtils，**不依賴任何遊戲程式** | Runtime |
| `SkillEditorUI` | 技能節點編輯器：`Private/Model/` 是純 C++ 規則層（不含 UE 標頭）；`Private/Adapter/` 把它接到引擎格式；面板 UI（開發中） | `AbilitySystem`、Slate、SlateCore、UMG | Runtime（不是 Editor 專用，打包後可用）；預設不啟用 |

（舊的 `SkillCreatorUI` 是 Editor 專用的舊積木編輯器，**不要用，也不要依賴 `UnrealEd`／`GraphEditor`**。）

## 2. 在目標專案怎麼接

1. 掛載：`powershell -ExecutionPolicy Bypass -File <repo>\link-plugins.ps1 -Project "<目標專案>"`（先加 `-DryRun`）。它建連結並在 `.uproject` 啟用 `StructUtils`、`AbilitySystem`、`SkillEditorUI`。
2. 遊戲模組 `Build.cs` 的 `PublicDependencyModuleNames` 加 `"AbilitySystem"`（要面板再加 `"SkillEditorUI"`）。
3. 目標專案的 `.gitignore` 排除 `Plugins/AbilitySystem/`、`Plugins/SkillEditorUI/`（連結不進版本控制）。
4. 實作遊戲端的**注入函式**（見第 4 節），否則技能不知道世界。
5. 產生專案檔、編譯。

## 3. 絕對規則（違反會讓所有專案一起壞）

1. **外掛原始碼只在 repo 一份。**目標專案的 `Plugins\AbilitySystem`、`Plugins\SkillEditorUI` 是連結：在那裡改檔就是改 repo，會影響所有掛上的專案與 repo 的測試。**不要為了讓某個遊戲能編譯而改外掛；**遊戲相關的東西寫在目標專案自己的模組裡。
2. **外掛不可依賴遊戲。**不要在外掛裡 include 目標專案的標頭、不要加遊戲模組依賴、不要寫遊戲專屬名稱。repo 的 `python check_ability_system_standalone.py` 會檢查；改外掛後要跑。
3. **遊戲端只透過注入點接入。**核心不知道世界、角色、戰鬥，只呼叫 `FExecutionContext`／`FSpellRunner` 上的 `TFunction`（26 個），沒設就沒有該能力。完整清單與每個的語意：`docs/spell-host-interface.md`。需要新的世界能力時，**先加新的注入點（並更新該文件），不要讓核心直接去碰世界**。
4. **存檔格式相容。**`OpCode`、`EBlockType`、`ESlotType`、`EGraphIssueCode` 等列舉的新值**只能加在尾端**，不可插入、刪除、重排（存檔記序號）。規則與序號表：`docs/skill-save-format.md`。節點圖存檔：`FSpellGraphSaveData`（有版本號）。
5. **改外掛的 `.h`（UCLASS／UPROPERTY／UENUM／USTRUCT）要關 Editor 完整 Rebuild**，不能 Live Coding。純 `.cpp` 邏輯才可 Live Coding。
6. **不要手改編輯器規則層就以為生效於引擎。**`SkillEditorUI/Private/Model/` 是編輯器端檢查（給玩家即時回饋）；引擎端另有 `FSpellGraph::Validate()` 與 `FEngraveValidator`，存檔前會再檢查一次。兩邊規則要一起改，並跑測試。
7. **`Private/Model/` 必須保持純 C++17**（不 include UE 標頭，用 `std::`），這樣才能在沒有 UE 的環境用 g++ 測：`sh Plugins/SkillEditorUI/Tests/run_model_tests.sh`（`-Werror` 全嚴格旗標）。UE 型別只准出現在 `Private/Adapter/` 與 UI 層。
8. **不要自己發明技能內容。**新增刻印／積木／元素反應／圖騰，照 repo `CLAUDE.md` 的「擴充速查」；刻印資料表在 `Engraving.cpp` 的 `BuildDefs()`。
9. **移植 Godot 原版行為前，必須先讀原始碼**（`C:\skill-creator\`，repo `tanyangbrocks/Skill-creator`），附檔案與行號；不可憑文件或記憶猜。
10. 使用者的規則：所有回覆用**繁體中文**；使用者問「你覺得／想想／如何」時只提案、不改檔；刪檔先問；回報要誠實（編過什麼、測過什麼、哪些只是推測）。

## 4. 使用流程（程式碼層）

```
玩家設計的技能 = FSpellGraph（節點與連線）＋ FSpellGraphContents（每個節點的刻印內容）
   │  FNodeContentLowering::LowerEntry(Graph, Contents)   → FLowerResult（積木樹 FBlockNode）
   ▼
FSpellCompiler::Compile(...)                                → TArray<FInstruction>
   ▼
FExecutionContext（填好注入函式） → FSpellRunner::Submit(...)，每幀 FSpellRunner::Tick(Dt)
```

- 技能存檔／載入：`FSpellGraphSaveData::FromGraph(...)` 與對應的還原函式；「積木樹」只是編譯用的中間產物，**不存檔**。
- 能力點與 MP：`FNodeContentLowering::TotalPointsActive(Graph, Contents)`（沒接上的節點不計）、`TotalMp(...)`。
- 檢查：`FSpellGraph::Validate()`、`FEngraveValidator::Validate(...)`。
- 注入點分組：實體、空間、數值（玩家屬性、戰鬥統計）、效果（傷害、移動、狀態、瞬移）、世界快照（錨點／回溯）、扣 MP、選擇請求、廣播、圖騰呼叫（`InvokeTotemFn`：`call_define` 以**定義名稱**當 `SlotRef`，遊戲端依名稱找到並執行該定義，可用 `FNodeContentLowering::LowerDefine`）、連段（`OnBuildComboContext`）。實體資料 `FEntityInfo` 含位置、HP、MP、攻擊、防禦、速度、面向——遊戲端要填。
- 範例／對照：本遊戲的接線在 `Source/SkillCreatorRuntime/Private/SpellHost/`（`SpellHostEntity.cpp`、`SpellHostSpatial.cpp`…）；`Hosts/SkillPanelHost` 是只含技能系統的最小宿主專案。

## 5. 要在其他專案開技能面板（`SkillEditorUI`）

- 面板的規格與進度：`docs/plan-skill-editor-ue5-ui.md` 第九～十三節；功能決定：`docs/plan-ui-function-changes.md`；編輯器模型與引擎格式的對照：`docs/skill-editor-model-mapping.md`。
- 玩家用的編輯器必須在遊戲端（Runtime），**不可依賴** `UnrealEd`／`GraphEditor`／`SGraphEditor`；節點、連線自己畫。
- UMG Widget 的版面一律在 `NativeOnInitialized()` 建立（**不是** `NativeConstruct()`），見 repo `CLAUDE.md`「新增 UI Widget」。
- 面板的存檔只存節點圖；節點位置等純編輯器資訊存在**編輯器專用側檔**（`SerializeLayout/ApplyLayout`，JSON），不進引擎存檔。
- 到目前（2026-12-24）為止：規則層完成並測過；轉換器、面板畫面、遊戲內開啟指令（`SkillEditor.Open`）尚在開發，**請先讀 `docs/handoff-windows-session.md` 看哪些還沒編譯過。**

## 5b. 做完某個刻印的執行端程式時（面板「尚未實作」清單）

面板調色盤會把「執行端沒有處理」的修飾刻印灰顯並註明「尚未實作」。清單在 `Plugins/AbilitySystem/.../NodeContent.cpp` 的 `FNodeContentLowering::IsUnimplementedModifier`。
- 你替某個刻印補上執行端程式後，**同一個 commit 要把它從該清單移除**；新增的刻印若還沒有執行端程式，則要加進清單。
- 提交前執行 `python -I scripts/audit/engraving_coverage.py --check`（結束碼 0 才算對得上），回報時寫「跑過、結果」。
- 這個腳本靠字串比對（執行端程式碼裡有沒有出現該編號），編輯器轉換層處理的刻印（例如 `green_call_container`）已列為例外；有誤判時改腳本內的例外清單，不要硬改清單湊數。

## 6. 出問題時

- 編譯錯誤指向外掛內部：先看是不是自己違反了第 3 節；是外掛本身的 bug 就到 repo 修（並跑 `run-all-tests.ps1`），不要在目標專案打補丁。
- 目標專案無法編譯因為 StructUtils：5.9 若已併入引擎，從 `.uproject` 與外掛的 `.uplugin`／`Build.cs` 拿掉再試（見 `Hosts/SkillPanelHost/build-panel-only.ps1` 開頭說明）。
- 想知道目前哪些功能可用、哪些只是寫過：`實作進度.md` 與 `docs/handoff-windows-session.md`。
