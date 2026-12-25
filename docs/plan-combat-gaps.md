# 戰鬥系統缺口補完計畫

*建立：2026-12-23 ｜ 狀態：**構想階段，尚未動工**（需要使用者決定第四節的設計問題；所有改動都動到傷害管線，須在電腦 Build 驗證）｜ 來源：設定集「戰鬥系統」分頁盤點｜ 相關：`docs/plan-base-value-system.md`、`docs/plan-combat-interface.md`、`origin text setting/base value system.txt`*

## 一、背景

設定集盤點傷害解算器（`FCombatResolver`、`FCharacterStats::ResolvePhysicalDmg`）時，發現三項「欄位或規則已有，程式沒接」。三項都沒有設計上的阻礙。

## 二、項目

### C1 攻擊力懲罰（建議最先做）

- 現況：`FCombatResolver::TakePhysicalDamage` 的註解留有 TODO（Phase C-4）。函式簽章只收 `const FCharacterStats* Atk`，拿不到攻擊方身上的異常狀態，因此恐懼等狀態的「攻擊力 −10%」不會影響輸出傷害。
- 做法：解算器三個函式增加攻擊方 `ICombatant*` 參數，讀取 `GetStatusAttackPenalty()`，在管線一開始乘上 `(1 − 懲罰)`。
- 影響範圍：`ASkillCreatorCharacter`、`ANPCCharacter`、`ABeastCharacter` 三個呼叫端，以及所有傳入 `Atk` 的地方。
- 驗收：新增自動化測試（有懲罰與無懲罰的傷害差）；實機以恐懼狀態攻擊確認傷害下降。

### C2 連擊（二連擊率、三連擊率、抗連擊率）

- 現況：`DoubleHitRate`、`TripleHitRate`、`AntiCombo` 只有欄位，整個程式沒有讀取。
- 原稿規則：攻擊命中後，依二連擊率立即再打一次相同攻擊；三連擊率再打兩次；抗連擊率同時抵銷對方的二、三連擊率；連擊攻擊本身也有連擊率。
- 做法：命中後加一段機率判定，成立則重複呼叫同一次傷害解算。
- 待決定：見第四節。

### C3 吸血與反傷

- 現況：`Lifesteal`、`Thorns` 只顯示在屬性面板（`UStatsWidget`），沒有效果。
- 做法：解算器在 `ApplyFinalDamage` 之後，依最終傷害回復攻擊方血量（吸血）、對攻擊方造成傷害（反傷）。
- 待決定：見第四節。

## 三、順序建議

C1 → C3 → C2。C1 讓已經做好的狀態真正生效；C3 改動最小；C2 牽涉遞迴與上限，最後做。三項可合併成一次 Build。

## 四、待決定

1. 連擊的連擊是否設次數上限，避免無限連鎖？上限多少？
2. 連擊的第二、三下是否各自重新判定命中、閃避、暴擊？
3. 吸血：傷害的百分比，還是固定值？以最終傷害還是防禦前傷害為基準？
4. 反傷：是否繞過攻擊方的防禦？反傷本身能否再觸發吸血、反傷（建議不能）？
5. 元素傷害與能量傷害是否也適用吸血、反傷？

## 五、驗證

- 本計畫的每一項都改 `.cpp`，C1 另改 `ICombatant` 介面與解算器標頭（`.h`），須關 Editor 後正常 Build。
- Build 須 0 錯誤 0 警告；為每一項補自動化測試。
