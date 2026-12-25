#include "StructureTemplate.h"
#include "MaterialRegistry.h"

namespace
{
    uint32 CellHash(int32 X, int32 Y, int32 Z, uint32 Salt, uint32 Seed)
    {
        uint32 h = (uint32)X * 73856093u ^ (uint32)Y * 19349663u ^ (uint32)Z * 83492791u ^ Salt * 2654435761u ^ Seed;
        h ^= h >> 16; h *= 0x7feb352dU; h ^= h >> 15; h *= 0x846ca68bU; h ^= h >> 16;
        return h;
    }

    bool Inside(const FStampOp& Op, const FStructurePlacement& P, int32 DXi, int32 DYi, int32 DZi)
    {
        const float R  = (float)FMath::Max(1, P.Radius);
        const float HH = (float)FMath::Max(1, P.HalfHeight);
        const float DX = (float)DXi - Op.OffX * R;
        const float DZ = (float)DZi - Op.OffZ * R;
        const float DY = (float)DYi;
        switch (Op.Shape)
        {
        case EStampShape::Ellipsoid:
        case EStampShape::EllipsoidShell:
        {
            const float A = Op.RX * R, B = Op.RY * HH, C = Op.RZ * R;
            if (A <= 0.f || B <= 0.f || C <= 0.f) return false;
            const float S = (DX * DX) / (A * A) + (DY * DY) / (B * B) + (DZ * DZ) / (C * C);
            if (S > 1.f) return false;
            if (Op.Shape == EStampShape::Ellipsoid) return true;
            const float K = FMath::Max(0.f, 1.f - Op.ThickAbs / FMath::Min(A, FMath::Min(B, C)));
            return S >= K * K;
        }
        case EStampShape::Cylinder:
        case EStampShape::Ring:
        {
            if (DY < Op.Y0 * HH || DY > Op.Y1 * HH) return false;
            const float Dist = FMath::Sqrt(DX * DX + DZ * DZ);
            const float Outer = Op.RadFrac * R;
            if (Op.Shape == EStampShape::Cylinder) return Dist <= Outer;
            return Dist <= Outer && Dist >= Outer - Op.ThickAbs;
        }
        case EStampShape::Box:
        {
            const float HX = Op.bFracSize ? Op.HX * R : Op.HX;
            const float HZ = Op.bFracSize ? Op.HZ * R : Op.HZ;
            const float Y0 = Op.Y0 * HH, Y1 = Op.Y1 * HH;
            if (FMath::Abs(DX) > HX || FMath::Abs(DZ) > HZ || DY < Y0 || DY > Y1) return false;
            if (!Op.bHollow) return true;
            return !(FMath::Abs(DX) <= HX - 1.f && FMath::Abs(DZ) <= HZ - 1.f && DY >= Y0 + 1.f && DY <= Y1 - 1.f);
        }
        }
        return false;
    }
}

bool EvalStructureCell(const FStructureTemplate& T, const FStructurePlacement& P, int32 WX, int32 WY, int32 WZ,
                       EMaterialType OriginalMat, uint32 Seed, EMaterialType& OutMat)
{
    const int32 DX = WX - P.Center.X, DY = WY - P.Center.Y, DZ = WZ - P.Center.Z;
    bool bChanged = false;
    EMaterialType Cur = OriginalMat;
    for (const FStampOp& Op : T.Ops)
    {
        if (!Inside(Op, P, DX, DY, DZ)) continue;
        if (Op.Prob < 1.f && (CellHash(WX, WY, WZ, Op.Salt, Seed) % 1000u) >= (uint32)(Op.Prob * 1000.f)) continue;
        if (Op.When == EStampWhen::OnlyOverAir && Cur != EMaterialType::Air) continue;
        if (Op.When == EStampWhen::OnlyOverSolid)
        {
            const EPhysicsCategory Ph = FMaterialRegistry::GetPhysics((uint8)Cur);
            if (Ph != EPhysicsCategory::Static && Ph != EPhysicsCategory::Powder) continue;
        }
        Cur = Op.Mat;
        bChanged = true;
    }
    if (bChanged) OutMat = Cur;
    return bChanged;
}

// ── 預設模板（第一批：只用現有材質；世界觀相關的之後會調整）──────────────────
TArray<FStructureTemplate> FStructureTemplateRegistry::BuildDefaultTemplates()
{
    using M = EMaterialType;
    TArray<FStructureTemplate> Out;
    auto Op = [](EStampShape Shape, M Mat) { FStampOp O; O.Shape = Shape; O.Mat = Mat; return O; };

    {   // 岩漿湖：橢球空腔、下層熔岩、洞壁黑曜石殼、湖心島（石＋少量金與硫磺）
        FStructureTemplate T; T.Id = "LavaLake";
        FStampOp Cavity = Op(EStampShape::Ellipsoid, M::Air);                                  T.Ops.Add(Cavity);
        FStampOp Shell  = Op(EStampShape::EllipsoidShell, M::Obsidian); Shell.When = EStampWhen::OnlyOverSolid; Shell.ThickAbs = 2.f; T.Ops.Add(Shell);
        FStampOp Lava   = Op(EStampShape::Cylinder, M::Lava); Lava.When = EStampWhen::OnlyOverAir; Lava.RadFrac = 0.95f; Lava.Y0 = 0.25f; Lava.Y1 = 1.f; T.Ops.Add(Lava);
        FStampOp Isle   = Op(EStampShape::Cylinder, M::Stone_Cobble); Isle.RadFrac = 0.16f; Isle.Y0 = 0.05f; Isle.Y1 = 1.f; T.Ops.Add(Isle);
        FStampOp Gold   = Op(EStampShape::Cylinder, M::Ore_Gold); Gold.When = EStampWhen::OnlyOverSolid; Gold.RadFrac = 0.16f; Gold.Y0 = 0.05f; Gold.Y1 = 0.3f; Gold.Prob = 0.18f; Gold.Salt = 1; T.Ops.Add(Gold);
        FStampOp Sulf   = Op(EStampShape::Cylinder, M::Ore_Sulfur); Sulf.When = EStampWhen::OnlyOverSolid; Sulf.RadFrac = 0.16f; Sulf.Y0 = 0.05f; Sulf.Y1 = 0.3f; Sulf.Prob = 0.18f; Sulf.Salt = 2; T.Ops.Add(Sulf);
        Out.Add(MoveTemp(T));
    }
    {   // 礦脈大洞：大空腔、洞壁高密度礦、兩根支撐柱
        FStructureTemplate T; T.Id = "OreCavern";
        T.Ops.Add(Op(EStampShape::Ellipsoid, M::Air));
        struct FOre { M Mat; float Prob; uint32 Salt; };
        const FOre Ores[] = { {M::Ore_Coal, 0.10f, 11}, {M::Ore_Copper, 0.09f, 12}, {M::Ore_Iron, 0.09f, 13}, {M::Ore_Tin, 0.06f, 14}, {M::Ore_Lead, 0.05f, 15}, {M::Ore_Silver, 0.04f, 16} };
        for (const FOre& R : Ores)
        {
            FStampOp O = Op(EStampShape::EllipsoidShell, R.Mat); O.When = EStampWhen::OnlyOverSolid; O.ThickAbs = 3.f; O.Prob = R.Prob; O.Salt = R.Salt; T.Ops.Add(O);
        }
        for (int32 s = -1; s <= 1; s += 2)
        {
            FStampOp P = Op(EStampShape::Cylinder, M::Stone_Cobble); P.OffX = 0.35f * s; P.OffZ = 0.25f * s; P.RadFrac = 0.06f; P.Y0 = -1.f; P.Y1 = 1.f; T.Ops.Add(P);
        }
        Out.Add(MoveTemp(T));
    }
    {   // 哥布林據點（世界觀相關，布景）：洞穴＋地板、木柵環、三間木屋、營火（火把）
        FStructureTemplate T; T.Id = "GoblinStronghold";
        FStampOp Cave = Op(EStampShape::Ellipsoid, M::Air); Cave.RY = 0.75f; T.Ops.Add(Cave);
        FStampOp Floor = Op(EStampShape::Cylinder, M::Dirt_Dry); Floor.When = EStampWhen::OnlyOverSolid; Floor.RadFrac = 1.f; Floor.Y0 = 0.72f; Floor.Y1 = 0.80f; T.Ops.Add(Floor);
        FStampOp Fence = Op(EStampShape::Ring, M::Wood); Fence.When = EStampWhen::OnlyOverAir; Fence.RadFrac = 0.72f; Fence.ThickAbs = 1.f; Fence.Y0 = 0.15f; Fence.Y1 = 0.72f; T.Ops.Add(Fence);
        const float HutOff[3][2] = { {0.30f, 0.10f}, {-0.30f, 0.25f}, {0.05f, -0.40f} };
        for (int32 i = 0; i < 3; ++i)
        {
            FStampOp H = Op(EStampShape::Box, M::Wood); H.When = EStampWhen::OnlyOverAir; H.bHollow = true; H.OffX = HutOff[i][0]; H.OffZ = HutOff[i][1];
            H.HX = 5.f; H.HZ = 4.f; H.Y0 = 0.30f; H.Y1 = 0.72f; T.Ops.Add(H);
        }
        FStampOp Fire = Op(EStampShape::Box, M::Torch); Fire.When = EStampWhen::OnlyOverAir; Fire.HX = 1.f; Fire.HZ = 1.f; Fire.Y0 = 0.62f; Fire.Y1 = 0.70f; T.Ops.Add(Fire);
        Out.Add(MoveTemp(T));
    }
    {   // 城邦（世界觀相關，布景；v1 材質固定，之後依群系換）：整平、城牆與四門、十字街、八間民宅、水井
        FStructureTemplate T; T.Id = "CityState";
        FStampOp Clear = Op(EStampShape::Cylinder, M::Air); Clear.When = EStampWhen::OnlyOverSolid; Clear.RadFrac = 1.f; Clear.Y0 = -1.f; Clear.Y1 = -0.04f; T.Ops.Add(Clear);
        FStampOp Ground = Op(EStampShape::Cylinder, M::Dirt_Dry); Ground.RadFrac = 1.f; Ground.Y0 = 0.f; Ground.Y1 = 0.16f; T.Ops.Add(Ground);
        FStampOp Wall = Op(EStampShape::Ring, M::Stone_Cobble); Wall.RadFrac = 1.f; Wall.ThickAbs = 4.f; Wall.Y0 = -1.f; Wall.Y1 = 0.f; T.Ops.Add(Wall);
        // 街道（十字，寬 12）
        FStampOp RoadX = Op(EStampShape::Box, M::Brick); RoadX.bFracSize = true; RoadX.HX = 0.98f; RoadX.HZ = 0.05f; RoadX.Y0 = 0.f; RoadX.Y1 = 0.f; T.Ops.Add(RoadX);
        FStampOp RoadZ = Op(EStampShape::Box, M::Brick); RoadZ.bFracSize = true; RoadZ.HX = 0.05f; RoadZ.HZ = 0.98f; RoadZ.Y0 = 0.f; RoadZ.Y1 = 0.f; T.Ops.Add(RoadZ);
        // 四座城門（挖開牆，寬 16、高 12）
        for (int32 k = 0; k < 4; ++k)
        {
            FStampOp G = Op(EStampShape::Box, M::Air);
            const bool bX = (k % 2 == 0); const float Sg = (k < 2) ? 1.f : -1.f;
            G.OffX = bX ? Sg * 0.99f : 0.f; G.OffZ = bX ? 0.f : Sg * 0.99f;
            G.HX = bX ? 6.f : 8.f; G.HZ = bX ? 8.f : 6.f; G.Y0 = -0.5f; G.Y1 = -0.04f; T.Ops.Add(G);
            FStampOp Road = Op(EStampShape::Box, M::Brick); Road.OffX = G.OffX; Road.OffZ = G.OffZ; Road.HX = G.HX; Road.HZ = G.HZ; Road.Y0 = 0.f; Road.Y1 = 0.f; T.Ops.Add(Road);
        }
        // 八間民宅
        const float House[8][2] = { {0.3f,0.3f},{-0.3f,0.3f},{0.3f,-0.3f},{-0.3f,-0.3f},{0.6f,0.3f},{-0.6f,0.3f},{0.6f,-0.3f},{-0.6f,-0.3f} };
        for (int32 i = 0; i < 8; ++i)
        {
            FStampOp H = Op(EStampShape::Box, M::Wood); H.bHollow = true; H.OffX = House[i][0]; H.OffZ = House[i][1];
            H.HX = 6.f; H.HZ = 5.f; H.Y0 = -0.45f; H.Y1 = 0.f; T.Ops.Add(H);
            FStampOp Door = Op(EStampShape::Box, M::Air); Door.OffX = House[i][0]; Door.OffZ = House[i][1]; Door.HX = 1.f; Door.HZ = 6.f; Door.Y0 = -0.17f; Door.Y1 = -0.04f; T.Ops.Add(Door);
        }
        // 水井（石環＋靜水）
        FStampOp WellR = Op(EStampShape::Cylinder, M::Stone_Cobble); WellR.OffX = 0.12f; WellR.OffZ = 0.12f; WellR.RadFrac = 0.04f; WellR.Y0 = -0.1f; WellR.Y1 = 0.16f; T.Ops.Add(WellR);
        FStampOp WellW = Op(EStampShape::Cylinder, M::Water_Still); WellW.OffX = 0.12f; WellW.OffZ = 0.12f; WellW.RadFrac = 0.03f; WellW.Y0 = 0.f; WellW.Y1 = 0.16f; T.Ops.Add(WellW);
        Out.Add(MoveTemp(T));
    }
    return Out;
}

const FStructureTemplate* FStructureTemplateRegistry::Find(FName TemplateId)
{
    static const TArray<FStructureTemplate> All = BuildDefaultTemplates();
    for (const FStructureTemplate& T : All) if (T.Id == TemplateId) return &T;
    return nullptr;
}
