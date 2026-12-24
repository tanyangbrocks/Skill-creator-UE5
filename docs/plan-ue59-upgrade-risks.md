# UE 5.7 → 5.9 升級風險清單（升級前的靜態檢查）

*建立：2026-12-24 ｜ 狀態：**純靜態推測，沒有編譯過** ｜ 依據：讀本專案的 `.uproject`、各 `Build.cs`、`Config/DefaultEngine.ini`，並用關鍵字統計各引擎 API 的用量 ｜ 相關：`docs/plan-ai-ue-operation.md` 第六節

> **誠實聲明**：我沒有 5.9 的 API 清單，搜尋也沒有找到 5.7→5.9 的完整破壞性變更表（只有 Mover 外掛有專屬遷移指南，本專案沒用到 Mover）。
> 下面是「依用量與歷史經驗推測哪裡最可能出錯」，排序是我的判斷，**不是事實**；實際以編譯結果為準。檔案數是 `grep` 統計（排除 `RealtimeMeshComponent-master`）。

## 一、升級當天的做法（建議）
1. 先 commit 並 push。2. 刪 `Binaries/`、`Intermediate/`、`DerivedDataCache/`。3. 右鍵 `.uproject` → Switch Unreal Engine version → 5.9（`.uproject` 的 `EngineAssociation` 已改成 5.9）。4. 產生專案檔、編譯，**把完整錯誤貼回來**。
5. 錯誤通常是連鎖的：先看第一個，修完重編；不要一次改很多。

## 二、風險排序（高 → 低）

### 1. GPU 運算（VoxelWorld 的 M-10 GPU CA）— 風險：中高
- 用量：9 個檔案用到 RDG／RHI。統計到的呼叫：`ENQUEUE_RENDER_COMMAND` 18 處、`FRHIGPUBufferReadback` 17 處、`FComputeShaderUtils::AddPass` 4 處、`GraphBuilder.QueueBufferUpload／QueueBufferExtraction／RegisterExternalBuffer／CreateBuffer／CreateUAV／AllocParameters`、`RHICreateGPUFence` 2 處、`FRDGBufferDesc::CreateStructuredDesc` 4 處、`TShaderMapRef` 4 處。
- 為什麼：渲染器的 RDG／RHI API 是各版本最常變動的部分。`VoxelWorldShaders.Build.cs` 依賴 `RenderCore`、`RHI`、`Projects`。
- 怎麼辦：如果這裡編不過，**先把 GPU 路徑（M-10）暫時排除出編譯**（例如在 `VoxelWorld.Build.cs` 暫不依賴 `VoxelWorldShaders`），先讓遊戲本體與技能面板可以跑，再單獨修。CA 預設是 CPU（CLAUDE.md 決策表：M-3 CPU、M-10 才是 GPU）。

### 2. 第三方外掛 RealtimeMeshComponent（地形渲染）— 風險：中高
- 用量：5 個檔案；`VoxelWorld.Build.cs` 依賴。外掛本身放在本機 `Plugins/RealtimeMeshComponent-master/`（被 `.gitignore` 排除）。
- 官方資訊矛盾：GitHub README 寫「UE 5.5 to 5.9」，Fab 頁面寫 5.5～5.8；有一則開放 issue（#303）回報 5.8 網格在 base pass 不顯示。
- 怎麼辦：編譯錯誤看外掛本身；若編得過但地形不見，先查 #303 的描述（材質／渲染路徑），並回報給我。

### 3. StructUtils 外掛與模組 — 風險：中（不確定）
- 用量：27 個檔案用 `FInstancedStruct`／StructUtils；`.uproject` 啟用 `StructUtils` 外掛；`AbilitySystem`、`SkillCreatorCore`、`SkillCreatorUI` 的 `Build.cs` 都列了 `"StructUtils"` 模組。
- 為什麼擔心：我的印象是 StructUtils 的內容在較新的引擎版本逐步併入引擎核心，外掛或模組名稱可能改變。**這是記憶，沒有查證。**
- 怎麼辦：若編譯訊息說找不到 `StructUtils` 模組或外掛，先試著把 `.uproject` 與各 `Build.cs` 的 `StructUtils` 拿掉（`#include` 路徑多半不變）。這是三個模組＋一個外掛清單的小修改。
- 注意：`check_ability_system_standalone.py` 的白名單也列了 `StructUtils`，改了之後要同步。

### 4. GameplayAbilities（GAS）— 風險：低中
- 用量：10 個檔案；`SkillCreatorRuntime.Build.cs` 依賴 `GameplayAbilities／GameplayTags／GameplayTasks`；`.uproject` 啟用外掛。技能核心（AbilitySystem）已刻意不依賴 GAS。

### 5. AI 與輸入（行為樹、EnhancedInput、NavigationSystem）— 風險：低中
- 用量：行為樹／黑板／AIModule 17 個檔案；EnhancedInput 4 個檔案。這些 API 較穩定，但偶有簽名調整。

### 6. Editor 專用模組（SkillCreatorUI、SkillCreatorEditor）— 風險：低中，**不影響打包後遊戲**
- `SkillCreatorUI.Build.cs` 依賴 `GraphEditor`、`EditorStyle`、`UnrealEd`、`ToolMenus`；`SkillCreatorEditor` 依賴 `UnrealEd`、`GraphEditor`。
- 已知疑點：`EditorStyle` 模組在較新版本已被 `AppStyle` 取代（我的印象，未查證），若編不過是這個模組名。
- `SkillCreatorRuntime` 只在 `Target.bBuildEditor` 時才依賴 `SkillCreatorUI` 與 `GraphEditor`，所以打包版不受影響。
- 決策：舊 `SkillCreatorUI` 先留著（2026-12-24）。若它在 5.9 編不過又不急著修，可以先把 `.uproject` 裡 `SkillCreatorUI` 設為停用，並暫時拿掉兩處對它的依賴。

### 7. 設定檔 `Config/DefaultEngine.ini` — 風險：低，但可能出現「設定默默失效」
- `r.Substrate=True`、`r.Substrate.ProjectGBufferFormat=0`：Substrate 是材質系統，各版本仍在演進（5.8 新增了建立在其上的實驗性 Toon 著色）。5.9 後若畫面材質異常，先檢查這兩行。
- `Interchange.FeatureFlags.Import.FBX=0`：這是 5.7 的 FBX 匯入變通（關掉 Interchange 攔截）。5.9 的匯入行為可能不同，**之後匯入動畫 FBX 時要重新驗證這個變通是否還需要**。
- `DefaultGraphicsRHI=DefaultGraphicsRHI_DX12`、其餘 `r.*` 設定：名稱若被改名，引擎只會在 log 警告、不會報錯。升級後 grep 一次 `SkillCreatorUE5.log` 的 "Unknown"／"deprecated"。

### 8. 不太可能受影響
- 沒有用到 Chaos 物理直接 API、`FEditorStyle`（只有 Build.cs 提到）、`TEnumAsByte`、`UE_DEPRECATED`、AssetRegistry 的 `FARFilter`。

## 三、專案版本字串與路徑（已改，2026-12-24）
- `SkillCreatorUE5.uproject`：`EngineAssociation` = 5.9
- `CLAUDE.md`：RunUAT 路徑 `UE_5.9`
- `run-all-tests.ps1`：預設 `EnginePath` 為 `UE_5.9`
- 其餘文件裡提到「UE 5.7」的敘述多是歷史紀錄，不用改。

## 四、升級後的驗證順序（建議）
1. 編譯通過（0 錯誤 0 警告，專案規則）。
2. `run-all-tests.ps1 -SkipUE`（preflight＋standalone；不開引擎）。
3. `run-all-tests.ps1`（Automation 測試，確認既有 96 個測試仍通過）。
4. 打包 Standalone，進遊戲看地形是否正常（RMC）。
5. 若要啟用新的 `SkillEditorUI` 外掛：在 `.uproject` 的 `Plugins` 加 `{"Name":"SkillEditorUI","Enabled":true}`，編譯後跑 `-Filter "SkillEditorUI"`。
