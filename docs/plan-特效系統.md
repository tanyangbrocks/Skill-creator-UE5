# 計畫：特效系統（登記表、佔位素材、播放、接線）

> 狀態：2026-12-31 建立。V0 已寫（未編譯）；V1 由**電腦端（有 UE 的 AI）**做；V2 以後待排。
> 相關：特效素材表（哪些情境要什麼特效、71 個 Id）`docs/設定-特效素材表.md`；登記系統總計畫 `docs/plan-asset-registry.md` §5-2；素材記錄表 `docs/素材記錄/`。

## 一、已定的原則（你 2026-12-31 的決定）
1. 風格偏**幻想光效**。
2. 素材表照我的版本當基準；**你看到好素材隨時替換，特效形式不一定照表**（Fab 5.9 相容性你自己查）。
3. 「播哪個特效」與「特效怎麼做」分開：程式只用特效 Id，Id→資產／形態／預設大小時間放登記表。換素材＝改登記表一列。
4. **第一批佔位特效素材交給有 UE 的電腦端處理**（本計畫 V1）。雲端沒有 UE，生成網格與材質的腳本寫了也無法驗證，所以雲端只負責規格與驗收標準。
5. 已用過 Niagara（你的說法），但 repo 看不到 Niagara 資產；Build.cs 目前沒有 Niagara 相依。

## 二、階段

| 階段 | 內容 | 誰做 | 狀態 |
|---|---|---|---|
| V0 | 登記表：`UEffectRegistry`／`FEffectEntry`、`EffectIds.h`（71 個 Id）、`make_effect_registry.py`、`Effect.Dump`、`SkillCreatorCore.Effect.Ids` 測試 | 雲端 | 已寫，未編譯 |
| V1 | **第一批 19 個佔位素材**：一張共用母材質＋19 個靜態網格＋19 個材質實例，放進 `/Game/Effects`，跑 `make_effect_registry.py` 填進登記表 | **電腦端** | 待做（規格見第三節） |
| V2 | 播放器 `UEffectPlayer`（子系統）：`Play(Id, 位置／旋轉／附著目標, 縮放, 顏色, 持續時間)`；依 Kind 生成元件、驅動材質參數、時間到銷毀、池化；Build.cs 加 `Niagara`（Niagara 形態才需要） | 雲端寫、電腦端編譯 | 待做 |
| V3 | 第一批接線：戰技形式（`CombatForms`）、能量衝擊、投射物命中、爆炸（`UPhenomenonSubsystem`）、受擊、重攻擊／蓄力釋放 | 雲端寫、電腦端編譯 | 待做 |
| V4 | 換素材：粒子範本（Niagara）、Fab 素材、手做光效，逐列替換佔位；每換一列更新素材記錄表 | 你＋電腦端 | 隨時 |
| V5 | 第二批、第三批（見素材表批次欄） | 同上 | 待做 |

## 三、V1 規格：第一批佔位素材（給電腦端）

### 3.1 共同約定
- **尺寸**：網格以「1 格＝100 UE 單位」製作（半徑 1 格的環＝半徑 100），原點在發射點，**+X 為前方**，+Z 向上。播放器再依武器長度、半徑（格）等乘縮放，所以網格一律做成「單位大小」。
- **命名**：網格 `/Game/Effects/FX_<特效Id>`（StaticMesh）、材質實例 `/Game/Effects/MI_<特效Id>`、共用母材質 `/Game/Effects/M_FX_Master`。命名就是慣例，腳本靠它自動填表。
- **母材質 `M_FX_Master`**（用 UE Python `MaterialEditingLibrary` 建，不要手拉）：Unlit、Translucent、Additive 混合、Two Sided、關閉深度寫入。參數：
  - `Tint`（向量，預設白）、`Intensity`（純量，預設 3，乘在顏色上做發光）、`Progress`（0～1，播放器依生命週期驅動）、`Opacity`（純量，預設 1）。
  - 貼圖不用外部檔：用程序漸層。U 軸＝沿長度、V 軸＝橫跨寬度；邊緣羽化 `sin(V·π)`；整體透明度＝`Opacity × (1 − Progress)²`（越到後面越淡）；`Progress` 前 15% 再乘一個快速淡入。
- **不用貼圖資產**（降低授權與記錄負擔）；所以素材記錄表來源類型＝「AI 建置」。

### 3.2 19 個網格（單位尺寸）
| Id | 形狀（單位尺寸） | 播放時縮放與動作（V2 做） |
|---|---|---|
| slash_light | 新月形光弧：90°、外半徑 1、內半徑 0.72，平放 XY 面，頂點色無 | 縮放＝武器長度；0.25 秒內由 0.8→1.0 並淡出 |
| slash_heavy | 同上，內半徑 0.55（更寬） | 武器長度×1.3；0.35 秒 |
| form_slash | 同 slash_light | 2.5 格 |
| form_strike | 平環：外半徑 1、內半徑 0.55，立在 YZ 面（面向 +X） | 2 格，由小擴大 |
| form_pierce | 長菱形帶：長 1（沿 +X）、最寬 0.17，兩片交叉成十字（從任何角度都看得到） | 長 3 格 |
| form_smash | 地面平環：外半徑 1、內半徑 0.3，加一圈低矮錐形環（高 0.15） | 3 格，快速外擴 |
| form_fan_blast／impact_fan | 90° 扇形片：半徑 1，平放 | 4 格／半徑格數 |
| form_whirlwind | 開口環帶：半徑 1、高 0.5，無頂無底，UV 沿圓周 | 3 格，繞 Z 旋轉，跟著角色 |
| form_wave | 長條漸細帶：長 1、寬 0.125，前端尖 | 長 8 格 |
| impact_self | 平環：外半徑 1、內半徑 0.8 | 半徑格數，外擴 |
| impact_line | 長條：長 1、寬 0.12，兩端漸淡 | 長度格數 |
| impact_far | 預告圈：平環外半徑 1、內半徑 0.9，加中心小圓點 | 半徑格數；預告 0.3 秒，之後換 `boom_*` |
| charge_release | 球殼（半徑 1，24 分段）加一圈平環 | 2 格，0.4 秒外擴淡出 |
| proj_bolt | 球（半徑 0.25）＋向 −X 拖尾的錐（長 1、底半徑 0.25） | 0.5 格 |
| proj_hit_burst | 球殼（半徑 0.5）＋小星形十字片 | 1 格，0.3 秒 |
| hit_spark | 小星形十字片：兩片交叉、四角星，半徑 0.5 | 0.5 格，0.2 秒 |
| boom_small | 球殼（半徑 1）＋地面平環（半徑 1） | 6 格，0.8 秒 |
| boom_large | 同 boom_small，另加外圈大平環（半徑 1，播放時放大到 1.6 倍） | 16 格，1.2 秒 |

> 粒子類（hit_spark、boom 的煙塵碎屑、form_smash 的碎屑貼花）的**真正版本**走 V4（Niagara／素材包）；V1 先用上述網格當佔位，保證「每個情境都看得到東西」，之後 V4 換進登記表那一列即可，不改程式。

### 3.3 登記表欄位要填的值（`make_effect_registry.py` 已做大部分）
- Kind：這 19 列因為資產是 StaticMesh，要設成「網格＋發光材質」（腳本偵測到 StaticMesh 就改，見第 3.4 節）。
- Material：`/Game/Effects/MI_<Id>`（腳本會依命名自動填）；顏色預設走呼叫端的元素色（`bUseCallerTint=true`），預設白金。
- DefaultScale、DefaultDuration：取素材表的「大小／時間」欄；`bAttachToOwner` 只有 `form_whirlwind` 為 true。
- Source＝AI 建置；SourceNote 寫「V1 佔位，腳本生成」。

### 3.4 電腦端要做的事（含需要補的腳本）
1. 編譯含 `UEffectRegistry.h` 的版本（改了 `.h`：關 Editor、一般 Build）。
2. 寫並執行 `scripts/make_effect_placeholders.py`（用 `scripts\run-editor-python.ps1`，commandlet 不開 Editor）：建 `M_FX_Master` → 依上表程序生成 19 個 StaticMesh（用 `unreal.MeshDescription`／`StaticMeshDescription` 或先用 Blender headless 輸出 FBX 再匯入，兩條路擇一）→ 建 19 個材質實例 → 全部存檔。可重複執行，已存在就跳過。
3. 跑 `scripts\run-editor-python.ps1 scripts\make_effect_registry.py` 填表（本次已補：偵測到 `/Game/Effects/MI_<Id>` 會填 Material；資產是 StaticMesh 就把 Kind 設成網格材質、來源設 AI 建置）。
4. 遊戲內或 commandlet 跑 `Effect.Dump`，確認 71 列、19 列有素材。
5. 更新 `docs/素材記錄/index.html`（19 個網格＋19 個材質實例＋1 個母材質，來源「AI 建置」，電腦端核對欄以 `scan_game_assets.py` 結果為準），重新發布 Artifact。

### 3.5 驗收
- `SkillCreatorCore.Effect.Ids` 通過；`Effect.Dump` 顯示 71 列、批次 1 的 19 列「素材≠無」。
- 在編輯器預覽（或之後 V2 的測試指令）每個網格：尺寸符合上表、+X 為前方、母材質參數 `Tint`／`Progress` 改動有反應。
- 19 個素材都有素材記錄表列，來源如實標示。

## 四、V2 播放器設計要點（先記，開工前再細化）
- `UEffectPlayer : UWorldSubsystem`；介面：`Play(FName Id, const FEffectPlayParams&)`，參數含位置、旋轉、附著目標與骨頭、縮放倍率、顏色（元素色）、持續時間倍率、瞬間／持續。回傳句柄供提前停止（持續類特效，例如護罩、光環）。
- 查表→無此 Id 或沒素材就記一行 log（節流）後返回，不報錯。
- MeshMaterial：生成 `UStaticMeshComponent`＋動態材質實例，每幀更新 `Progress`、縮放曲線（先 0.8→1.0 ease-out），到時間銷毀；元件池化避免頻繁配置。
- Niagara：用 `UNiagaraFunctionLibrary::SpawnSystemAttached／AtLocation`，把 `Tint`、`Scale`、`Duration` 當使用者參數傳入（範本要遵守這三個參數名，V4 製作範本時照辦）。Build.cs 在此階段才加 `Niagara`，uproject 要啟用 Niagara 外掛。
- 網路多人先不管；表演層與玩法分離（特效只看事件，不影響判定）。
- 數量上限與距離裁切：預設同時 64 個、離鏡頭太遠（>64 格）且屬小特效不播；大特效（boom_large 等）不裁。

## 五、待你決定／補資料
- 無需決定即可開工 V1（電腦端）。
- 不急：你已有的 Niagara 資產路徑、Fab 5.9 可用清單（V4 用）。
