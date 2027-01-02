# 計畫：事件播報系統（三種訊息，三種顏色）

> 狀態：2027-01-02 **B0～B5 已寫（UE 部分未編譯）**；§六 的 6 項你回覆「全部照你建議」，見 §七。純 C++ 模型 g++ 67 項檢查全過。起因：你要把「正式版看不到的螢幕除錯訊息」裡玩家會遇到的那些提示，放進事件播報系統，並分三種文字、三種顏色。
> 標示：【已定】＝你說的；【我補的】＝我為了能實作補的，等確認；【待決定】＝要你選。
> 世界觀相關的文字（例：「最璀璨的靈魂降臨在這個世界」）放資料表，之後會調整，不寫死在邏輯裡。

## 〇、先說現況
- 畫面最頂端中央的聊天室（`UActivityFeedWidget`，文字來源 `Activity::FEntityActionLog` 的「活動紀錄」）目前**只有一種**文字：**附近的人做了什麼**，而且要玩家開啟「活動紀錄」才會顯示（預設關）。
- 玩家提示目前用 `GEngine->AddOnScreenDebugMessage`（螢幕左上），**Shipping 正式版看不到**（見 `docs/審查-正式版看不見的畫法.md`）。
- 你 2027-01-02 決定：除錯訊息（F2／F3 那些）不處理；**玩家會遇到的提示改放進事件播報系統**。

## 一、三種訊息【已定】＋顏色【我補的】
| 頻道 | 內容 | 例子 | 預設顏色 | 顯示秒數（平常模式） |
|------|------|------|----------|------|
| **系統提示** | 系統給玩家的提示（只有玩家看到） | 「吃不下」「這件物品不能裝在那個欄位」「自動鎖定：開」 | 黃 `#FFD966` | 6 秒 |
| **附近發生的事** | 玩家附近的人／怪做了什麼（現在的活動紀錄，含玩家自己打的字） | 「哥布林攻擊了你」「你：大家好」 | 白灰 `#E6E6EB` | 8 秒（現況） |
| **世界重大事件** | 整個世界的大事，所有人都聽得到 | 「最璀璨的靈魂降臨在這個世界」 | 金橘 `#FFB22E`（加粗、字稍大） | 12 秒，另外頂端跳一條橫幅 |
- 每行前面加很小的頻道標記（系統／附近／世界），顏色以外再多一個辨識（色盲友善）【我補的】。
- 顏色是資料（頻道表），之後可以改；個別訊息也可以指定自己的顏色覆寫。

## 二、架構【我補的】
### 2-1 純 C++ 規則層（可用 g++ 測，與 `ComboTracker.h`、`WeatherModel.h` 同模式）
`Source/SkillCreatorCore/Public/BroadcastModel.h`（namespace `Broadcast`）：
- `enum Channel { System, Nearby, World }`（頻道是固定三種的機制分類，不是世界觀，用列舉沒問題）。
- **訊息表**（資料）`FMessageDef { Id(FName 字串 Id)、Channel、Template（樣板文字，含 {item}、{why} 這類參數）、Seconds（顯示秒數）、Color（可空，空＝用頻道色）、Cooldown（同一個 Id 多久內不重複，例如採掘提示 3 秒）}`。
- `Format(Def, Args)`：把樣板填成一行字；`FMessage { Channel, Time, Text, Id }`。
- 紀錄庫 `FMessageLog`（雙端佇列、上限 300 筆、Cooldown 去重、依時間合併）。
- **跟活動紀錄分開**：系統提示與世界事件**不受「活動紀錄」開關影響**（關著也要看得到提示）；附近發生的事照舊受開關控制。聊天室把兩邊合併（依時間排序）顯示。

### 2-2 UE 接線
- `BroadcastHooks`（仿 `ActivityHooks`）：
  - `Broadcast::Notice(World, Id, Args)`＝系統提示（只給本機玩家）。
  - `Broadcast::WorldEvent(World, Id, Args)`＝世界重大事件（單機就是玩家自己；之後多人才需要分發）。
  - 附近發生的事：沿用 `ActivityHooks::Emit`，不改。
- `UActivityFeedWidget`：讀三個來源合併；依頻道上色；篩選列多三個頻道勾選（系統／附近／世界）；世界事件另外在畫面頂端跳橫幅（C++ 程式化 UMG，不需 .uasset），淡入 0.4 秒→停 3.5 秒→淡出 1 秒。
- 檔案 log（`Saved/ActivityLogs/*.tsv`）多一欄頻道，系統與世界事件也寫進去（覆盤用）。

## 三、現有提示搬進來的對照【我補的分類，請確認】
| 原本（`AddOnScreenDebugMessage`） | 新頻道 | 訊息 Id | 樣板 |
|---|---|---|---|
| 這件物品不能裝在那個欄位 | 系統 | `equip_wrong_slot` | 這件物品不能裝在那個欄位 |
| 吃到一半被打斷 | 系統 | `eat_interrupted` | {why} |
| 吃不下 | 系統 | `eat_full` | 吃不下 |
| 現在睡不著 | 系統 | `sleep_daytime` | 現在睡不著（夜晚 19:30～04:30 才能睡） |
| 附近有敵人睡不著 | 系統 | `sleep_enemy_near` | 附近有敵人，睡不著 |
| 睡醒的原因 | 系統 | `wake_reason` | {why} |
| 已設定重生點 | 系統 | `respawn_set` | 已設定重生點（死亡後會在這張床旁重生） |
| 床不見了 | 系統 | `respawn_bed_missing` | 你的床不見了，改在世界出生點重生 |
| 自動鎖定開／關 | 系統 | `autolock_on／autolock_off` | 自動鎖定：開／關 |
| 已收攤 | 系統 | `shop_closed` | 已收攤（營業時間 {hours}） |
| 採掘提示（新） | 系統 | `mine_blocked／mine_slow` | 採集力不足：範圍內的「{mat}」挖不動／工具不太適合這種材質：挖得比較慢（匹配 {pct}%）；**只在狀態改變時發一次，同一目標 3 秒內不重複**，不每幀洗版 |
| NPC 切磋開始／結束 | **附近**（這是 NPC 說的話，算「附近發生的事」）；【待決定】也可放系統 | `spar_start／spar_end` | {who}：{line} |
- 現有的 F2／F3 等除錯訊息維持原樣（不處理）。

## 四、世界重大事件（第三種）
目前先有一個【已定】：
| Id | 樣板 | 何時觸發 |
|----|------|----------|
| `soul_descent` | 最璀璨的靈魂降臨在這個世界 | **進入遊戲時**（`StartGameplayWithWorld` 完成、玩家出生後發一次；讀檔進入也算，死亡重生不算）【我補的：每次進入遊戲都發】 |
- 文字屬世界觀，放資料表，之後會調整。
- 【待決定】要不要帶玩家名字（「最璀璨的靈魂——{name}——降臨在這個世界」）？我提案先不帶，保持你給的原句。
- 之後可以加的世界事件（只是提案，**這次不做**）：七曜連珠（天體系統，一年一次）、魔神夜降臨、首次擊敗 Boss、沙塵暴／暴風雪來襲、玩家死亡（可選）。

## 五、實作階段
| 階段 | 內容 | 驗證 |
|------|------|------|
| B0 | `BroadcastModel.h`：頻道、訊息表、樣板填入、紀錄庫、冷卻去重、合併排序（純 C++） | g++ 測試 |
| B1 | `BroadcastHooks`＋訊息表資料（本檔 §三與 §四）；`FEntityActionLog` 不動 | UE 自動測試（樣板填入、冷卻） |
| B2 | `UActivityFeedWidget`：三種顏色、頻道標記、頻道篩選；系統提示不受活動紀錄開關影響；世界事件橫幅 | 電腦端 Build＋實機 |
| B3 | 把 §三的 12 處 `AddOnScreenDebugMessage` 改成 `Broadcast::Notice`；採掘提示改成狀態改變才發 | 實機逐一觸發 |
| B4 | 進入遊戲發 `soul_descent` | 實機 |
| B5 | 設定集新增「事件播報」分頁（訊息表、頻道色） | 網頁檢查 |

## 六、【待決定】
1. 三種顏色可以嗎（黃／白灰／金橘）？要不要別的色？
2. 系統提示與世界事件**不受「活動紀錄」開關影響**（關著也顯示），可以嗎？我建議這樣。
3. 切磋開始／結束算「附近」還是「系統」？
4. 世界事件要不要頂端橫幅（我建議要）？
5. `soul_descent` 是否每次進入遊戲都發，要不要帶玩家名字？
6. 這些提示也寫進檔案 log 嗎（我建議寫）？

## 七、你的回覆與實作結果（2027-01-02）
**回覆**：§六 全部照建議——三色（黃／白灰／金橘）、系統提示與世界事件不受活動紀錄開關影響、切磋歸「附近」、要橫幅、`soul_descent` 每次進入遊戲都發且不帶名字、寫進檔案 log。

| 階段 | 做了什麼 | 檔案 |
|------|----------|------|
| B0 | 純 C++ 模型：頻道、頻道色與標記與秒數、訊息表 16 則（系統 13、附近 2、世界 1）、樣板填入、同 Id 冷卻；g++ 67 項檢查全過（`sh Source/SkillCreatorCore/Tests/run_broadcast_tests.sh`） | `BroadcastModel.h`、`Tests/broadcast_tests.cpp` |
| B1 | `FEvent` 新增 `Channel／Seconds／Color`；`FEntityActionLog::EmitMessage`（不看範圍與節流；活動紀錄關閉時播報訊息多留 30 秒）；`Did／AnyMatching` 略過播報訊息；類別表加「系統」「世界」；`Describe` 對播報訊息直接回 Text；`BroadcastHooks::Send／Send1`；檔案 log 多「頻道」欄、讀檔相容舊檔 | `EntityActionLog.h/.cpp`、`BroadcastHooks.h/.cpp`、`ActivityHooks` |
| B2 | 聊天室每行加〔系統〕〔附近〕〔世界〕標記並依頻道上色、類別篩選自動多出「系統」「世界」；**活動紀錄關閉時仍顯示系統與世界（平常模式）**，附近的事不顯示；`UWorldBannerWidget` 頂端橫幅（淡入 0.4／停 3.5／淡出 1.0 秒，排隊） | `UActivityFeedWidget.cpp`、`UWorldBannerWidget.h/.cpp`、`ASkillCreatorPlayerController` |
| B3 | 12 處提示改走 `BroadcastHooks`（裝備欄位、吃到一半被打斷、吃不下、睡不著×2、睡醒原因、重生點×2、自動鎖定開／關、收攤）＋採掘提示（只在內容或目標改變時發）＋切磋開始／結束（附近） | `ASkillCreatorHUD`、`ASkillCreatorCharacter`、`UTradeWidget`、`UNPCMenuWidget`、`ANPCCharacter` |
| B4 | `StartGameplayWithWorld` 延遲 1.5 秒發 `soul_descent`（最璀璨的靈魂降臨在這個世界） | `ASkillCreatorGameMode.cpp` |
| B5 | 設定集「事件播報」分頁（`scripts/build_broadcast_tab.py`） | `docs/設定集/index.html` |

已知簡化：①切磋訊息只在活動紀錄開著時看得到；②橫幅只有文字，沒有特效素材；③F2／F3 等除錯訊息維持原樣；④`mine_blocked` 的材質名稱目前直接顯示列舉名稱（例如 Ancient_Stone），之後可加中文名稱表；⑤UE 自動測試 `SkillCreatorCore.Broadcast.Model` 已寫未跑。
