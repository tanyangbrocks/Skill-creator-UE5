// 天體效果（星恩、魔神夜）給玩法端用的小工具（2027-01-01；docs/plan-天體系統.md §C4）。
// 項目（Stat）字串對照：skill_exp 技能經驗、attack 攻擊力、gather_drop 採集掉落、npc_favor NPC 好感、gold_gain 金幣、move_speed 移速、
// emotion_calm 負面情緒、loot_drop 怪物掉落、common_drop／rare_drop 普通／稀有掉落、luck 幸運、hunger_rate 飢餓速度、kill_heal 擊殺回血、
// poison_dmg 毒系傷害、mob_power 怪物強度。數值是加成比例（0.1＝+10%）。
#pragma once
#include "CoreMinimal.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "UCelestialSubsystem.h"

namespace CelestialFx
{
    inline const UCelestialSubsystem* Get(const UObject* Ctx)
    {
        const UWorld* W = Ctx ? Ctx->GetWorld() : nullptr;
        return W ? W->GetSubsystem<UCelestialSubsystem>() : nullptr;
    }
    // 今晚對某項的加成比例（白天、查不到＝0）
    inline float Night(const UObject* Ctx, const TCHAR* Stat)
    {
        const UCelestialSubsystem* C = Get(Ctx);
        return C ? C->GetNightEffect(FName(Stat)) : 0.f;
    }
    inline float Mul(const UObject* Ctx, const TCHAR* Stat) { return FMath::Max(0.f, 1.f + Night(Ctx, Stat)); }
    inline float MonsterPowerMul(const UObject* Ctx) { const UCelestialSubsystem* C = Get(Ctx); return C ? C->GetMonsterPowerMul() : 1.f; }
    // 這個 Actor 是不是本機玩家（星恩只給玩家；怪物強度只加在玩家受到的傷害上）
    inline bool IsLocalPlayer(const AActor* A)
    {
        return A && UGameplayStatics::GetPlayerPawn(A->GetWorld(), 0) == A;
    }
    // 小數倍率換成整數個數：整數部分必得，小數部分當機率（Count×Mul 的期望值正確）
    inline int32 ScaleCount(int32 Count, float Mult, FRandomStream& Rng)
    {
        const float V = float(Count) * FMath::Max(0.f, Mult);
        int32 N = FMath::FloorToInt(V);
        if (Rng.FRand() < V - float(N)) ++N;
        return N;
    }
}
