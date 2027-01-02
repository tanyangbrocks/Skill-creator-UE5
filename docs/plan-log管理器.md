# 計畫：Log 管理器與全事件診斷（目標：下次測試不會再出現「沒有 log 所以不知道原因」）

建立日期：2027-01-02　狀態：**P0／P1／P3 已寫、P2 部分完成，全部未編譯、未實測**（使用者 2027-01-02 五項都照建議，要求開始做；見第九章）
適用分支：`merge-trial`（`_main59`）。`sandbox` 不動。

## 一、目標

使用者原話：「下次測試時 100% 絕對不可能發生『因為沒 log 所以不知道原因』的情況」、「你可以隨時決定哪些 log 開、哪些關，甚至可以在我玩到一半時開關」。

「100%」在工程上做不到（引擎內部與第三方外掛的行為不在我們掌控內），所以這份計畫把它拆成四個可以檢查的具體條件，四個都做到才算達標：

1. **每個會讓玩家看到「沒反應」的分支都有 log。** 凡是 `return`、`continue`、`if (!X) break` 這類「不做事」的出口，都要記下「為什麼不做」（原因代碼）。過去所有查不出原因的案例，共通點都是這一類：事情沒發生，而程式靜默略過。
2. **每個領域有一條可以從頭追到尾的事件鏈。** 例如「按下技能鍵 → 施放 → 產生投射物 → 飛行 → 命中 → 爆炸 → 破壞地形 → 特效」，每一步都有 log，缺哪一步就知道斷在哪。
3. **平常不吵，出事時有全部資料。** 環形緩衝：平常在記憶體裡保留最近一段「全開」等級的紀錄，不寫硬碟；出事（按鍵、卡頓、死亡、指令、我要求）時整段傾印成檔。這解決「開太多拖慢遊戲、關太多又查不出來」的兩難。
4. **有腳本檢查覆蓋率。** 用腳本掃原始碼，列出「沒有 log 的早退出口」與「沒有 log 的事件入口」，未清零就不算完成。靠人記得去補一定會漏。

## 二、現況盤點（2027-01-02 用腳本掃 `Source/`、`Plugins/`，排除 VibeUE）

- 原始碼檔：877 個 `.cpp`／`.h`。
- `UE_LOG` 共 623 行：`LogTemp` 500、`LogRealtimeMesh` 72、`LogRealtimeMeshInterface` 23，其餘零星分類（`LogCelestialSky`、`LogWeather`、`LogUnderground`）。
- 等級：Log 371、Warning 201、Error 34、Verbose 10、Display 5、VeryVerbose 1、Fatal 1。
- **沒有 `[前綴]` 的 `UE_LOG`：159 行**（無法用前綴篩選，也無法個別關閉）。
- 有前綴的共 154 種。最多的前綴：`Audio` 27、`EffectPlayer` 20、`PanelDiag` 15、`MeleeDiag` 14、`SkEdHost` 14、`Chain` 11、`GrandTransDiag` 11、`Bench` 10、`CastDiag` 9。
- 已經有的相關機制（要併進來，不重做）：
  - `ActivityHooks::Emit`／`Activity.Log`／`Activity.FileLog`（`docs/plan-實體行為事件.md`）：實體行為事件，有檔案輸出與緩衝。
  - `StutterNote::Event`（5 處）：卡頓幀附註「前 1.5 秒事件」。
  - `[StutterWin]`、`[StutterFrame]`、`[HitchEngine]`：幀時間統計，其中已有「診斷自耗」欄位。
  - 主控台指令 36 個、`TAutoConsoleVariable` 41 個（`Activity.*`、`Audio.*`、`Effect.*`、`Grip.*`、`Mining.*` 等）。
- 一局約 13 分鐘的遊戲 log 約 5.5 MB。吵的前綴（一局約 7 分鐘的實測行數）：`CursorDiag` 2815、`NearActorDiag` 1423、`FarDiag` 1245、`StuckDiag` 728、`StutterWin` 714、`GrandTransDiag` 601、`TurnDiag` 465、`VoxelDiag` 413、`PerfDiag` 410、`DrawStat` 410、`ColumnDiag` 410。

### 已經發生過的「沒 log 所以不知道」案例（每一個都要在新機制下不可能再發生）

1. **可破壞地形打不到樹**：`UTerrainImpactSubsystem::SubmitVolume` 只有破壞格數大於 0 才印 log，等於 0 時完全靜默；上游 `GatedBlast`、`TechniqueBlast` 也沒有任何 log。無法分辨是沒進爆破、半徑太小、爆心不在樹上，還是被抗爆擋住。
2. **挖不到東西**：`ASkillCreatorCharacter::OnMine` 有十幾個 `return`（沒有體素世界、沒打到、超出距離、不可採、採集力不足、正在採集植物……）都沒有 log，只能從 `[AimDiag]` 動作=None 反推。
3. **投射物沒出現**：投射物本身沒有可見元件，靠特效；生成、特效查表（`UEffectRegistry::Find`）、載入結果沒有 log，分不出「沒發射」與「發射了但沒畫面」。
4. **手持劍沒接上手**：掛載與握點、縮放沒有 log（已補 `[HeldDiag]`）。
5. **煞停／衝刺起步時身體轉一下又閃回**：身體偏移、動畫進度、權重沒有 log（已補 `[LocoDiag] 煞停補償`）。
6. **特效整體沒出現**：`UEffectPlayer::PlayAt` 找不到 Id 時靜默略過。
7. **載入地形卡住、進度倒退**：放人條件的每一項結果曾經沒有逐項記錄（`[HoldDiag]` 已補一部分）。

這 7 個案例的共通規律：**不是「出錯」沒 log，而是「不做事」沒 log。** 所以本計畫的核心是「決策 log」，不是把錯誤訊息印得更多。

## 三、設計

### 3.1 統一的 log 巨集（放 `SkillCreatorCore`，所有模組共用）

新增 `Plugins/SkillDiag/Source/SkillDiag/Public/DiagLog.h`（純 C++，不依賴遊戲類別）。

- `SC_DIAG(前綴, 等級, 格式, ...)`：取代 `UE_LOG(LogTemp, 等級, TEXT("[前綴] ..."))`。先查該前綴目前是開或關，關著就直接跳過，連字串都不組，所以關掉的 log 幾乎不耗效能。
- `SC_DIAG_EVERY(前綴, 秒, 格式, ...)`：每 N 秒最多印一行（取代散落各處的 `static double Last...`）。
- `SC_DIAG_CHANGE(前綴, 鍵, 值, 格式, ...)`：只有「值改變」才印（狀態型 log，例如游標狀態、移動模式）。
- `SC_DIAG_ONCE(前綴, 格式, ...)`：整個程式只印一次（例如「找不到資產」）。
- `SC_DECISION(前綴, 事件, 結果, 原因代碼, 鍵值...)`：**決策 log**。格式固定：`[前綴] 事件=... 結果=做了|沒做 原因=... 鍵=值 ...`。每個早退出口必用這個。原因代碼是固定字串（例如 `NoVoxelWorld`、`RayMiss`、`OutOfRange`、`NotMineable`、`ToolTooWeak`、`CollectingPlant`），方便 grep 與統計。
- 每行自動附：遊戲時間、`GFrameCounter`、執行緒（遊戲／背景）。背景執行緒的 log 要標出來，否則看不出順序。
- 等級對應：`Error`（壞掉）、`Warn`（不該發生）、`Info`（事件）、`Detail`（決策細節）、`Trace`（每幀資料）。`Trace` 預設全關。

### 3.2 前綴分組與預設值

把 154 種前綴歸進約 20 個群組（輸入、移動、動畫、戰鬥、技能、投射物、爆炸與地形、採掘放置、物品、生物與 AI、特效、音效音樂、UI、轉場、世界載入、體素算繪、CA 模擬、天氣天體、存檔、效能、基準測試）。預設規則：

- 每幀或每秒多次的（`CursorDiag`、`NearActorDiag`、`FarDiag`、`StuckDiag`、`VoxelDiag`、`PerfDiag`、`DrawStat`、`ColumnDiag`、`TurnDiag`）預設 `Trace`，關閉；需要時再開。
- 事件型（技能施放、投射物、爆炸、採掘、物品、存檔、載入、生物死亡）預設 `Info` 開。
- 決策 log 預設 `Detail` 開（量少，價值最高）。
- 效能類（`StutterWin`、`StutterFrame`、`HitchEngine`）維持現狀。

### 3.3 開關方式（三種，玩到一半都能用）

1. **設定檔輪詢**：遊戲每秒檢查 `Saved/DiagSwitch.ini` 的修改時間，變了就重讀。內容是「群組或前綴 = Off／Error／Warn／Info／Detail／Trace」加每個前綴的「每秒上限」。**我（Claude）直接改這個檔，使用者不用輸入任何指令，玩的過程中就生效，延遲約一秒。**
2. **主控台指令**：`Diag.On <名稱>`、`Diag.Off <名稱>`、`Diag.Level <名稱> <等級>`、`Diag.Rate <名稱> <每秒>`、`Diag.List`（列出目前全部前綴與狀態）、`Diag.Preset <Minimal|Normal|Full|Perf>`、`Diag.Dump`（立刻傾印環形緩衝）。
3. **預設組（Preset）**：`Minimal`（只留錯誤與事件）、`Normal`（預設）、`Full`（全開，含決策與 `Trace`，測試「找不到原因」的那一輪用）、`Perf`（量效能用，關掉全部診斷）。

### 3.4 環形緩衝與出事傾印（達成「不可能沒 log」的關鍵）

- 記憶體內固定大小（預設約 20000 行、可調）的環形緩衝，**永遠以 `Full` 等級寫入**，不受上面的開關影響，不寫硬碟。
- 傾印觸發：`Diag.Dump` 指令、熱鍵、`[StallDiag]` 偵測到遊戲執行緒卡住、單幀超過門檻、玩家 HP 歸零、`ensure`／`check` 失敗、離開遊戲（正常或崩潰前）。
- 傾印成 `Saved/Logs/DiagDump_<時間>_<原因>.log`，內容是「事發前最近 N 秒」的完整紀錄。
- 這樣平常可以關掉吵的 log 保持流暢，出事時仍然拿得到完整現場。

### 3.5 狀態快照

每 N 秒（預設 10 秒）與每次傾印時，印一份固定欄位的快照：玩家位置、速度、移動模式與狀態、生命與法力、目前物品與手持、技能欄、輸入模式與游標、開著的 UI 面板、載入中的世界與區塊數、目前幀率與執行緒時間、記憶體、天氣與時間。事後可以用快照對照「那一刻世界是什麼狀態」。

### 3.6 效能預算與自耗

- 巨集關閉時：一次讀取「前綴狀態」（陣列索引，無鎖、無配置）。
- 每個前綴有「每秒上限」，超過就丟棄並在該秒結束時補一行「丟棄 N 行」，不會無聲遺漏。
- 沿用 `[StutterWin]` 的「診斷自耗」，把管理器自己的耗時併進去；自耗超過幀預算 2% 時自動降級並印警告。
- 背景執行緒的 log 先進無鎖佇列，由遊戲執行緒每幀取出，避免在工作執行緒卡住檔案 I/O。

### 3.7 格式統一

`[前綴] 事件=... 結果=... 原因=... 鍵=值`，鍵值用半形等號、值不含空白（含空白用引號）。理由：之後可以用一支腳本把 log 解析成表，統計「原因」分布，而不是每次人工讀。

## 四、必須覆蓋的事件清單（「所有可能事件」）

每個領域列出「必須有 log 的事件」與「必須有原因代碼的拒絕出口」。數字是 2027-01-02 腳本實測。

### 4.1 輸入
- 17 個 Enhanced Input 動作（`IA_Move`、`IA_Look`、`IA_Jump`、`IA_Mine`、`IA_Place`、`IA_PrimaryTap`、`IA_Camera`、`IA_SpellU/I/O/P`、`IA_SnapTake/Apply`、`IA_Dbg*`）：按下、放開、被誰吃掉（UI 焦點、輸入模式、面板開著）。
- 輸入模式切換（遊戲／UI／只 UI）、滑鼠游標顯示與鎖定、鍵盤焦點落在哪個 Widget。
- 拒絕原因：輸入被 UI 攔截、玩家死亡、睡覺、過場中、暫停。

### 4.2 移動與動畫
- 移動狀態 9 種（走、跑、衝刺、超級衝刺等）的切換與原因；落地、起跳、空中；滑行、翻滾、後撤。
- 動作表 80 個動作（`ActionDef.cpp`）：每次 `PlayAction` 的請求、結果（成功／沒有動畫／被擋）、被誰打斷、播放長度、混合權重。
- 身體轉向：偏移量、轉身動作、煞停補償、起步、衝刺前傾。
- 拒絕原因：動作被鎖（`bLocksMovement`）、已在播放、沒有對應動畫、動畫藍圖未接手。

### 4.3 戰鬥與傷害
- 揮擊登記、判定區間開始與結束、命中、未命中、格擋、彈反、閃避、擊退、死亡、重生。
- 傷害管線每一步：來源標記（`FDamageSourceScope`）、基礎值、修飾、抗性、最終值、是否被免疫或護盾吸收。
- 持續傷害的來源（解決「持續扣血來源不明」）：每次扣血都帶來源標籤。
- 狀態效果（燃燒、中毒、麻痺、元素附著、元素反應）：施加、疊加、到期、被免疫。

### 4.4 技能（積木、刻印、圖騰）
- 技能編輯：開啟、編輯、儲存（含降階結果與錯誤）、載入、遷移。
- 施放：按鍵、選槽、冷卻、法力扣除、容器型態、指令數、鏈結。
- 積木類型 105 種與 VM 指令 83 種：編譯輸出、執行每一步（預設 `Trace`），早退出口逐一有原因（法力不足、冷卻中、沒有目標、被限制條件擋住）。
- 刻印與修飾：每次施放解析出的 `FSpellMods` 全部欄位（可破壞地形、爆炸等級、追蹤、散射等），避免「掛了修飾但沒生效」查不到。

### 4.5 投射物
- 生成（誰、位置、方向、速度、射程）、每步移動（`Trace`）、命中偵測（命中什麼、為何沒命中）、分裂、追蹤目標選取、偏折、銷毀原因（射程用完、命中、撞地形、被偏折）。
- 視覺：特效 Id、登記表查詢結果、載入結果、掛到哪個元件、是否可見。

### 4.6 爆炸與地形破壞
- `GatedBlast` → `TerrainOnlyBlast`／`Explode` → `SubmitVolume` → `TileWorld::Explode` → 碎塊生成：每一步的參數與結果。
- 沒破壞任何格時要印原因：半徑內材質分布與抗爆值、強度、爆心材質。
- 地形破裂（分塊、新裂面）、掉落物生成、抗爆與免疫。

### 4.7 採掘、放置、採集
- 採掘：目標格與材質、工具、效率、採集力、時間、進度百分比、被取消原因、揮動速率、完成與掉落。
- 放置：形狀、大小、被擋原因（有實體、超出範圍、材質不可放）。
- 採集（植物、掉落物、生物）：候選、選中哪個、距離、進度、完成。
- 拒絕原因逐一列舉（沿用 `OnMine` 的所有 `return`）。

### 4.8 物品、背包、裝備、手持
- 物品種類 77 種：取得、失去、合成、使用、丟棄、拾取、掉落物生命週期（生成、過期、被吸收）。
- 背包欄位變化、熱鍵切換、手持物掛載（骨頭、握點、縮放）、裝備穿脫與屬性。
- 武器類別 23 種的握法。

### 4.9 世界、材質、CA
- 材質 53 種：生成、破壞、轉換（燃燒、融化、凍結）、流體流動、氣體擴散。
- CA 每幀處理量、活動 chunk 數、髒 chunk 重新標記的**來源**（目前查不出是誰一直把玩家腳邊標髒）。
- 區塊串流：載入、卸載、淘汰、存檔；玩家凍結與放人條件的每一項（`[HoldDiag]` 已有，納入統一格式）。
- 網格：派工、套用、延遲、三角形數、LOD 切換、碰撞開關。

### 4.10 生物、AI、NPC
- 敵人類型、生物（`Critter`）、NPC：生成、刪除、狀態機切換、行為樹任務（`BTTask`／`BTService` 共 7 個）的進入、成功、失敗與原因。
- 捕捉（`Capture`）：繩網投擲、命中、成功、失敗、綁定。
- NPC 對話、交易、廣播事件。

### 4.11 特效、音效、音樂
- 特效 Id 73 個：每次 `PlayAt`／`PlayAttached` 的 Id、登記表查詢結果、材質與網格載入、掛載對象、最終是否可見；**找不到時必須印**（現在是靜默略過）。
- 音效與音樂：請求、載入、播放、停止、音量、被誰蓋掉（`[AudioDiag]` 納入；注意不可在非音訊執行緒存取 `FAudioDevice`，曾因此崩潰）。

### 4.12 UI
- 69 個 Widget 與技能編輯器：建立、顯示、隱藏、銷毀、焦點、大小、可見度。
- 面板開關與互斥、過場（大轉場、輕轉場）的開始、遮滿、揭幕、結束；面板動畫計時器的實際每秒次數（`[PanelAnimDiag]`）。
- 世界算繪開關（面板開著時停用世界算繪）的狀態。

### 4.13 存檔與載入
- 角色存檔、世界存檔、技能存檔：讀、寫、版本、失敗原因、耗時。
- 遊戲流程：選單、建立世界、生成進度、進入世界、離開世界。

### 4.14 天氣、天體、時間
- 天氣切換、日夜、天體、星空、地下深度；各自的狀態變化事件（用 `SC_DIAG_CHANGE`）。

### 4.15 效能與診斷本身
- 幀時間統計、卡頓幀的階段歸因、GC、記憶體、執行緒等待、背景工作佇列。
- 診斷管理器的自耗與丟棄行數。

## 五、實作階段

**P0　最小可用版（先做，單次編譯）**
- `DiagLog.h/.cpp`：巨集、前綴登記表、等級、每秒上限、環形緩衝、傾印。
- 設定檔輪詢與主控台指令、四個 Preset。
- 快照函式（位置、狀態等固定欄位）。
- 先把今天缺 log 的 7 個案例接上決策 log，作為驗證。

**P1　搬遷既有 log（腳本）**
- 腳本 `scripts/log/migrate_ue_log.py`：把 154 種前綴共 464 行有前綴的 `UE_LOG(LogTemp, ...)` 改成 `SC_DIAG(...)`；等級照原本對應；附 `--dry-run` 輸出差異，沒有前綴的 159 行列成清單，由人（我）逐條指定前綴。
- 吵的前綴改用 `SC_DIAG_EVERY`／`SC_DIAG_CHANGE`，並套上預設等級。

**P2　決策 log 補齊（逐領域）**
- 依第四章的領域順序，每個領域做一批：先用覆蓋稽核腳本列出該領域的早退出口，再逐一補上 `SC_DECISION`。
- 建議順序：採掘與採集 → 技能施放與投射物 → 爆炸與地形 → 特效與音效 → 動畫與移動 → 物品與手持 → 世界載入 → UI → 生物與 AI → 其餘。
- 每批一次編譯，不分小批。

**P3　覆蓋稽核腳本**
- `scripts/log/check_log_coverage.py`：
  - 掃描函式內的 `return`、`continue`、`break`，找出「前後沒有 `SC_DECISION`／`SC_DIAG`」的出口，輸出檔案行號清單。
  - 掃描事件入口（`PlayAction`、`SpawnActor<...>`、`Submit*`、`On*` 回呼、`Execute`、`Emit`）是否有對應 log。
  - 輸出覆蓋率與未覆蓋清單；設門檻，未清零就回報未完成。

**P4　驗證**
- 自動測試：觸發每一類事件，檢查 log 是否出現（沿用 `-Benchmark` 與 `-OpenPanel` 這類啟動參數的做法）。
- 人工：使用 `Full` Preset 玩一輪，用 log 反推使用者操作，看能否還原每個症狀。
- 統計：用解析腳本把一局 log 轉成「事件＞拒絕原因」表，檢查有沒有「原因不明」這種空值。

## 六、驗收標準

1. 第二章的 7 個案例，各自在新機制下只看 log 就能指出原因所在的那一步。
2. 覆蓋稽核腳本回報的未覆蓋出口數為 0（或每個例外都有書面理由）。
3. `Perf` Preset 下，診斷管理器對幀時間的影響小於 0.5 ms（用 `[StutterWin]` 診斷自耗驗證）。
4. `Full` Preset 玩 10 分鐘：遊戲仍可玩（幀率下降不超過 15%），傾印檔小於 50 MB。
5. 玩到一半改 `DiagSwitch.ini`，一秒內生效，不需重開遊戲。

## 七、風險與取捨

- **效能**：`Full` 下字串組裝與檔案寫入仍有成本；以環形緩衝（不寫盤）與每秒上限控制。專案目前就卡，所以 `Perf` Preset 與自耗統計是必要的。
- **檔案量大**：會改動數百處 `.cpp`。分批、每批一次編譯；並且要避開其他 session 正在改的檔案（特效接入、採掘、手持物等），動手前先問該 session 或等它提交。
- **編譯成本**：新增 `SkillCreatorCore` 公開標頭會讓全專案重編；P0 與 P1 合併成同一次編譯批次，符合專案「輸入齊全才編譯」的規定。
- **誤導的 log**：決策 log 寫錯原因比沒有 log 更糟。每個原因代碼要有單元測試或至少有一次實際觸發的驗證。
- **無法涵蓋的範圍**：引擎內部、RealtimeMesh 外掛、驅動與硬體問題。這類仍靠引擎自己的 log 與 `[StallDiag]` 堆疊取樣。
- **「100%」的限度**：本計畫保證的是「本專案程式碼裡的事件與拒絕出口」，並用腳本證明覆蓋；不是保證任何問題都能一眼看穿。

## 八、待使用者確認

1. 預設等級與各前綴的開關（第 3.2 節）是否照建議。
2. 傾印觸發要不要加「熱鍵」，以及熱鍵用哪一個。
3. P1 搬遷 154 種前綴會一次改動大量檔案，是否同意照「一個批次、一次編譯」的方式做；做之前我會列出要動的檔案並避開其他 session 的未提交檔案。
4. 是否同意把這份計畫的進度記入 `實作進度.md`。
5. 與雲端正在重做的地形系統如何分工：建議地形系統的新程式一開始就使用 `SC_DIAG`／`SC_DECISION`，不要再寫 `UE_LOG`。

## 九、進度（2027-01-02；全部未編譯、未實測）

使用者第八章五項全部「照建議」。以下是實際做了什麼與與計畫的差異。

**已寫**
- P0：`DiagLog.h`／`DiagLog.cpp`（`SkillCreatorCore`）：`SC_DIAG`、`_EVERY`、`_CHANGE`、`_ONCE`、`SC_DECISION`、`SC_DECISION_CHANGE`；頻道登記、等級、每秒上限（超過丟棄並補一行通知）、環形緩衝 20000 行、`Saved/DiagSwitch.ini` 每秒輪詢、主控台 `Diag.*`、四個 Preset、傾印（含崩潰前）、每 10 秒狀態快照。`DiagSnapshot.cpp`（`SkillCreatorRuntime`）提供玩家與效能快照。
- P1：`scripts/log/migrate_ue_log.py`。已套用：60 個檔案、362 行有前綴的 `UE_LOG(LogTemp, ...)` 改成 `SC_DIAG`。
- P2（部分）：`OnMine` 的 9 個拒絕出口（`MineDecision`）、投射物生成與生成失敗（`ProjectileDiag`）、特效登記表找不到或載入失敗（`EffectDecision`）、爆破路徑（`TerrainDiag`，上一輪已加）。
- P3：`scripts/log/check_log_coverage.py`。
- 使用規範：`docs/規範-log系統使用.md`。

**與計畫的差異與未做的事（誠實列出）**
- **熱鍵傾印沒做**：改成 `DiagSwitch.ini` 的 `DumpNow=標籤` 與主控台 `Diag.Dump`。原因：熱鍵要動輸入層，放到之後與輸入領域一起做。
- **覆蓋稽核未達標**：腳本實測條件式早退出口 2589 個，有 log 覆蓋 29 個（1.1%）。許多是單純的空指標防呆，要逐領域審視，第二章的 7 個案例只補了其中 4 個的上游，其餘（`UEffectPlayer::PlayAt` 找不到 Id、`PlayAction` 各出口）因檔案有別的 session 未提交的修改而**暫不動**，待該檔提交後補。
- **沒有 `[前綴]` 的 159 行 `UE_LOG`** 尚未搬（約 60 行在可搬的模組，列在腳本輸出裡）；`AbilitySystem` 模組沒有相依 `SkillCreatorCore`，該模組內的 log 未搬（要先在它的 `Build.cs` 加相依，屬於 `.Build.cs` 變動，會重編，列待確認）。
- `ASkillCreatorCharacter.cpp`、`UEffectPlayer.cpp` 因有其他 session 未提交修改，搬遷腳本略過（前者只提交了 `OnMine` 的決策 log 這一段）。
- 編譯後要確認：`Normal` 預設下十個吵的前綴（`CursorDiag`、`NearActorDiag`、`FarDiag`、`StuckDiag`、`GrandTransDiag`、`TurnDiag`、`VoxelDiag`、`PerfDiag`、`DrawStat`、`ColumnDiag`）預設關閉，這是刻意的；需要時用 `Diag.On`。

**第二批（同日，使用者要求「一次做完」；已寫、未編譯）**
- 新腳本 `scripts/log/add_exit_logs.py`：替 11 個領域、約 70 個玩家操作路徑檔案裡的單行 `if (...) return ...;` 自動補 `SC_DECISION_CHANGE`（前綴 `CharacterExit`、`SpellExit`、`BlastExit`、`EffectExit`、`CombatExit`、`UiExit`、`ItemExit`、`AiExit`、`VoxelExit`、`AudioExit`、`FlowExit`），共約 970 個出口。名稱以 `Exit` 結尾的頻道在 `Normal` 預設關閉（不拖慢平常遊玩），`Full` 才開；`Preset=Full` 的每秒上限從不限改為 200。
- `--unprefixed`：沒有 `[前綴]` 的 `UE_LOG` 依檔名補前綴並改成 `SC_DIAG`，92 行；`Source`、`Plugins` 內已沒有任何 `UE_LOG(LogTemp`。
- `AbilitySystem.Build.cs` 加 `SkillCreatorCore` 相依，該模組的 log 也搬過來。
- 覆蓋稽核：條件式早退出口 2594 個，覆蓋 999 個（38.5%）。剩下的多在磁磚迴圈熱點（`TileWorld3D`、`MapGenerator3D`、網格器）、技能編輯器 UI 與其他非操作路徑檔案，以及 `continue`／`break` 與多行的出口；這些刻意不自動補（熱點會拖慢），要逐一審視。稽核腳本認得行尾 `// log-skip`（刻意不記，需在旁邊寫理由）。
- 熱鍵傾印仍未做。

### 外掛獨立（2027-01-02）
log 管理器核心（`DiagLog.h/.cpp`）搬到獨立外掛 `Plugins/SkillDiag`（只依賴引擎 Core）。原因：`AbilitySystem`、`SkillEditorUI` 要能單獨掛到其他專案，不可依賴 `SkillCreatorCore`（`check_ability_system_standalone.py` 的規則）。`SkillCreatorCore`、`AbilitySystem`、`SkillEditorUI` 依賴 `SkillDiag`；`link-plugins.ps1` 與 `.uproject` 已同步。

### 編譯結果（2027-01-03）
編輯器目標（SkillCreatorUE5Editor Development，build_ed28）：Result Succeeded，0 錯誤 0 警告。過程中修掉：include 放在使用之後（SkEdIcons、UStyleATitleArtWidget、SkillCreatorCoreTests、UCaptureSubsystem）、OnMine 的 log 原因字串不可用 `? :`（巨集把它接成寬字串）、外掛依賴（SkillDiag）。**未打包、未實測**；自動測試 SkillCreatorRuntime.Spell.ActionRoutes 通過；log 環狀緩衝、快照、DiagSwitch.ini 即時開關仍未在遊戲內驗證。
