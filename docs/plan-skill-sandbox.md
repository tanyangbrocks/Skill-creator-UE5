# plan-skill-sandbox — 技能沙盒競技場小遊戲

**目標**：以積木技能設計為唯一核心玩法，做出一個可執行的競技場生存小遊戲。
驗通「積木編輯器 → 設計技能 → 施放 → 命中敵人 → 效果套用」這條主線，同時積累的 bug fix 透過 git 帶回主專案。

**分支**：`sandbox`（從 `main` 開出，VoxelWorld 停用）
**原則**：AbilitySystem + SkillCreatorUI plugin 直接沿用，不改介面；完善後 bug fix 用 `git cherry-pick` 回 main。

---

## 里程碑

### S-0 分支建立 + 環境清理
**目標**：sandbox 分支能 Build 0 錯誤，不帶任何 VoxelWorld 元件。

步驟：
1. `git checkout -b sandbox`
2. `SkillCreatorUE5.uproject` 把 VoxelWorld plugin 設 `"Enabled": false`
3. 確認 `SkillCreatorRuntime.Build.cs` 有無直接依賴 VoxelWorld → 有則移除
4. 建 `ASandboxGameMode`（繼承 `AGameModeBase`，不帶 AVoxelWorldActor）
5. `Config/DefaultGame.ini` 把 GameMode 指向 `ASandboxGameMode`
6. Build 0 錯誤 0 警告

關鍵風險：`ASkillCreatorGameMode` / `ASkillCreatorHUD` 可能有 VoxelWorld include，sandbox 分支先新建精簡版 GameMode，主專案原版不動。

---

### S-1 競技場場景
**目標**：玩家能在平面競技場走動、跳躍、鏡頭正常，沒有任何 voxel 殘留。

步驟：
1. 新建關卡 `Maps/SandboxArena`，設為預設地圖（`DefaultGame.ini`）
2. 放置 `Floor`（Static Mesh Plane，2000×2000cm）+ 四面邊界牆
3. 放置 `ASandboxPlayerController` + `ASkillCreatorCharacter`（沿用，移除 voxel 相關呼叫）
4. ThirdPerson 鏡頭、WASD 移動、空白鍵跳躍確認 work
5. 打包驗證能跑

---

### S-2 積木編輯器接通
**目標**：E 鍵能開啟積木編輯器，設計並儲存一個技能到技能槽。

步驟：
1. 確認 `UBlockEditorWidget`（`SkillCreatorUI` plugin）在 sandbox 能正常載入
2. `ASandboxHUD`：E 鍵呼叫 `ToggleBlockEditor()`，`FInputModeUIOnly` 開啟
3. 能拖積木、連線、按儲存 → 技能存入 `SpellGroups.GetActiveLoadout().Slots[0]`
4. 關閉編輯器恢復 `FInputModeGameOnly`
5. **驗證點**：存檔後重開遊戲，技能還在（`SpellSaveSystem` 持久化）

---

### S-3 技能施放驗通
**目標**：按技能熱鍵，施放積木設計的技能，能看到 projectile 飛出並造成效果。

步驟：
1. `ASandboxPlayerController`：數字鍵 1~0 呼叫 `TryCastSlot(i)`
2. 確認 `SpellCompiler::Compile()` → `SpellRunner::Tick()` → `ExecutionLoop::Step()` 鏈路正常
3. `ASpellProjectile` 能生成、飛行、顯示（Static Mesh 或 Niagara）
4. 命中 Dummy Target（`ABeastCharacter` 設為站立不動）→ log 確認 `ApplyFinalDamage` 被呼叫
5. **驗證點**：HP 數值真的減少（Standalone log 確認）

---

### S-4 敵人接通
**目標**：敵人能追玩家、受傷有視覺反應、死亡消失。

步驟：
1. `ABeastCharacter` 加簡單 BT（追玩家 → 近身攻擊），沿用現有 `UBTTask_MoveOnGrid` 或改用 UE5 NavMesh（競技場平面可用 NavMesh，比 tile A* 簡單）
2. 受傷閃紅（`UMaterialInstanceDynamic` Hit Flash）
3. HP 歸零 → `Destroy()` + 掉落 XP 或物品（可暫時 stub）
4. 玩家受近身攻擊扣 HP，HP 歸零 → 死亡畫面（S-6 實作）

---

### S-5 波次生成
**目標**：自動生成敵人波次，每波清完才進下一波。

步驟：
1. `ASandboxWaveSpawner`（新 Actor）：持有 `TArray<FWaveDesc>`（每波敵人數量 + 類型）
2. 競技場四角固定 SpawnPoint，每波從這些點生成
3. `OnEnemyDied` delegate → 計數 → 全滅後延遲 3 秒開始下一波
4. 波次難度遞增：敵人數量 `= 3 + WaveIndex * 2`，HP 乘數 `1 + WaveIndex * 0.15f`
5. HUD 顯示「第 N 波」+ 剩餘敵人數

---

### S-6 遊戲迴圈
**目標**：有開始 → 遊戲 → 死亡/通關 的完整迴圈。

步驟：
1. 開始畫面：「開始遊戲」按鈕 + 操作說明（E=技能編輯器、1~0=施放、WASD=移動）
2. 死亡畫面：顯示撐過幾波 + 「再試一次」按鈕
3. 通關條件（暫定）：撐過第 10 波
4. 存最高波數（`USaveGame`，沿用 `FlowSaveSystem` 或單獨建簡易版）

---

### S-7 打包驗證
**目標**：Standalone exe 完整跑通主線，沒有 crash、UI 能點、技能能施放。

步驟：
1. Build 0 錯誤 0 警告
2. 完整打包（含 `-build`）
3. 執行 exe，走完：開始畫面 → 開積木編輯器 → 設計技能 → 關閉 → 施放 → 敵人死亡 → 波次推進
4. 確認 binary 時間戳 > 最後一次源碼修改時間

---

## 合併回主專案

沙盒完善後，把 plugin 的 bug fix commit 帶回 main：

```powershell
git checkout main
# 只 cherry-pick AbilitySystem / SkillCreatorUI / SkillCreatorCore 相關 commit
git cherry-pick <commit-hash>
```

`.uproject` 的 VoxelWorld disabled 那行**不帶回**（直接 revert 或 cherry-pick 時排除）。

---

## 不在範圍內

- CA 體素世界、ChunkStreaming、GreedyMesher
- NPC Brain / llama-server
- 物品欄 / 加工 / 採礦
- GPU CA（M-10）
- 任何需要動態地形的技能效果（沙盒裡技能效果只針對敵人）
