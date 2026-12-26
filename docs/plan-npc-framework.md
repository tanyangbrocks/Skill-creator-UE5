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

## 風險／待電腦端確認
- 全部未編譯：`ANPCCharacter.h`（新增 IInteractable 繼承、委派、欄位）、`UNPCDialogueWidget`（新類）。`IInteractable` 的 `_Implementation` 沿用寶箱的寫法（不加 override）。
- 對話介面的輸入模式／Esc 與既有 HUD 面板、暫停選單的互動需實機確認。
- `TryAdd` 回傳的是「實際放進去的數量」（已據此寫）。
