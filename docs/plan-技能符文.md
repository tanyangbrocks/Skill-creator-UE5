# 計畫：技能符文實作（面板、存檔、編譯器、執行端）

> 狀態：2026-01-01 建立；R0～R3、R5、R6（面板）、R7（編輯器端遷移）已做、R4 部分（程式已寫、**未編譯未實測**；純 C++ 的編輯器規則層已用 g++ 實跑通過）。設定與清單見 `docs/設定-技能符文.md`（33 個符文、待確認項）；事件端見 `docs/plan-實體行為事件.md`（A5 併入本計畫 R5）。
> 依據：已讀 `Engraving.h/.cpp`、`CondExpr.h`、`SpellCompiler.cpp`（`EmitCondExpr`、`ForEachNearby`）、`ExecutionLoop.cpp`（`ForEachStart`）、`ExecutionContext.h`（`FEntityInfo`）、`SkEdExpr.h`、`SkEdExprConvert.h`。

## 一、目標與不動的東西
- 目標：把設定裡的 33 個符文做出來——玩家能在面板的「分析」頁籤拖進刻印插槽、存檔讀檔不壞、技能執行時求得到值。
- **不動**：圖（`FSpellGraph`）的節點種類、圖騰、動作／流程／修飾刻印、`FCondExpr`／`FNumExpr` 的既有欄位、存檔的 JSON 外層格式。
- **世界觀相關**（實體種類、能量類別、元素、武器類別）一律走資料表與 `FName`，不寫死列舉（見 CLAUDE.md「牽扯世界觀的設定」）。

## 二、現況盤點（我讀過的）
三層結構，符文要每層都改：
| 層 | 位置 | 現況 |
|---|---|---|
| 編輯器模型 | `Plugins/SkillEditorUI/.../Model/SkEdExpr.*`（純 C++、`SkEd::Expr` 樹，型別代號 b/n/v/e/m） | 運算式種類固定為字串 `K`（cmp、and、attr、selfent、nearest、near、var、st、hurt…） |
| 轉接層 | `Adapter/SkEdExprConvert.*` | `SkEd::Expr` ⇄ 引擎 `FEngraveExpr`；引擎沒有的功能回報錯誤，不默默丟掉 |
| 引擎 | `Plugins/AbilitySystem/.../Engraving.*`（`FEngraveDef` 登記表、`FEngraveExpr`、`FEngraveValidator`、`FEngraveLowering`） | 刻印定義＝Id＋輸出型別＋插槽；降階成 `FCondExpr`（葉節點帶 `PreCode` 讀值指令）或指令步驟＋`FNumRef` |
| 執行 | `ExecutionLoop.cpp`、`ExecutionContext.h` | 已有讀值指令：`GetEntityProp(Of)`、`QueryNearest`、`QueryNearCount`、`ReadBattleStat`、`ReadStatusEvent`；實體快照 `FEntityInfo`（位置、血、魔、攻防速、面向） |

**現有的「近符文」刻印**（已在引擎登記）：`var`、`player_stat`、`entity_prop`（＋`self_entity`、`nearest_enemy`）、`near_count`、`near_projectile_count`、`took_damage`、`status_event`、`entity_pos`、`entity_facing`。符文版要取代其中的一部分（第六節遷移）。

## 三、核心設計決定

### 3.1 符文＝刻印登記表裡的一種「角色」，不另開資料結構
- `EEngraveRole` 尾端追加 `Rune`（序號只能追加）。符文仍是 `FEngraveInst`（`DefId`＋`Fills`）放在 `FEngraveExpr` 裡，**存檔格式、`Validate`、巢狀、複製貼上全部沿用**，不需要新的序列化。
- **規則（資料模型強制）**：符文定義**不能有 `Typed` 插槽**，只能有 `Option`（選單）、`Text`、`Literal`（新增的 `ESlotKind::Literal`，尾端追加，只收數字字面值、不收運算式）。`Validate` 加一條錯誤碼 `RuneHasSlot`（尾端追加）；另有單元測試掃整張登記表確認。
- 符文只能出現在插槽裡：動作樹的根必須是動作／流程刻印（現有規則），符文當根會被擋；面板也不接受把符文拖進圖騰或空白處。
- 編輯器模型（`SkEd::Expr`）新增一種種類 `rune`，欄位 `Name`＝符文 Id、新增 `Params`（`std::map<string,string>`，選單與字面值都存成字串）；型別由登記表的輸出型別決定。

### 3.2 單一對象與多值對象
- 對象選單分兩群：**單一對象**（自己、最近敵人、眼前敵人、當前鎖定目標、攻擊者）——永遠代表一個實體或空實體；**多值對象**（友方、敵方、任意）——代表「符合的任何一個」（any）。
- 多值對象**只能出現在條件裡**（「任意敵方.血量 < 50%」成立＝存在一個）。放進純數值位置（例如設變數＝敵方.血量）→ `Validate` 報錯「友方／敵方／任意只能用在條件裡」，因為那不知道要取哪一個。【我補的規則，待確認】

### 3.3 「任意」怎麼求值（本計畫最難的一塊）
- 量詞範圍：**含多值對象的「最近的非邏輯條件祖先」整棵子樹**（比較、距離比較、實體狀態…）；遇到且／或／非／互斥或就停。所以「任意.血量<50% 且 自己.魔力>10」只有左半邊是量化的；同一個子樹裡同一個符文實例代表同一個實體；不同子樹各自獨立（你 2026-12-31 同意「各自獨立」）。【我補的界線，待確認】
- **為什麼不能直接用 `PreCode`**：`EmitCondExpr` 把葉節點的 `PreCode` 逐條貼進主程式，而 `JumpIfFalse`／`Jump` 的目標是**主程式的絕對位置**，`PreCode` 裡放迴圈會打亂位置。`ForEachNearby` 是整塊由編譯器展開的，不是葉節點能用的。
- **做法（建議）**：新增指令 `AnyEntityCond`（`EOpCode` 尾端追加）。負載＝對象篩選（任意／友方／敵方）＋一段**預先編譯好的子程式**（把受量化的子樹編成短路跳轉鏈，跳轉位置相對子程式自己）。執行時：向遊戲端要候選實體清單 → 逐一把該實體綁到「目前迭代實體」（執行脈絡已有 `CurrentIterEntity`、`SetEntityVars`）→ 跑子程式 → 有一個成立就把結果變數設 1 並停止。子程式裡的「任意」符文降階成「讀目前迭代實體的屬性」（`GetEntityPropOf`）。
- **候選清單**：由遊戲端提供（`Ctx.EntityQuery` 之外新增 `Ctx.EntityCandidates(篩選)`），只含**活著、已載入**的實體，不設半徑（你 2026-12-31 說不需要範圍）；範圍由條件本身（例如距離）決定。效能對策：子程式第一個葉節點若是「距離 ≤ N」可先用它縮小候選（之後優化）；被動技能每次評估都要跑，所以對同一技能同一幀的結果快取、且最多每 0.1 秒算一次。【我補的】
- **R0 技術驗證結論（2026-01-01，讀 `ExecutionLoop.cpp` 與 `SpellCompiler.cpp`）：可行。** 現成的「使用條件」門檻就是這個做法：`FSpellCompiler::CompileGuard(FCondExpr)` 編出一段條件子程式、`FExecutionLoop::EvaluateGuard(Ctx)` 在獨立的執行脈絡裡同步跑完、結果放變數 `_guard`。`AnyEntityCond` 只是對每個候選實體各跑一次這個流程，不需要退路。
  - 實作注意：子脈絡用複製目前脈絡取得（保留所有注入點與 `Globals`），複製前暫時把 `Ctx.Code` 搬走避免複製整份主程式；每個候選開始前重設變數，互不干擾。
  - 綁定方式：把候選實體 Id 存進量詞專用的實體變數（`_any_<前綴>_<索引>`），子程式裡的「任意」符文與多值對象降階成對這個變數做 `GetEntityPropOf`／`VecFromEntityVar`。
  - **同一個量詞子樹內，相同種類的多值對象共用同一個被綁定的實體**（例如「敵方.血量 > 敵方.魔力」是同一個敵人）；不同量詞子樹（例如且的兩邊）各自獨立。同一個條件不能混用不同種類（友方＋敵方、任意＋敵方），驗證會報 `MixedMultiSubject`。

### 3.4 有遊戲端資料的符文：一個通用指令，不是每個符文一個指令
- 新增指令 `ReadRune`（`EOpCode` 尾端追加）：負載＝符文 Id、`Subject`、`Arg1`、`Arg2`（`FName`）、`ResultVar`。執行時呼叫脈絡上的 `Ctx.RuneQuery(Id, Params) → FRuneValue`（數值／座標／條件／實體四種之一）。
- 遊戲端用 **提供者登記表**（`FRuneProviderRegistry`：`FName → 函式`）註冊；新增符文＝登記一個函式，不動列舉、不動編譯器。技能外掛不依賴遊戲模組（注入點規則）。
- 已有專用指令的符文（`var`、`near_count`、`took_damage`、狀態事件…）維持原指令，不走 `ReadRune`。

### 3.5 對象、屬性、類別都走資料表
- 「對象」「屬性」「狀態」「元素」「武器類別」「動作」選單的選項**由資料表產生**（現有的 `PlayerStats`／`EntityProps` 常數陣列改成讀表），名稱走資料。
- 實體種類用資料表 Id（`FName`），世界觀改名不壞檔。

## 四、階段

| 階段 | 內容 | 主要檔案 | 誰 | 測試 |
|---|---|---|---|---|
| **R0 技術驗證** | 讀 `ExecutionLoop` 確認子程式遞迴可行；`ISpellCasterHost`（或 `Ctx`）注入點命名；決定 `AnyEntityCond` 與退路 | 只讀、寫結論回本檔 | 雲端 | **完成**（結論見 3.3） |
| **R1 資料模型（已寫，未編譯）** | `EEngraveRole::Rune`、`ESlotKind::Literal`、`RuneHasSlot`、多值對象只能在條件的規則；符文定義表 `RuneDefs.cpp`（33 個，資料驅動）；選單表 | `Engraving.h/.cpp`、新增 `RuneDefs.*` | 雲端寫、電腦端編譯 | `AbilitySystem.Rune.Registry`（符文無 Typed 插槽、Id 不重複、選單非空）、`.Validate`（多值對象放數值位置被擋、符文當根被擋） |
| **R2 降階與指令（已寫，未編譯）** | 新指令 `ReadRune`、`AnyEntityCond`（尾端追加 `EOpCode`）；`FEngraveLowering` 認符文；量詞子樹編譯；`Ctx.RuneQuery`、`Ctx.EntityCandidates` | `OpCode.h`、`Instruction.h`、`Engraving.cpp`、`SpellCompiler.cpp`、`ExecutionLoop.cpp`、`ExecutionContext.h` | 雲端寫、電腦端編譯 | `.Lowering`（每個符文降階輸出）、`.VmAny`（假提供者：任意成立／不成立／候選為空、兩個「任意」獨立、且／或短路） |
| **R3 提供者（批次一，資料現成；已寫，未編譯）** | 眼前敵人、當前鎖定目標（`ASkillCreatorCharacter::LockedTarget`，只有 `AEnemy`）、攻擊者、情緒值、連擊數、狀態層數、離地高度、隨機數、準心命中點、實體屬性（符文版）、持有武器類別、持有物品、實體種類、比對相同、實體狀態（持有中）、狀態旗標（空中／水中／地面）、本幀受傷量 | 新增 `Source/SkillCreatorRuntime/.../RuneProviders.cpp`，註冊到登記表 | 雲端寫、電腦端編譯 | 遊戲內 `Rune.Dump <Id>` 指令印出當下值；自動測試用假世界 |
| **R4 提供者（批次二，要別的系統先到位）** | 實體行為（接 `FEntityActionLog::Did／AnyMatching`＝事件計畫 A5，需要 `IsHostileTo` 過濾友敵）、遊戲時間（遊戲時鐘 `UGameClockSubsystem` 已完成，2027-01-01 已接）、能量剩餘與本技能能量類別（能量類別還沒接）、身上附著元素（要核對元素附著狀態怎麼讀）、腳下材質（讀 CA 格）、實體標記（接〔附加標記〕）、迴圈第幾輪與技能已執行秒數（執行脈絡加計數器） | 同上＋ `ExecutionContext.h`、`ActivityHooks` | 雲端寫、電腦端編譯 | 同上；實體行為用假紀錄庫測視窗與友敵 |
| **R5 編輯器模型與轉接（已寫；規則層 g++ 實跑通過，轉接層未編譯）** | `SkEd::Expr` 加 `rune` 種類與 `Params`；型別推導、`SlotsOf`、`ExprText`；`SkEdExprConvert` 雙向轉換；舊種類自動轉符文（第六節） | `SkEdExpr.*`、`SkEdExprConvert.*`、`SkEdEngineCatalog.*` | 雲端寫（純 C++ 可用 g++ 實跑）、電腦端編譯 | 既有 `SkEdModelTests` 擴充：符文往返不變、型別規則、舊資料轉換；雲端可實跑 |
| **R6 面板 UI（已寫；編輯選單與欄位的規則層 g++ 實跑通過，Slate 畫面未編譯）** | 「分析」頁籤拆「運算／符文」兩個可展開區；符文方塊與在插槽內的顯示（圖示＋選單）；彈出圖示選單（對象→屬性兩層）；拖曳規則（符文只接受拖進插槽，否則提示）；符文圖示（33 個，走素材收件匣） | `SSkEdPanel.*`、`SSkEdSlot.*`、`SSkEdIcon.*`、`SkEdStyle.h` | 雲端寫、電腦端編譯與看畫面 | 既有 `SkEdSnapshotAutomationTest` 加符文畫面快照；`Hosts/SkillPanelHost` 實測 |
| **R7 存檔與遷移（編輯器端遷移已寫；`SpellMigrator`／存檔版本未動）** | 舊刻印 Id → 符文的對照表；讀檔時自動轉換；版本號＋`SpellMigrator`；`FillGraphDocs`／JSON 測試更新；存檔格式不變（符文沿用 `DefId`＋`Fills`） | `SpellMigrator.cpp`、`SpellSaveSystem.h`、`NodeContent.cpp`、`SpellGraphDocJsonTests.cpp` | 雲端寫、電腦端編譯 | `.Migration`（舊存檔讀進來結果等價、不能轉的保留並警告） |
| **R8 文件與驗收** | 更新 `engraving-mapping.md`、`skill-editor-model-mapping.md`、設定集；玩家可見的說明字串；整體驗收（第七節） | docs | 雲端 | 驗收清單 |

階段之間可平行：R1→R2 是主線；R3 與 R5 可在 R2 之後同時做；R6 要等 R5；R4 依賴別的系統，排在最後。

## 五、33 個符文各自要什麼（對照設定表）
- **單一對象（輸出實體）**：實體對象、眼前敵人、當前鎖定目標、攻擊者（`ReadRune`／既有 `QueryNearest`）；**任意**（`AnyEntityCond` 量詞綁定）。
- **數值（輸出數值）**：取變數、附近敵人數量、附近投射物數量（既有指令）；實體屬性、情緒值、能量剩餘、連擊數、迴圈第幾輪、技能已執行秒數、遊戲時間、狀態層數、離地高度、本幀受傷量、隨機數（`ReadRune`）。
- **座標**：準心命中點、錨點（`ReadRune`；錨點由「設錨點」流程刻印寫入執行脈絡，提供者讀它）；實體屬性選「位置／面向」時輸出座標。
- **條件**：本幀受到傷害（既有）；狀態旗標、實體狀態（剛施加／剛解除用既有 `ReadStatusEvent`，持有中用 `ReadRune`）、持有武器類別、身上附著元素、腳下材質、本技能能量類別、持有物品、實體種類、比對相同、實體行為、實體標記（`ReadRune`）。
- 細節（參數、來源）以 `docs/設定-技能符文.md` 為準，本計畫只負責怎麼做。

## 六、舊資料遷移（R7）
| 舊刻印 | 轉成 | 條件 |
|---|---|---|
| `entity_prop`（實體＝`self_entity`，屬性選單） | 符文「實體屬性」（對象＝自己） | 一定可轉 |
| `entity_prop`（實體＝`nearest_enemy`，半徑與第幾近為字面值） | 符文「實體屬性」（對象＝最近敵人，帶半徑與第幾近字面值） | 字面值才可轉 |
| `entity_prop`（實體是別的運算式，或半徑／第幾近是運算式） | **保留為舊刻印**（面板不再列出，讀得進來、存得回去），警告列提示「這個運算式用了舊式刻印，建議改用符文」 | 不轉 |
| 單獨的 `self_entity`、`nearest_enemy`（給瞬移座標等槽用） | 符文「實體對象」 | 同上規則 |
| `near_count`／`near_projectile_count`（半徑字面值） | 同名符文 | 字面值才可轉 |
| `status_event` | 符文「實體狀態」（對象＝自己，模式＝剛施加／剛解除） | 一定可轉 |
| `player_stat` | 符文「實體屬性」（對象＝自己） | 一定可轉（血量%、魔力%等衍生值要核對） |
| `var`、`took_damage`、`entity_pos`、`entity_facing` | 不變（`entity_pos`／`entity_facing` 因為有實體插槽，留在刻印；符文版的「實體屬性（位置／面向）」是另一條路） | — |
舊刻印 Id 永遠不刪除（存檔相容），只是不列在面板。`entity_prop` 等的移除是你 2026-12-31 決定的（刻印版實體屬性移除）：移除＝「面板不再提供、能轉就轉」，不是「讀不了」。

## 七、驗收
1. 單元測試全過（`AbilitySystem.Rune.*`、`SkEd` 模型測試、`SpellGraphDocJson` 測試）。
2. 在面板拖出「任意實體距離我 < 5 → 虛空擊」與「任意實體進入某座標 → 該座標爆炸」兩個範例，存檔、讀檔、施放，行為正確。
3. 舊存檔（含 `entity_prop`、`status_event` 的技能）讀進來能轉的都轉成符文，效果等價；不能轉的保留並提示。
4. 多值對象放進數值位置會被擋並說明原因；符文拖進圖騰或空白處被拒絕並提示。
5. 被動技能含「任意」時，場上 100 個實體仍不卡（每 0.1 秒一次、同幀快取）。

## 八、風險
- **量詞求值（3.3）**是最大風險，所以先做 R0 驗證；退路是展開成 `ForEachNearby`（要有半徑上限，與你「不要範圍」衝突，要再討論）。
- **改了 `.h`**（`EEngraveRole`、`ESlotKind`、`EOpCode`、`FEngraveIssue`、`Instruction.h`）：電腦端要關 Editor 一般 Build；`Engraving.h` 這類被廣泛引用的標頭會觸發大範圍重編。
- **兩層模型要同步**（`SkEd::Expr` 與 `FEngraveExpr`）：任何一邊漏改，轉接層會回報錯誤而不是默默丟掉（現有機制）；靠 R5 的往返測試守住。
- **圖示**：33 個符文圖示要另外做；走 `asset/inbox/gpt/` 流程（`docs/plan-ai-assets-trial.md`），未到位時用程式向量圖佔位（面板現有做法）。
- **效能**：被動技能每幀評估的成本（見 3.3）。

## 九、待你決定（都有預設，不決定也能開工 R0～R2）
1. 量詞範圍的界線（3.3）：「最近的非邏輯條件祖先」，可以嗎？
2. 多值對象只能用在條件裡（3.2），可以嗎？
3. 符文在面板上的**外觀**：和刻印要一眼分得出來。我的預設＝刻印維持圓柱方塊，符文做成較小的**六角徽記**（依型別著色：實體粉、數值黃、座標紫、條件綠，沿用現有插槽框色），圖示放中間；要不要換形狀？
4. 第一批做哪些（R3）：預設＝全部批次一；若要縮小範圍，請點名。

## 十、進度紀錄
- **R0**（2026-01-01）：完成，結論見 3.3。
- **R1**（2026-01-01，已寫未編譯）：`Engraving.h`（`EEngraveRole::Rune`、`ESlotKind::Literal`、`FEngraveDef::bLegacy`、`FRuneSubjects`、錯誤碼 `RuneHasSlot`／`MultiSubjectOutsideCondition`／`MixedMultiSubject`）；`RuneDefs.h/.cpp`（31 個新符文定義；`var`、`took_damage` 直接改成符文角色；`self_entity`、`nearest_enemy`、`entity_prop`、`near_count`、`near_projectile_count`、`status_event` 標為 legacy）；驗證（符文可放進插槽、Literal 不收刻印、多值對象規則 `CheckMulti`）。`player_stat` 保留為一般刻印（有百分比屬性，與符文版語意不同，不遷移）。
- **R2**（2026-01-01，已寫未編譯）：新指令 `ReadRune`（`FReadRuneArgs`）、`AnyEntityCond`（`FAnyEntityArgs`，放在 `CondExpr.h`）；積木型別 `EBlockType::ReadRune`；`SpellCompiler`／`NodeContent` 對應；`ExecutionContext` 新增 `FRuneQuery`／`FRuneValue` 與注入點 `RuneQueryFn`、`EntityCandidatesFn`；`ExecutionLoop` 兩個處理；`Engraving.cpp` 降階（`LowerSubject`、`MakeReadRune`、`LowerRuneCondVar`、量詞 `LowerQuantified`）。
- 測試 `AbilitySystem.Rune.Registry／Validate／Vm／Any`（`Private/Tests/RuneTests.cpp`）。
- **電腦端要做**：關 Editor → 一般 Build（改了 `OpCode.h`、`BlockType.h`、`Instruction.h`、`CondExpr.h`、`ExecutionContext.h`、`Engraving.h`）→ 跑 `AbilitySystem.Rune.*` 與既有 `AbilitySystem.Engrave.*`、`AbilitySystem.VM.*`、`AbilitySystem.NodeContent.*` 確認沒有壞。
- **R3**（2026-01-01，已寫未編譯）：`Private/SpellHost/SpellHostRunes.h/.cpp`——提供者登記表（`SpellHost::RegisterRuneProvider`）；`BindRunes` 補上 `SelfEntityIdFn`（原本遊戲端沒綁，「自己」一直讀不到）、`EntityCandidatesFn`（活著的實體、不含自己、依敵對關係篩友方／敵方）、`ProjectileCountFn`（世界座標 100 cm＝1 格）、`RuneQueryFn`；`EntityByIdFn` 由「敵人」擴大為「所有存活實體」（傷害與移動仍只作用在敵人）；已登記 18 個提供者：眼前敵人、當前鎖定目標、攻擊者、情緒值、隨機數、離地高度、準心命中點、狀態旗標（空中／地面／水中）、實體狀態（持有中）、狀態層數、持有武器類別、持有物品、身上附著元素、腳下材質、實體種類、比對相同、實體行為、能量剩餘；測試 `SkillCreatorRuntime.Rune.Providers`。
  - **已知近似**（電腦端要實測）：眼前敵人與準心命中點用「施法者位置＋`HostAimDir()`」當射線（玩家的攝影機位置與起點要核對）、沒判斷地形遮擋；身上附著元素目前只讀本體元素 `NativeElement`；持有物品只支援手持；持有武器類別與物品只支援施法者自己；攻擊者靠活動紀錄短窗（2 秒）且只有填了對象的出招（敵人近戰與遠程）看得到；能量剩餘先回傳總 MP（能量類別未接）。
- **R4（部分）**：技能已執行秒數（引擎自己的 `ElapsedSeconds`，在 `ReadRune` 裡直接回答）已做。**尚未做**：迴圈第幾輪（`RepeatN`、`ForEach`、`While` 各有各的計數，要加統一的迴圈索引堆疊）、錨點（「設錨點」目前只存方塊快照，沒有座標，要補中心座標並以名稱索引）、本幀受傷量、連擊數（要先找到連擊系統的資料）、實體標記（接〔附加標記〕）、本技能能量類別（能量類別未接）、實體狀態的「剛施加／剛解除」（`StatusEventFn` 遊戲端還沒綁，要在異常狀態系統加事件旗標）、持有物品的「背包」位置。這些符文在登記表裡都已定義，但沒有提供者時讀到 0／空／不成立（不會當機，也不會報錯）。
- **R5**（2026-01-01）：`Model/SkEdRunes.h/.cpp`（純 C++：31 個符文的型別／中文名／必填參數／顯示順序表、`RuneType`、`RuneText`、`RuneMissingRequired`、多值對象判斷）；`SkEd::Expr` 新增 `Params`（符文參數，字串）；`SkEdExpr.cpp` 的 `TypeOf`、`ExprText`、`HasHole` 認得符文；`Adapter/SkEdExprConvert.cpp` 雙向轉換（選單／文字→文字、字面數字→數字）。**規則層已用 g++（`-Werror -Wconversion` 等最嚴設定）實跑通過**：`sh Plugins/SkillEditorUI/Tests/run_rune_tests.sh`（型別、文字、必填、多值對象、遷移全過）。轉接層與 UE 測試 `SkillEditorUI.Rune.TableMatchesEngine`（編輯器符文表與引擎登記表對照）、`.RoundTrip`（往返不變、最近敵人的字面數字、舊刻印讀入自動轉符文）未編譯。注意：既有的 `run_model_tests.sh` 在這個環境就編不過（`SkEdViewTests.cpp` 與 `SkEdModelTests.cpp` 用到已不存在的 `Node::Actions`、`AddNode` 回傳型別），是先前就有的問題，與符文無關，先記著。
- **R7（編輯器端）**：`MigrateToRunes`（自己／最近敵人的屬性→`rune_attr`、單獨的自己／最近敵人→`rune_entity`、附近數量→`rune_near_*`、狀態事件→`rune_status`）；`FromEngraveExpr` 讀入引擎刻印後一律先轉一次，所以舊存檔讀進面板就是符文，存回去寫的是符文 Id。轉不了的（實體是別的運算式）保留舊種類。`player_stat` 不轉（有百分比屬性），`var`、`took_damage` 在編輯器維持原種類（引擎端已改成符文角色）。**尚未做**：`SpellMigrator`／存檔版本號（引擎端圖資料不需要，因為舊刻印 Id 仍可讀）。
- **R6**（2026-01-01，Slate 畫面未編譯、規則層已實跑）：規則層（`SkEdRunes`／`SkEdExprEdit`）——`MakeExprByKey("rune:<Id>")`、`ChoicesFor` 動態加入符文（條件槽收條件符文為原生、數值符文為「自動轉換」；座標槽收實體符文為自動轉換）、`FieldsOf`／`SetField` 依參數產生選單與輸入框（對象選單 8 項、選「最近敵人」才出現第幾近與半徑、實體對象只有自己／最近敵人）、`HasHole`（必填文字沒填）；舊鍵 `st`／`eattr`／`nen`／`npr`／`self`／`nearest` 不再列在選單，但 `MakeExprByKey` 仍建得出（讀舊檔）。畫面——`SSkEdPanel`「分析」頁籤：「運算」組（比較、邏輯、四則、距離、座標分量、座標、實體位置）＋四個符文組（實體粉、數值黃、座標紫、條件綠，沿用插槽框色；取變數、目前世代、本幀受到傷害放進對應的組），符文方塊只能拖進插槽（點擊會提示）；`SSkEdSlot` 新增符文的顯示（圖示＋各參數欄位橫向排開）。符文圖示 key 是 `rune:<Id>`，還沒有專屬圖示時圖示元件會退回顯示名稱第一個字（圖示走素材收件匣，之後補）。
  - 外觀：見下面「R6 外觀」（2026-01-01 已做，六角徽記）。
- **R4 追加**（2026-01-01，已寫未編譯）：錨點（引擎記「設錨點」時施法者的位置 `LastAnchorPoint`，`rune_anchor` 不再有名稱參數）；本幀受傷量（`UCombatStateSubsystem::DamageTakenThisFrame`，`OnPlayerTookDamage(float Amount)` 由玩家受傷處傳入，目前只有玩家）。**仍沒做（5 個符文沒有提供者）**：連擊數（找不到連擊系統的資料）、迴圈第幾輪（要統一迴圈索引堆疊，`RepeatN`／`ForEach`／`While` 各有各的計數）、實體標記（接〔附加標記〕）、本技能能量類別（能量類別未接）；另有「實體狀態」的剛施加／剛解除（`StatusEventFn` 遊戲端未綁）。

- **R4 再追加**（2026-01-01，已寫未編譯）：迴圈第幾輪——`FExecutionContext::LoopIndexStack`（從 1 開始、最內層在最後；`RepeatPush`／`ForEachStart`／`WhileCheck` 第一輪推入，`RepeatStep`／`ForEachStep`／`WhileCheck` 遞增，迴圈結束與 `LoopBreak` 彈出），`ReadRune` 的 `rune_loop_index` 由引擎自己回答，不在迴圈裡＝0。實體狀態剛施加／剛解除——`USpecialStatusComponent` 記各狀態「第一層加上／最後一層解除」的幀號（`StatusEventRecently`，本幀或上一幀都算，因為 Tick 順序不固定），`BindRunes` 綁上 `StatusEventFn`（只支援施法者自己）。**仍沒有提供者（4 個）**：連擊數、遊戲時間、實體標記、本技能能量類別。

- **R4 再追加二**（2027-01-01，已寫未編譯）：遊戲時鐘其實已存在（`UGameClockSubsystem`，先前文件「`plan-game-clock.md` 未實作」是過時的）；`rune_game_time`（hour／day）與 `rune_flag` 的白天／夜晚已接上。**仍沒有提供者（3 個）**：連擊數、實體標記、本技能能量類別。

- **R4 再追加三**（2027-01-01，已寫未編譯）：**查證結果：專案原本沒有連擊計數器**（設定-技能符文寫的「連擊系統已有」不實）。只有 `FCharacterStats` 的二／三連擊率、抗連擊率（機率），以及積木「讀取連擊數」＝本次技能命中的圖騰數（`ExecutionLoop` `comboCount`＝`HitTotems.Num()`，不是時間窗連擊）。現新增 `UCombatStateSubsystem::ComboCount`（玩家每次有效命中＋1；`ComboWindowSeconds`＝3 秒沒再命中歸零；`bComboBreakOnHurt`＝被打是否中斷，預設否）與 `rune_combo` 提供者。**待你決定**：視窗長度、被打是否中斷、積木「讀取連擊數」是否改讀這個真連擊、NPC／敵人是否也要連擊。**仍沒有提供者（2 個）**：實體標記、本技能能量類別。

- **R4 再追加四**（2027-01-01，已寫未編譯）：連擊改為 per-entity 追蹤器（`FComboTracker`，綁戰鬥傷害管線，玩家／敵人／NPC 都有；視窗最多 3 秒、被打中斷），並新增 3 個符文：打擊間隔（秒）、準拍打擊（條件）、連續準拍數——符文共 36 個。細節見 `docs/plan-連擊系統.md`。

- **R4 再追加五**（2027-01-01，已寫未編譯）：**最後兩個提供者完成，36 個符文全部有實作**。能量剩餘／本技能能量類別——能量類別＝MP 類型 Id（`ManaTypeKey`）：新增 `ISpellCasterHost::HostGetManaOf(Key)`（玩家讀對應 `FManaSlot`、其他預設回總 MP）、`USpellCaster::CurrentSpellUsesMana`（最近一次施放的技能整構用到哪些 MP 類型）；實體標記——`USpellCaster::HasMarkOn`（只看施法者自己放的標記，名稱＝定義圖騰名，空＝任何標記）。限制：本技能能量類別看「最近一次施放的技能」，多技能同時執行時可能不準；標記只認自己放的。

- **符文圖示**（2027-01-01，你說「做」）：34 個符文（面板符文選單列出的全部）都畫了簡易佔位圖示，key＝`rune:<Id>`，放在 `scripts/skill-icons-extra.json`（`SkEd_299`～`SkEd_332`），PNG 與 `SkEdIconManifest.inc` 已重生；電腦端要再匯入一次圖示並 Build。精緻版走素材收件匣，之後再排。

## 十一、接下來
1. **電腦端**：關 Editor → 一般 Build（改了多個 `.h`）→ 跑 `AbilitySystem.Rune.*`、`SkillCreatorRuntime.Rune.Providers`、`SkillEditorUI.Rune.*`，以及既有的 `AbilitySystem.Engrave.*`、`AbilitySystem.VM.*`、`AbilitySystem.NodeContent.*` 確認沒有被改壞；開面板看「分析」頁籤。
2. **遊戲內實測**：拖出「任意實體距離我 < 5 → 虛空擊」與「任意實體進入某座標 → 該座標爆炸」兩個範例（驗收 2）；實測眼前敵人的射線起點、準心命中點、鎖定目標、`Activity.Log` 與「實體行為」符文。
3. **你決定**：符文外觀（六角徽記或維持現在的方塊）、圖示（走素材收件匣）；剩下 2 個提供者要等對應系統（附加標記、能量類別）。
4. **我接著可做**：迴圈第幾輪（統一迴圈索引）、實體狀態的剛施加／剛解除（在異常狀態系統加事件旗標）（遊戲時間也已接上時鐘）。
- **R6 改版（2026-01-01，你要求「符文另開一區」）**：符文不再放在「分析」頁籤裡，改成面板左側最上面那個開關的**第三段**——「圖騰｜刻印｜符文」。`SSkEdSwitch` 擴成可選的三段（`LabelC`；兩段時畫面與行為不變，三段時旋鈕寬度＝(整條寬−8)/段數、點擊依位置分三段）；`SSkEdPanel::PaletteTab` 新增 2＝符文；「分析」頁籤現在只剩「運算」（比較、邏輯、四則、距離、座標分量、座標、實體位置，加待做的列表取值）；符文頁列四組（實體粉、數值黃、座標紫、條件綠；取變數、目前世代、本幀受到傷害放進對應的組）。符文頁沒有子分頁圓鈕（那排圓鈕只在「刻印」分頁顯示）。未編譯、未看畫面。
- **R6 外觀（2026-01-01，你說「做」，已寫未編譯未看畫面）**：符文用**六角形徽記**（尖頂），和刻印的圓形徽記一眼分得出來；顏色＝輸出型別色（實體粉 `0xFF7AC8`、數值黃 `0xFFE14D`、座標紫 `0xB58CFF`、條件綠 `0x4DFFA0`，與插槽框色一致）。做法：`SSkEdIcon` 新增 `bHex`（外框色→深色底→偏亮內芯三層同心六角形，Slate 沒有現成的填滿多邊形，所以用同心描邊近似：`FPainter::HexFill`／`HexOutline`／`HexPoints`）；`SSkEdTile::EStyle::Rune`（邊與底用 Group 主題色，徽記 `bHex`）；符文頁的方塊（含取變數、目前世代、本幀受到傷害）與槽內的符文都用它。電腦端要看：六角形有沒有被裁切（尖頂上下比左右長）、同心描邊有沒有縫或太吃效能（每個符文約 3 層、每層約 20 圈線）、滑過發光。圖示貼圖（`rune:<Id>`）到位前顯示名稱第一個字。
