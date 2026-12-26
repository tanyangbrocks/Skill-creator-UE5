#include "ANPCAIController.h"
#include "BehaviorTree/BehaviorTree.h"
#include "ASkillCreatorCharacter.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "WorldScale.h"
#include "GridMoveTiming.h"
#include "MaterialType.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

ANPCAIController::ANPCAIController()
{
    PrimaryActorTick.bCanEverTick = true;
}

void ANPCAIController::OnPossess(APawn* InPawn)
{
    Super::OnPossess(InPawn);

    if (BehaviorTreeAsset)
        RunBehaviorTree(BehaviorTreeAsset);
}

void ANPCAIController::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    if (BehaviorTreeAsset) return; // BT asset 已接管，不重複驅動

    AttackTimer -= DeltaTime;
    ANPCCharacter* NPC = Cast<ANPCCharacter>(GetPawn());
    if (!NPC || !NPC->IsAlive()) return;

    if (NPC->IsMovementBlocked()) return;   // 硬直、結凍等不能移動
    FTileWorld3D* TW = NPC->CachedVoxelWorld ? NPC->CachedVoxelWorld->GetTileWorld() : nullptr;
    if (!TW) return;

    // 共用狀態機（ENPCState）：昏迷／對話中站著不動；其餘依狀態走對應的一步
    const ENPCState State = NPC->GetNPCState();
    if (State == ENPCState::Talking)
    {
        // 面向對話中的玩家（只轉朝向，不移動）
        if (const ASkillCreatorCharacter* P = NPC->TalkPartner.Get())
        {
            const FVector D = P->GetActorLocation() - NPC->GetActorLocation();
            NPC->SetActorRotation(FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), 0.f));
        }
        return;
    }
    if (State == ENPCState::Unconscious) return;

    // 時間制移動：每走 1 遊戲單位的秒數由行為資料決定（Behavior.SecPerUnit），速度不隨 Grain、幀率改變
    const float SecPerUnit = NPC->Behavior.SecPerUnit > 0.f ? NPC->Behavior.SecPerUnit : MoveInterval;
    const int32 MoveSteps = GridMove::ConsumeSteps(NPC->MoveAccum, DeltaTime, SecPerUnit);
    for (int32 i = 0; i < MoveSteps; ++i)
    {
        switch (State)
        {
        case ENPCState::Flee:   StepFlee(NPC, TW); break;
        case ENPCState::Follow: StepFollow(NPC, TW); break;
        case ENPCState::Combat: StepCounterAttack(NPC, TW); break;
        default:                StepWander(NPC, TW); break;
        }
    }
}

bool ANPCAIController::TryStep(ANPCCharacter* NPC, FTileWorld3D* TW, int32 Dx, int32 Dz)
{
    if (Dx == 0 && Dz == 0) return false;
    const FGridPos Next(NPC->GridPosition.X + Dx, NPC->GridPosition.Y, NPC->GridPosition.Z + Dz);
    if (TW->GetTile(Next.X, Next.Y, Next.Z) != EMaterialType::Air) return false;
    // P-19: DangerFlags — 避免踩上危險地板（bit0=Fire，bit1=Water，bit2=Poison，bit3=Radioactive）
    if (FMaterialRegistry::Get(TW->GetTile(Next.X, Next.Y + 1, Next.Z)).DangerFlags != 0) return false;
    NPC->GridPosition = Next;
    NPC->SetActorLocation(WorldScale::TileToWorld(Next, NPC->CachedVoxelWorld->WorldHeight));
    return true;
}

void ANPCAIController::StepFlee(ANPCCharacter* NPC, FTileWorld3D* TW)
{
    APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
    if (!Player) return;

    const FGridPos PlayerPos = WorldScale::WorldToTile(
        Player->GetActorLocation(), NPC->CachedVoxelWorld->WorldHeight);
    const FGridPos Cur = NPC->GridPosition;

    const int32 Dx = FMath::Sign(Cur.X - PlayerPos.X);
    const int32 Dz = FMath::Sign(Cur.Z - PlayerPos.Z);
    const int32 StepX = (Dx != 0) ? Dx : (FMath::RandBool() ? 1 : -1);
    const int32 StepZ = (Dz != 0) ? Dz : (FMath::RandBool() ? 1 : -1);

    if (!TryStep(NPC, TW, StepX, StepZ))
        if (!TryStep(NPC, TW, StepX, 0))
            TryStep(NPC, TW, 0, StepZ);
}

void ANPCAIController::StepFollow(ANPCCharacter* NPC, FTileWorld3D* TW)
{
    const FGridPos Cur    = NPC->GridPosition;
    const FGridPos Target = WorldScale::WorldToTile(
        NPC->FollowTarget->GetActorLocation(), NPC->CachedVoxelWorld->WorldHeight);

    if (Cur == Target) return;

    const int32 Dx = FMath::Sign(Target.X - Cur.X);
    const int32 Dz = FMath::Sign(Target.Z - Cur.Z);

    if (!TryStep(NPC, TW, Dx, Dz))
        if (!TryStep(NPC, TW, Dx, 0))
            TryStep(NPC, TW, 0, Dz);
}

void ANPCAIController::StepCounterAttack(ANPCCharacter* NPC, FTileWorld3D* TW)
{
    ASkillCreatorCharacter* Player = nullptr;
    float BestDistSq = TNumericLimits<float>::Max();
    for (TActorIterator<ASkillCreatorCharacter> It(GetWorld()); It; ++It)
    {
        if (!It->IsAlive()) continue;
        const float D = NPC->GetPosition().EuclideanDistance(It->GetPosition());
        if (D < BestDistSq) { BestDistSq = D; Player = *It; }
    }
    if (!Player) return;

    const FGridPos NPos = NPC->GetPosition();
    const FGridPos PPos = Player->GetPosition();

    if (NPos.ChebyshevDistance(PPos) <= AttackRangeTiles)
    {
        if (AttackTimer <= 0.f)
        {
            Player->TakeDirectDamage(NPC->Stats.Power);
            AttackTimer = MoveInterval;   // 原本每個移動間隔（0.35 秒）打一次
        }
        return;
    }

    const int32 Dx = FMath::Sign(PPos.X - NPos.X);
    const int32 Dz = FMath::Sign(PPos.Z - NPos.Z);

    if (!TryStep(NPC, TW, Dx, Dz))
        if (!TryStep(NPC, TW, Dx, 0))
            TryStep(NPC, TW, 0, Dz);
}

void ANPCAIController::StepWander(ANPCCharacter* NPC, FTileWorld3D* TW)
{
    if (!NPC->bHasWanderTarget || NPC->GridPosition == NPC->WanderTarget)
    {
        NPC->bHasWanderTarget = false;
        NPC->WanderRetryTimer -= MoveInterval / WorldScale::GrainCurrent;   // 每步的秒數＝每單位的秒數 ÷ Grain
        if (NPC->WanderRetryTimer > 0.f) return;

        const int32 Radius = WorldScale::UnitsI(NPC->Behavior.WanderRadiusUnits);
        if (Radius <= 0) { NPC->WanderRetryTimer = MaxRetryInterval; return; }   // 半徑 0＝原地不動
        const int32 Dx = FMath::RandRange(-Radius, Radius);
        const int32 Dz = FMath::RandRange(-Radius, Radius);
        const FGridPos Candidate(
            NPC->SpawnGridPos.X + Dx, NPC->GridPosition.Y, NPC->SpawnGridPos.Z + Dz);

        if (TW->GetTile(Candidate.X, Candidate.Y, Candidate.Z) == EMaterialType::Air)
        {
            NPC->WanderTarget     = Candidate;
            NPC->bHasWanderTarget = true;
        }
        NPC->WanderRetryTimer = FMath::FRandRange(MinRetryInterval, MaxRetryInterval);
        return;
    }

    const FGridPos Cur = NPC->GridPosition;
    const int32 Dx = FMath::Sign(NPC->WanderTarget.X - Cur.X);
    const int32 Dz = FMath::Sign(NPC->WanderTarget.Z - Cur.Z);

    bool bMoved = TryStep(NPC, TW, Dx, Dz);
    if (!bMoved) bMoved = TryStep(NPC, TW, Dx, 0);
    if (!bMoved) bMoved = TryStep(NPC, TW, 0, Dz);

    if (!bMoved)
        NPC->bHasWanderTarget = false; // 卡住，放棄這個目標
}
