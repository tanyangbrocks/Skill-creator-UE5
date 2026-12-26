# 編輯器資料模型（SkillEditorUI 的 `SkEd::Graph`）⇄ 引擎存檔格式（`FSpellGraph`＋`FNodeContent`）對照表

*建立：2026-12-24 ｜ 狀態：依據**實際讀過的原始碼**（檔案名稱見每節），沒有編譯 ｜ 用途：寫轉接層（`Plugins/SkillEditorUI`）時照表對欄位，不用猜 ｜ 相關：`docs/skill-save-format.md`、`docs/plan-skill-node-graph.md`、`docs/plan-skill-editor-ue5-ui.md`*

來源檔案：`Plugins/AbilitySystem/Source/AbilitySystem/Public/` 的 `SpellGraph.h`、`NodeContent.h`、`Engraving.h`、`SpellGraphSaveData.h`、`ContentSaveData.h`、`TotemLibrary.h`、`SpellArray.h`、`ManaType.h`，以及 `Private/Engraving.cpp`（刻印註冊表 `BuildDefs()`）與 `Private/NodeContent.cpp`（`ResolveModifier`、`ActionPoints`）。

> **一句話**：引擎的存檔格式是「**節點圖（FSpellGraph）＋每個節點的刻印內容（FNodeContent）**」，沒有座標；編輯器的 `SkEd::Graph` 多了座標、大小、懸空刻印、修飾格子座標，並且運算式用「種類字串」而不是引擎的「刻印註冊表＋插槽」。轉接層要做的就是在兩者之間轉換，並把**引擎還沒有的功能**（第六節）補上或明確降級。

## 一、整張圖

| 編輯器 `SkEd::Graph` | 引擎 | 備註 |
|---|---|---|
| `Form`（"Instant"／"Declare"／"Passive"） | `FSpellGraph::Form`（`ESpellForm`：Instant／Declare／Passive）；存檔 `FSpellGraphSaveData::FormOrdinal` | 一對一；存檔用序號，只能尾端追加 |
| `Nodes` | `FSpellGraph::Nodes`（`TArray<FGraphNode>`） | |
| `Entry` | `EntryNodeId` | |
| `NextId` | `NextNodeId` | |
| 常數 `MaxEnergyTotems`＝3 | `MaxEnergyTotems`（預設 3，**遊戲可覆寫**） | 轉接層要把引擎的值帶進編輯器，不要寫死 |
| `BaseMp`（20） | **沒有對應**。技能施放用 `FSpellArray::BaseMpCost`；右側統計列接進施放在引擎計畫 P4 | 原型的 MP 顯示是示意 |
| `Contents`（`map<int, Content>`） | `FSpellGraphContents`＝`TMap<int32, FNodeContent>`；存檔 `FNodeContentSaveData` | |
| `Floats`（懸空刻印） | **沒有對應** | 編輯器專有；存檔需新欄位（見第六節） |
| 整份文件 | `FSpellGraphDocSaveData`＝`FSpellGraphSaveData`＋`FNodeContentSaveData`（各有 `FormatVersion`，目前皆為 1） | 載入只檢查格式；刻印型別問題交給驗證器 |

## 二、節點（`SkEd::Node` ⇄ `FGraphNode`）

| 編輯器 | 引擎 | 備註 |
|---|---|---|
| `Id` | `Id`（`INDEX_NONE`＝無效；存檔要求正數且不重複） | |
| `Kind`（"Energy"／"Define"／"Structure"） | `Kind`（`EGraphNodeKind`） | 字串 ⇄ 列舉，序號：Energy 0、Define 1、Structure 2 |
| `Structure`（"If"／"Repeat"／"Branch"／"Execute"／"Choice"／"Require"） | `Structure`（`EStructureKind`：If、Repeat、Branch、Execute、Choice、Require，序號依此順序） | |
| `Ports`（`map<string,int>`） | `Ports`（`TMap<FName,int32>`）；存檔 `Links`（`FGraphLinkSave{Port, Child}`，依埠名排序） | 埠名稱相同：Out、Body、Then、Else、Gate、After、Arm0… |
| `Mana`（`vector<string>`） | `ManaTypes`（`TArray<FName>`，最多 `MaxManaPerEnergy`＝3） | key 形式如 `wu_dao`（`FManaType::Key`），與原型相同 |
| `Name` | `Name`（`FName`；Define 才有，同圖不可重複） | 原型的 `Name` 欄位只當節點備註 |
| `Trigger`（"WhileTrue"…） | `IfTrigger`（`EIfTrigger`：WhileTrue、RisingEdge、FallingEdge、FirstTrue） | |
| `Mode`（"Count"…） | `RepeatMode`（`ERepeatMode`：Count、While、Until、ForEachNearby） | |
| `BranchMode`（"Random"…） | `BranchMode`（`EBranchMode`：Random、Sequential、OddEven） | |
| `Count` | `RepeatCount` | 另有 `FNodeContent::Count`（刻印樹）可覆蓋 |
| `Arms` | `BranchArms`（範圍 `MinBranchArms`=2～`MaxBranchArms`=8） | 編輯器常數 `MinArms`／`MaxArms` 相同 |
| `X, Y, W, H` | **沒有對應** | `docs/plan-skill-node-graph.md` 第 64 行：「位置可由結構算出，不必儲存座標」。後果：**沒有上游的根節點（多個能量圖騰、定義圖騰、尚未接線的節點）重新載入後位置會丟失**，需新欄位（見第六節） |

連線規則：編輯器的 `LinkError`（回傳字串）對應引擎的 `FSpellGraph::Connect`（回傳 `EGraphConnectResult`：SelfLink、ParentNotFound、ChildNotFound、InvalidPort、PortOccupied、ChildAlreadyLinked、ChildIsRoot、WouldCycle）。兩邊**門檻埠只接使用條件**這條規則一致：引擎在 `Connect` 內檢查（`SpellGraph.cpp:168-169`，違反時回傳 `InvalidPort`，所以編輯器的「門檻埠接執行／使用條件接一般埠」兩種錯誤在引擎都是同一個結果碼，要自己分辨文字）；轉接層載入後呼叫 `FSpellGraph::Validate` 取得 `FGraphIssue`（含給玩家看的繁體中文訊息）。

## 三、節點內容（`SkEd::Content` ⇄ `FNodeContent`）

| 編輯器 | 引擎 | 備註 |
|---|---|---|
| `Cond`（`ExprPtr`，條件式） | `Cond`（`FEngraveExpr`；`Root` 無效＝沒放） | 運算式轉換見第五節 |
| （重複次數、半徑在原型是節點上的數字） | `Count`、`Radius`（`FEngraveExpr`）、`QueryVar` | 原型只有純數字；引擎允許刻印樹，但「字面數字或變數」之外的樹降階尚不支援 |
| `Actions`（`vector<Act>`） | `Actions`（`TArray<FActionEntry>`） | 第四節 |
| `Mods`（能量圖騰的全域修飾） | `GlobalMods`（`TArray<FModifierEntry>`） | 只對入口能量圖騰有意義 |
| — | `MpCost`（被動形態執行圖騰每次扣的 MP，呼叫端算） | 編輯器不編輯 |

## 四、動作與修飾

### 動作（`SkEd::Act` ⇄ `FActionEntry`）
| 編輯器 | 引擎 |
|---|---|
| `Id`＝`act_summon`／`act_area`／`act_projectile`（有選項的合併動作） | `MergedId` 同名；`Option` ⇄ 選單值（summon：minion、turret、guardian、weapon、building、vehicle；area：fan、around、distant、beam；projectile：energy、physical） |
| `Id`＝`act_technique`（含 `sword`、`punch` 選項）等其他 `act_*` | 舊動作刻印編號 `LegacyActionId`（例如 `act_area_fan`）；`TechniqueOptions()`＝sword、punch |
| `Id`＝`flow_*`（流程刻印） | `Expr`（`FEngraveExpr`，根是 Flow 角色的刻印定義）。對照：`flow_setvar`→`set_var`；`flow_setprop`→`set_entity_prop`；`flow_wait`→`wait`；`flow_broadcast`→`broadcast`；`flow_anchor`→`anchor`；`flow_rewind`→`rollback`；`flow_end`→`terminate`。**`flow_loopctl`、`flow_call`、`flow_cast` 在引擎註冊表裡沒有定義**（第六節） |
| `act_teleport` ＋ `Dest` | 註解寫「移動到實體＝瞬移的引擎端」：`Dest` 為座標→`teleport_to`（插槽 `dest`：Vector）；為實體→`move_to_entity`（插槽 `entity`：Entity）。編輯器只列「瞬移」一個 |
| `Param`（文字參數，如變數名稱） | 對應刻印的 `TextSlot`（`Fills[...].Text`） |
| `Mods` | `Mods`（`TArray<FModifierEntry>`） |
| — | `ManaTypeKey`（舊動作刻印：此圖騰插槽注入的 MP 類型；遷移舊存檔時帶入） |

### 修飾（`SkEd::Mod` ⇄ `FModifierEntry`）
| 編輯器 | 引擎 | 備註 |
|---|---|---|
| `Id`、`Option` | `Id`、`Option` | 合併刻印 `attach_status`／`attach_element`／`attach_law` 的選單值要照引擎選項：狀態用英文 `Stun、Burn、Bleed、Petrify、Fear、Paralysis、Frozen、InstantDeath、SuperArmor、Invincible`；元素 `metal、wood、water、fire、earth、ice、wind、light、dark、thunder、poison`；法則 `time、space、genesis、causality、cycle、life_death、soul、yin_yang、extreme、infinite、create、dimension、world、chaos`。**原型用中文選項（暈眩、金、時間…）**，轉接層要做中英文對照 |
| `Points`（int） | `Points`（float） | |
| `GridX`、`GridY` | **沒有對應** | 修飾格子位置（第六節） |

### 能力點
- 修飾：引擎 `FEngraveData::TotalAbilityPointCost() = (限制型 ? -1 : 1) × (BaseCost + Points)`；編輯器 `ModAp = (限制型 ? -1 : 1) × (選項點數或基礎點數 + Points)`。**公式相同**，編輯器的「基礎點數」＝引擎的 `BaseCost`（合併刻印時＝對應舊刻印的 `BaseCost`，由 `ResolveModifier` 換回舊編號後查 `FTotemLibrary::FindEngraving`）。
- 動作：引擎 `FNodeContentLowering::ActionPoints`＝動作刻印的 `BaseCost`（`Points` 視為 0）＋該動作預設圖騰的 `BaseAbilityPointCost`（查 `DefaultActionEngraveId()` 反向對應）＋所有修飾點數。編輯器 `ActionAp`＝選項點數（或動作點數）＋修飾點數。轉接層的 `ISkEdCatalog::FindAction` 回傳值應等於引擎 `ActionPoints`（不含修飾）。
- 等級門檻：`FEngraveData::RequiredPlayerLevel`、`FTotemData::RequiredPlayerLevel`；編輯器清單的鎖定要取這兩個值。

## 五、運算式（`SkEd::Expr` ⇄ `FEngraveExpr`）

引擎的運算式是**資料驅動**：`FEngraveExpr` 有 `Nodes`（`FEngraveInst` 陣列，每個有 `DefId` 與 `Fills` 插槽表）和 `Root`；每個插槽有型別（`ESlotType`：Condition、Number、Vector、Entity、List、TotemRef）與填法（`Typed`／`Option`／`Text`），子刻印用**索引**引用。編輯器的運算式是樹狀、以種類字串區分。轉換要遞迴：每個 `SkEd::Expr` 變成一個 `FEngraveInst`，子運算式變成 `Fills[slot].Child` 索引。

| 編輯器種類 | 引擎刻印 id（插槽） | 差異 |
|---|---|---|
| `cmp`（a, op, b；op 為 `< ≤ ＝ ≥ > ≠`） | `cmp`（`left`:Number、`op`:Option `== != < <= > >=`、`right`:Number） | op 字元要轉換；**引擎只比較數值**，編輯器允許座標用 `＝`／`≠` 比（第六節） |
| `and`／`or`／`not` | `and`／`or`／`not`（`a`、`b`:Condition） | 一致 |
| `xor` | **沒有** | 第六節 |
| `hurt` | `took_damage` | |
| `st`（狀態剛施加／解除） | **沒有** | 第六節 |
| `const` | 不是刻印；用插槽的 `Fills[slot].bHasNumber／Number` | |
| `var` | `var`（`name`:Text） | |
| `attr`（實體＋屬性：血量、最大血量、魔力、攻擊力、防禦力、移動速度、位置、面向） | 分兩個：`player_stat`（`stat`:Option `hp、mp、hpPct、mpPct`）與 `entity_prop`（`entity`:Entity、`prop`:Option `hp、maxhp、mp、maxmp、x、y、z`） | 引擎**沒有「屬性吃實體插槽」的統一形式**，也沒有攻擊力、防禦力、移動速度、面向；「位置」要用 `entity_pos`（Vector） |
| `epos` | `entity_pos`（`entity`:Entity）→ Vector | |
| `selfent` | **沒有**（只有 `nearest_enemy`） | 第六節 |
| `nearest` | `nearest_enemy`（`radius`、`index`:Number）→ Entity | |
| `bin`（＋－×÷，可吃座標） | `math`（`a`、`op` `+ - * /`、`b`:Number）與 `vec_op`（`a`、`op` `+ -`、`b`:Vector） | **座標×數值、座標÷數值、數值×座標在引擎沒有**（第六節）；符號要轉（`＋`→`+`、`×`→`*`、`÷`→`/`、`－`→`-`） |
| `dist`、`comp` | **沒有** | 第六節 |
| `near`（附近敵人／投射物數量，半徑） | `near_count`（`radius`:Number）只有敵人 | 投射物數量沒有 |
| `coord` | `coord`（`x`、`y`、`z`:Number）→ Vector | |
| `vop`（座標加減） | `vec_op` | |

型別代號對照：`'b'`＝Condition、`'n'`＝Number、`'v'`＝Vector、`'e'`＝Entity；編輯器的 `'m'`（數值或座標的多型槽）與 `'x'`（不合理組合）**引擎沒有**；引擎的 `List`、`TotemRef` 編輯器目前沒用。

## 六、引擎目前沒有、編輯器有的東西（轉接層與引擎要補的清單）

1. **版面座標**：節點 `X、Y`（至少是沒有上游的根節點）→ 存檔要新欄位，或編輯器另存一份「編輯器版面」。
2. **懸空刻印**（`Floats`）→ 編輯器專有，存檔要新欄位（例如 `EditorFloating`）或另存編輯器資料，**不能進引擎的執行資料**。
3. **修飾格子座標**（`GridX／GridY`）→ `FModifierSave` 要新欄位；否則重新載入後格子位置會重排。
4. **運算式**：`xor`、`st`（狀態剛施加／解除）、`dist`（距離）、`comp`（座標分量）、`selfent`（自己）、投射物數量、統一的「實體屬性」（吃實體、含攻擊力／防禦力／移動速度／面向）、座標的乘除、座標比較（＝／≠）、多型 `'m'` 槽。這些在引擎的 `BuildDefs()` 都沒有定義；**要用就得先在 `Engraving.cpp` 補刻印定義、降階（`FEngraveLowering`）與執行端指令**。屬於引擎計畫，不在編輯器外掛範圍。
5. **流程刻印**：`flow_loopctl`（跳出／繼續）、`flow_call`（呼叫定義）、`flow_cast`（施放其他技能）在 `FEngraveRegistry` 沒有定義。
6. **選單值**：附加狀態／元素／法則在原型是中文、引擎是英文鍵（第四節）。

## 七、轉接層的最小實作順序（建議）
1. **`ISkEdCatalog` 實作**：動作與修飾的能力點、選項、等級門檻，全部查 `FTotemLibrary`／`FNodeContentLowering`（第四節公式）。
2. **圖 → `FSpellGraph`**：節點、埠、參數（第二節）；用 `FSpellGraph::Validate` 取得問題清單。
3. **內容 → `FNodeContent`**：先做能對應的運算式（第五節表中有引擎對應的），其餘降級（見第八節）。
4. **反向**：`FSpellGraphDocSaveData` → 編輯器模型；位置不存在的節點用 `RelayoutGraph` 排。
5. 版面座標、懸空刻印、格子座標的存放位置，等第六節的決定。

## 八、遇到引擎沒有的功能時的建議做法（待使用者決定）
- **方案 A（建議）**：編輯器端照原型保留這些功能，但存檔／降階時若遇到引擎不支援的運算式，**拒絕轉換並顯示「這個刻印引擎還不支援」**（與引擎 `Unsupported` 問題碼的精神一致），同時把清單寫進引擎計畫逐項補。
- 方案 B：編輯器先隱藏這些刻印，等引擎補完再開放。
- 兩者都不需要改編輯器規則層。

## 2026-12-24 補記：引擎已補上的運算（未編譯）

D3／D4／D5 對應的引擎端（`Engraving.cpp`、`ExecutionLoop.cpp`、`SpellCompiler.cpp`）與轉換器（`SkEdExprConvert.cpp`）已寫好，編輯器的互斥或、狀態剛施加／解除、距離、座標分量、自己、附近投射物數量、座標乘除與比較、實體面向、攻擊／防禦／移動速度都不再被轉換器擋掉。上面各節寫的「引擎沒有」以此為準更新。**全部未編譯、未執行**；遊戲端要提供 `SelfEntityIdFn`、`ProjectileCountFn`、`StatusEventFn` 與 `FEntityInfo` 的攻擊／防禦／速度／面向（見 `spell-host-interface.md`）。
