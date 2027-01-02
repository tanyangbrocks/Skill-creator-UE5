# 規範：新增或修改程式時，一律搭配 Log 系統

建立日期：2027-01-02（使用者要求：「後續要建立其他檔案時都要搭配這個 log 系統」）
對應計畫：`docs/plan-log管理器.md`。巨集在 `Plugins/SkillDiag/Source/SkillDiag/Public/DiagLog.h`。

## 一、鐵則

1. **新程式不准直接寫 `UE_LOG(LogTemp, ...)`**，一律用 `SC_DIAG` 系列巨集。需要 `#include "DiagLog.h"`（`SkillCreatorCore` 模組已公開；模組的 `Build.cs` 要有 `SkillCreatorCore`）。
2. **每個「不做事」的出口都要有決策 log**：`return`、`continue`、`break`、`if (!X) ...`，只要結果是「這件事沒發生」，就要記原因。過去所有查不出原因的案例，都是程式靜默略過。例外只有純運算函式的回傳，以及「指標為空」這類不可能的防呆（仍建議記一行 `SC_DIAG_ONCE`）。
3. **每個新功能都要有一條從頭到尾的事件鏈**：入口（被觸發）、關鍵決策、結果（做了什麼、影響多少）。缺哪一步，一看 log 就知道斷在哪。
4. **找不到資產、登記表沒有這一筆、載入失敗，一律要印**，並寫出 Id 與路徑。不准靜默退回預設。
5. **每個功能要選好前綴並登記**（見第四節）。一個前綴對應一個領域，不要每個檔案各自發明。

## 二、巨集怎麼選

- `SC_DIAG(前綴, 等級, TEXT("格式"), 參數...)`：一般事件。
- `SC_DIAG_EVERY(前綴, 等級, 秒, TEXT("格式"), ...)`：每 N 秒最多一行。每幀會走到的地方用這個。
- `SC_DIAG_CHANGE(前綴, 鍵, 值, 等級, TEXT("格式"), ...)`：值改變才印。狀態型資訊用這個。
- `SC_DIAG_ONCE(前綴, 等級, TEXT("格式"), ...)`：整個程式只印一次。
- `SC_DECISION(前綴, "事件", 做了與否, "原因代碼", TEXT("鍵=值 ..."), ...)`：決策 log，一次性的拒絕出口。
- `SC_DECISION_CHANGE(...)`：同上，但只在「結果或原因改變」時才印。每幀呼叫的函式（`OnMine`、Tick 裡的判斷）必用這個。

**等級**：`Error`（壞掉）、`Warn`（不該發生）、`Info`（一般事件）、`Detail`（決策細節，決策 log 固定是這級）、`Trace`（每幀資料，預設不輸出）。

**原因代碼**：英文駝峰，固定不變，方便搜尋與統計。例如 `NoVoxelWorld`、`RayMiss`、`OutOfRange`、`NotMineable`、`ToolTooWeakOrBlocked`、`SpawnFailed`、`NoEntry`。同一個原因在不同地方用同一個字串。

## 三、格式

- `TEXT("鍵=值 鍵=值")`，鍵用中文或英文皆可，值不含空白（含空白的用引號）。理由：之後可用腳本解析統計。
- 座標一律寫成 `(x,y,z)`；布林寫 0／1；列舉用 `UEnum::GetValueAsString`。
- 不要在 log 裡呼叫昂貴的函式。巨集在前綴關閉時不會組字串，但參數只在組字串時才求值，所以參數不要有副作用。

## 四、前綴命名與預設

- 用「領域＋Diag」：`MineDecision`、`ProjectileDiag`、`EffectDecision`、`TerrainDiag`、`CastDiag`、`HeldDiag`。
- 每幀或每秒多次的前綴，要在 `Plugins/SkillDiag/Source/SkillDiag/Private/DiagLog.cpp` 的 `NoisyChannels` 加上名稱，預設關閉（需要時用 `Diag.On 名稱` 或 `Saved/DiagSwitch.ini` 開）。
- 新前綴不需要預先註冊，第一次使用就會自動建立。
- 在 `docs/plan-log管理器.md` 第四章對應的領域下，補上新事件。

## 五、開關與傾印（給測試時用）

- `Saved/DiagSwitch.ini`：遊戲每秒檢查一次，改了就生效（玩到一半可改）。每行一項：
  - `Preset=Normal`（`Minimal`／`Normal`／`Full`／`Perf`）
  - `MineDecision=Trace`（把某前綴開到某等級；`Off` 關閉）
  - `Rate.CursorDiag=20`（每秒最多幾行；0＝不限）
  - `Ring.CursorDiag=0`（是否寫進環形緩衝）
  - `DumpNow=標籤`（標籤一改就立刻把環形緩衝傾印成檔）
- 主控台：`Diag.List`、`Diag.On 前綴`、`Diag.Off 前綴`、`Diag.Level 前綴 等級`、`Diag.Rate 前綴 N`、`Diag.Preset 名稱`、`Diag.Dump [原因]`、`Diag.Snapshot`。
- 傾印檔：`Saved/Logs/DiagDump_<時間>_<原因>.log`（崩潰前也會自動傾印）。
- 測試「找不到原因」的那一輪，用 `Preset=Full`。

## 六、完成前自檢

1. 這個功能的每個早退出口，都看得出「為什麼沒做」嗎？
2. 找不到資產或登記表沒有時，有印嗎？
3. 每幀會走到的 log，用了 `_EVERY`／`_CHANGE` 嗎？
4. 執行 `python scripts/log/check_log_coverage.py --file 你改的檔名 --list`，新增的出口沒有出現在未覆蓋清單裡。
5. 要搬舊 log 到新系統時，用 `python scripts/log/migrate_ue_log.py`（預設只列差異，`--apply` 才寫入）。

## 七、其他 session 與雲端

- 所有 session（含雲端）新增或修改程式，都遵守本規範。
- 地形系統重做時，新程式一開始就用 `SC_DIAG`／`SC_DECISION`，不寫 `UE_LOG`。
- 本規範尚未寫入 `CLAUDE.md`（修改 `CLAUDE.md` 需使用者同意），請見對話中的詢問。
