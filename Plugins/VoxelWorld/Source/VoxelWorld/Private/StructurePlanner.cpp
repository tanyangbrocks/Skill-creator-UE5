#include "StructurePlanner.h"
#include "DiagLog.h"
#include "BiomeRegistry.h"

// ── 雜湊（座標＋種子 → 固定亂數；無共用可變狀態，thread-safe）──
static uint32 Mix32(uint32 h)
{
    h ^= h >> 16; h *= 0x7feb352dU;
    h ^= h >> 15; h *= 0x846ca68bU;
    h ^= h >> 16;
    return h;
}

uint32 FStructurePlanner::Hash(uint32 A, uint32 B, uint32 C, uint32 D, uint32 E)
{
    uint32 h = Mix32(A + 0x9E3779B9u);
    h = Mix32(h ^ (B + 0x85EBCA6Bu));
    h = Mix32(h ^ (C + 0xC2B2AE35u));
    h = Mix32(h ^ (D + 0x27D4EB2Fu));
    h = Mix32(h ^ (E + 0x165667B1u));
    return h;
}

FStructurePlanner::FStructurePlanner(const TArray<FStructureDef>& InDefs, int32 InSeed, int32 InWorldHeight, FIntPoint InSpawnXZ)
    : Defs(InDefs), Seed(InSeed), WorldHeight(InWorldHeight), SpawnXZ(InSpawnXZ), Noise(InSeed, InWorldHeight, InSpawnXZ)
{
    FBiomeRegistry::Initialize();
    Defs.StableSort([](const FStructureDef& A, const FStructureDef& B) { return A.Priority < B.Priority; });
}

FIntPoint FStructurePlanner::RegionOf(int32 WX, int32 WZ)
{
    return FIntPoint(FloorDiv(WX, RegionSize), FloorDiv(WZ, RegionSize));
}

int32 FStructurePlanner::FindDefIndex(FName Id) const
{
    for (int32 i = 0; i < Defs.Num(); ++i) if (Defs[i].Id == Id) return i;
    return INDEX_NONE;
}

FName FStructurePlanner::MakeStructureId(const FStructureDef& D, int32 UX, int32 UZ) const
{
    return FName(*FString::Printf(TEXT("%s_%d_%d"), *D.Id.ToString(), UX, UZ));
}

// ── ① 硬條件 ────────────────────────────────────────────────────────────
bool FStructurePlanner::Eligible(const FStructureDef& D, int32 CX, int32 CZ, int32 Radius, bool bRelax, int32& OutCenterY, float DepthFrac) const
{
    if (D.SpawnProtectRadius > 0)
    {
        const int64 DX = (int64)CX - SpawnXZ.X, DZ = (int64)CZ - SpawnXZ.Y;
        if (DX * DX + DZ * DZ < (int64)D.SpawnProtectRadius * D.SpawnProtectRadius) { SC_EXIT(VoxelExit, "FStructurePlanner::Eligible", "DX_DX_DZ_DZ_int64_D_SpawnProtectRadius_D_SpawnProtectRad"); return false; }
    }
    if (!D.BiomeIds.IsEmpty())
    {
        const FBiomeDef& B = FBiomeRegistry::QueryAt(Noise, CX, CZ);
        bool bMatch = false;
        for (const FName& Id : D.BiomeIds)
        {
            // "FloatingIsle" 不是地表群系，是「浮空碎島群範圍」標籤（FWorldNoise::IsSkyZone）
            if (Id == FName("FloatingIsle") ? Noise.IsSkyZone(CX, CZ) : (B.BiomeId == Id)) { SC_EXIT(VoxelExit, "FStructurePlanner::Eligible", "Id_FName_FloatingIsle_Noise_IsSkyZone_CX_CZ_B_BiomeId_Id"); bMatch = true; break; }
        }
        if (!bMatch) { SC_EXIT(VoxelExit, "FStructurePlanner::Eligible", "bMatch"); return false; }
    }
    const int32 Surf = Noise.SeabedY(CX, CZ);       // 有海洋時是海床；陸地＝自然地表
    switch (D.Layer)
    {
    case EStructureLayer::Surface:
    {
        OutCenterY = Surf;
        if (D.MaxHeightDelta > 0)
        {
            const int32 Limit = D.MaxHeightDelta * (bRelax ? FMath::Max(1, D.GuaranteeRelaxFactor) : 1);
            int32 Lo = Surf, Hi = Surf;
            for (int32 Ring = 1; Ring <= 2; ++Ring)
            {
                const int32 R = Radius * Ring / 2;
                for (int32 k = 0; k < 8; ++k)
                {
                    const float Ang = k * (PI / 4.f);
                    const int32 Y = Noise.SurfaceY(CX + FMath::RoundToInt(FMath::Cos(Ang) * R), CZ + FMath::RoundToInt(FMath::Sin(Ang) * R));
                    Lo = FMath::Min(Lo, Y); Hi = FMath::Max(Hi, Y);
                }
            }
            if (Hi - Lo > Limit) { SC_EXIT(VoxelExit, "FStructurePlanner::Eligible", "Hi_Lo_Limit"); return false; }
        }
        return true;
    }
    case EStructureLayer::Underground:
    {
        const int32 YMin = (int32)(WorldHeight * D.DepthMin), YMax = (int32)(WorldHeight * D.DepthMax);
        int32 Y = YMin + (int32)((YMax - YMin) * DepthFrac);
        const int32 LowerBound = Surf + D.HalfHeight + 6;      // 空腔一定在自然地表以下
        if (Y < LowerBound) Y = LowerBound;
        if (Y > YMax || Y + D.HalfHeight > WorldHeight - 3) { SC_EXIT(VoxelExit, "FStructurePlanner::Eligible", "Y_YMax_Y_D_HalfHeight_WorldHeight_3"); return false; }
        OutCenterY = Y;
        return true;
    }
    case EStructureLayer::Sky:
    {
        // 站在浮空碎島頂：島中心要夠厚（遮罩 > 0.55），占地周圍一圈也要是島（> 0.35）
        if (!Noise.IsIsland(CX, CZ, 0.55f)) { SC_EXIT(VoxelExit, "FStructurePlanner::Eligible", "Noise_IsIsland_CX_CZ_0_55f"); return false; }
        for (int32 k = 0; k < 8; ++k)
        {
            const float Ang = k * (PI / 4.f);
            if (!Noise.IsIsland(CX + FMath::RoundToInt(FMath::Cos(Ang) * Radius), CZ + FMath::RoundToInt(FMath::Sin(Ang) * Radius), 0.35f)) { SC_EXIT(VoxelExit, "FStructurePlanner::Eligible", "Noise_IsIsland_CX_FMath_RoundToInt_FMath_Cos_Ang_Radius_"); return false; }
        }
        OutCenterY = Noise.IslandTopY();
        return true;
    }
    case EStructureLayer::Seabed:
        if (Noise.WaterDepth(CX, CZ) < FMath::Max(1, D.MinWaterDepth)) { SC_EXIT(VoxelExit, "FStructurePlanner::Eligible", "Noise_WaterDepth_CX_CZ_FMath_Max_1_D_MinWaterDepth"); return false; }
        OutCenterY = Surf;                                           // 海床表面
        return true;
    }
    return false;
}

// ── ⑤ 跨類距離與占地不重疊（只對「優先序比自己高」的定義）──────────────────
bool FStructurePlanner::ConflictsWithHigher(int32 DefIndex, const FIntVector& C, int32 Radius, int32 HalfH) const
{
    const FStructureDef& D = Defs[DefIndex];
    for (int32 j = 0; j < DefIndex; ++j)
    {
        const FStructureDef& O = Defs[j];
        int32 CrossCells = 0;
        for (const FStructureCrossDistance& X : D.CrossDistances) if (X.OtherId == O.Id) CrossCells = FMath::Max(CrossCells, X.Cells);
        for (const FStructureCrossDistance& X : O.CrossDistances) if (X.OtherId == D.Id) CrossCells = FMath::Max(CrossCells, X.Cells);
        const int32 Required = CrossCells * CellSize;
        const int32 Reach = FMath::Max(Required, Radius + O.RadiusMax + 8);
        const FIntPoint R0 = RegionOf(C.X - Reach, C.Z - Reach), R1 = RegionOf(C.X + Reach, C.Z + Reach);
        for (int32 rz = R0.Y; rz <= R1.Y; ++rz)
        for (int32 rx = R0.X; rx <= R1.X; ++rx)
        {
            const TSharedPtr<FRegionResult> Res = GetResult(j, FIntPoint(rx, rz));
            for (const FStructurePlacement& P : Res->Placements)
            {
                const double DX = (double)C.X - P.Center.X, DZ = (double)C.Z - P.Center.Z;
                const double Dist = FMath::Sqrt(DX * DX + DZ * DZ);
                if (Dist < Required) { SC_EXIT(VoxelExit, "FStructurePlanner::ConflictsWithHigher", "Dist_Required"); return true; }
                if (D.Layer == O.Layer)
                {
                    if (D.Layer == EStructureLayer::Underground && FMath::Abs(C.Y - P.Center.Y) >= HalfH + P.HalfHeight + 4) { SC_EXIT(VoxelExit, "FStructurePlanner::ConflictsWithHigher", "D_Layer_EStructureLayer_Underground_FMath_Abs_C_Y_P_Cent"); continue; }
                    if (Dist < Radius + P.Radius + 8) { SC_EXIT(VoxelExit, "FStructurePlanner::ConflictsWithHigher", "Dist_Radius_P_Radius_8"); return true; }
                }
            }
        }
    }
    return false;
}

// ── ②③ 單元：抖動位置＋擲機率 ────────────────────────────────────────────
bool FStructurePlanner::PlaceUnit(int32 DefIndex, int32 UX, int32 UZ, bool bRelax, FCand& Out) const
{
    const FStructureDef& D = Defs[DefIndex];
    const int32 U = D.SpacingCells * CellSize;
    const int32 Margin = U / 4;
    const uint32 Span = (uint32)FMath::Max(1, U / 2);
    const uint32 Type = GetTypeHash(D.Id);
    for (int32 A = 0; A < MaxAttempts; ++A)
    {
        const uint32 H = Hash((uint32)Seed, Type, (uint32)UX, (uint32)UZ, (uint32)A);
        const int32 CX = UX * U + Margin + (int32)(Hash(H, 1, 0, 0, 0) % Span);
        const int32 CZ = UZ * U + Margin + (int32)(Hash(H, 2, 0, 0, 0) % Span);
        const int32 Radius = D.RadiusMin + (int32)(Hash(H, 3, 0, 0, 0) % (uint32)(D.RadiusMax - D.RadiusMin + 1));
        const float DepthFrac = (Hash(H, 4, 0, 0, 0) % 1000) / 1000.f;
        int32 CY = 0;
        if (!Eligible(D, CX, CZ, Radius, bRelax, CY, DepthFrac)) { SC_EXIT(VoxelExit, "FStructurePlanner::PlaceUnit", "Eligible_D_CX_CZ_Radius_bRelax_CY_DepthFrac"); continue; }
        if (ConflictsWithHigher(DefIndex, FIntVector(CX, CY, CZ), Radius, D.HalfHeight)) { SC_EXIT(VoxelExit, "FStructurePlanner::PlaceUnit", "ConflictsWithHigher_DefIndex_FIntVector_CX_CY_CZ_Radius_"); continue; }

        const uint32 UH = Hash((uint32)Seed, Type, (uint32)UX, (uint32)UZ, 777u);   // 不隨嘗試次數變：取捨用的固定優先值
        Out.UX = UX; Out.UZ = UZ;
        Out.Center = FIntVector(CX, CY, CZ);
        Out.Radius = Radius;
        Out.Key = UH;
        Out.bRolled = D.UnitProb >= 1.f || ((Hash(UH, 6, 0, 0, 0) % 10000) / 10000.f) < D.UnitProb;
        Out.bForced = false;
        return true;
    }
    return false;
}

// ── 出生點保證：出生點半徑內「最近的合格單元」固定放一座 ──────────────────────
TOptional<FStructurePlanner::FCand> FStructurePlanner::GetGuaranteed(int32 DefIndex) const
{
    {
        FScopeLock L(&Lock);
        if (const TSharedPtr<TOptional<FCand>>* Found = GuaranteeCache.Find(DefIndex)) { SC_EXIT(VoxelExit, "FStructurePlanner::GetGuaranteed", "const_TSharedPtr_TOptional_FCand_Found_GuaranteeCache_Fi"); return **Found; }
    }
    const FStructureDef& D = Defs[DefIndex];
    TOptional<FCand> Best;
    if (D.SpawnGuaranteeRadius > 0)
    {
        const int32 U = D.SpacingCells * CellSize;
        const int32 R = D.SpawnGuaranteeRadius;
        for (int32 Pass = 0; Pass < 2 && !Best.IsSet(); ++Pass)
        {
            const bool bRelax = (Pass == 1);
            if (bRelax && D.GuaranteeRelaxFactor <= 1) { SC_EXIT(VoxelExit, "FStructurePlanner::GetGuaranteed", "bRelax_D_GuaranteeRelaxFactor_1"); break; }
            double BestDist = DBL_MAX;
            for (int32 UZ = FloorDiv(SpawnXZ.Y - R, U); UZ <= FloorDiv(SpawnXZ.Y + R, U); ++UZ)
            for (int32 UX = FloorDiv(SpawnXZ.X - R, U); UX <= FloorDiv(SpawnXZ.X + R, U); ++UX)
            {
                FCand C;
                if (!PlaceUnit(DefIndex, UX, UZ, bRelax, C)) { SC_EXIT(VoxelExit, "FStructurePlanner::GetGuaranteed", "PlaceUnit_DefIndex_UX_UZ_bRelax_C"); continue; }
                const double DX = (double)C.Center.X - SpawnXZ.X, DZ = (double)C.Center.Z - SpawnXZ.Y;
                const double Dist = FMath::Sqrt(DX * DX + DZ * DZ);
                if (Dist <= R && Dist < BestDist) { BestDist = Dist; C.bForced = true; C.bRolled = true; Best = C; }
            }
        }
    }
    FScopeLock L(&Lock);
    GuaranteeCache.Add(DefIndex, MakeShared<TOptional<FCand>>(Best));
    return Best;
}

// ── ④ 區域：夾上下限 ──────────────────────────────────────────────────────
TSharedPtr<FStructurePlanner::FRegionResult> FStructurePlanner::Compute(int32 DefIndex, FIntPoint Region) const
{
    const FStructureDef& D = Defs[DefIndex];
    const int32 U = D.SpacingCells * CellSize;
    const int32 X0 = Region.X * RegionSize, Z0 = Region.Y * RegionSize;
    const int32 X1 = X0 + RegionSize,       Z1 = Z0 + RegionSize;

    TOptional<FCand> G;
    if (D.SpawnGuaranteeRadius > 0) G = GetGuaranteed(DefIndex);

    TArray<FCand> Cands;
    for (int32 UZ = FloorDiv(Z0 - U, U); UZ <= FloorDiv(Z1 + U, U); ++UZ)
    for (int32 UX = FloorDiv(X0 - U, U); UX <= FloorDiv(X1 + U, U); ++UX)
    {
        FCand C;
        if (G.IsSet() && G->UX == UX && G->UZ == UZ) C = *G;
        else if (!PlaceUnit(DefIndex, UX, UZ, false, C)) { SC_EXIT(VoxelExit, "FStructurePlanner::Compute", "PlaceUnit_DefIndex_UX_UZ_false_C"); continue; }
        if (C.Center.X < X0 || C.Center.X >= X1 || C.Center.Z < Z0 || C.Center.Z >= Z1) { SC_EXIT(VoxelExit, "FStructurePlanner::Compute", "C_Center_X_X0_C_Center_X_X1_C_Center_Z_Z0_C_Center_Z_Z1"); continue; }
        Cands.Add(C);
    }

    TSharedRef<FRegionResult> Res = MakeShared<FRegionResult>();
    Res->Diag.Eligible = Cands.Num();

    // 目前被選中的（擲中或強制）
    int32 Chosen = 0;
    for (const FCand& C : Cands) if (C.bRolled || C.bForced) ++Chosen;
    Res->Diag.Rolled = Chosen;

    // 超過上限：拿掉優先值最大的（強制的不拿）
    while (Chosen > D.RegionMax)
    {
        int32 Worst = INDEX_NONE;
        for (int32 i = 0; i < Cands.Num(); ++i)
            if (Cands[i].bRolled && !Cands[i].bForced && (Worst == INDEX_NONE || Cands[i].Key > Cands[Worst].Key)) Worst = i;
        if (Worst == INDEX_NONE) { SC_EXIT(VoxelExit, "FStructurePlanner::Compute", "Worst_INDEX_NONE"); break; }
        Cands[Worst].bRolled = false;
        --Chosen;
    }
    // 不足下限（只在合格單元數夠時）：從沒擲中的挑優先值最小的補上
    if (Chosen < D.RegionMin && Cands.Num() >= D.MinEligibleForMin)
    {
        while (Chosen < D.RegionMin)
        {
            int32 Best = INDEX_NONE;
            for (int32 i = 0; i < Cands.Num(); ++i)
                if (!Cands[i].bRolled && !Cands[i].bForced && (Best == INDEX_NONE || Cands[i].Key < Cands[Best].Key)) Best = i;
            if (Best == INDEX_NONE) { SC_EXIT(VoxelExit, "FStructurePlanner::Compute", "Best_INDEX_NONE"); break; }
            Cands[Best].bRolled = true;
            ++Chosen;
        }
    }

    Cands.Sort([](const FCand& A, const FCand& B) { return A.Key < B.Key; });
    for (const FCand& C : Cands)
    {
        if (!C.bRolled && !C.bForced) { SC_EXIT(VoxelExit, "FStructurePlanner::Compute", "C_bRolled_C_bForced"); continue; }
        FStructurePlacement P;
        P.DefId = D.Id;
        P.StructureId = MakeStructureId(D, C.UX, C.UZ);
        P.Center = C.Center;
        P.Radius = C.Radius;
        P.HalfHeight = D.HalfHeight;
        P.SortKey = C.Key;
        P.bForced = C.bForced;
        Res->Placements.Add(P);
    }
    Res->Diag.Final = Res->Placements.Num();
    return Res;
}

TSharedPtr<FStructurePlanner::FRegionResult> FStructurePlanner::GetResult(int32 DefIndex, FIntPoint Region) const
{
    const FIntVector Key(DefIndex, Region.X, Region.Y);
    {
        FScopeLock L(&Lock);
        if (const TSharedPtr<FRegionResult>* Found = Cache.Find(Key)) { SC_EXIT(VoxelExit, "FStructurePlanner::GetResult", "const_TSharedPtr_FRegionResult_Found_Cache_Find_Key"); return *Found; }
    }
    TSharedPtr<FRegionResult> Res = Compute(DefIndex, Region);   // 不持鎖計算（遞迴會再取鎖）；競爭時重複計算結果相同
    FScopeLock L(&Lock);
    Cache.Add(Key, Res);
    return Res;
}

TArray<FStructurePlacement> FStructurePlanner::PlanRegionForDef(int32 DefIndex, FIntPoint Region, FDiag* OutDiag) const
{
    if (!Defs.IsValidIndex(DefIndex)) { SC_EXIT(VoxelExit, "FStructurePlanner::PlanRegionForDef", "Defs_IsValidIndex_DefIndex"); return {}; }
    const TSharedPtr<FRegionResult> R = GetResult(DefIndex, Region);
    if (OutDiag) *OutDiag = R->Diag;
    return R->Placements;
}

TArray<FStructurePlacement> FStructurePlanner::PlanRegion(FIntPoint Region) const
{
    TArray<FStructurePlacement> Out;
    for (int32 i = 0; i < Defs.Num(); ++i) Out.Append(PlanRegionForDef(i, Region));
    return Out;
}

TArray<FStructurePlacement> FStructurePlanner::PlacementsNear(int32 WX, int32 WZ, int32 Radius) const
{
    TArray<FStructurePlacement> Out;
    int32 MaxR = 0;
    for (const FStructureDef& D : Defs) MaxR = FMath::Max(MaxR, D.RadiusMax);
    const int32 Reach = Radius + MaxR + 8;
    const FIntPoint R0 = RegionOf(WX - Reach, WZ - Reach), R1 = RegionOf(WX + Reach, WZ + Reach);
    for (int32 rz = R0.Y; rz <= R1.Y; ++rz)
    for (int32 rx = R0.X; rx <= R1.X; ++rx)
    for (const FStructurePlacement& P : PlanRegion(FIntPoint(rx, rz)))
    {
        const double DX = (double)WX - P.Center.X, DZ = (double)WZ - P.Center.Z;
        if (FMath::Sqrt(DX * DX + DZ * DZ) <= Radius + P.Radius) Out.Add(P);
    }
    return Out;
}

bool FStructurePlanner::IsInsideSurfaceStructure(int32 WX, int32 WZ, int32 Margin) const
{
    for (const FStructurePlacement& P : PlacementsNear(WX, WZ, Margin))
    {
        const int32 Idx = FindDefIndex(P.DefId);
        if (Idx != INDEX_NONE && (Defs[Idx].Layer == EStructureLayer::Surface || Defs[Idx].Layer == EStructureLayer::Sky)) { SC_EXIT(VoxelExit, "FStructurePlanner::IsInsideSurfaceStructure", "Idx_INDEX_NONE_Defs_Idx_Layer_EStructureLayer_Surface_De"); return true; }
    }
    return false;
}
