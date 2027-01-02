#include "UCritterSubsystem.h"
#include "DiagLog.h"
#include "ACritter.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "MaterialRegistry.h"
#include "UWeatherSubsystem.h"
#include "UGameClockSubsystem.h"
#include "WorldScale.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"

bool UCritterSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    const UWorld* W = Cast<UWorld>(Outer);
    return W && W->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

ACritter* UCritterSubsystem::SpawnAt(FName CritterId, const FVector& WorldCm)
{
    UWorld* W = GetWorld();
    if (!W) { SC_DECISION_CHANGE(ItemExit, "UCritterSubsystem::SpawnAt", false, "W", TEXT("")); return nullptr; }
    FActorSpawnParameters P; P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ACritter* C = W->SpawnActor<ACritter>(ACritter::StaticClass(), WorldCm, FRotator::ZeroRotator, P);
    if (!C) { SC_DECISION_CHANGE(ItemExit, "UCritterSubsystem::SpawnAt", false, "C", TEXT("")); return nullptr; }
    C->InitCritter(CritterId);
    Alive.Add(C);
    return C;
}

void UCritterSubsystem::Tick(float DeltaTime)
{
    Timer -= DeltaTime;
    if (Timer > 0.f) { SC_DECISION_CHANGE(ItemExit, "UCritterSubsystem::Tick", false, "Timer_0_f", TEXT("")); return; }
    Timer = SpawnEverySeconds;
    UWorld* W = GetWorld();
    const APawn* Player = W ? UGameplayStatics::GetPlayerPawn(W, 0) : nullptr;
    if (!Player) { SC_DECISION_CHANGE(ItemExit, "UCritterSubsystem::Tick", false, "Player", TEXT("")); return; }
    // 清掉已消失的與離玩家太遠的
    for (int32 i = Alive.Num() - 1; i >= 0; --i)
    {
        ACritter* C = Alive[i].Get();
        if (!C) { SC_EXIT(ItemExit, "UCritterSubsystem::Tick", "C"); Alive.RemoveAt(i); continue; }
        if (FVector::DistSquared(C->GetActorLocation(), Player->GetActorLocation()) > FMath::Square(WorldScale::GeCm(DespawnDistUnits))) { C->Destroy(); Alive.RemoveAt(i); }
    }
    if (Alive.Num() < MaxAlive) TrySpawnOne();
}

void UCritterSubsystem::TrySpawnOne()
{
    UWorld* W = GetWorld();
    AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(W);
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    const APawn* Player = UGameplayStatics::GetPlayerPawn(W, 0);
    if (!TW || !Player) { SC_DECISION_CHANGE(ItemExit, "UCritterSubsystem::TrySpawnOne", false, "TW_Player", TEXT("")); return; }

    // 時段與天氣
    bool bDay = true, bRain = false;
    if (const UGameInstance* GI = W->GetGameInstance()) if (const UGameClockSubsystem* Clk = GI->GetSubsystem<UGameClockSubsystem>()) bDay = Clk->IsDay();
    if (const UWeatherSubsystem* WS = W->GetSubsystem<UWeatherSubsystem>()) bRain = WS->GetCurrent().PrecipKind != 0 && WS->GetCurrent().PrecipIntensity > 0.1f;

    // 依權重抽物種（時段：day／night／rain／any；雨天 rain 與 any 都行、白天夜晚的照時段）
    TArray<const Capture::FCritter*> Pool; float Total = 0.f;
    for (const Capture::FCritter& C : Capture::Critters())
    {
        const bool bOk = C.Time == "any" || (C.Time == "day" && bDay) || (C.Time == "night" && !bDay) || (C.Time == "rain" && bRain);
        if (bOk) { Pool.Add(&C); Total += C.Weight; }
    }
    if (Pool.Num() == 0 || Total <= 0.f) { SC_DECISION_CHANGE(ItemExit, "UCritterSubsystem::TrySpawnOne", false, "Pool_Num_0_Total_0_f", TEXT("")); return; }
    float R = FMath::FRand() * Total;
    const Capture::FCritter* Pick = Pool.Last();
    for (const Capture::FCritter* C : Pool) { R -= C->Weight; if (R <= 0.f) { Pick = C; break; } }

    // 找生成點：玩家附近的地表（水中物種要找到水面）
    const FGridPos PG = WorldScale::WorldToTile(Player->GetActorLocation(), TW->Height);
    const float Ang = FMath::FRand() * 2.f * PI;
    const float Dist = FMath::FRandRange(MinDistUnits, MaxDistUnits) * static_cast<float>(WorldScale::GrainCurrent);
    const int32 TX = PG.X + FMath::RoundToInt(FMath::Cos(Ang) * Dist), TZ = PG.Z + FMath::RoundToInt(FMath::Sin(Ang) * Dist);
    const bool bWater = Pick->Move == "water";
    const int32 R3 = WorldScale::UnitsI(6.f);
    for (int32 y = PG.Y - R3; y <= PG.Y + R3; ++y)   // 由上往下找第一個非空氣
    {
        const EMaterialType M = TW->GetTile(TX, y, TZ);
        if (M == EMaterialType::Air) { SC_EXIT(ItemExit, "UCritterSubsystem::TrySpawnOne", "M_EMaterialType_Air"); continue; }
        const bool bLiquid = FMaterialRegistry::Get(M).Physics == EPhysicsCategory::Liquid;
        const bool bSolid = FMaterialRegistry::Get(M).Physics == EPhysicsCategory::Static || FMaterialRegistry::Get(M).Physics == EPhysicsCategory::Powder;
        if (bWater ? !bLiquid : !bSolid) { SC_DECISION_CHANGE(ItemExit, "UCritterSubsystem::TrySpawnOne", false, "bWater_bLiquid_bSolid", TEXT("")); return; }
        if (bLiquid && (M == EMaterialType::Lava)) { SC_DECISION_CHANGE(ItemExit, "UCritterSubsystem::TrySpawnOne", false, "bLiquid_M_EMaterialType_Lava", TEXT("")); return; }
        const FVector Pos = WorldScale::TileToWorld(FGridPos(TX, y - 1, TZ), TW->Height);
        SpawnAt(FName(UTF8_TO_TCHAR(Pick->Id.c_str())), Pos);
        return;
    }
}
