# NPC 通用架構計畫（2026-12-26）

> 狀態：**程式已寫、未編譯**（雲端沒有 UE5；`.h` 有變動，電腦端要關 Editor 後一般 Build）。
> 目標：先把「所有 NPC 子類共用」的架構做好，之後新增子類（商人、旅行者、罪犯…）只加資料與少量專屬邏輯。
> 範圍：只做通用架構；15 個子類中除游蕩詩人外都「暫不實作」，只在行為資料表留示範列（不會被生成）。

## 一、行為資料化（`NPCBehavior.h/.cpp`，Core）
`FNPCBehaviorDef`（以子類 Id＝FName 為 key，`FNPCBehaviorRegistry::Get/All`）：MaxHp、WanderRadiusUnits（格）、SecPerUnit（走 1 格秒數）、OnHurt（Fight/Flee/None）、HostileCooldownSec、bAggressive＋AggroRangeUnits、bInteractable＋InteractKind（Talk/Trade/Quest）＋TalkRangeUnits、bStartsUnconscious、GoodsSlots。
- 查不到子類 → 預設值（中立遊蕩者）。數值為【我補的，待確認】；詩人以外的列是示範，名字與數值之後依世界觀調整。
- `ANPCCharacter::InitializeIdentity` 查表套用（血量、反擊冷卻、昏迷、物品格）；`ANPCAIController` 的遊蕩半徑與步速改讀 Behavior。
- 測試：`SkillCreatorCore.NPC.BehaviorRegistry`。

## 二、互動入口
`ANPCCharacter` 實作 `IInteractable`（右鍵→`BeginTalk`＋開對話介面）。因 NPC 是 Pawn、Visibility 射線不一定打得到，`ASkillCreatorCharacter::UpdateInteractableTrace()` 加後備：視線離 NPC 身體中心 ≤0.75 格、且在互動範圍內就算對準（取最近）。

## 三、玩家對話介面（M-NPC-5，`UNPCDialogueWidget`）
C++ 建 UI（NativeOnInitialized）：標題（NPC 名）、對話紀錄（ScrollBox）、輸入框（Enter 送出）、送出／離開按鈕、Esc 離開。送出→`TriggerDialogue(輸入)`（現回傳 bool；大腦未就緒顯示「對方沒有回應」）；NPC 回覆經 `OnReply` 委派加進紀錄；NPC 端結束（走遠、受傷）經 `OnTalkEnded` 關閉介面。

## 四、共用狀態機
`ENPCState`：Unconscious > Talking > Flee > Combat > Follow > Wander，由旗標（bUnconscious、bTalking、bFleeRequested／FleeRemaining、Disposition、FollowTarget）算出（`GetNPCState()`）。AI Tick 依狀態切換：對話與昏迷站著不動（對話中轉向玩家）。
- 被打：依 `OnHurt` → 反擊（Hostile）／逃跑 FleeRemaining 秒／無反應；並結束對話。
- 對話中玩家離開 `TalkRangeUnits` 自動結束。
- 罪犯類（bAggressive）：中立時玩家進入警戒範圍轉敵對。

## 五、行動執行器
NPC 持有 `Goods`（FItemStack 陣列，格數由 Behavior 決定）；`GiveGoodsTo(玩家, 物品, 數量)` 透過玩家背包 `TryAdd`。`GiveItem` 行動改為實作（給持有物品的第一格 1 個；ENPCAction 還不帶「哪個物品」，之後 Parser 要加欄位）。Trade／CastSpell／PlaceTile／BreakTile 仍是明確登記的佔位（無交易介面／貨幣／NPC 技能欄）。

## 六、批量預先生成（M-NPC-7）
`ANPCSpawnController` 維持 3 個預先生成好的身分池（`Batch_<子類>_<序號>`，一次只生一個，生完補下一個）；生成 NPC 時優先領池中同子類 Id（`LoadOrGenerate` 直接讀回存檔），池空退回現場生成。已知限制：若生成失敗而回呼不觸發，池會停止補充（退回現場生成，不影響遊戲）。

## 七、戰鬥接上共用管線（2026-12-26）
敵對 NPC 近戰改走 `FCombatResolver`：`MakeAttackerInfo`＋`MakeMeleeHit`（命中部位）→ `Player->TakePhysicalDamage(NPC->GetAttackPower(), &NPC->Stats, NPC, &Info)`，與野獸近戰同一套（防禦、部位護甲、暴擊、元素、傷殘、擊退都會算）。攻擊力＝`Stats.Power`（>0 時）否則 `Behavior.AttackPower`；出手間隔 `Behavior.AttackIntervalSec`。
被打反應只在「戰鬥管線命中」（`ApplyFinalDamage`）觸發；環境與狀態持續傷害（`TakeDirectDamage`，含飢餓、窒息）只扣血、不反應——否則餓肚子的 NPC 會變敵對。

## 八、共用生存系統（2026-12-26）
**玩家現況（改前）**：數值（飽足、口渴、氧氣、體力、精力、心情、體溫）已經是獨立組件 `UCharacterStateComponent`；但「規則」（泡水判定、飽足低加虛弱、飽足 0 套飢餓、氧氣 0 套窒息、進食）散在 `ASkillCreatorCharacter::Tick` 與食用函式裡，NPC 用不到。
**改後**：新增 `USurvivalComponent`（Runtime），把這些規則整套搬進去：`TickSurvival`（泡水→氧氣→狀態推進→虛弱／飢餓／窒息）、`BeginEat`／進食 1 秒／中斷、`DrinkTick`、`FindWaterWithin`、`FindFoodSlot`。玩家與 NPC 都掛同一個組件，玩家的 `bHeadInWater`／`bEating` 等變成每幀從組件複製的鏡像（舊程式還在讀）。
**NPC 也有**：`InventoryComp`（30 格，與玩家同一個組件）、`EquipmentComp`（防具防禦與玩家共用 `GetPartPhysicalDefense`，命中部位只吃該件）、`StateComp`、`SurvivalComp`。出生依行為資料 `StartItems` 進物品欄，可裝備的自動穿上；飽足、口渴隨機 60～100 起始。

## 九、NPC 自己知道吃、喝、躲（`UpdateNeeds` 每 0.5 秒重算；AI 讀旗標）
- **吃**：飽足 < `EatBelow`（預設 50）且物品欄有食物 → 狀態 Eat，站著吃 1 秒（被打會中斷）；口渴 < `DrinkBelow` 且有可喝的食物（`FoodThirst`>0）優先吃它。
- **喝**：口渴 < `DrinkBelow` 且沒有可喝物品 → 狀態 Drink：每 3 秒在 16 格內找最近的水（取樣間隔 1/4 格），走到 1.5 格內原地喝（每秒 +20，到 95 才停）；附近沒水就照常遊蕩邊走邊找；被擋住太久放棄重找。
- **躲危險**：自己腳下或四周 0.25 格內有火、岩漿、有 `DangerFlags` 的地板 → 狀態 Avoid（優先於逃跑與戰鬥），往遠離危險的方向走。
- 優先序：昏迷＞對話＞躲危險＞逃跑＞戰鬥＞吃＞喝＞跟隨＞遊蕩。
- 限制：NPC 目前只在水平面移動、不會游泳或爬升，所以「頭在水裡」的溺水不會主動處理；沒有食物也沒有水源時，會慢慢餓死渴死（之後可加覓食、買東西）。

## 風險／待電腦端確認
- 全部未編譯：`ANPCCharacter.h`（新增 IInteractable 繼承、委派、欄位）、`UNPCDialogueWidget`（新類）。`IInteractable` 的 `_Implementation` 沿用寶箱的寫法（不加 override）。
- 對話介面的輸入模式／Esc 與既有 HUD 面板、暫停選單的互動需實機確認。
- 玩家生存規則搬進 `USurvivalComponent` 是對既有玩家程式的重構（吃東西、氧氣、飢餓、虛弱、泡水）：Build 後請電腦端用既有測試與實機各吃一次、潛水一次，確認行為與之前一致。
- 順手修了 `UEquipmentComponent::TryEquip` 的一個疑似問題：Consume 之後才讀槽位的 ItemId（槽位若剛好清空會裝上 None），改成先記下。
- `TryAdd` 回傳的是「實際放進去的數量」（已據此寫）。
