# 動畫通知攻擊判定（拳頭碰撞球＋身體部位碰撞盒）

> 狀態：**階段 1 的 C++ 與兩支腳本已寫、未編譯、未實測**（2026-12-27）；階段 2、3 未做。可行性驗證結果見 §九。
> 起因：試玩時按 J 只看到出拳一瞬間；追查發現傷害在放開 J 的那一刻就判定，跟動畫無關。使用者希望改成魂系做法：動畫通知圈出有效時間，區間內由碰撞盒判定，並且打到不同部位有不同結果。

## 一、現況（讀過程式確認）

- 按下 J：`ASkillCreatorCharacter::StartChargingAttack` 開始蓄力並播出拳動畫，不判定傷害。
- 放開 J：`ReleaseAttack`（`ASkillCreatorCharacter.cpp`）立刻判定。蓄力短走 `PerformLightAttack`，長走蓄力攻擊，一次對範圍內所有敵人造成傷害與擊退。動畫只是視覺。
- 命中部位：`FCombatResolver::MakeMeleeHit`（`FCombatResolver.cpp`）用攻擊者身高與仰角「估」一個命中高度，換成目標腳底以上多高，再查 `BodyPart.h` 的部位表，得出頭、軀幹、四肢。這是「做法 A」：每個姿勢（站、蹲、滑鏟）一張用格寫的虛擬方盒表，**不是**真碰撞盒。
- 玩家與生物目前都只有一個膠囊體碰撞，沒有每個部位的碰撞盒。`BodyPart.h` 開頭已把「真正的每部位碰撞盒、跟著骨架與動畫走」記為待辦（B），並指向 `docs/設定-身體部位.md` §十。
- 生物骨架網格目前只有 6 個，種族全指向同一個人型替身（`DT_MobMeshRegistry`），四足、鳥、史萊姆等尚無自己的骨架。

## 二、目標

1. 出拳傷害發生在動畫「揮到」的那段時間，不是按鍵瞬間。
2. 打到哪裡由實際接觸點決定，取代現在的「估高度」。
3. 同一次揮擊對同一個敵人只算一次傷害。
4. 敵人逐步換成真正的部位碰撞盒；換完之前能用現有虛擬部位表，不退化。

## 三、不做什麼

- 不改傷害公式、部位倍率、傷殘規則（沿用 `docs/設定-身體部位.md`）。
- 範圍攻擊、投射物、法術先維持現有判定，不在第一階段動。
- 不一次換掉所有生物；沒有骨架的生物維持虛擬表。

## 四、分階段

### 階段 1：攻擊端（玩家拳頭）

做法：
- 在玩家骨架的右手骨掛一個 socket，socket 上掛一個小的碰撞球（只做查詢、不做物理）。
- 在出拳動畫（`AS_Punch`）上加兩個動畫通知（Anim Notify State 的起止）：有效區間內開啟碰撞球，區間外關閉。
- 區間內每幀對碰撞球做重疊／掃掠查詢，碰到敵人時：
  - 命中點取球與目標的接觸點，換成「目標腳底以上的高度」後，直接丟進現有部位表（`FBodyPartTable`）得出部位。這樣階段 1 不需要敵人有任何碰撞盒。
  - 記下本次揮擊已打過的敵人，同一次揮擊不重複算。
- 傷害公式與擊退沿用 `ReleaseAttack` 現有那一段，只是觸發時機改成「通知區間內碰到敵人」。
- 蓄力設計保留：按住是前搖（蓄力），放開後才播出拳段，出拳段裡才有判定區間。蓄力比例仍決定傷害與擊退。

要處理的事：
- 確認玩家骨架有可用的手骨名稱（Mixamo 預期是 `RightHand`，需實際檢查骨架）。
- 動畫通知要加在匯入的 `AS_Punch` 上；這是動畫資產，加通知屬資產編輯，能用 Python 腳本（`scripts\run-editor-python.ps1`）自動加，不要求使用者手動操作。
- 輕攻擊與蓄力攻擊是否共用同一段出拳動畫、區間長度是否隨蓄力變化，【待決定】。
- 目前每次只有一個「基礎出拳」動畫；之後有武器的攻擊動畫，要各自有通知區間（資料化，不寫死）。

驗收：
- 放開 J 後，拳頭實際揮到敵人時才扣血；站遠一點揮空不會扣血。
- 同一次揮擊不會對同一敵人連續扣血。
- 打頭、軀幹、四肢仍有不同倍率（log 印出命中部位與接觸點）。

### 階段 2：被擊端試點（人型替身）

做法：
- 對人型替身網格自動產生 Physics Asset（Python／命令列），再調整各部位盒子大小。
- 建「骨頭名稱到部位 Id」對照資料表（`FName`，放資料表，不寫死；每種骨架一份）。
- 敵人只在「有人正在進行攻擊判定」時才開啟骨頭盒的查詢，平時關閉，以控制效能。
- 階段 1 的拳頭球改為對骨頭盒做查詢，打到哪個骨頭盒就是哪個部位；找不到骨頭盒的目標退回虛擬表。

驗收：
- 對人型替身，打頭與打腿得到的部位由骨頭盒決定，且在跑步、出拳等動畫中盒子跟著動。
- 量測同時有 N 個敵人時的幀時間（N 的目標值【待決定】，目前沒有上限資料）。

### 階段 3：擴到其他生物與範圍攻擊

- 每新增一種有骨架的生物：自動產生 Physics Asset、補骨頭對照表。
- 範圍攻擊（爆炸、地面法術）改為對骨頭盒做重疊查詢，再套現有規則（重疊到軀幹算軀幹；只碰頭算頭；只碰四肢算四肢）。
- 玩家自己的被擊判定是否也改骨頭盒，【待決定】，可最後做。
- 姿勢表（站、蹲、滑鏟）是否退休，視階段 2 驗證蹲、滑、翻滾動畫能否帶動盒子而定。

## 五、風險

1. 沒有骨架的生物無法做階段 2、3；要等模型補齊（見 `docs/plan-模型補齊.md`）。
2. 動畫驅動的碰撞體有每幀更新成本，敵人多時要量；做法是平時關閉、只在判定時開。
3. 兩套判定共存期間，近戰與投射物、範圍攻擊用的部位來源不同，需要明確標示避免混淆。
4. 自動產生的 Physics Asset 盒子常需人工微調；若要求完全不手動，需決定可接受的自動品質。
5. 蓄力攻擊的「有效區間」若隨蓄力變化，通知區間要能由資料或程式調整，不能固定在動畫上。

## 六、待使用者決定

- 階段 1 的有效區間長度（出拳段的起止時間）與是否隨蓄力變化。
- 輕攻擊與蓄力攻擊共用同一段動畫還是各一段。
- 階段 2 試點生物與敵人數量上限（用來量效能）。
- 玩家被擊是否也換骨頭盒。

## 七、相關檔案

- `Source/SkillCreatorRuntime/Private/ASkillCreatorCharacter.cpp`（`StartChargingAttack`、`ReleaseAttack`、`PerformLightAttack`）
- `Source/SkillCreatorRuntime/Private/FCombatResolver.cpp`（`MakeMeleeHit`）
- `Source/SkillCreatorCore/Public/BodyPart.h`、`docs/設定-身體部位.md`
- `Source/SkillCreatorRuntime/Private/ABeastCharacter.cpp`（`GetBodyPartTable`）
- `docs/plan-模型補齊.md`（生物骨架來源）

## 八、腳本化（2026-12-27 使用者提議：新動作或素材放進來，跑一下就做好）

目標：新增一個攻擊動畫或一種生物骨架時，不用手動進 Editor 加通知、拉碰撞盒，丟進資料夾後執行一支腳本就完成。沿用專案現有做法：`scripts\run-editor-python.ps1` 以 commandlet 執行 Python，不需開 Editor；資產匯入腳本（`import_*.py`）已是這個模式，這一支接在匯入之後。

**一份資料檔當唯一設定來源**（資料表或 JSON，放 `Content`／`asset` 下，不寫死在腳本或程式）：
- 動畫：動畫資產名、判定區間（起、止，用動畫長度的比例表示）、掛碰撞球的骨頭（預設右手）、球的大小。
- 骨架：骨頭名稱到部位 Id 的對照規則（用名稱樣式，例如含 Head 的骨頭歸 Head；Mixamo 與其他骨架各一組樣式）。

**腳本要做的事**：
1. 動畫通知：讀資料檔，對每個動畫資產在指定區間加上「攻擊判定區間」通知（已存在就更新，不重複加）。
2. 判定區間的預設值：資料檔沒填時，用手骨在每一幀的移動速度找出揮出去最快的那一段當區間（取速度超過峰值一半的連續幀）。這要靠 Python 讀動畫逐幀骨頭位置，我估計可行但還沒在這個專案驗證；若不行就退回「必須在資料檔填」。
3. 骨架：對每個骨架網格自動產生 Physics Asset，再依對照規則把骨頭歸到部位；對不到部位的骨頭列在報告裡。UE 的 Python 是否有完整的 Physics Asset 自動產生介面，我還沒確認（需要查引擎的 Python 說明或實測）；若沒有，改用 C++ 在執行時用骨頭長度建盒子。
4. 檢查報告：列出每個動畫的區間、每個骨架有幾個部位盒、哪些骨頭沒歸類，任何缺漏用非零結束碼回報，讓 `rebuild-assets.ps1` 可以串接。

**限制（誠實標示）**：
- 腳本能保證「流程自動」，不能保證「每個生物的盒子位置都剛好」。自動產生的盒子品質要實測，必要時在資料檔加每骨頭的大小覆寫，而不是要人進 Editor 拖。
- 沒有骨架的生物仍然做不了真碰撞盒，腳本只會報告它們缺骨架。

**接入**：做成 `scripts\setup_attack_anims.py`（動畫通知）與 `scripts\setup_body_colliders.py`（骨架與 Physics Asset），並在 `scripts\rebuild-assets.ps1` 的匯入步驟後加一個選項（例如 `-AttackSetup`）串接。

### 八之二、現成做法查證（2026-12-27 網路查，只讀文件，尚未實測）

- **動畫通知可以用 Python 加**：`unreal.AnimationLibrary` 有 `add_animation_notify_track`（建軌道）與 `add_animation_notify_state_event`（指定軌道、起點、長度、通知狀態類別）。參數名稱隨引擎版本不同，5.x 用 `animation_sequence_base`；要對照 UE 5.9 的實際簽名。官方資料沒有完整範例，需自己驗證。
- **Physics Asset 可以用編輯器子系統建**：`SkeletalMeshEditorSubsystem.CreatePhysicsAsset`（參數含是否指派回網格、用哪個 LOD）。Python 介面名稱沒有核實；論壇有人反映 Python 端功能比編輯器介面少，也有人遇到「骨頭太小，無法建立 Physics Asset」的錯誤，所以腳本要處理失敗並回報。`FPhysAssetCreateParams`（`PhysicsAssetUtils.h`）可調幾何類型與是否每根骨頭一個盒，但不確定 Python 是否暴露，不暴露就得走 C++。
- **近戰判定現成方案**：
  - 開源：`rlewicki/MeleeTrace`（GitHub）。做法是動畫通知區間內，每幀對武器 socket「上一幀位置到這一幀位置」做球掃描，並記下已打過的目標避免同一次重複命中。這跟本計畫階段 1 的想法一致。授權條款還沒讀，要採用或參考前先確認。
  - 商業（Fab 與 Marketplace 上有 Modular Melee Hitbox、Easy Dev Hit Detection、Hitbox Rig 等）：多半是 Blueprint 框架，用 socket 掛判定盒加通知窗口。不打算採購，只當設計參考。
- **結論**：「球掃描加通知區間加去重」是成熟做法，可以自己寫（程式量不大），不需要依賴外部外掛；真正要自己做的是「骨頭名稱到部位」的對照與批次腳本，這部分沒查到現成工具。

## 九、可行性驗證與階段 1 實作紀錄（2026-12-27，commandlet 實測，未存檔）

### 九之一、三項可行性（UE 5.9）
- **(a) 動畫通知：可行。** `unreal.AnimationLibrary.add_animation_notify_track(anim, 軌名, 顏色)`、`add_animation_notify_state_event(anim, 軌名, 起, 長, 通知狀態類別)` 對 `AS_Punch` 成功，後者**回傳通知狀態實例**，可直接 `set_editor_property` 寫骨頭名與半徑。讀回要用 `get_animation_notify_events`／`get_animation_notify_events_for_track`；直接讀 `notifies` 屬性被引擎保護。
- **(b) Physics Asset：能建，但 Python 看不到內容。** `SkeletalMeshEditorSubsystem.create_physics_asset(mesh, set_to_mesh, lod)`／`create_physics_asset_at_path` 對 `SK_Mob_Humanoid` 回傳資產；`PhysicsAsset` 的身體列表（SkeletalBodySetups）Python 讀不到，只有 `get_constraints(includes_terminated)`。對我們 FBX 單骨頭方盒的佔位網格，約束數為 0（盒子 ≤1 個），自動產生不夠用；階段 2 要真的每部位一個盒，需要 C++ 輔助（`FPhysAssetCreateParams` 的最小骨頭尺寸 Python 不暴露）。
- **(c) 逐幀讀手骨：可行。** `AnimPoseExtensions.get_anim_pose_at_time` ＋ `get_bone_pose(pose, 骨頭, AnimPoseSpaces.WORLD)`（元件空間，單位 cm）。`AS_Punch`：26 幀、長 0.867 秒、`RightHand` 存在；用手骨速度算出的區間是 **0.167～0.300 秒**（峰值 272 cm/s，取 ≥ 峰值一半的連續幀）。
- 附帶發現：`SkeletonModifier.set_skeletal_mesh` 在 commandlet 回 False，骨頭列表改用 `get_bone_parent`／`get_bone_children` 從已知骨頭爬樹；FBX 匯入自動建的骨架（`*_Skeleton`）不會被 `save=True` 存檔，`import_mobs.py` 已補 `save_directory`（否則重開後網格的 Skeleton 變 None）。

### 九之二、階段 1 做了什麼
- `UAnimNotifyState_MeleeWindow`（`Source/SkillCreatorRuntime`）：通知上存 `BoneName`、`RadiusUnits`（格，隨 Grain），Begin／Tick／End 轉給 `ASkillCreatorCharacter::MeleeWindowBegin/Tick/End`。
- 放開 J → `TryBeginSwing`：登記這次揮擊（輕攻或蓄力攻，傷害公式與擊退照舊）、從頭重播 `Anim_Punch`；**不立刻傷害**。
- 區間內每幀：手骨（用骨頭位置，不另外建 socket 資產）上一幀到這一幀做球掃描（`SweepMultiByObjectType`，ECC_Pawn）；同一次揮擊同一目標只算一次（`Swing.HitActors`）；命中點＝接觸點，經 `FCombatResolver::MakeMeleeHitAtPoint` 換成目標腳底以上高度後丟進現有部位表。
- 退路：出拳播完仍沒進過判定區間（動畫沒加通知）→ 警告並退回舊的瞬間判定，不會變成打不到人；被打斷（`CancelAttack`）→ 這次揮擊作廢。
- 診斷 log 前綴 `[MeleeDiag]`：揮擊登記、區間開始（骨頭是否存在、半徑）、掃描結果（有掃到才印）、命中（點、高度、傷害）、區間結束、揮擊結束與是否退回舊判定。
- 腳本：`scripts/setup_attack_anims.py`（加通知，區間用手骨速度自動算，失敗退備用比例）、`scripts/setup_body_colliders.py`（骨頭→部位對照檢查＋建 Physics Asset，已存在不覆蓋）；設定來源 `asset/data/attack_anim_setup.json`；`scripts/rebuild-assets.ps1 -AttackSetup` 串接；`ATTACK_SETUP_DRYRUN=1` 乾跑。缺漏用例外回報（commandlet 非 0 結束）。
- 乾跑實測（`_main59`，不改資產）：攻擊動畫腳本報 `AS_Punch` 區間 0.167～0.300、無缺漏；骨架腳本報人型 8 根骨頭（含匯入多出來的 `Humanoid_Armature`）、獸類 5 根、玩家 65 根全部歸到部位、無缺漏。
- 資料檔的素材路徑目前是登記表（`plan-asset-registry.md`）之前的直接資產路徑；是否改接登記表【待決定】，先不自行沿用舊慣例做新東西以外的擴張。

### 九之三、【待決定】的預設值（先這樣做，不卡住）
- 區間長度：自動算（目前約 0.13 秒），不隨蓄力變；球半徑隨蓄力 1～2 倍（輕攻 0.4 格）。
- 輕攻與蓄力攻共用 `AS_Punch`。
- 階段 2 試點生物與敵人上限：未定（階段 2 才用到）。
- 玩家被擊是否換骨頭盒：未定（階段 3）。
- 重裝（2×2 格）敵人的碰撞仍是 1 格方塊，球掃描只打得到中間那一格大小；之後要跟著放大。

### 九之四、未驗證
- C++ 全部**未編譯**、未實測；`setup_attack_anims.py` 的寫入路徑（加通知、存檔）因通知類別尚未編譯進 `_main59`，只做了乾跑。
- 手骨球的實際半徑與區間是否打得到站在 1 格外的敵人，要看畫面與 `[MeleeDiag]` log 才知道。
