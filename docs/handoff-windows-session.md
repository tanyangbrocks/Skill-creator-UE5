# 交接：請在使用者的 Windows 電腦上接手（2026-12-24）

> **2026-12-24 交接更新：技能面板的介面後續工作（畫面層 `Private/UI/`、編譯錯誤、外觀對照、互動修正）由電腦端接手**，使用者決定。
> 雲端不再改 `Private/UI/`，只負責不依賴 UE 的部分（規則層 `Private/Model/`、文件、網頁原型、設定集 artifact）。要雲端做什麼，請在 `docs/ui-電腦端編譯與實測回報.md` 寫明。
> 雲端留下的對照資料：`docs/ui-原型控制項清單.md`、`docs/ui-面板與原型差異清單-v2.md`（§R 實作狀態、§U 只能進 UE 的事）、`docs/給電腦端-面板編譯與截圖清單.md`。

> 寫給在使用者電腦（`C:\SkillCreatorUE5\`，UE 5.9 已安裝或升級中）上開的 Claude Code 工作階段。
> 之前的工作都在雲端容器做，**容器沒有 UE5、沒有 Windows、沒有 PowerShell，所以以下 C++（凡是用到 UE 型別的）全部「只寫過、沒編譯過、沒跑過」**。你的第一要務是編譯、跑測試、修錯。

> ⚠️ **範圍提醒（2026-12-24 使用者確認）**：現在只做技能面板，不碰 `sandbox`（競技場沙盒，與本工作無關，只是未來可能的測試媒介）。不要編譯、修改、合併或更新 `sandbox`。詳見 `CLAUDE.md`「目前工作範圍」。

## 要掛的 repo（開工前先全部備齊）

| repo | 用途 | 本機路徑 | 必要性 |
|---|---|---|---|
| `tanyangbrocks/Skill-creator-UE5` | 主要工作 repo，分支 `claude/skill-module-split-plan` | `C:\SkillCreatorUE5\` | 必要 |
| `tanyangbrocks/Skill-creator`（Godot 4 原版，封存） | `CLAUDE.md` 規定遷移或修復 Godot 行為前，必須先讀對應 `.cs`（檔案＋行號佐證）；本次剩餘工作（D13 流程刻印、面板互動）若要對照原版行為就會用到 | `C:\skill-creator\` | 需要對照 Godot 時必要；唯讀，不要修改 |
| `TriAxis-Games/RealtimeMeshComponent` | 渲染外掛（本機放在被 gitignore 的 `Plugins/RealtimeMeshComponent-master/`）；升 5.9 時要確認是否相容，需要看原始碼或 issue（例如 #303）時參考 | 已在上述 Plugins 資料夾 | 只在做升級驗證時 |

如果你的環境用 `add_repo` 掛 repo：至少掛前兩個。若 `Skill-creator` 本機已有 `C:\skill-creator\`，直接讀本機檔案即可，不必另外掛。

## 0. 先讀

1. `CLAUDE.md`（專案規則；所有回覆用繁體中文；commit 結尾要兩行署名，見下）
2. `實作進度.md` 頭幾行
3. `docs/plan-ui-function-changes.md`（15 項功能決定 D1–D15 與狀態表）
4. `docs/skill-editor-model-mapping.md`（編輯器模型 ⇄ 引擎格式）
5. `docs/plan-skill-editor-ue5-ui.md` 第九～十三節（外掛 `SkillEditorUI` 的規劃，最終目標：UE5 編好後能「直接在遊戲裡開技能面板」）
6. `docs/plan-ue59-upgrade-risks.md`（升級 5.9 的風險排序）

分支：`claude/skill-module-split-plan`（PR #1 已存在，**不要開新 PR**）。使用者說過外掛 `SkillEditorUI` 直接建在 `main` 上、舊的 `SkillCreatorUI`（Editor 專用 Slate）保持不動。

## 1. 第一步：編譯（先做這個）

1. 確認 `.uproject` 的 `EngineAssociation` 是 5.9（雲端已改，未驗證）。
2. 只編技能面板（不碰舊世界端的編譯錯誤）：`Hosts\SkillPanelHost\build-panel-only.ps1`（會建 junction 到 repo 的外掛、編 `SkillPanelHostEditor`；加 `-Test` 會跑 Automation）。這個腳本**從沒跑過**，有錯就修。
3. 需要時再編整個專案。依 `CLAUDE.md`：改 `.h`（UCLASS/UPROPERTY/UENUM）要關 Editor＋完整 Rebuild，不能 Live Coding；Build 要 0 錯 0 警告；Build 後依規定打包 Standalone（RunUAT 路徑 `UE_5.9`）。
4. 跑測試：`run-all-tests.ps1`（預檢＋獨立檢查＋UE Automation，過濾器含 `SkillEditorUI`、`AbilitySystem`）。**也從沒跑過**。
5. 把每個編譯錯誤逐一修好、再回報；修的時候保持「原意」，不要為了過編譯刪功能。

## 2. 雲端已寫、等你編譯與驗證的引擎改動（全部未編譯）

位置：`Plugins/AbilitySystem/Source/AbilitySystem/`

| 項目 | 檔案 | 說明 |
|---|---|---|
| 型別與自動轉型 | `Public/Engraving.h`、`Private/Engraving.cpp` | `ESlotType::Poly`（尾端追加）、`FEngraveTypes::Accepts/Resolve`；條件槽收條件／數值、數值槽收數值／條件、座標槽收座標／實體 |
| 新刻印定義 | `Private/Engraving.cpp` `BuildDefs()` | `xor`、`dist`、`comp`、`math`（可算座標：座標±座標、座標×÷數值）、`self_entity`、`near_projectile_count`、`status_event`、`entity_facing`、`call_define`、`cast_spell`、`loop_break`、`loop_continue`；`entity_prop` 加 attack／defense／speed；`cmp` 兩邊型別需相同、座標只能 ＝／≠ |
| 降階 | `Private/Engraving.cpp` | `LowerCondAsNumber`、`LowerNumberNode`、`LowerVectorNode`、`LowerCondNode`、`LowerEntityNode`、動作流程降階 |
| 新 OpCode／BlockType（尾端追加） | `Public/OpCode.h`、`Public/BlockType.h` | `EntitySelf`、`QueryProjectileCount`、`ReadStatusEvent`、`VecFacingFromEntityVar`、`LoopBreak`、`LoopContinue`；`Instruction.h` 新增 `FStatusEventArgs`、`FLoopBreakArgs` |
| 執行 | `Private/ExecutionLoop.cpp` | 上列 OpCode 的 handler；`ReadEntityProp` 讀 attack／defense／speed |
| 編譯器 | `Private/SpellCompiler.cpp` | 新積木 case；**迴圈脈絡堆疊**（`LoopStack()`，thread_local）讓 `LoopBreak`／`LoopContinue` 知道所在迴圈；RepeatN／RepeatWhile／ForEachNearby 編完後 `FinishLoop` 補跳轉目標（Break 依迴圈種類先彈出重複計數或迭代器） |
| 動作→積木 | `Private/NodeContent.cpp` `OpToBlock` | 補上 VecMake／VecAdd／VecSub／VecScale／VecLength／VecGetComp／StoreCompare(→`EBlockType::Compare`)／InvokeTotem／InvokeSpell／新 OpCode |
| 主機注入點 | `Public/ExecutionContext.h` | 新增第 24～26 個：`SelfEntityIdFn`、`ProjectileCountFn`、`StatusEventFn`；`FEntityInfo` 加 `Attack`／`Defense`／`Speed`／`Facing`。**遊戲端要接線**（見 `docs/spell-host-interface.md`） |
| 邊緣觸發限制（D11） | `Public/SpellGraph.h`、`Private/SpellGraph.cpp` | `EGraphIssueCode::PassiveOnly`：邊緣觸發的「如果」只有被動形態能用 |
| 能力點（D2、D7） | `Private/NodeContent.cpp/.h` | `TotalPointsActive`（沒接上的節點不計）；`teleport_to`／`move_to_entity` 的運算式動作按舊 `act_teleport` 點數計 |
| 復原 100 步（編輯器） | `Plugins/SkillEditorUI/.../SkEdHistory.h` | 101 張快照 |
| 測試 | `Private/Tests/EngraveConversionTests.cpp`（新）、`EngravingTests.cpp`（兩條舊斷言改寫）、`SpellGraphTests.cpp`（`PassiveOnly`）、`AbilitySystemTests.cpp`（`VM.LoopBreak`）、`NodeContentTests.cpp`（`ActivePointsOnly`） | 全部沒跑過；失敗時**先判斷是測試寫錯還是實作錯**，不要直接改測試遷就 |

已知要特別留意的風險點（我沒有編譯器可確認）：
- `ExecutionLoop.cpp` 新 handler 用了 `WriteEntityVar`、`ResolveEntityVar`（匿名命名空間函式）、`SetVec`、`ResolveNum`（`FExecutionLoop` 成員）；若可見性不對要改呼叫方式。
- `SpellCompiler.cpp` 的 `FinishLoop`／`PushLoop` lambda 放在 `EmitBlock` 開頭，使用 `PatchJump`（類別私有靜態，lambda 在成員函式內，應可存取）。
- `FLoopBreakArgs{}` 以空結構當 `LoopContinue` 的占位負載；`LoopContinue` 在編譯後會被換成 `Jump`，不在迴圈內時不產生指令。
- `Engraving.cpp` 驗證器 Poly 槽、字面數字處理、`Resolve` 遞迴深度。
- `OptionOf(...)` 對 Text 槽回傳文字（`var`、`call_define`、`cast_spell`、`status_event` 都依賴這點）。

## 3. 外掛 `SkillEditorUI`（`Plugins/SkillEditorUI/`）

- `Private/Model/`：純 C++17（不含 UE 標頭）規則層，**雲端已用 g++ 驗證**：`sh Plugins/SkillEditorUI/Tests/run_model_tests.sh` → 182 項通過。在 Windows 若沒有 sh，可用 `g++`（WSL／MinGW）照該腳本的旗標手動編，或直接靠 UE Automation `SkillEditorUI.Model.AllRules`。
- `Private/Adapter/`（用 UE 型別，**從沒編譯**）：`SkEdEngineCatalog`、`SkEdExprConvert`（運算式 ⇄ `FEngraveExpr`；今天剛改寫支援 xor、st、dist、comp、self、投射物、座標運算、面向、攻擊／防禦／速度）、`SkEdGraphConvert`、`SkEdStrings.h`。
- 外掛 `EnabledByDefault:false`，專案 `.uproject` 尚未啟用；要測試時加 `{"Name":"SkillEditorUI","Enabled":true}`（或用 `Hosts/SkillPanelHost`）。
- `python check_ability_system_standalone.py`：確認 AbilitySystem 與 SkillEditorUI 不依賴外掛以外的專案檔案（雲端通過；你加 include／模組依賴後要重跑）。
- `generate_vfx_assets.py`（以 Python 在 Editor 內建立 UI 特效材質，從沒跑過）。

## 4. 還沒做的功能（依序）

1. **D13 已在雲端完成（2026-12-24）**：網頁原型與 C++ 原型的「設定變數／設定實體屬性」欄位、規則層 `Act.Value`／`Act.Entity`、驗證、側檔 JSON、轉換器 `FlowToExpr`（設定變數、設定實體屬性、跳出／繼續、呼叫定義、施放其他技能）都寫好了。規則層與兩個原型已在雲端測過；**轉換器（`Private/Adapter/SkEdGraphConvert.cpp`、`SkEdEngineCatalog.cpp`、`SkEdExprConvert.cpp`）仍未編譯**，請一併編譯並修錯。
2. **D5 遊戲端**：實體資料填 `Attack`／`Defense`／`Speed`／`Facing`；接上 `SelfEntityIdFn`、`ProjectileCountFn`、`StatusEventFn`、`InvokeTotemFn`（`call_define` 以定義名稱當 `SlotRef`，要在遊戲端依名稱找到並執行該定義，可用 `FNodeContentLowering::LowerDefine`）。使用者說遊戲端細節等「正式接新遊戲」再處理（D15），所以這項只要把介面接好或留清楚的 TODO。
3. **D8／D9 側檔案 IO**：純 C++ 的 `SerializeLayout/ApplyLayout`（JSON）已完成並有測試；UE 端讀寫檔案與路徑（編輯器專用側檔，存根節點座標、修飾格位置、懸空刻印）還沒寫。
4. **面板本身（最終目標）**：（2026-12-24 起雲端已寫三刀畫面層程式：Slate 畫布、整體版面、右側檢查器、運算式編輯樹、拖放、對話框、儲存／載入介面 `FSkEdHost`、動畫；細節見 `docs/plan-skill-editor-ue5-ui.md` 最後兩節，與原型的逐項差異與狀態見 `docs/ui-面板與原型差異清單.md`。**全部未編譯、沒看過畫面**，請先編譯、修錯，再在遊戲裡 `SkillEditor.Open` 看畫面並回報。編譯時要留意：Slate 繪圖 API 的簽名、`FDragDropOperation`、`SComboButton`／`FMenuBuilder`、`RegisterActiveTimer`、unity build 下匿名命名空間的函式名稱重複。）（視角平移縮放、連線幾何、點擊命中的純 C++ 邏輯已在 `Private/Model/SkEdView.*` 寫好並測過，Slate 層直接呼叫即可。）Slate `SSkEdCanvas`＋`USkEdPanelWidget`＋ console 指令 `SkillEditor.Open`／`SkillEditor.Close`，讓編譯後的遊戲能直接開面板。規格在 `docs/plan-skill-editor-ue5-ui.md` 第九～十三節；視覺與互動以網頁原型為規格、C++ 原型為規則實作的對照。節點、連線自己畫，不依賴 `GraphEditor`／`UnrealEd`（打包後不存在）。UI Widget 一律在 `NativeOnInitialized()` 建立版面（見 `CLAUDE.md`）。
5. **D11 面板端**：做面板時依形態灰顯邊緣觸發選項（規則層驗證已完成）。
6. **5.9 升級風險清單**（`docs/plan-ue59-upgrade-risks.md`）：GPU／RDG／RHI 程式（9 個檔）、RealtimeMeshComponent（`Plugins/RealtimeMeshComponent-master/`，被 gitignore；官方 README 說 5.5～5.9，Fab 頁寫 5.5～5.8，GitHub issue #303 提到 5.8 網格在 base pass 不顯示，**未確認 5.9**）、StructUtils、GAS、AI／EnhancedInput、Editor 模組、ini 設定（Substrate／Interchange）。逐項驗證。
7. 使用者待你提醒的事：跑一次 `docs\archive-done.ps1`；確認舊 5.7 的磁碟空間處理；`D10`（MP 數值為估算，沿用面板數值當待定）不用動。

## 5. 使用者的決定（已定案，不要再問）

D1 行動刻印也按等級鎖定；D2 沒接上的節點不判定、不耗點（面板保留「沒接到任何圖騰，不會執行」提示，可一行移除）；D3 自動轉型按原型；D4／D5 補進引擎；D6 「執行」節點中位於所有動作之前的修飾刻印灰顯、不計判定與點數；D7 瞬移點數先任意（沿用 `act_teleport`）；D8／D9 編輯器專用側檔；D10 MP 數值先用面板值；D11 被動專屬限制引擎與編輯器都做；D12 選擇結構引擎降階已存在；D13 流程刻印一起改；D14 原型專有功能（JSON 匯出、範例、設定頁的玩家等級輸入）不放進遊戲內面板；D15 返回／儲存流程先照原型，其餘等接新遊戲。復原＝100 步。

## 6. 工作規則提醒

- 回覆一律繁體中文。使用者問「你覺得／想想／如何」時只提案，不改檔。要刪檔先問。
- 動 Godot 邏輯前必須先讀 `C:\skill-creator\` 的對應 `.cs`（CLAUDE.md 強制規則）。
- 功能完成 ＋ `實作進度.md` 同步 ＝ 一個 commit；計畫有變動要同時更新 `docs/設定集/index.html` 的 `PLANS`／`DECIDE` 並重新發布 Artifact「蒼究專案」（slug `76f7e0fd-dedf-4e52-97f6-1066f5d5ac2c`；發布前用 node 檢查檔內 JS 語法）。
- commit 訊息結尾兩行：
  ```
  Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>
  Claude-Session: https://claude.ai/code/session_015muNEVCPcpRZXrbtfTLRzn
  ```
  推送：`git push -q origin claude/skill-module-split-plan`；被拒就 `git fetch` 後 merge，**不要 force push**。
- 回報時要誠實：哪些編過、哪些測過、哪些只是推測；有失敗就貼輸出。
