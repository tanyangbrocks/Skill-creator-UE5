#include "ANPCAIController.h"
#include "DiagLog.h"
#include "NPCInteract.h"
#include "BehaviorTree/BehaviorTree.h"
#include "ASkillCreatorCharacter.h"
#include "USurvivalComponent.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "WorldScale.h"
#include "GridMoveTiming.h"
#include "MaterialType.h"
#include "EngineUtils.h"
#include "FCombatResolver.h"
#include "AttackerInfo.h"
#include "UElementalAuraComponent.h"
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

    if (BehaviorTreeAsset) { SC_EXIT(RuntimeExit, "ANPCAIController::Tick", "BehaviorTreeAsset"); return; }

    AttackTimer -= DeltaTime;
    ANPCCharacter* NPC = Cast<ANPCCharacter>(GetPawn());
    if (!NPC || !NPC->IsAlive()) { SC_EXIT(RuntimeExit, "ANPCAIController::Tick", "NPC_NPC_IsAlive"); return; }

    if (NPC->IsMovementBlocked()) { SC_EXIT(RuntimeExit, "ANPCAIController::Tick", "NPC_IsMovementBlocked"); return; }
    FTileWorld3D* TW = NPC->CachedVoxelWorld ? NPC->CachedVoxelWorld->GetTileWorld() : nullptr;
    if (!TW) { SC_EXIT(RuntimeExit, "ANPCAIController::Tick", "TW"); return; }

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
        SC_EXIT(RuntimeExit, "ANPCAIController::Tick", "State_ENPCState_Talking");
        return;
    }
    if (State == ENPCState::Unconscious) { SC_EXIT(RuntimeExit, "ANPCAIController::Tick", "State_ENPCState_Unconscious"); return; }

    // 吃：站著吃（固定 1 秒；與玩家同一個 USurvivalComponent::BeginEat）
    if (State == ENPCState::Eat)
    {
        if (NPC->SurvivalComp && !NPC->SurvivalComp->bEating && NPC->EatPickSlot >= 0)
            NPC->SurvivalComp->BeginEat(NPC->EatPickSlot, /*bRequireActiveHotbar=*/false);
        SC_EXIT(RuntimeExit, "ANPCAIController::Tick", "State_ENPCState_Eat");
        return;
    }

    // 喝：每 0.5 秒判斷一次「是否在水邊」（範圍 1.5 格），在就原地喝，不在就走向水
    if (State == ENPCState::Drink && NPC->SurvivalComp)
    {
        WaterCheckTimer -= DeltaTime;
        if (WaterCheckTimer <= 0.f)
        {
            WaterCheckTimer = 0.5f;
            FIntVector Dummy;
            bAtWater = NPC->SurvivalComp->FindWaterWithin(WorldScale::UnitsI(1.5f), 2, Dummy);
        }
        if (bAtWater) { SC_EXIT(RuntimeExit, "ANPCAIController::Tick", "bAtWater"); NPC->SurvivalComp->DrinkTick(DeltaTime); return; }
        WaterSearchTimer -= DeltaTime;
    }
    else { bHasWaterTarget = false; bAtWater = false; WaterStuckSteps = 0; }

    // 時間制移動：每走 1 遊戲單位的秒數由行為資料決定（Behavior.SecPerUnit），速度不隨 Grain、幀率改變
    const float SecPerUnit = NPC->Behavior.SecPerUnit > 0.f ? NPC->Behavior.SecPerUnit : MoveInterval;
    const int32 MoveSteps = GridMove::ConsumeSteps(NPC->MoveAccum, DeltaTime, SecPerUnit);
    for (int32 i = 0; i < MoveSteps; ++i)
    {
        switch (State)
        {
        case ENPCState::Avoid:  StepAvoid(NPC, TW); break;
        case ENPCState::Drink:  StepToWater(NPC, TW); break;
        case ENPCState::Flee:   StepFlee(NPC, TW); break;
        case ENPCState::Follow: StepFollow(NPC, TW); break;
        case ENPCState::Combat: StepCounterAttack(NPC, TW); break;
        default:                StepWander(NPC, TW); break;
        }
    }
}

bool ANPCAIController::TryStep(ANPCCharacter* NPC, FTileWorld3D* TW, int32 Dx, int32 Dz)
{
    if (Dx == 0 && Dz == 0) { SC_EXIT(RuntimeExit, "ANPCAIController::TryStep", "Dx_0_Dz_0"); return false; }
    const FGridPos Next(NPC->GridPosition.X + Dx, NPC->GridPosition.Y, NPC->GridPosition.Z + Dz);
    if (TW->GetTile(Next.X, Next.Y, Next.Z) != EMaterialType::Air) { SC_EXIT(RuntimeExit, "ANPCAIController::TryStep", "TW_GetTile_Next_X_Next_Y_Next_Z_EMaterialType_Air"); return false; }
    // P-19: DangerFlags — 避免踩上危險地板（bit0=Fire，bit1=Water，bit2=Poison，bit3=Radioactive）
    if (FMaterialRegistry::Get(TW->GetTile(Next.X, Next.Y + 1, Next.Z)).DangerFlags != 0) { SC_EXIT(RuntimeExit, "ANPCAIController::TryStep", "FMaterialRegistry_Get_TW_GetTile_Next_X_Next_Y_1_Next_Z_"); return false; }
    NPC->GridPosition = Next;
    NPC->SetActorLocation(WorldScale::TileToWorld(Next, NPC->CachedVoxelWorld->WorldHeight));
    return true;
}

void ANPCAIController::StepFlee(ANPCCharacter* NPC, FTileWorld3D* TW)
{
    APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
    if (!Player) { SC_EXIT(RuntimeExit, "ANPCAIController::StepFlee", "Player"); return; }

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

    if (Cur == Target) { SC_EXIT(RuntimeExit, "ANPCAIController::StepFollow", "Cur_Target"); return; }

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
        if (!It->IsAlive()) { SC_EXIT(RuntimeExit, "ANPCAIController::StepCounterAttack", "It_IsAlive"); continue; }
        const float D = NPC->GetPosition().EuclideanDistance(It->GetPosition());
        if (D < BestDistSq) { BestDistSq = D; Player = *It; }
    }
    if (!Player) { SC_EXIT(RuntimeExit, "ANPCAIController::StepCounterAttack", "Player"); return; }

    const FGridPos NPos = NPC->GetPosition();
    const FGridPos PPos = Player->GetPosition();

    // 有技能就先試著施放（投射物或接觸；法力、冷卻、距離都由 TryCastSpell 判斷）。
    // 遠程技能在射程內就站著放，不繼續逼近；沒放成（沒法力、冷卻中）才照舊近戰或逼近
    if (!NPC->Spells.IsEmpty() && !NPC->bSparring)   // 切磋中不放技能（先簡化；設計是 ×0.5 且不用爆炸類）
    {
        if (NPC->TryAutoCast(Player)) { SC_EXIT(RuntimeExit, "ANPCAIController::StepCounterAttack", "NPC_TryAutoCast_Player"); return; }
        const bool bCanShootSoon = NPC->Mp >= 1.f
            && NPos.EuclideanDistance(PPos) <= WorldScale::Units(NPC->Behavior.SpellRangeUnits)
            && NPos.ChebyshevDistance(PPos) > AttackRangeTiles;
        if (bCanShootSoon && NPC->SpellCooldown > 0.f) { SC_EXIT(RuntimeExit, "ANPCAIController::StepCounterAttack", "bCanShootSoon_NPC_SpellCooldown_0_f"); return; }
    }

    if (NPos.ChebyshevDistance(PPos) <= AttackRangeTiles)
    {
        if (AttackTimer <= 0.f)
        {
            // 走完整傷害管線（2026-12-26）：命中／閃避、防禦（含部位護甲）、暴擊、元素、命中部位與傷殘、擊退，
            // 與野獸近戰同一套（ABeastCharacter::OnWindupEnd）；不再用 TakeDirectDamage 繞過
            FAttackerInfo AtkInfo = FCombatResolver::MakeAttackerInfo(*NPC);
            AtkInfo.Hit = FCombatResolver::MakeMeleeHit(*NPC, *Player);
            float AtkPower = NPC->GetAttackPower();
            if (NPC->bSparring)
            {
                AtkPower *= NPC->SparDamageMult;
                // 這一下會把玩家打到 20% 以下就收手（切磋不會打死玩家）
                if (Player->CurrentHp - AtkPower <= Player->GetMaxHp() * Spar::EndHpFraction) { SC_EXIT(RuntimeExit, "ANPCAIController::StepCounterAttack", "Player_CurrentHp_AtkPower_Player_GetMaxHp_Spar_EndHpFrac"); NPC->EndSpar(false, true); return; }
            }
            Player->TakePhysicalDamage(AtkPower, &NPC->Stats, NPC, &AtkInfo);
            // 手持武器的元素附著到目標（與玩家／野獸近戰同樣的接觸元素）
            const ESkillElementType WepElem = NPC->GetWeaponElement();
            if (WepElem != ESkillElementType::None && Player->GetAuraComp())
                Player->GetAuraComp()->ApplyImmediate(WepElem, UElementalAuraComponent::DefaultAuraDuration, Player->AsElementalTarget());
            AttackTimer = NPC->Behavior.AttackIntervalSec;
        }
        SC_EXIT(RuntimeExit, "ANPCAIController::StepCounterAttack", "NPos_ChebyshevDistance_PPos_AttackRangeTiles");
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
        if (NPC->WanderRetryTimer > 0.f) { SC_EXIT(RuntimeExit, "ANPCAIController::StepWander", "NPC_WanderRetryTimer_0_f"); return; }

        const int32 Radius = WorldScale::UnitsI(NPC->Behavior.WanderRadiusUnits);
        if (Radius <= 0) { SC_EXIT(RuntimeExit, "ANPCAIController::StepWander", "Radius_0"); NPC->WanderRetryTimer = MaxRetryInterval; return; }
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
        SC_EXIT(RuntimeExit, "ANPCAIController::StepWander", "NPC_bHasWanderTarget_NPC_GridPosition_NPC_WanderTarget");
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

// 迴避危險：NPC::UpdateNeeds 已算出 AvoidDir（遠離危險的方向）。先試那個方向，再試軸向，最後任何安全的鄰格
void ANPCAIController::StepAvoid(ANPCCharacter* NPC, FTileWorld3D* TW)
{
    const int32 Dx = NPC->AvoidDir.X, Dz = NPC->AvoidDir.Y;
    if (Dx != 0 || Dz != 0)
    {
        if (TryStep(NPC, TW, Dx, Dz)) { SC_EXIT(RuntimeExit, "ANPCAIController::StepAvoid", "TryStep_NPC_TW_Dx_Dz"); return; }
        if (TryStep(NPC, TW, Dx, 0)) { SC_EXIT(RuntimeExit, "ANPCAIController::StepAvoid", "TryStep_NPC_TW_Dx_0"); return; }
        if (TryStep(NPC, TW, 0, Dz)) { SC_EXIT(RuntimeExit, "ANPCAIController::StepAvoid", "TryStep_NPC_TW_0_Dz"); return; }
    }
    // 自己站在危險上（或方向被擋）：隨機找一個能走的鄰格
    static const int32 Dirs[8][2] = { {1,0},{-1,0},{0,1},{0,-1},{1,1},{-1,-1},{1,-1},{-1,1} };
    const int32 Start = FMath::RandRange(0, 7);
    for (int32 i = 0; i < 8; ++i)
    {
        const int32* D = Dirs[(Start + i) % 8];
        if (TryStep(NPC, TW, D[0], D[1])) { SC_EXIT(RuntimeExit, "ANPCAIController::StepAvoid", "TryStep_NPC_TW_D_0_D_1"); return; }
    }
}

// 走向水邊：每 3 秒在 16 格內找最近的水（取樣間隔 1/4 格）；被擋住太久就放棄、稍後重找
void ANPCAIController::StepToWater(ANPCCharacter* NPC, FTileWorld3D* TW)
{
    if (!NPC->SurvivalComp) { SC_EXIT(RuntimeExit, "ANPCAIController::StepToWater", "NPC_SurvivalComp"); return; }
    if (!bHasWaterTarget)
    {
        if (WaterSearchTimer > 0.f) { SC_EXIT(RuntimeExit, "ANPCAIController::StepToWater", "WaterSearchTimer_0_f"); return; }
        WaterSearchTimer = 3.f;
        FIntVector W;
        if (NPC->SurvivalComp->FindWaterWithin(WorldScale::UnitsI(16.f), FMath::Max(2, WorldScale::GrainCurrent / 4), W))
        {
            WaterTarget = W; bHasWaterTarget = true; WaterStuckSteps = 0;
        }
        else
        {
            StepWander(NPC, TW);   // 附近沒水：照常遊蕩，邊走邊找
            SC_EXIT(RuntimeExit, "ANPCAIController::StepToWater", "else");
            return;
        }
    }
    const FGridPos Cur = NPC->GridPosition;
    const int32 Dx = FMath::Sign(WaterTarget.X - Cur.X);
    const int32 Dz = FMath::Sign(WaterTarget.Z - Cur.Z);
    bool bMoved = TryStep(NPC, TW, Dx, Dz);
    if (!bMoved) bMoved = TryStep(NPC, TW, Dx, 0);
    if (!bMoved) bMoved = TryStep(NPC, TW, 0, Dz);
    if (!bMoved && ++WaterStuckSteps > 12) { bHasWaterTarget = false; WaterStuckSteps = 0; }   // 卡住：放棄這個目標，3 秒後重找
}
