# 計畫：merge-trial 與雲端分支的合併（2026-12-27 擬；本機合併已完成，2026-12-27 使用者說「推」後推送）

狀態：第 2～4 步已做（合併提交 b6261a8、已編譯打包 0 錯誤 0 警告）；第 1 步使用者只回報了拖入圖騰崩潰（已修），其餘尚待實測；第 5 步使用者已說「推」，推到遠端 `merge-trial`（新分支，不動 `main`、`main-ue59`、雲端分支）。

## 一、現況（2026-12-27 `git fetch` 後實查）

- 分支關係
  - `merge-trial`（本機，在 `_main59`）：比共同祖先 `c5759b5` 多 24 個提交，**尚未推送**。
  - `origin/claude/skill-module-split-plan`（雲端，`8319f4e`）：比共同祖先多 22 個提交（NPC 通用架構與戰鬥、施法器解耦 6 步、NPC 分池法力、遠景分級常數隨 Grain 縮放、遠景方塊診斷清單、設定集同步）。
  - `origin/main` 停在 2026-06-29（`dcacff4`），`merge-trial` 領先它 456 個提交；遠端沒有 `main-ue59`（只存在本機，`e232f8c`）。
  - 雲端分支在 `1317f62` 已經併過一次 `merge-trial`（主世界線）的較早版本。
- 兩邊都改過的檔：`AVoxelWorldActor.cpp`、`GreedyMesher.cpp`、`ASkillCreatorGameMode.cpp`、`實作進度.md`。其餘互不重疊（雲端 59 個檔多為 NPC、施法器、技能面板、文件；`merge-trial` 25 個檔為世界、渲染、診斷）。

## 二、預演結果（`git merge-tree`，不動工作樹）

只合已提交的部分：
- `AVoxelWorldActor.cpp`、`GreedyMesher.cpp`：**自動合併成功**。雲端的 `1a98283`（距離審查 §20.1／§20.2：分級常數用格換算、`Cnts` 加寬）與本機的繞向修正在不同行。
- `ASkillCreatorGameMode.cpp`：衝突，但只是 `#include` 區塊（雲端加 `SpellBaseline.h`、`GenericPlatformMisc.h`，本機已有 `CommandLine.h`、`Parse.h`），兩邊都留即可。
- `實作進度.md`：衝突，兩邊都在「最新完成」表格最上面新增列，兩邊都留（新的在上），並檢查超過 5 筆要跑歸檔腳本。

## 三、尚未提交的本機變更（合併前要先提交）

這批還沒進任何提交，內容多數屬世界與畫面：
- 世界：遠景結構輪廓 A／精確快取 B／`[FarDiag]`（`FarTerrainMesher.*`、`AVoxelWorldActor.cpp`）、`MapGenerator3D.h` 把 `ComputeChunkData` 改公開、分級預設開。
- 非世界：存檔背包格數修復（`ASkillCreatorCharacter.cpp`、`UInventoryComponent.cpp`）、畫面設定（`SkillGraphicsSettings.*`、`UPlayerSettingsWidget.*`、`ASkillCreatorGameMode.cpp` 一行）。
- 工具：`scripts/run-benchmark.ps1` 旗標。
- `SkillCreatorUE5.uproject` 是使用者自己的引擎版本設定，**不放進任何提交**。

風險：`ASkillCreatorGameMode.cpp` 是三方都碰的檔（雲端加 SpellBaseline 開局、本機加基準模式、本次加畫面設定一行），合併時要再看一次。

## 四、建議步驟

1. 使用者玩新版，確認閃退、遠景結構輪廓、設定畫面（本計畫之外，已在對話提出）。
2. 把第三節的變更與 `實作進度.md`、本計畫一起提交到 `merge-trial`（排除 `.uproject`）。
3. 在 `merge-trial` 上併入 `origin/claude/skill-module-split-plan`：解第二節兩個衝突，保留雙方內容；`AVoxelWorldActor.cpp` 合併後再檢查雲端的 Grain 換算常數沒有被本機未提交的改動蓋掉。
4. 編譯＋打包（0 錯誤 0 警告），驗證執行檔時間與字串；跑一次基準與一次 `-AutoStart`／施法器基準（雲端的 `run-spellbaseline`），確認雙方功能都沒壞。
5. 使用者說「推」，才把 `merge-trial` 推到遠端（新分支名，不動 `main`、`main-ue59`、雲端分支）。
6. 之後是否開 PR 進 `main`（落後 456 提交）另行決定。

## 五、待使用者決定

- 第 3 步要不要由我在 `merge-trial` 上合併雲端分支（會產生合併提交），或改成請雲端那邊把 `merge-trial` 併過去。
- 推送的目標分支名稱。
- 雲端要求回報的「遠景方塊診斷」結果（`docs/給電腦端-遠景方塊診斷.md` 的結果節）是否由我寫入並推到雲端分支，還是只留在 `docs/plan-lod-terrain.md` §9.5。

## 六、執行結果（2026-12-27）

- 「五、待使用者決定」三件事已定：由電腦端在 `merge-trial` 合併；推送分支名為 `merge-trial`；遠景方塊診斷結果已寫回雲端分支（`c5978d3`，只改診斷文件）。
- 合併後額外修了：技能編輯器拖入圖騰崩潰（`SkEdPaint.h` 陣列自我 Add）。另寫了「挖掘一次一格」（未編譯），見 `實作進度.md` 最新完成第一列。
- 尚未驗證：雲端新加的 NPC／施法器功能、畫面設定頁排版、遠景輪廓長時間表現。
- 仍待做：遠景距離放進畫質預設、A／B 輪廓差異量測、多層懸挑結構、遠景海面、wp4／wp5 慢的原因。
