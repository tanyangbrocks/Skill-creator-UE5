#include "UTerrainImpactSubsystem.h"
#include "UDroppedItemManager.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "MaterialRegistry.h"
#include "HAL/PlatformTime.h"
#include "DiagLog.h"

UTerrainImpactSubsystem* UTerrainImpactSubsystem::Get(UWorld* World)
{
    return World ? World->GetSubsystem<UTerrainImpactSubsystem>() : nullptr;
}

int32 UTerrainImpactSubsystem::SubmitVolume(TerrainFracture::FImpact Impact, int32 RadiusTiles, float Strength)
{
    using namespace TerrainFracture;
    LastTiles = LastFragments = LastSpawned = LastNewFaces = 0;
    SC_DIAG(TerrainDiag, Info, TEXT("SubmitVolume 可破壞=%d 中心=(%d,%d,%d) 半徑=%d 強度=%.1f 力道=%.1f 形式=%s"),
        Impact.bDestroyTerrain ? 1 : 0, Impact.Center.X, Impact.Center.Y, Impact.Center.Z, RadiusTiles, Strength, Impact.Force, *Impact.FormId.ToString());
    if (!Impact.bDestroyTerrain || RadiusTiles <= 0) { SC_DIAG(TerrainDiag, Info, TEXT("SubmitVolume 提早結束：bDestroyTerrain=%d 半徑=%d"), Impact.bDestroyTerrain ? 1 : 0, RadiusTiles); return 0; }
    UWorld* W = GetWorld();
    AVoxelWorldActor* VW = W ? AVoxelWorldActor::FindInWorld(W) : nullptr;
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    if (!TW) { SC_DIAG(TerrainDiag, Info, TEXT("SubmitVolume 提早結束：找不到 TileWorld（VW=%d）"), VW ? 1 : 0); return 0; }
    const double T0 = FPlatformTime::Seconds();

    const FFormDef* Form = FFormRegistry::Find(Impact.FormId);
    if (!Form) Form = FFormRegistry::Find(FFormRegistry::Explosion());
    if (Impact.Seed == 0) Impact.Seed = HashCombine(GetTypeHash(Impact.Center), ++EventCounter);

    // 1) 解析：球形體積＋抗爆門檻（沿用 FTileWorld3D::Explode；傳 OutDestroyed 時它不再發舊的聚合回呼）
    TArray<TPair<FIntVector, EMaterialType>> Destroyed;
    TW->Explode(Impact.Center.X, Impact.Center.Y, Impact.Center.Z, RadiusTiles, 1.f, Strength, &Destroyed);
    LastTiles = Destroyed.Num();
    if (Destroyed.Num() == 0)
    {
        // 半徑內有哪些非空氣材質、各自抗爆值（強度不夠會被保留）；用來分辨「範圍內沒東西」與「被抗爆門檻擋住」
        TMap<uint8, int32> Cnt;
        for (int32 dx = -RadiusTiles; dx <= RadiusTiles; ++dx) for (int32 dy = -RadiusTiles; dy <= RadiusTiles; ++dy) for (int32 dz = -RadiusTiles; dz <= RadiusTiles; ++dz)
            if (dx*dx + dy*dy + dz*dz <= RadiusTiles*RadiusTiles)
            {
                const EMaterialType Mt = TW->GetTile(Impact.Center.X + dx, Impact.Center.Y + dy, Impact.Center.Z + dz);
                if (Mt != EMaterialType::Air) ++Cnt.FindOrAdd((uint8)Mt);
            }
        FString Mats;
        for (const TPair<uint8, int32>& C : Cnt) Mats += FString::Printf(TEXT("%s×%d(抗爆%.1f) "), *UEnum::GetValueAsString((EMaterialType)C.Key), C.Value, FMaterialRegistry::Get((EMaterialType)C.Key).BlastResistance);
        SC_DIAG(TerrainDiag, Info, TEXT("SubmitVolume 沒有破壞任何格：強度=%.1f 半徑內非空氣材質=%s"), Strength, Mats.IsEmpty() ? TEXT("（全是空氣）") : *Mats);
        return 0;
    }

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
        if (DestroyedSet.Contains(Pos)) { SC_DECISION_CHANGE(BlastExit, "UTerrainImpactSubsystem::SubmitVolume", false, "DestroyedSet_Contains_Pos", TEXT("")); return true; }
        const EMaterialType M = TW->GetTile(Pos.X, Pos.Y, Pos.Z);
        if (M == EMaterialType::Air) { SC_DECISION_CHANGE(BlastExit, "UTerrainImpactSubsystem::SubmitVolume", false, "M_EMaterialType_Air", TEXT("")); return false; }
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

    SC_DIAG(TerrainImpact, Info, TEXT("form=%s center=(%d,%d,%d) force=%.1f radius=%d tiles=%d fragments=%d spawned=%d newFaces=%d ms=%.2f"),
        *Impact.FormId.ToString(), Impact.Center.X, Impact.Center.Y, Impact.Center.Z, Impact.Force, RadiusTiles,
        LastTiles, LastFragments, LastSpawned, LastNewFaces, (FPlatformTime::Seconds() - T0) * 1000.0);
    return LastTiles;
}
