#include "UBTTask_NPCCounterAttack.h"
#include "DiagLog.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "AIController.h"
#include "ANPCCharacter.h"
#include "ASkillCreatorCharacter.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "WorldScale.h"
#include "GridMoveTiming.h"
#include "MaterialType.h"
#include "EngineUtils.h"
#include "ActivityHooks.h"
#include "UCombatStateSubsystem.h"
#include "Engine/GameInstance.h"

UBTTask_NPCCounterAttack::UBTTask_NPCCounterAttack()
{
    NodeName = TEXT("NPC Counter Attack");
}

EBTNodeResult::Type UBTTask_NPCCounterAttack::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* /*NodeMemory*/)
{
    AAIController* AIC = OwnerComp.GetAIOwner();
    if (!AIC) { SC_EXIT(RuntimeExit, "UBTTask_NPCCounterAttack::ExecuteTask", "AIC"); return EBTNodeResult::Failed; }

    ANPCCharacter* NPC = Cast<ANPCCharacter>(AIC->GetPawn());
    if (!NPC || !NPC->IsAlive() || NPC->Disposition != ENPCDisposition::Hostile)
        { SC_EXIT(RuntimeExit, "UBTTask_NPCCounterAttack::ExecuteTask", "NPC_NPC_IsAlive_NPC_Disposition_ENPCDisposition_Hostile"); return EBTNodeResult::Failed; }
    if (NPC->IsCaptureBound()) { SC_EXIT(RuntimeExit, "UBTTask_NPCCounterAttack::ExecuteTask", "NPC_IsCaptureBound"); return EBTNodeResult::Failed; }

    // 沒有 Blackboard target service（NPC 平時是中立的，不像敵人一直追蹤玩家位置），
    // 反擊時直接掃最近的玩家——敵對狀態通常只維持 HostileCooldownDuration 那麼短的時間，
    // O(玩家數) 掃描的成本可以忽略。
    ASkillCreatorCharacter* Player = nullptr;
    float BestDistSq = TNumericLimits<float>::Max();
    for (TActorIterator<ASkillCreatorCharacter> It(OwnerComp.GetWorld()); It; ++It)
    {
        if (!It->IsAlive()) { SC_EXIT(RuntimeExit, "UBTTask_NPCCounterAttack::ExecuteTask", "It_IsAlive"); continue; }
        const float D = NPC->GetPosition().EuclideanDistance(It->GetPosition());
        if (D < BestDistSq) { BestDistSq = D; Player = *It; }
    }
    if (!Player) { SC_EXIT(RuntimeExit, "UBTTask_NPCCounterAttack::ExecuteTask", "Player"); return EBTNodeResult::Failed; }

    const FGridPos NPos = NPC->GetPosition();
    const FGridPos PPos = Player->GetPosition();
    const int32 Dist = NPos.ChebyshevDistance(PPos);

    if (Dist <= AttackRangeTiles)
    {
        ActivityHooks::Emit(NPC, TEXT("attack_melee"), Player);   // 實體行為事件：NPC 反擊出招
        Player->TakeDirectDamage(NPC->Stats.Power);   // 直接扣血不走傷害管線，連擊在這裡手動登記（攻擊者＋玩家被打）
        if (UWorld* CW = NPC->GetWorld()) if (UGameInstance* CGI = CW->GetGameInstance()) if (UCombatStateSubsystem* Cs = CGI->GetSubsystem<UCombatStateSubsystem>())
            if (NPC->AsElementalTarget()) Cs->RegisterComboHit(NPC->AsElementalTarget()->GetEntityId());
        SC_EXIT(RuntimeExit, "UBTTask_NPCCounterAttack::ExecuteTask", "Dist_AttackRangeTiles");
        return EBTNodeResult::Succeeded;
    }

    // 追擊：單步往玩家移動（同 UBTTask_WanderRandomly 的單步嘗試邏輯）
    FTileWorld3D* TW = NPC->CachedVoxelWorld ? NPC->CachedVoxelWorld->GetTileWorld() : nullptr;
    if (!TW) { SC_EXIT(RuntimeExit, "UBTTask_NPCCounterAttack::ExecuteTask", "TW"); return EBTNodeResult::Succeeded; }

    // 時間制移動（遊戲單位/秒）
    const int32 MoveSteps = GridMove::ConsumeSteps(NPC->MoveAccum, OwnerComp.GetWorld()->GetDeltaSeconds(), GridMove::NpcSecPerUnit);
    for (int32 i = 0; i < MoveSteps; ++i)
    {
        FGridPos Cur = NPC->GridPosition;
        if (Cur.ChebyshevDistance(PPos) <= AttackRangeTiles) { SC_EXIT(RuntimeExit, "UBTTask_NPCCounterAttack::ExecuteTask", "Cur_ChebyshevDistance_PPos_AttackRangeTiles"); break; }
        const int32 Dx = FMath::Sign(PPos.X - Cur.X);
        const int32 Dz = FMath::Sign(PPos.Z - Cur.Z);

        auto TryStep = [&](int32 StepX, int32 StepZ) -> bool
        {
            if (StepX == 0 && StepZ == 0) { SC_EXIT(RuntimeExit, "UBTTask_NPCCounterAttack::ExecuteTask", "StepX_0_StepZ_0"); return false; }
            const FGridPos Next(Cur.X + StepX, Cur.Y, Cur.Z + StepZ);
            if (TW->GetTile(Next.X, Next.Y, Next.Z) != EMaterialType::Air) { SC_EXIT(RuntimeExit, "UBTTask_NPCCounterAttack::ExecuteTask", "TW_GetTile_Next_X_Next_Y_Next_Z_EMaterialType_Air"); return false; }
            Cur = Next;
            return true;
        };

        if (!TryStep(Dx, Dz))
            if (!TryStep(Dx, 0))
                TryStep(0, Dz);

        if (Cur == NPC->GridPosition) { SC_EXIT(RuntimeExit, "UBTTask_NPCCounterAttack::ExecuteTask", "Cur_NPC_GridPosition"); break; }
        NPC->GridPosition = Cur;
        NPC->SetActorLocation(WorldScale::TileToWorld(Cur, NPC->CachedVoxelWorld->WorldHeight));
    }

    return EBTNodeResult::Succeeded;
}
