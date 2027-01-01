# 計畫：實體行為事件廣播（附近的人做了什麼事）

> 狀態：2026-12-31 建立；A1～A4 程式已寫（**未編譯、未實測**），A5 等符文實作。起因：技能符文「實體行為」要能問「自己／友方／敵方／任意 剛做出某個動作」（`docs/設定-技能符文.md`）；你另外要求像 MC 那樣有一個「即時記錄附近的誰做了什麼事」的系統，玩家可以自己開關。
> 相關：`docs/設定-技能符文.md`、`docs/plan-角色動作與手持.md`（動作表 `ActionDef`）、`docs/plan-skill-node-graph.md`。

## 一、要什麼（你的要求，原話意思）
1. 一個事件廣播系統：附近的實體做了什麼事（攻擊、閃避、跳躍、放技能、說話…，以後社交動作也能接），**即時記錄**。
2. **玩家可以自己決定開或關**（像 MC 的設定）。
3. 技能符文「實體行為」讀這份紀錄。

## 二、設計

### 2.1 兩層，各自的用途與開關
| 層 | 內容 | 開關 | 預設 |
|---|---|---|---|
| **短窗（給符文）** | 只保留最近 2 秒的事件，供「實體行為」符文的「剛做出」查詢 | 不能關（關了符文就壞）；很便宜，有數量上限 | 永遠開 |
| **活動紀錄（給玩家）** | **不限時間、依筆數上限保留**（預設 20,000 筆，約 4 MB，可用 `Activity.MaxEvents` 調）；可選「同時寫入檔案」做長時間覆盤；可用 `Activity.Dump` 列出、畫面左下角顯示最近幾行動態（例如「哥布林 攻擊 → 你」）、展開成覆盤視窗 | **玩家開關**（設定畫面一個選項＋console `Activity.Log 0/1`） | 關（我補的；開啟才畫在螢幕上，避免洗版） |

> 關掉「活動紀錄」不影響符文，因為符文用的是短窗。這是為了避免玩家一關紀錄、技能就失效。

### 2.2 事件長什麼樣（`FEntityActionEvent`，Core 純 C++，不依賴遊戲）
- `EntityKey`（uint32，`AActor::GetUniqueID()`；Core 不認識 AActor，只存數字）
- `Action`（FName，動作 Id）、`Category`（FName，動作類別，見 2.3）
- `Time`（世界秒數，由呼叫端傳入，Core 不碰時鐘）
- `Location`（FVector，做出動作時的位置）
- `TargetKey`（uint32，對誰做的；沒有就 0）、`Param`（FName，例如放的是哪個技能）

### 2.3 動作與類別（資料表，不寫死）
- 事件的 `Action` 沿用 `ActionDef` 的動作 Id（28 個：`attack_basic`、`roll`、`slide`、`backdash`…），再加三個動作表裡沒有、但事件需要的：`cast_skill`（放技能，Param＝技能名）、`speak`（說話，保留給之後社交動作）、`jump`（若動作表沒有就補）。
- **類別**把動作分組：攻擊、閃避、跳躍、放技能、說話、移動、互動…（類別表放資料，名稱也走資料，不寫在邏輯字串裡）。符文選單預設選「類別」，進階選單才選單一動作 Id。【我補的】
- 顯示名稱（畫面動態用）也走這張表。

### 2.4 紀錄庫（`FEntityActionLog`，Core）
- 雙端佇列（丟最舊的是 O(1)）。活動紀錄**關閉**時：只留 2 秒短窗（上限 1024 筆）。**開啟**時：**不限時間**，只依筆數上限（預設 20,000）丟最舊的；時間倒退（讀檔、換關）也不清，方便翻回去覆盤。【你 2026-12-31 決定不要只留 120 秒】
- `Emit(Event)`：O(1)。同一實體同一動作 0.1 秒內重複送只記一筆（節流；連點攻擊不洗版）。
- 查詢：
  - `Did(EntityKey, ActionOrCategory, Now, WindowSeconds)`：這個實體剛做過嗎。
  - `Near(Center, Radius, Now, WindowSeconds, ActionOrCategory)`：範圍內誰做過（回傳事件列表，由呼叫端再依友方／敵方過濾）。
  - `Recent(N)`：給畫面動態與 `Activity.Dump`。
- 只記錄玩家附近的：離玩家超過 `RecordRadius`（預設 40 格，用 `WorldScale::Units`；我補的）的實體不記，省效能。符文自己的範圍（20～30 格）都在這個範圍內。

### 2.5 誰來送事件（接線，C++ 小改）
| 來源 | 位置 | 送什麼 |
|---|---|---|
| 玩家身體動作 | `ASkillCreatorCharacter::PlayAction`（集中點，翻滾、滑鏟、後撤、基本攻擊都經過這裡）＋跳躍 | 動作 Id |
| 放技能 | `USpellCaster` 技能開始施放 | `cast_skill`，Param＝技能名 |
| 敵人／NPC 攻擊 | `AEnemy`、`ANPCCharacter` 出招處 | 攻擊類動作 |
| 說話 | `ANPCCharacter::TriggerDialogue` | `speak` |
| 受傷（選用） | `FCombatResolver` 結算處 | `hurt`（不是「做出動作」，但活動紀錄想顯示） |

做法同情緒系統的 `EmotionHooks`：Runtime 加一個小工具 `ActivityHooks::Emit(const AActor*, FName Action, …)`，其他系統只呼叫它，不依賴紀錄庫細節。

### 2.6 符文怎麼讀
- 技能外掛（AbilitySystem）不能依賴遊戲，所以走注入點：`ISpellHost` 加 `QueryRecentAction(對象種類, 動作, 視窗秒數, 半徑)`，遊戲端實作去查紀錄庫、再用 `IsHostileTo` 區分友方／敵方（友方＝非敵方、非自己）。
- 自己：直接 `Did(自己, …)`；友方／敵方／任意（any）：取短窗裡所有事件，依 `IsHostileTo` 過濾，只要有一個符合就成立。符文沒有半徑參數（你 2026-12-31 更正）；能看到的範圍只受「記錄範圍」（離玩家 40 格）限制。
- 視窗＝0.3 秒（你已同意）。

### 2.7 畫面動態（活動紀錄開啟時）【已定：像聊天室】
- **平常**：左下角顯示最近 6 行，每行淡出（保留 8 秒）。
- **點開**：點那塊區域就展開成可捲動的視窗（像聊天室），可往上捲看整份歷史（筆數上限內；更早的可從檔案載入）；此時不限 6 行。再點一下或按 Esc 收回。
- **語句**：每行＝主詞＋動詞（＋對象）。「〈誰〉〈動作名〉→〈對象〉」只是先用的樣板；語句細節之後再設計並替換，所以樣板放資料（每個動作一個語句模板），換模板不改程式。
- 名稱取自實體身份（NPC 身份名字、敵人名稱），動作名取自動作表顯示名；不寫死字串。離玩家太遠（超過記錄範圍）不顯示。

### 2.7.1 覆盤視窗（2026-12-31 追加：你要求翻回去覆盤）
- **虛擬化**：展開視窗只建 16 行文字方塊，依捲動位置換內容；滾輪一格 3 行、Shift＋滾輪一頁；再長的歷史也不卡。往上看歷史時，新事件進來不會把畫面擠走；「回到最新」按鈕跳回底部。
- **篩選**：八個類別核取方塊（類別名稱來自動作表資料）＋「名稱篩選」（主詞或對象的名稱包含該字）。篩選清單在紀錄有變動時最多每 0.25 秒重建一次。
- **寫入檔案**（獨立開關，預設關；設定畫面核取方塊或 `Activity.FileLog`）：只有活動紀錄開著時才寫。檔案 `Saved/ActivityLogs/<開機時間>.tsv`，UTF-8、Tab 分隔，每行一筆（時間、主詞、動作、類別、對象、參數、X、Y、Z、語句），每 3 秒與結束遊戲時寫出。不佔記憶體，上限只有硬碟。
- **載入更早的**：展開視窗的按鈕，從這次開機的檔案讀出「比記憶體裡最舊的還早」的最後 5000 筆，接在前面一起捲、一起篩選。實體鍵不寫進檔案，所以讀回的舊紀錄只能按名稱篩選。

### 2.8 不做的事
- 不存檔（重新載入就清空）。
- 不做多人網路同步。
- 事件只作觀察，不影響遊戲判定（符文讀它做條件是技能的事）。

## 三、階段
| 階段 | 內容 | 誰做 | 狀態 |
|---|---|---|---|
| A0 | 本計畫與符文文件對齊（符文「實體行為」引用此計畫） | 雲端 | 完成 |
| A1 | Core：`EntityActionLog.h/.cpp`＋測試 `SkillCreatorCore.ActivityLog.Basic／Rules`（環形緩衝、修剪、節流、記錄範圍、`Did`／`AnyMatching`、語句） | 雲端寫，電腦端編譯測試 | 已寫，未編譯 |
| A2 | Runtime：`ActivityHooks`（`Emit`、開關存 GameUserSettings、`LabelOf`）、console `Activity.Log`／`Activity.Dump`／`Activity.Radius`、設定畫面「操作細節」加核取方塊 | 同上 | 已寫，未編譯 |
| A3 | 接線：`ASkillCreatorCharacter::PlayAction`（翻滾、滑鏟、後撤、基本攻擊）與起跳、`USpellCaster::ExecuteCastEffects`（`cast_skill`，第一段才記）、`ABeastCharacter::OnWindupEnd`（`attack_melee`）、`UBTTask_AttackPlayer`（`attack_ranged`）、`ANPCCharacter::HandleBrainResponse`（`speak`） | 同上 | 已寫，未編譯 |
| A4 | 畫面動態 `UActivityFeedWidget`（左下角 6 行淡出；`;` 鍵或點一下展開成可捲動視窗；標題「收起」按鈕）；控制器建立並處理輸入模式 | 同上 | 已寫，未編譯 |
| A5 | 符文端：`ISpellHost::QueryRecentAction`、`實體行為`符文求值 | 與符文實作一起 | 等符文計畫 |

測試（Core）：`SkillCreatorCore.ActivityLog.*`——緩衝上限、時間修剪（關／開兩種保留時間）、節流 0.1 秒、`Did` 視窗邊界、`Near` 範圍與視窗、距離過濾。

## 四、已定（你 2026-12-31 回覆）
1. 活動紀錄**預設關**。
2. 記錄範圍 40 格、平常最多 6 行（可點開成可捲動的聊天室式視窗，此時不限 6 行）——通過。**保留時間不限（你 2026-12-31 要求「可以翻回去覆盤」）**，改為筆數上限 20,000＋可選寫入檔案＋虛擬化視窗＋篩選。
3. 動作類別先用：攻擊、閃避、跳躍、放技能、說話、移動、互動；語句是「主詞＋動詞」，細節之後再設計並替換。
沒有待決定項，A1 可以直接開工。

## 五、電腦端要做的事（A1～A4）
1. 關 Editor → 一般 Build（新增 `.h`、`UPlayerSettingsWidget`／`ASkillCreatorPlayerController` 的 UPROPERTY／UFUNCTION 有變）。
2. 跑自動測試 `SkillCreatorCore.ActivityLog.*`。
3. 遊戲內驗證：`Activity.Log 1` 開啟 → 做翻滾、跳躍、攻擊、放技能，左下角應出現「你翻滾」「你施放 〈技能名〉」等；敵人出招應出現「〈名稱〉近戰攻擊 → 你」；按 `;` 展開、可捲動、按「收起」或再按 `;` 收回；`Activity.Dump` 看 log（前綴 `[Activity]`）；設定畫面「活動紀錄」核取方塊與 `Activity.Log` 同步；關閉後畫面動態消失，但短窗仍在（`Activity.Dump` 仍有最近 2 秒）。
4. 回報：有沒有編譯錯誤、動作名稱是否合理、左下角位置與樣式要不要調。

## 六、接線現況與已知限制（2027-01-01 更新；全部未編譯）
- **出招**：敵人近戰（攻擊幀）、遠程（發射當下）、NPC 反擊、玩家的動作與放技能都已接。盤點過，**目前專案裡沒有其他生物攻擊種類**（敵人只有近戰與遠程兩種；技能類走 `cast_skill`），所以「生物其他攻擊」沒有東西可接；以後新增攻擊種類時照 `ActivityHooks::Emit` 加一行。
- **移動（你決定：只記開始與停下）**：`ActivityHooks::TrackMovement(Who, Dt)` 每幀偵測水平速度，超過 20 cm/s 記 `move_start`、低於門檻持續 0.4 秒才記 `move_stop`（門檻與時間是我補的）。玩家（`ASkillCreatorCharacter::Tick`）、NPC（`ANPCCharacter::Tick`）、敵人（`AEnemyManager` 每幀）都有接；超出觀察半徑的事件紀錄庫會過濾掉。
- **互動**：玩家右鍵互動統一在 `ASkillCreatorCharacter::OnPlace` 記 `interact`（NPC、寶箱、工作臺、床都走這裡，取代原本只在 NPC 那邊記）；拿起物件與自動撿起掉落物記 `pickup`；挖穿一塊記 `mine`（中心格挖穿才記，不逐格）；放置方塊記 `place_block`。以上動作都歸「互動」類別，新動作 Id 在 `EntityActionLog.cpp` 的動作表。
- 名稱只有活動紀錄開啟時才填，所以關著時不會有「你／哥布林」文字（符文只看鍵與動作，不需要名稱）。
- 【待你看】移動事件頻率：敵人閒逛會產生不少開始／停下事件，若洗版再調門檻或只記玩家。

## 七、覆盤追加（2026-12-31，已寫未編譯）
- Core：`Settings.MaxHistoryEvents`（取代 `HistorySeconds`）、`TDeque` 儲存、`At(Index)`、`TotalRecorded()`；測試改為「開啟不論多久都在」「筆數上限」「開後再關修剪回短窗」。
- Runtime：`ActivityHooks::IsFileLogEnabled／SetFileLogEnabled／CurrentLogFile／LoadArchive`；console `Activity.FileLog`、`Activity.MaxEvents`；設定畫面多一個核取方塊。
- 畫面：`UActivityFeedWidget` 重寫為虛擬化覆盤視窗（篩選、載入更早的、回到最新）。
- 電腦端驗證加：開「寫入檔案」後玩一陣子，檢查 `Saved/ActivityLogs` 有檔、展開後滾輪可捲、篩選可用、「載入更早的」能接上舊資料；用 `Activity.MaxEvents 100` 測上限會丟最舊的。
