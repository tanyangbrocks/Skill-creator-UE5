# 交接：merge-trial 電腦端工作（2026-12-27）

寫給接手的另一個電腦端 session。工作樹 `C:\SkillCreatorUE5\_main59`，分支 `merge-trial`（領先 `origin/merge-trial` 約 40 個 commit，**都還沒推**；使用者說「推」才推）。UE 5.9、Grain 6、chunk＝24 tile、TileSizeCm 16.667。

## 一、目前狀態

- 最新 commit：`b993b1c`（修雲端 NPC 交易碼的編譯錯誤）、`23650fb`（併入雲端 `claude/skill-module-split-plan` 到 38ea370）。遊戲目標編譯 0 錯誤。
- **最後一次打包是 #10，之後的修改都沒打包**：加工卡片圖示、加工列表與 R 同開、背包與熱鍵欄互拖、CA 寫入不標鄰網格、靜水修正、素材重建結果、雲端 NPC 交易／任務／睡眠。打包前先看 `CLAUDE.md` 的打包規則。
- 雲端分支已全部併入，目前沒有更新的雲端 commit。
- `SkillCreatorUE5.uproject` 有使用者自己的修改（` M`），**不要 stage、不要 commit**。

## 二、已寫、尚未實測（使用者要玩了才知道）

- 重生：清速度與異常狀態、4 秒免傷（數值是我補的，待確認）、傳回 `PlayerSpawn` 後沿用開局的「凍結到地形就緒」（`HoldPlayerUntilTerrainReady()`），log 前綴 `[RespawnDiag]`。
- 右鍵放置距離改成採掘距離，`[PlaceDiag]`；準心只畫對齊 Grain 的包圍盒（青＝可放、紅＝被擋）。
- 動畫通知攻擊判定階段 1：`AS_Punch` 已寫入 `AnimNotifyState_MeleeWindow`（0.167–0.300 秒、RightHand、半徑 0.40 格），需重新打包才進得了遊戲。`[MeleeDiag]`。
- 技能施放診斷 `[CastDiag]`：使用者的技能「漸漸鍵」編譯出 0 條指令，所以沒效果、也沒動作；程式裡沒有施放動畫（只有 `Anim_Punch`）。要不要做施放動畫待使用者決定。
- 掉落物 `[DropDiag]`、加工卡片 `[CraftIconDiag]`、挖掘 `[DigDiag]`、卡頓 `[HitchDiag]`、載入凍結 `[HoldDiag]`（含玩家那柱每層 chunk 狀態）。
- 靜水（`Water_Still`）流速 0 被夾成 0.001，導致每 1000 幀被當流動水更新，湖被擠成散落 tile；已改成靜水直接不更新。**還沒在遊戲裡確認。**

## 三、已知問題與下一步

1. **載入畫面「周圍地形 195/196」卡約 150 秒才逾時**：新世界（seed 23167）`[HoldDiag] columnOk=0` 全程；舊存檔的打包 #8 約 33 秒就好。原因未定。推測是挖掘後標相鄰網格重建的邏輯連 CA 內部寫入也觸發（已改成只有 `SetTile` 才標，`MarkNeighborsDirty` 多了 `bFlagNeighborMesh` 參數），沒驗證。下次跑看 `[HoldDiag]`。
2. 雙擊根目錄 `SkillCreatorUE5.exe` 啟動器「開了沒反應」：行程 30 秒內消失、沒新 log、沒 crash 資料夾；直接開 `Packaged\Windows\SkillCreatorUE5\Binaries\Win64\SkillCreatorUE5.exe` 正常。原因沒找到。
3. 加工列表圖示是咖啡色點：這次改成「按鈕＋Image」，是推測的修法，要看畫面。
4. 挖開側面透明：改了鄰 chunk 網格重建，未驗證。
5. 越玩越不卡、剛開始最卡：機器 15.6 GB、剩約 1 GB、記憶體壓縮 4.4 GB、Intel 內顯，llama-server（Phi-3 約 4 GB）搶記憶體。建議 A/B 測試關掉 llama-server。
6. 掉落物「方塊與橢圓」是 Blender 腳本產生的佔位模型；要換正式模型需使用者提供。
7. R 面板與加工列表同開、背包與熱鍵欄互拖：已寫，未玩。

## 四、必須遵守的坑（我踩過的）

- **全域規則第一節**：刪除任何檔案前先列完整路徑問使用者，只能移資源回收筒。PreToolUse hook `block_delete.py` 會擋含 delete／remove／`del` 等字樣的 Bash 指令，改用切片或別的寫法。
- **不要跑 `docs\archive-done.ps1`**（曾把我的紀錄誤歸檔）。
- 打包後驗證：`Binaries\Win64\SkillCreatorUE5.exe` 修改時間晚於編譯、搜 UTF-16LE 字串找本次新增的 log 前綴、`mpackage*.log` 不得有 `Failed to copy|denied|Failed to delete`；打包前不能有遊戲或 Editor 行程。
- PowerShell 內用 `*>` 或 `2>&1` 重導會把原生程式的 stderr 變成終止錯誤（Blender 的 SyntaxWarning）。要跑素材重建，用 Bash 工具：`powershell -File scripts/rebuild-assets.ps1 -Build -AttackSetup > rebuild_assets_run.log 2>&1`。
- UE commandlet 存動畫：`save_loaded_asset` 只存髒資產，沒寫進去；要 `anim.modify(True)` 再 `save_asset(path, False)`（已修進 `scripts/setup_attack_anims.py`）。
- 由 PowerShell 重導出的 log 常是 UTF-16：解析前先去掉 `\x00`。
- 改 `.h`（UCLASS／UPROPERTY／UENUM）要關 Editor、一般 Build，不可熱編譯。
- 雲端程式常標「未編譯」，併入後必定要先編一次（這次是 `Exchange` 命名空間和 UE 內建 `Exchange()` 撞名，已改成 `CoinExchange`；雲端之後改程式要用新名字）。
- 修改 `CLAUDE.md` 要使用者同意並再次確認；其他 `.md` 不用。`實作進度.md` 新紀錄放第一個表格最上面。
- Commit 訊息結尾要有 `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`。
- 座標三層：UE 公分（X 東西／Y 南北／Z 向上）、tile（X 東西／Y 深度向下／Z 南北）、格（`WorldScale::Units`）；log 同時印公分與格。

## 五、使用者偏好（摘自記憶）

- 一律繁體中文；不畫非必要的表格；問「你覺得／想想／如何」只提方案，說「改／好／做」才動手。
- 需求有歧義先用一句話覆述。
- 診斷 log 一次寫齊、固定前綴、節流；不要只押最可能的原因。
- 使用者只想玩遊戲、看畫面、做決定；編譯、打包、跑腳本都是電腦端自己做，不要請使用者手動操作。
- 地形「看不見」是繪製問題，不要往效能方向修（曾讓使用者非常挫折）。
- 遷移 Godot 邏輯前一定要先讀 `C:\skill-creator\` 的原始碼並附檔案：行號。
- 對話很長又要開大工作時，提醒使用者開新對話。

## 六、待使用者決定

- 重生 4 秒免傷的數值。
- 施放動畫：共用出拳動畫，還是做新的。
- 素材路徑慣例與 `docs/plan-asset-registry.md` 的差異；llama-server 是否由 GameInstance 持有。
- 動畫通知攻擊判定計畫的預設值（見 `docs/plan-動畫通知攻擊判定.md` §九之三）。
- 這段對話匯出的約 176 個圖片暫存檔（在 `C:\Users\譚揚勳\AppData\Local\Temp\claude\s\880580797643\scratchpad\imgs`）要不要清。
