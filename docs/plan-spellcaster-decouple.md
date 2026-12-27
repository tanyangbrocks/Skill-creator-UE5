# 計畫：USpellCaster 從玩家解耦，讓 NPC 能跑完整技能（2026-12-26）

> **交接**：2026-12-26 使用者決定交給電腦端 session 有空時做；逐步細節（介面簽名、行號、驗收）在 `docs/給電腦端-施法器解耦交接.md`。
> 狀態：**步驟 0～5 已完成並編過（2026-12-27；Build 0/0、測試 99/99、SpellBaseline 一致）。差異：沒有另拆 FSpellCastCore，NPC 直接重用 USpellCaster 元件**。3 個決定你已回覆（見最下方）。雲端沒有 UE5，所有步驟都是「寫了、未編譯」，每一步結束都要電腦端 Build＋測試後才進下一步。
> 目的：NPC（以及未來的召喚物、敵人）能執行與玩家同一套技能：直接施放、區域、召喚、積木虛擬機技能。現在 NPC 只能走旁路（`ANPCCharacter::TryCastSpell`，僅投射物與接觸命中）。

## 現況盤點（已讀過程式）
- 技能核心（`Plugins/AbilitySystem`：編譯器、VM、`FExecutionContext`）早已與遊戲分離，只靠 `Private/SpellHost/`（5 個 .cpp，約 300 行）轉接。
- `USpellCaster.cpp` 1099 行；碰到玩家 `ASkillCreatorCharacter` 的成員約 20 種：`AuraComp`×8、`GetActorForwardVector`×7、`GetPosition`×4、`EquipmentComp`×4、`ActiveManaSlots`×4，其餘各 1～2 次（`GetManaSlot`、`SpecialStatusComp`、`ActionBus`、`TeleportTo`、`TakeDirectDamage`、`SetActorLocation`、`Level`、`IsAlive`、`InventoryComp`、`GetController`、`GetControlRotation`、`GetActorRotation`、`CurrentMp`）。`SpellHost` 另用 `CurrentMp`、`Stats`、`GetMaxMp`、`CurrentHp`、`ActiveManaSlots`、`TeleportTo`。
- 「敵人」在設計上是標籤（`ICombatant` 註解：任何 `ICombatant` 且 `IsHostile()`），玩家投射物命中已用 `UCombatantRegistrySubsystem::FindHostileAt`；**但技能施放這條路還在用舊寫法**：`SpellHostEntity.cpp` 的實體查詢／傷害／位移，與 `USpellCaster.cpp` 3 處（接觸命中、對附近敵人套修飾、轉接層），都直接遍歷 `AEnemyManager::GetEnemies()`（只有 `AEnemy`）。
- 風險：`USpellCaster` 這層幾乎沒有自動測試（`AbilitySystem` 的 47 個測試測的是核心，不經過它），改壞要靠實機施法才發現。

## 步驟（依序；每步都獨立可編譯、可驗證，行為不變為原則）

### 步驟 0：補一層保護網（先做，才敢改）【已寫、未編譯】
- 寫 Runtime 自動測試，覆蓋現在的行為：①投射物與接觸命中打到 `AEnemy`（用測試用的最小世界）②法力不足拒放、冷卻拒放③等級上限拒放④直接施放能提交 VM。
- 若測試環境起不來 `USpellCaster`（依賴世界與玩家），改寫成「純函式」層級的測試（扣法力分配、敵人距離排序），其餘列入電腦端實機清單（`docs/給電腦端-施法解耦驗證清單.md`，列出要手動施放哪幾種技能、預期結果）。
- **實際產出**（2026-12-26）：
  - `Private/Tests/SpellCasterBaselineTests.cpp`（3 個純邏輯測試：法力按類型分攤、等級上限邊界、轉接層座標轉換截斷）。
  - 主控台指令 `SpellBaseline`（`Public/SpellBaseline.h`、`Private/SpellBaseline.cpp`，玩家角色上的 `UFUNCTION(Exec)`）：對玩家依序施放 7 個固定技能（火投射物、雷接觸、風投射物、法力不足、超過等級上限、兩種 MP 類型、無積木的直接施放），每案例輸出一行 `[SpellBaseline] case=… cast=… mp…Δ=… targetHp…`，改前跑一次存成基準、改後比對。只呼叫既有的 `TryCast`，不改任何施法行為。
  - `docs/給電腦端-施法解耦驗證清單.md`：電腦端自動跑的指令、基準 log 存放處、要人手玩一次的項目（區域、武技、召喚、被動等需要畫面判斷的）。
  - 注意：`SpellBaseline` 指令改了玩家角色 `.h`（新增一個 UFUNCTION），一般 Build。

### 步驟 1：定義施法者介面 `ISpellCasterHost`（純 C++ 介面，不動行為）
- 放在 Runtime，提供技能層需要的能力（以玩家現在的用法為準，一項一項對照上面盤點）：
  - 身分與狀態：`AsActor`、`GetPosition`、`IsAlive`、`GetHp/GetMaxHp`、`GetSpecialStatusComp`、`GetAuraComp`、`GetStats`（多數 `ICombatant` 已有）
  - 法力：`GetMp/GetMaxMp`、`TryConsumeMana(Key, Amount)`（原子扣除：玩家照舊分配到各 MP 類型槽，NPC 任何類型都扣同一池）、`RefundMana`
  - 瞄準：`GetAimDirection()`（玩家＝攝影機視角，NPC＝朝目前目標）、`GetAimPitch()`
  - 位移：`TeleportTo`
  - 等級：`GetLevel()`（能力點上限用；NPC 給固定值或行為資料欄位）
  - `ActionBus`、手持武器元素（`GetHeldWeaponElement()`）
- 玩家 `ASkillCreatorCharacter` 實作它（全部委派給現有成員，零行為變化）。
- 產出：新標頭＋玩家實作。`.h` 變動，電腦端一般 Build。

### 步驟 2：`USpellCaster` 與 `SpellHost` 改認介面（玩家行為不變）
- `FSpellHostEnv::Char`（`ASkillCreatorCharacter`）換成 `ISpellCasterHost*`；`USpellCaster::GetOwnerCharacter()` 改成取介面。把 20 種成員存取逐一換成介面呼叫。
- 這步結束時，玩家的施法應與改前完全相同。**驗證：步驟 0 的測試＋實機清單全過，才進下一步。**
- 注意：`ASpellProjectile::OnHitEnemy`、`DealSpellDamage(..., GetOwnerCharacter())` 的施法者參數也改成 `ICombatant*`（本來就是）。

### 步驟 3：敵人查詢改成標籤（補完舊遷移）
- `SpellHostEntity.cpp` 的 `EntityQuery`、`EntityByIdFn`、`DamageEntity`、`MoveEntity`，與 `USpellCaster` 的接觸命中、對附近敵人套修飾：全改成走 `UCombatantRegistrySubsystem`（查「存活且對施法者敵對」的 `ICombatant`）。
- 實體 Id 改用 `ICombatant` 的 Id；位移與傷害改對 `ICombatant` 操作（`AEnemy::GridPosition` 之類的直接賦值改成 `ICombatant` 的移動入口，沒有就補）。
- 新增 **`ICombatant::IsHostileTo(const ICombatant& Other)`**，預設實作＝`IsHostile()`（對玩家敵對那條，玩家施法行為不變）；`ANPCCharacter` 覆寫：敵對狀態時對玩家敵對。`UCombatantRegistrySubsystem` 加「對某個施法者敵對的所有存活者」查詢。
- 副作用（這步才開始改變行為）：玩家的技能現在也能打到敵對 NPC；需要在清單裡驗證。
- 驗證：打野獸行為不變、能打到敵對 NPC、不會打到中立 NPC 與自己。

### 步驟 4：NPC 實作 `ISpellCasterHost`、換掉旁路
- `ANPCCharacter` 實作介面：單池法力（`Mp`）、朝目標瞄準、固定等級、`TeleportTo` 走 NPC 的格座標移動；各容器（直接施放、區域、召喚、積木）交給同一個 `USpellCaster`。
- 讓 NPC 掛一個 `USpellCaster`（或把需要的部分拆成不依賴玩家輸入的「施法核心」，玩家的 `USpellCaster` 只多一層輸入與技能組）。**這裡有一個設計決定要你定：** 是 NPC 也掛完整 `USpellCaster`（簡單，但帶著技能組、V 鍵切組這些玩家專用東西），還是拆出 `FSpellCastCore`（乾淨，工作量多一些）。我的建議是拆，玩家的 `USpellCaster` 持有 core。
- 刪掉 `ANPCCharacter::TryCastSpell` 的旁路，`TryAutoCast` 改呼叫 core。
- NPC 技能範本可以放寬到所有容器；範本多加幾個（區域、召喚、積木）。
- 驗證：詩人原有 5 個範本行為與旁路版一致；新增一個區域範本、一個召喚範本實測。

### 步驟 5：收尾與同步
- 更新 `docs/spell-host-interface.md`（轉接層的新契約）、`docs/plan-npc-framework.md` §十（限制欄劃掉）、`實作進度.md`、設定集 NPC 分頁缺口與 `PLANS`，重新發布 Artifact。
- 玩家端「探查」類技能：資料（`Spells`、`DescribeSpells()`）已備好，介面與技能本身另案，不在本計畫。

## 風險與退路
| 風險 | 對策 |
|------|------|
| 改壞玩家施法，雲端看不到 | 步驟 0 先補測試與實機清單；每步只做一種變化；步驟 2 要求「行為完全不變」再往下 |
| 編譯錯誤（20 種成員要換、`.h` 變動） | 每步一個 commit，電腦端 Build 失敗就能只退最後一步 |
| `AEnemy` 專屬欄位（`Mp`、`MaxMp`、`GridPosition`）在實體資訊裡被用到 | 步驟 3 先盤點全部用到的欄位，缺的補進 `ICombatant` 或給預設 |
| NPC 技能傷害與平衡 | 沿用玩家同一套公式，不另設係數；數值之後由你調 |

## 你的決定（2026-12-26 已回覆）
1. **拆**：步驟 4 拆出不依賴玩家輸入的 `FSpellCastCore`，玩家的 `USpellCaster` 持有 core、只多輸入與技能組。
2. **NPC 等級（能力點上限）**：**依身份優先**；身份沒有明確對應時，才用行為資料的欄位（合理身份下可用）。實作：`FNPCBehaviorDef` 加 `FallbackLevel`；`ANPCCharacter::GetSpellLevel()` 先看身份（`Identity` 的身份／階級欄位對應的等級規則，放資料表，不寫死），查不到才回 `FallbackLevel`。身份對應表現在沒有資料，先留空表＋fallback，等你給身份與等級的對應再補。
3. **敵對關係：要**（NPC 對 NPC、勢力對勢力）。步驟 3 的 `IsHostileTo` 因此不能只是「預設等於 IsHostile」：
   - 敵對關係做成**資料**：勢力 Id（`FName`）＋關係表（勢力 A 對勢力 B：敵對／中立／友好），演算法不認得任何具體勢力；牽扯世界觀，之後會大幅調整（依 CLAUDE.md 世界觀規則標「世界觀相關・之後會調整」）。
   - 預設關係：玩家與所有「`IsHostile()`」的對象互相敵對（與現況一致）；NPC 之間預設中立；表裡有明列才敵對。
   - 個體狀態也算：NPC 被某實體攻擊後，對該實體暫時敵對（現有 `Disposition` 的延伸）。
   - 這一塊勢力清單與關係本身要你之後給設定；先做機制與空表。

## 預估
- 步驟 0～2：純機械重構，風險在編譯與回歸；步驟 3 是語意變更；步驟 4 有設計決定。
- 每步都要電腦端 Build＋跑測試＋實機施法一次，才開下一步。
