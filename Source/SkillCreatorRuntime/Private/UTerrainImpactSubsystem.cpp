#include "UTerrainImpactSubsystem.h"
#include "UDroppedItemManager.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "MaterialRegistry.h"
#include "HAL/PlatformTime.h"
#include "WorldScale.h"
#include "ImpactDamage.h"
#include "DiagLog.h"
#include "Components/PrimitiveComponent.h"

UTerrainImpactSubsystem* UTerrainImpactSubsystem::Get(UWorld* World)
{
    return World ? World->GetSubsystem<UTerrainImpactSubsystem>() : nullptr;
}

int32 UTerrainImpactSubsystem::SubmitVolume(TerrainFracture::FImpact Impact, int32 RadiusTiles, float Strength)
{
    using namespace TerrainFracture;
    LastTiles = LastFragments = LastSpawned = LastNewFaces = 0;
    if (!Impact.bDestroyTerrain || RadiusTiles <= 0) return 0;
    UWorld* W = GetWorld();
    AVoxelWorldActor* VW = W ? AVoxelWorldActor::FindInWorld(W) : nullptr;
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    if (!TW) return 0;
    const double T0 = FPlatformTime::Seconds();

    const FFormDef* Form = FFormRegistry::Find(Impact.FormId);
    if (!Form) Form = FFormRegistry::Find(FFormRegistry::Explosion());
    if (Impact.Seed == 0) Impact.Seed = HashCombine(GetTypeHash(Impact.Center), ++EventCounter);

    // 1) 解析：球形體積＋抗爆門檻（沿用 FTileWorld3D::Explode；傳 OutDestroyed 時它不再發舊的聚合回呼）
    TArray<TPair<FIntVector, EMaterialType>> Destroyed;
    TW->Explode(Impact.Center.X, Impact.Center.Y, Impact.Center.Z, RadiusTiles, 1.f, Strength, &Destroyed);
    LastTiles = Destroyed.Num();
    if (Destroyed.Num() == 0) return 0;

    TArray<FTileRef> Tiles;
    TSet<FIntVector> DestroyedSet;
    TSet<uint8> Mats;
    Tiles.Reserve(Destroyed.Num());
    for (const TPair<FIntVector, EMaterialType>& D : Destroyed)
    {
        Tiles.Add({ D.Key, D.Value });
        DestroyedSet.Add(D.Key);
        Mats.Add((uint8)D.Value);
    }

    // 2) 分塊（純函數）
    FSolveParams P;
    P.DensityOf     = [](EMaterialType M) { const float D = FMaterialRegistry::Get(M).Density; return D > 0.01f ? D : 1.f; };
    P.BrittlenessOf = [](EMaterialType M) { return FMaterialRegistry::GetBrittleness(M); };
    P.CoveredBefore = [TW, &DestroyedSet](FIntVector Pos)
    {
        if (DestroyedSet.Contains(Pos)) return true;   // 這次被破壞的格，破裂前是實心
        const EMaterialType M = TW->GetTile(Pos.X, Pos.Y, Pos.Z);
        if (M == EMaterialType::Air) return false;
        const EPhysicsCategory C = FMaterialRegistry::Get(M).Physics;
        return C == EPhysicsCategory::Static || C == EPhysicsCategory::Powder;   // 液體、氣體不遮面
    };
    TArray<FFragment> Frags;
    Solve(Impact, *Form, Tiles, P, Frags);
    LastFragments = Frags.Num();

    // 3) 生成碎塊（每塊各自套用碎片公式；不足最低標準的碎塊直接消失）
    UDroppedItemManager* Drop = W->GetSubsystem<UDroppedItemManager>();
    TMap<uint8, float> BritMul;   // 脆性臨時倍率每材質只取一次（ConsumeBrittlenessMul 會清除紀錄）
    for (uint8 M : Mats) BritMul.Add(M, TW->ConsumeBrittlenessMul((EMaterialType)M));
    for (const FFragment& F : Frags)
    {
        LastNewFaces += F.NewFaceCount;
        if (Drop && Drop->SpawnFragmentDebris(F, *Form, Impact, BritMul.FindRef((uint8)F.Mat))) ++LastSpawned;
    }

    UE_LOG(LogTemp, Log, TEXT("[TerrainImpact] form=%s center=(%d,%d,%d) force=%.1f radius=%d tiles=%d fragments=%d spawned=%d newFaces=%d ms=%.2f"),
        *Impact.FormId.ToString(), Impact.Center.X, Impact.Center.Y, Impact.Center.Z, Impact.Force, RadiusTiles,
        LastTiles, LastFragments, LastSpawned, LastNewFaces, (FPlatformTime::Seconds() - T0) * 1000.0);
    return LastTiles;
}

// ── 地形受擊（動能）─────────────────────────────────────────────────────

int32 UTerrainImpactSubsystem::SubmitKinetic(const FIntVector& Center, const FVector& TileDir, float MassKg, float SpeedUnitsPerSec,
                                             uint32 SourceId, int32 Generation, FName SpecifiedForm, const TCHAR* SourceTag)
{
    UWorld* W = GetWorld();
    const float Now = W ? W->GetTimeSeconds() : 0.f;
    const TerrainHit::FHit H = TerrainHit::KineticToImpact(MassKg, SpeedUnitsPerSec);
    if (!H.bSend)
    {
        SC_DECISION(TerrainDiag, "Kinetic", false, "BelowMinStrength",
                    TEXT("src=%s mass=%.1f speed=%.2f energy=%.0f strength=%.3f"), SourceTag, MassKg, SpeedUnitsPerSec, H.Energy, H.Strength);
        return 0;
    }
    if (const float* Last = LastSendBySource.Find(SourceId))
        if (const char* Why = TerrainHit::CheckCooldown(*Last, Now))
        {
            SC_DECISION(TerrainDiag, "Kinetic", false, "SourceCooldown", TEXT("src=%s id=%u why=%hs"), SourceTag, SourceId, Why);
            return 0;
        }
    if (const char* Why = TerrainHit::CheckBudget(Gate, Now, Generation))
    {
        SC_DECISION(TerrainDiag, "Kinetic", false, "BudgetOrDepth", TEXT("src=%s gen=%d why=%hs"), SourceTag, Generation, Why);
        return 0;
    }
    LastSendBySource.Add(SourceId, Now);
    if (LastSendBySource.Num() > 256)   // 清掉太舊的紀錄
        for (auto It = LastSendBySource.CreateIterator(); It; ++It) if (Now - It.Value() > 5.f) It.RemoveCurrent();

    const bool bAbove = TerrainHit::IsFromAbove(TileDir.X, TileDir.Y, TileDir.Z, 0.f, 1.f, 0.f);
    const FName FormId = SpecifiedForm.IsNone()
        ? (bAbove ? TerrainFracture::FFormRegistry::Crush() : TerrainFracture::FFormRegistry::Impact())
        : SpecifiedForm;

    TerrainFracture::FImpact I;
    I.Center     = Center;
    I.Direction  = TileDir;
    I.Force      = H.Force;
    I.FormId     = FormId;
    I.Generation = Generation;
    const int32 RadiusTiles = TerrainHit::RadiusTiles(H.RadiusUnits, WorldScale::GrainCurrent);
    const int32 N = SubmitVolume(I, RadiusTiles, H.Strength);
    SC_DIAG(TerrainDiag, Info, TEXT("Kinetic src=%s form=%s center=(%d,%d,%d) mass=%.1f speed=%.2f energy=%.0f strength=%.2f force=%.1f radius=%d gen=%d destroyed=%d"),
            SourceTag, *FormId.ToString(), Center.X, Center.Y, Center.Z, MassKg, SpeedUnitsPerSec, H.Energy, H.Strength, H.Force, RadiusTiles, Generation, N);
    return N;
}

int32 UTerrainImpactSubsystem::SubmitFall(const FIntVector& FeetTile, int32 FallTiles, float MassKg, uint32 SourceId, const TCHAR* SourceTag)
{
    if (FallTiles <= 0)
    {
        SC_DECISION(TerrainDiag, "Fall", false, "NoFall", TEXT("src=%s"), SourceTag);
        return 0;
    }
    const float HeightUnits = static_cast<float>(FallTiles) / static_cast<float>(WorldScale::GrainCurrent);
    const float Speed = FMath::Sqrt(2.f * ImpactDamage::GravityUnitsPerSec2 * HeightUnits);   // v＝√(2gh)，格/秒
    return SubmitKinetic(FIntVector(FeetTile.X, FeetTile.Y + 1, FeetTile.Z), FVector(0.f, 1.f, 0.f), MassKg, Speed, SourceId, 0,
                         NAME_None, SourceTag);
}

int32 UTerrainImpactSubsystem::SubmitBodyImpact(const FVector& WorldLocCm, const FVector& VelocityCmPerSec, float MassKg,
                                                uint32 SourceId, int32 Generation, const TCHAR* SourceTag)
{
    UWorld* W = GetWorld();
    AVoxelWorldActor* VW = W ? AVoxelWorldActor::FindInWorld(W) : nullptr;
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    if (!TW)
    {
        SC_DECISION(TerrainDiag, "BodyImpact", false, "NoVoxelWorld", TEXT("src=%s"), SourceTag);
        return 0;
    }
    const float SpeedUnits = VelocityCmPerSec.Size() / WorldScale::GeCm(1.f);   // cm/s → 格/s
    // UE 世界 → tile 座標（X→X、Z→-Y、Y→Z）
    const FVector TileDir(VelocityCmPerSec.X, -VelocityCmPerSec.Z, VelocityCmPerSec.Y);
    // 撞擊點：沿速度方向再前進半格，找到第一個非空氣的 tile；找不到就不送（不是撞到地形）
    const FVector Dir = VelocityCmPerSec.GetSafeNormal();
    FGridPos Hit = WorldScale::WorldToTile(WorldLocCm, VW->WorldHeight);
    bool bFound = false;
    for (int32 Step = 0; Step <= 3 && !bFound; ++Step)
    {
        const FGridPos P = WorldScale::WorldToTile(WorldLocCm + Dir * (WorldScale::TileSizeCm * float(Step)), VW->WorldHeight);
        if (TW->InBounds(P.X, P.Y, P.Z) && TW->GetTile(P.X, P.Y, P.Z) != EMaterialType::Air) { Hit = P; bFound = true; }
    }
    if (!bFound)
    {
        SC_DECISION(TerrainDiag, "BodyImpact", false, "NoSolidAhead", TEXT("src=%s speed=%.2f"), SourceTag, SpeedUnits);
        return 0;
    }
    return SubmitKinetic(FIntVector(Hit.X, Hit.Y, Hit.Z), TileDir, MassKg, SpeedUnits, SourceId, Generation, NAME_None, SourceTag);
}

void UTerrainImpactSubsystem::ProbeBody(FTerrainBodyProbe& Probe, UPrimitiveComponent* Body, float DeltaTime, float MassKg,
                                        uint32 SourceId, int32 Generation, bool bSkip, const TCHAR* SourceTag)
{
    if (!Body || !Body->IsSimulatingPhysics() || DeltaTime <= KINDA_SMALL_NUMBER) { Probe.bHasPrev = false; return; }
    const FVector V = Body->GetPhysicsLinearVelocity();
    const FVector Prev = Probe.PrevVelocityCm;
    const bool bHadPrev = Probe.bHasPrev;
    Probe.PrevVelocityCm = V;
    Probe.bHasPrev = true;
    if (!bHadPrev || bSkip) return;
    const float PrevSpeed = Prev.Size() / WorldScale::GeCm(1.f);   // 格/s
    const float NowSpeed  = V.Size() / WorldScale::GeCm(1.f);
    if (PrevSpeed < 3.f) return;                      // 太慢不算（省掉每幀的微小減速）
    if (NowSpeed > PrevSpeed * 0.5f) return;          // 沒有「突然減速」就不是撞擊
    SubmitBodyImpact(Body->GetComponentLocation(), Prev, MassKg, SourceId, Generation, SourceTag);
}
