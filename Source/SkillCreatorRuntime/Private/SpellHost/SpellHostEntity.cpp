#include "SpellHost.h"
#include "ICombatant.h"
#include "FCombatResolver.h"
#include "AEnemy.h"
#include "AEnemyManager.h"
#include "UCombatStateSubsystem.h"
#include "Engine/World.h"
#include "WorldScale.h"
#include "Engine/GameInstance.h"

void SpellHost::BindEntityQueries(FExecutionContext& Ctx, const FSpellHostEnv& Env)
{
    Ctx.EntityQuery = [Env](float Radius) -> TArray<FEntityInfo>
    {
        TArray<FEntityInfo> Out;
        ISpellCasterHost* Host = Env.GetHost();
        AEnemyManager* Mgr = Env.GetEnemyMgr ? Env.GetEnemyMgr() : nullptr;
        if (!Host || !Mgr) return Out;
        FGridPos CP = Host->HostCombatant().GetPosition();
        for (AEnemy* E : Mgr->GetEnemies())
        {
            if (!E || !E->IsAlive()) continue;
            FGridPos EP = E->GetPosition();
            float Dist = FMath::Sqrt((float)((EP.X-CP.X)*(EP.X-CP.X) + (EP.Z-CP.Z)*(EP.Z-CP.Z)));
            if (Dist <= Radius * WorldScale::GrainCurrent)   // 節點的查詢半徑是遊戲單位（預設 10），位置是 tile
                Out.Add({ E->GetEntityId(), GridToVec(EP), E->GetHp(), E->GetMaxHp(), E->Mp, E->MaxMp });
        }
        // S-8: 依距離升序排列，確保 QueryNearest 取 [0] 得到最近敵人（Godot SpellCaster.cs:401-406）
        Out.Sort([CP](const FEntityInfo& A, const FEntityInfo& B)
        {
            float dax = (float)(A.Position.X-CP.X), daz = (float)(A.Position.Z-CP.Z);
            float dbx = (float)(B.Position.X-CP.X), dbz = (float)(B.Position.Z-CP.Z);
            return (dax*dax + daz*daz) < (dbx*dbx + dbz*dbz);
        });
        return Out;
    };

    // 依 Id 取單一實體（實體變數用）。死亡或不存在回傳空值；不受半徑限制。
    Ctx.EntityByIdFn = [Env](int32 Id) -> TOptional<FEntityInfo>
    {
        AEnemyManager* Mgr = Env.GetEnemyMgr ? Env.GetEnemyMgr() : nullptr;
        if (!Mgr) return TOptional<FEntityInfo>();
        for (AEnemy* E : Mgr->GetEnemies())
        {
            if (!E || !E->IsAlive() || E->GetEntityId() != Id) continue;
            return FEntityInfo{ Id, GridToVec(E->GetPosition()), E->GetHp(), E->GetMaxHp(), E->Mp, E->MaxMp };
        }
        return TOptional<FEntityInfo>();
    };
}

void SpellHost::DamageEntity(const FSpellHostEnv& Env, int32 EntityId, float Damage,
                             ESkillElementType Elem, FName ManaTypeKey)
{
    AEnemyManager* Mgr = Env.GetEnemyMgr ? Env.GetEnemyMgr() : nullptr;
    if (!Mgr) return;
    for (AEnemy* E : Mgr->GetEnemies())
    {
        if (!E || E->GetEntityId() != EntityId) continue;
        float HpBefore = E->GetHp();
        // 2026-12-24：走傷害管線（施法者的攻擊力懲罰、元素克制、防禦與抗性）；統計用實際扣掉的血量
        FCombatResolver::DealSpellDamage(*E, Damage, Elem, ManaTypeKey, Env.GetHost() ? &Env.GetHost()->HostCombatant() : nullptr);
        const float Dealt = FMath::Max(0.f, HpBefore - E->GetHp());
        UWorld* W = Env.World.Get();
        if (auto* GI = W ? W->GetGameInstance() : nullptr)
        if (auto* Sub = GI->GetSubsystem<UCombatStateSubsystem>())
        {
            Sub->OnPlayerDealtDamage(Dealt);
            if (HpBefore > 0.f && E->GetHp() <= 0.f)
                Sub->OnEnemyKilled();
            Sub->OnHit.Broadcast(E->GridPosition, Dealt, false);
        }
        return;
    }
}

void SpellHost::MoveEntity(const FSpellHostEnv& Env, int32 EntityId, const FVector& NewPosVec)
{
    AEnemyManager* Mgr = Env.GetEnemyMgr ? Env.GetEnemyMgr() : nullptr;
    if (!Mgr) return;
    const FGridPos NewPos = VecToGrid(NewPosVec);
    for (AEnemy* E : Mgr->GetEnemies())
    {
        if (!E || E->GetEntityId() != EntityId) continue;
        E->GridPosition = NewPos;
        E->SetActorLocation(FVector((float)NewPos.X, (float)NewPos.Y, (float)NewPos.Z));
        return;
    }
}
