#include "UBTTask_NPCFlee.h"
#include "DiagLog.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "AIController.h"
#include "ANPCCharacter.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "WorldScale.h"
#include "GridMoveTiming.h"
#include "MaterialType.h"
#include "Kismet/GameplayStatics.h"

UBTTask_NPCFlee::UBTTask_NPCFlee()
{
    NodeName = TEXT("NPC Flee");
}

EBTNodeResult::Type UBTTask_NPCFlee::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* /*NodeMemory*/)
{
    AAIController* AIC = OwnerComp.GetAIOwner();
    if (!AIC) { SC_EXIT(RuntimeExit, "UBTTask_NPCFlee::ExecuteTask", "AIC"); return EBTNodeResult::Failed; }

    ANPCCharacter* NPC = Cast<ANPCCharacter>(AIC->GetPawn());
    if (!NPC || !NPC->bFleeRequested) { SC_EXIT(RuntimeExit, "UBTTask_NPCFlee::ExecuteTask", "NPC_NPC_bFleeRequested"); return EBTNodeResult::Failed; }
    if (NPC->IsMovementBlocked()) { SC_EXIT(RuntimeExit, "UBTTask_NPCFlee::ExecuteTask", "NPC_IsMovementBlocked"); return EBTNodeResult::Succeeded; }

    FTileWorld3D* TW = NPC->CachedVoxelWorld ? NPC->CachedVoxelWorld->GetTileWorld() : nullptr;
    if (!TW) { SC_EXIT(RuntimeExit, "UBTTask_NPCFlee::ExecuteTask", "TW"); return EBTNodeResult::Succeeded; }

    APawn* Player = UGameplayStatics::GetPlayerPawn(OwnerComp.GetWorld(), 0);
    if (!Player) { SC_EXIT(RuntimeExit, "UBTTask_NPCFlee::ExecuteTask", "Player"); return EBTNodeResult::Succeeded; }

    const FGridPos PlayerPos = WorldScale::WorldToTile(
        Player->GetActorLocation(), NPC->CachedVoxelWorld->WorldHeight);

    // 時間制移動（遊戲單位/秒）：每步往遠離玩家的方向走 1 tile
    const int32 MoveSteps = GridMove::ConsumeSteps(NPC->MoveAccum, OwnerComp.GetWorld()->GetDeltaSeconds(), GridMove::NpcSecPerUnit);
    for (int32 i = 0; i < MoveSteps; ++i)
    {
        const FGridPos Cur = NPC->GridPosition;
        const int32 Dx = FMath::Sign(Cur.X - PlayerPos.X);
        const int32 Dz = FMath::Sign(Cur.Z - PlayerPos.Z);
        const int32 StepX = (Dx != 0) ? Dx : (FMath::RandBool() ? 1 : -1);
        const int32 StepZ = (Dz != 0) ? Dz : (FMath::RandBool() ? 1 : -1);

        auto TryStep = [&](int32 sx, int32 sz) -> bool
        {
            if (sx == 0 && sz == 0) { SC_EXIT(RuntimeExit, "UBTTask_NPCFlee::ExecuteTask", "sx_0_sz_0"); return false; }
            const FGridPos N(Cur.X + sx, Cur.Y, Cur.Z + sz);
            if (TW->GetTile(N.X, N.Y, N.Z) != EMaterialType::Air) { SC_EXIT(RuntimeExit, "UBTTask_NPCFlee::ExecuteTask", "TW_GetTile_N_X_N_Y_N_Z_EMaterialType_Air"); return false; }
            NPC->GridPosition = N;
            NPC->SetActorLocation(WorldScale::TileToWorld(N, NPC->CachedVoxelWorld->WorldHeight));
            return true;
        };

        if (!TryStep(StepX, StepZ))
            if (!TryStep(StepX, 0))
                if (!TryStep(0, StepZ)) { SC_EXIT(RuntimeExit, "UBTTask_NPCFlee::ExecuteTask", "TryStep_0_StepZ"); break; }
    }

    return EBTNodeResult::Succeeded;
}
