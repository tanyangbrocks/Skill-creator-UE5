#pragma once
// 戰技施放形式與戰技修飾的規則（純函數；docs/設定-戰技與投射物修飾.md §五，2026-12-31 你全部接受）。
// 武器類型用 FName（外掛不依賴遊戲的 EWeaponCategory，由遊戲端轉換）：
//   none（徒手）、staff（棍）、brush（刷）、blade（刀）、sword（劍）、dagger（匕）、fan（扇）、shears（剪）、saw（鋸）、
//   spear（槍）、halberd（戟）、drill（鑽）、hammer（錘）、axe（斧）、hoe（鋤）、shovel（鏟）、pickaxe（鎬）、other（盾、弓、鞭、槍械…）
#include "CoreMinimal.h"

namespace CombatForms
{
    // 施放形式 Id（戰技修飾「改變施放形式」選單；同一個戰技只能有一個）
    ABILITYSYSTEM_API const TArray<FName>& AllForms();    // strike, slash, pierce, smash, chop, fan_blast, multi_hit
    ABILITYSYSTEM_API FName DefaultForm(FName WeaponClass);
    // 限定：斬擊限 刀劍匕扇剪鋸；刺擊限 刀劍匕槍戟鑽；其餘無限定。不符＝不能發動（玩家隨時可能切換武器）
    ABILITYSYSTEM_API bool IsFormAllowed(FName Form, FName WeaponClass);

    struct FFormStats
    {
        float RangeUnits = 2.f;     // 範圍（格）：打擊的半徑／其他形式的長度
        float WidthUnits = 2.f;     // 寬度（格）
        float DamageMul  = 1.f;     // 傷害倍率
        int32 Hits       = 1;       // 一次施放的攻擊次數
        float HitInterval = 0.f;    // 多段時的間隔（秒）
        float ArcDegrees = 360.f;   // 扇形／弧形的角度
        float RandomOffsetUnits = 0.f;   // 位置隨機範圍（刺擊 ±0.5 格）
    };
    ABILITYSYSTEM_API FFormStats StatsOf(FName Form);

    // 窮盡：在釋放的瞬間以剩餘 MP 算出次數，一次扣完
    constexpr int32 MaxExhaustRepeats = 20;   // 快速連擊的系統上限【我補的】
    constexpr int32 MaxExhaustBodies  = 6;    // 多重身的系統上限【我補的】
    constexpr float BodyCostPerExtra  = 0.4f; // 每多一個分身 +40% 單次 MP
    ABILITYSYSTEM_API int32 ExhaustRepeats(float RemainingMp, float CostPerCast);   // 快速連擊（含原本那一次）
    ABILITYSYSTEM_API int32 ExhaustBodies(float RemainingMp, float CostPerCast);    // 多重身（含本體）
    ABILITYSYSTEM_API float BodiesMpCost(int32 Bodies, float CostPerCast);          // 單次 MP×(1＋0.4×(分身數−1))
    ABILITYSYSTEM_API float RepeatsMpCost(int32 Repeats, float CostPerCast);        // 每次重複各扣一次完整 MP

    // 〔多重連擊〕與〔快速連擊〕同時裝＝快速進行多重連擊好幾次：總攻擊次數
    ABILITYSYSTEM_API int32 TotalHits(FName Form, int32 QuickRepeats);
}
