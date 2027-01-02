#include "SpellHost.h"
#include "DiagLog.h"
#include "ICombatant.h"
#include "FCombatResolver.h"
#include "UCombatantRegistrySubsystem.h"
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
        UWorld* W = Env.World.Get();
        UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
        if (!Host || !Reg) { SC_EXIT(RuntimeExit, "SpellHost::BindEntityQueries", "Host_Reg"); return Out; }
        FGridPos CP = Host->HostCombatant().GetPosition();
        // 「敵人」＝註冊表裡對施法者敵對、且存活的實體（標籤查詢；不再只認 AEnemyManager 的野獸）
        for (ICombatant* E : Reg->GetAllHostileTo(Host->HostCombatant()))
        {
            FGridPos EP = E->GetPosition();
            float Dist = FMath::Sqrt((float)((EP.X-CP.X)*(EP.X-CP.X) + (EP.Z-CP.Z)*(EP.Z-CP.Z)));
            if (Dist <= Radius * WorldScale::GrainCurrent)   // 節點的查詢半徑是遊戲單位（預設 10），位置是 tile
                Out.Add({ E->AsElementalTarget()->GetEntityId(), GridToVec(EP), E->GetHp(), E->GetMaxHp(), E->GetEntityMp(), E->GetEntityMaxMp() });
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
    // 2026-01-01：範圍由「對施法者敵對的」擴大為「所有存活實體」（含施法者自己與友方），符文才讀得到自己與友方的屬性；
    // 傷害與移動（DamageEntity／MoveEntity）仍只作用在敵人，不受這個擴大影響。
    Ctx.EntityByIdFn = [Env](int32 Id) -> TOptional<FEntityInfo>
    {
        ISpellCasterHost* Host = Env.GetHost();
        UWorld* W = Env.World.Get();
        UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
        if (!Host || !Reg) { SC_EXIT(RuntimeExit, "SpellHost::BindEntityQueries", "Host_Reg"); return TOptional<FEntityInfo>(); }
        for (ICombatant* E : Reg->GetAllAlive())
        {
            if (E->AsElementalTarget()->GetEntityId() != Id) { SC_EXIT(RuntimeExit, "SpellHost::BindEntityQueries", "E_AsElementalTarget_GetEntityId_Id"); continue; }
            return FEntityInfo{ Id, GridToVec(E->GetPosition()), E->GetHp(), E->GetMaxHp(), E->GetEntityMp(), E->GetEntityMaxMp() };
        }
        return TOptional<FEntityInfo>();
    };
}

void SpellHost::DamageEntity(const FSpellHostEnv& Env, int32 EntityId, float Damage,
                             ESkillElementType Elem, FName ManaTypeKey)
{
    ISpellCasterHost* Host = Env.GetHost();
    UWorld* RegWorld = Env.World.Get();
    UCombatantRegistrySubsystem* Reg = RegWorld ? RegWorld->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    if (!Host || !Reg) { SC_EXIT(RuntimeExit, "SpellHost::DamageEntity", "Host_Reg"); return; }
    for (ICombatant* E : Reg->GetAllHostileTo(Host->HostCombatant()))
    {
        if (E->AsElementalTarget()->GetEntityId() != EntityId) { SC_EXIT(RuntimeExit, "SpellHost::DamageEntity", "E_AsElementalTarget_GetEntityId_EntityId"); continue; }
        float HpBefore = E->GetHp();
        // 2026-12-24：走傷害管線（施法者的攻擊力懲罰、元素克制、防禦與抗性）；統計用實際扣掉的血量
        FCombatResolver::DealSpellDamage(*E, Damage, Elem, ManaTypeKey, &Host->HostCombatant());
        const float Dealt = FMath::Max(0.f, HpBefore - E->GetHp());
        UWorld* W = Env.World.Get();
        if (Host->HostCombatant().GetCreatureKind() == ECreatureKind::Player)   // 戰鬥統計只算玩家
        if (auto* GI = W ? W->GetGameInstance() : nullptr)
        if (auto* Sub = GI->GetSubsystem<UCombatStateSubsystem>())
        {
            Sub->OnPlayerDealtDamage(Dealt);
            if (HpBefore > 0.f && E->GetHp() <= 0.f)
                Sub->OnEnemyKilled();
            Sub->OnHit.Broadcast(E->GetPosition(), Dealt, false);
        }
        return;
    }
}

void SpellHost::MoveEntity(const FSpellHostEnv& Env, int32 EntityId, const FVector& NewPosVec)
{
    ISpellCasterHost* Host = Env.GetHost();
    UWorld* RegWorld = Env.World.Get();
    UCombatantRegistrySubsystem* Reg = RegWorld ? RegWorld->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    if (!Host || !Reg) { SC_EXIT(RuntimeExit, "SpellHost::MoveEntity", "Host_Reg"); return; }
    const FGridPos NewPos = VecToGrid(NewPosVec);
    for (ICombatant* E : Reg->GetAllHostileTo(Host->HostCombatant()))
    {
        if (E->AsElementalTarget()->GetEntityId() != EntityId) { SC_EXIT(RuntimeExit, "SpellHost::MoveEntity", "E_AsElementalTarget_GetEntityId_EntityId"); continue; }
        E->ForceMoveToTile(NewPos);
        return;
    }
}
