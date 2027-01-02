#include "StructureTemplate.h"
#include "DiagLog.h"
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
        const float K = StructureScale::Linear;   // 占地內的「絕對尺寸」（牆厚、門寬、屋寬…）跟著結構整體放大
        const float R  = (float)FMath::Max(1, P.Radius);
        const float HH = (float)FMath::Max(1, P.HalfHeight);
        const float DX = (float)DXi - Op.OffX * R;
        const float DZ = (float)DZi - Op.OffZ * R;
        const float DY = (float)DYi;
        const float DYe = DY - Op.OffY * HH;   // 橢球用的垂直座標（含偏移）
        switch (Op.Shape)
        {
        case EStampShape::Ellipsoid:
        case EStampShape::EllipsoidShell:
        {
            const float A = Op.RX * R, B = Op.RY * HH, C = Op.RZ * R;
            if (A <= 0.f || B <= 0.f || C <= 0.f) { SC_EXIT(VoxelExit, "檔案", "A_0_f_B_0_f_C_0_f"); return false; }
            const float S = (DX * DX) / (A * A) + (DYe * DYe) / (B * B) + (DZ * DZ) / (C * C);
            if (S > 1.f) { SC_EXIT(VoxelExit, "檔案", "S_1_f"); return false; }
            if (Op.Shape == EStampShape::Ellipsoid) { SC_EXIT(VoxelExit, "檔案", "Op_Shape_EStampShape_Ellipsoid"); return true; }
            const float Kin = FMath::Max(0.f, 1.f - Op.ThickAbs * K / FMath::Min(A, FMath::Min(B, C)));
            return S >= Kin * Kin;
        }
        case EStampShape::Cylinder:
        case EStampShape::Ring:
        {
            if (DY < Op.Y0 * HH || DY > Op.Y1 * HH) { SC_EXIT(VoxelExit, "檔案", "DY_Op_Y0_HH_DY_Op_Y1_HH"); return false; }
            const float Dist = FMath::Sqrt(DX * DX + DZ * DZ);
            const float Outer = Op.RadFrac * R;
            if (Op.Shape == EStampShape::Cylinder) { SC_EXIT(VoxelExit, "檔案", "Op_Shape_EStampShape_Cylinder"); return Dist <= Outer; }
            return Dist <= Outer && Dist >= Outer - Op.ThickAbs * K;
        }
        case EStampShape::Box:
        {
            const float HX = Op.bFracSize ? Op.HX * R : Op.HX * K;
            const float HZ = Op.bFracSize ? Op.HZ * R : Op.HZ * K;
            const float Y0 = Op.Y0 * HH, Y1 = Op.Y1 * HH;
            if (FMath::Abs(DX) > HX || FMath::Abs(DZ) > HZ || DY < Y0 || DY > Y1) { SC_EXIT(VoxelExit, "檔案", "FMath_Abs_DX_HX_FMath_Abs_DZ_HZ_DY_Y0_DY_Y1"); return false; }
            if (!Op.bHollow) { SC_EXIT(VoxelExit, "檔案", "Op_bHollow"); return true; }
            return !(FMath::Abs(DX) <= HX - K && FMath::Abs(DZ) <= HZ - K && DY >= Y0 + K && DY <= Y1 - K);   // 殼厚 1 格 ×K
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
        if (!Inside(Op, P, DX, DY, DZ)) { SC_EXIT(VoxelExit, "EvalStructureCell", "Inside_Op_P_DX_DY_DZ"); continue; }
        if (Op.Prob < 1.f && (CellHash(WX, WY, WZ, Op.Salt, Seed) % 1000u) >= (uint32)(Op.Prob * 1000.f)) { SC_EXIT(VoxelExit, "EvalStructureCell", "Op_Prob_1_f_CellHash_WX_WY_WZ_Op_Salt_Seed_1000u_uint32_"); continue; }
        if (Op.When == EStampWhen::OnlyOverAir && Cur != EMaterialType::Air) { SC_EXIT(VoxelExit, "EvalStructureCell", "Op_When_EStampWhen_OnlyOverAir_Cur_EMaterialType_Air"); continue; }
        if (Op.When == EStampWhen::OnlyOverSolid)
        {
            // 以「蓋章前的原始材質」判斷（洞壁殼層要換掉的是被挖空前原本是石頭的格）
            const EPhysicsCategory Ph = FMaterialRegistry::GetPhysics((uint8)OriginalMat);
            if (Ph != EPhysicsCategory::Static && Ph != EPhysicsCategory::Powder) { SC_EXIT(VoxelExit, "EvalStructureCell", "Ph_EPhysicsCategory_Static_Ph_EPhysicsCategory_Powder"); continue; }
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
    {   // 水晶洞窟：橢球空腔、洞壁水晶殼與魔晶礦、地面水池、幾根水晶尖柱（光元素簽名）
        FStructureTemplate T; T.Id = "CrystalCave";
        FStampOp Cave = Op(EStampShape::Ellipsoid, M::Air); Cave.RY = 0.85f; T.Ops.Add(Cave);
        FStampOp Crys = Op(EStampShape::EllipsoidShell, M::Crystal); Crys.RY = 0.85f; Crys.When = EStampWhen::OnlyOverSolid; Crys.ThickAbs = 2.f; Crys.Prob = 0.22f; Crys.Salt = 21; T.Ops.Add(Crys);
        FStampOp Magic = Op(EStampShape::EllipsoidShell, M::Ore_MagicCrystal); Magic.RY = 0.85f; Magic.When = EStampWhen::OnlyOverSolid; Magic.ThickAbs = 3.f; Magic.Prob = 0.07f; Magic.Salt = 22; T.Ops.Add(Magic);
        FStampOp Pool = Op(EStampShape::Cylinder, M::Water_Still); Pool.When = EStampWhen::OnlyOverAir; Pool.OffX = -0.2f; Pool.OffZ = 0.15f; Pool.RadFrac = 0.28f; Pool.Y0 = 0.66f; Pool.Y1 = 0.85f; T.Ops.Add(Pool);
        const float Spire[5][2] = { {0.35f, 0.2f}, {-0.4f, -0.25f}, {0.1f, -0.45f}, {0.5f, -0.1f}, {-0.1f, 0.5f} };
        for (int32 i = 0; i < 5; ++i)
        {
            FStampOp S = Op(EStampShape::Cylinder, M::Crystal); S.When = EStampWhen::OnlyOverAir; S.OffX = Spire[i][0]; S.OffZ = Spire[i][1]; S.RadFrac = 0.035f; S.Y0 = 0.25f + 0.1f * i; S.Y1 = 0.85f; T.Ops.Add(S);
        }
        Out.Add(MoveTemp(T));
    }
    {   // 蜘蛛洞穴：空腔＋十字通道、到處是蛛網（洞壁邊更密）、頂部三個繭
        FStructureTemplate T; T.Id = "SpiderNest";
        FStampOp Cave = Op(EStampShape::Ellipsoid, M::Air); Cave.RY = 0.8f; Cave.RX = 0.7f; Cave.RZ = 0.7f; T.Ops.Add(Cave);
        FStampOp TunX = Op(EStampShape::Box, M::Air); TunX.bFracSize = true; TunX.HX = 1.0f; TunX.HZ = 0.07f; TunX.Y0 = -0.3f; TunX.Y1 = 0.3f; T.Ops.Add(TunX);
        FStampOp TunZ = Op(EStampShape::Box, M::Air); TunZ.bFracSize = true; TunZ.HX = 0.07f; TunZ.HZ = 1.0f; TunZ.Y0 = -0.3f; TunZ.Y1 = 0.3f; T.Ops.Add(TunZ);
        FStampOp WebAll = Op(EStampShape::Ellipsoid, M::Cobweb); WebAll.When = EStampWhen::OnlyOverAir; WebAll.RX = 0.7f; WebAll.RZ = 0.7f; WebAll.RY = 0.8f; WebAll.Prob = 0.10f; WebAll.Salt = 31; T.Ops.Add(WebAll);
        FStampOp WebWall = Op(EStampShape::EllipsoidShell, M::Cobweb); WebWall.When = EStampWhen::OnlyOverAir; WebWall.RX = 0.7f; WebWall.RZ = 0.7f; WebWall.RY = 0.8f; WebWall.ThickAbs = 4.f; WebWall.Prob = 0.35f; WebWall.Salt = 32; T.Ops.Add(WebWall);
        const float Cocoon[3][2] = { {0.2f, 0.1f}, {-0.25f, 0.2f}, {0.05f, -0.3f} };
        for (int32 i = 0; i < 3; ++i)
        {
            FStampOp C = Op(EStampShape::Box, M::Cobweb); C.OffX = Cocoon[i][0]; C.OffZ = Cocoon[i][1]; C.HX = 2.f; C.HZ = 2.f; C.Y0 = -0.55f; C.Y1 = -0.2f; C.bHollow = true; T.Ops.Add(C);
        }
        Out.Add(MoveTemp(T));
    }
    {   // 鐘乳石洞穴：高大空腔、石灰岩殼、頂部鐘乳（向下）、地面石筍（向上）、地面小水窪
        FStructureTemplate T; T.Id = "StalactiteCave";
        T.Ops.Add(Op(EStampShape::Ellipsoid, M::Air));
        FStampOp Lime = Op(EStampShape::EllipsoidShell, M::Limestone); Lime.When = EStampWhen::OnlyOverSolid; Lime.ThickAbs = 3.f; T.Ops.Add(Lime);
        for (int32 i = 0; i < 8; ++i)
        {
            const float Ang = i * (2.f * PI / 8.f), Rad = (i % 2 == 0) ? 0.45f : 0.2f;
            FStampOp S = Op(EStampShape::Cylinder, M::Stalactite); S.When = EStampWhen::OnlyOverAir; S.OffX = FMath::Cos(Ang) * Rad; S.OffZ = FMath::Sin(Ang) * Rad;
            S.RadFrac = 0.03f; S.Y0 = -1.0f; S.Y1 = -0.45f - 0.08f * (i % 3); T.Ops.Add(S);        // 鐘乳：從洞頂往下
            FStampOp G = Op(EStampShape::Cylinder, M::Limestone); G.When = EStampWhen::OnlyOverAir; G.OffX = FMath::Cos(Ang + 0.4f) * (Rad + 0.1f); G.OffZ = FMath::Sin(Ang + 0.4f) * (Rad + 0.1f);
            G.RadFrac = 0.028f; G.Y0 = 0.6f + 0.05f * (i % 3); G.Y1 = 1.0f; T.Ops.Add(G);          // 石筍：從地面往上
        }
        FStampOp Pud = Op(EStampShape::Cylinder, M::Water_Still); Pud.When = EStampWhen::OnlyOverAir; Pud.OffX = 0.f; Pud.OffZ = 0.f; Pud.RadFrac = 0.18f; Pud.Y0 = 0.93f; Pud.Y1 = 1.0f; T.Ops.Add(Pud);
        Out.Add(MoveTemp(T));
    }
    {   // 蒼鬱洞窟：空腔、洞壁苔蘚、螢光菌、地面苔蘚、一池靜水（木元素；之後補樹根）
        FStructureTemplate T; T.Id = "VerdantCave";
        T.Ops.Add(Op(EStampShape::Ellipsoid, M::Air));
        FStampOp Moss = Op(EStampShape::EllipsoidShell, M::Moss); Moss.When = EStampWhen::OnlyOverSolid; Moss.ThickAbs = 3.f; Moss.Prob = 0.40f; Moss.Salt = 41; T.Ops.Add(Moss);
        FStampOp Fung = Op(EStampShape::EllipsoidShell, M::Glow_Fungus); Fung.When = EStampWhen::OnlyOverSolid; Fung.ThickAbs = 2.f; Fung.Prob = 0.08f; Fung.Salt = 42; T.Ops.Add(Fung);
        FStampOp Floor = Op(EStampShape::Cylinder, M::Moss); Floor.When = EStampWhen::OnlyOverSolid; Floor.Y0 = 0.80f; Floor.Y1 = 0.92f; Floor.Prob = 0.5f; Floor.Salt = 43; T.Ops.Add(Floor);
        FStampOp Pool = Op(EStampShape::Cylinder, M::Water_Still); Pool.When = EStampWhen::OnlyOverAir; Pool.OffX = 0.2f; Pool.OffZ = -0.2f; Pool.RadFrac = 0.25f; Pool.Y0 = 0.70f; Pool.Y1 = 1.0f; T.Ops.Add(Pool);
        Out.Add(MoveTemp(T));
    }
    {   // 冰窟：空腔、洞壁與地面全是冰、頂部冰柱
        FStructureTemplate T; T.Id = "IceGrotto";
        T.Ops.Add(Op(EStampShape::Ellipsoid, M::Air));
        FStampOp Wall = Op(EStampShape::EllipsoidShell, M::Ice); Wall.When = EStampWhen::OnlyOverSolid; Wall.ThickAbs = 3.f; Wall.Prob = 0.75f; Wall.Salt = 51; T.Ops.Add(Wall);
        FStampOp Floor = Op(EStampShape::Cylinder, M::Ice); Floor.When = EStampWhen::OnlyOverSolid; Floor.Y0 = 0.78f; Floor.Y1 = 0.95f; T.Ops.Add(Floor);
        for (int32 i = 0; i < 6; ++i)
        {
            const float Ang = i * (2.f * PI / 6.f);
            FStampOp C = Op(EStampShape::Cylinder, M::Ice); C.When = EStampWhen::OnlyOverAir; C.OffX = FMath::Cos(Ang) * 0.4f; C.OffZ = FMath::Sin(Ang) * 0.4f; C.RadFrac = 0.025f; C.Y0 = -1.0f; C.Y1 = -0.45f; T.Ops.Add(C);
        }
        Out.Add(MoveTemp(T));
    }
    {   // 火山（世界高度限制：地表約在第 77 格，所以高度只做到 HalfHeight 60）：階梯式圓錐、火山口與熔岩、四周灰燼
        FStructureTemplate T; T.Id = "Volcano";
        for (int32 k = 0; k < 10; ++k)
        {
            FStampOp C = Op(EStampShape::Cylinder, k < 7 ? M::Stone_Cobble : M::Obsidian); C.RadFrac = 1.0f - 0.085f * k; C.Y0 = -(k + 1) * 0.1f; C.Y1 = -k * 0.1f; T.Ops.Add(C);
        }
        FStampOp AshSkirt = Op(EStampShape::Cylinder, M::Ash); AshSkirt.When = EStampWhen::OnlyOverSolid; AshSkirt.RadFrac = 1.15f; AshSkirt.Y0 = -0.02f; AshSkirt.Y1 = 0.f; AshSkirt.Prob = 0.6f; AshSkirt.Salt = 61; T.Ops.Add(AshSkirt);
        FStampOp Crater = Op(EStampShape::Cylinder, M::Air); Crater.RadFrac = 0.14f; Crater.Y0 = -1.0f; Crater.Y1 = -0.62f; T.Ops.Add(Crater);
        FStampOp Lava = Op(EStampShape::Cylinder, M::Lava); Lava.RadFrac = 0.14f; Lava.Y0 = -0.66f; Lava.Y1 = -0.56f; T.Ops.Add(Lava);
        Out.Add(MoveTemp(T));
    }
    {   // 巨樹（橡木森林）：粗樹幹、寬大樹冠、樹幹中部一座木平台小屋、根部有洞
        FStructureTemplate T; T.Id = "GiantTree";
        FStampOp Trunk = Op(EStampShape::Cylinder, M::Wood); Trunk.RadFrac = 0.09f; Trunk.Y0 = -1.0f; Trunk.Y1 = 0.15f; T.Ops.Add(Trunk);
        FStampOp Crown = Op(EStampShape::Ellipsoid, M::Leaves); Crown.When = EStampWhen::OnlyOverAir; Crown.RX = 1.0f; Crown.RZ = 1.0f; Crown.RY = 0.30f; Crown.OffY = -0.78f; Crown.Prob = 0.85f; Crown.Salt = 71; T.Ops.Add(Crown);
        FStampOp Platform = Op(EStampShape::Cylinder, M::Wood); Platform.RadFrac = 0.22f; Platform.Y0 = -0.52f; Platform.Y1 = -0.50f; T.Ops.Add(Platform);
        FStampOp Hut = Op(EStampShape::Box, M::Wood); Hut.bHollow = true; Hut.OffX = 0.15f; Hut.HX = 5.f; Hut.HZ = 5.f; Hut.Y0 = -0.62f; Hut.Y1 = -0.50f; T.Ops.Add(Hut);
        FStampOp HutDoor = Op(EStampShape::Box, M::Air); HutDoor.OffX = 0.15f; HutDoor.HX = 1.f; HutDoor.HZ = 6.f; HutDoor.Y0 = -0.56f; HutDoor.Y1 = -0.51f; T.Ops.Add(HutDoor);
        FStampOp Hollow = Op(EStampShape::Box, M::Air); Hollow.HX = 2.f; Hollow.HZ = 2.f; Hollow.Y0 = -0.08f; Hollow.Y1 = 0.f; T.Ops.Add(Hollow);
        Out.Add(MoveTemp(T));
    }
    {   // 沙漠神殿：八階砂岩金字塔、內部墓室、東側入口
        FStructureTemplate T; T.Id = "DesertTemple";
        for (int32 k = 0; k < 8; ++k)
        {
            FStampOp B = Op(EStampShape::Box, M::Sandstone); B.bFracSize = true; B.HX = 1.0f - 0.11f * k; B.HZ = 1.0f - 0.11f * k; B.Y0 = -(k + 1) / 8.f; B.Y1 = -k / 8.f; T.Ops.Add(B);
        }
        FStampOp Chamber = Op(EStampShape::Box, M::Air); Chamber.bFracSize = true; Chamber.HX = 0.30f; Chamber.HZ = 0.30f; Chamber.Y0 = -0.45f; Chamber.Y1 = -0.02f; T.Ops.Add(Chamber);
        FStampOp Door = Op(EStampShape::Box, M::Air); Door.OffX = 0.8f; Door.HX = 12.f; Door.HZ = 3.f; Door.Y0 = -0.16f; Door.Y1 = -0.02f; T.Ops.Add(Door);
        FStampOp Altar = Op(EStampShape::Box, M::Brick); Altar.HX = 2.f; Altar.HZ = 2.f; Altar.Y0 = -0.08f; Altar.Y1 = -0.02f; T.Ops.Add(Altar);
        Out.Add(MoveTemp(T));
    }
    {   // 沉船（海床；允許覆蓋水體）：半埋的木殼、桅杆、周圍礫石
        FStructureTemplate T; T.Id = "Shipwreck"; T.bOverwriteWater = true;
        FStampOp Hull = Op(EStampShape::Box, M::Wood); Hull.bHollow = true; Hull.HX = 14.f; Hull.HZ = 5.f; Hull.Y0 = -0.9f; Hull.Y1 = 0.3f; T.Ops.Add(Hull);
        FStampOp Deck = Op(EStampShape::Box, M::Wood); Deck.HX = 14.f; Deck.HZ = 5.f; Deck.Y0 = -0.45f; Deck.Y1 = -0.4f; Deck.Prob = 0.6f; Deck.Salt = 81; T.Ops.Add(Deck);
        FStampOp Mast = Op(EStampShape::Cylinder, M::Wood); Mast.OffX = 0.2f; Mast.RadFrac = 0.05f; Mast.Y0 = -1.0f; Mast.Y1 = -0.4f; T.Ops.Add(Mast);
        FStampOp Gravel = Op(EStampShape::Cylinder, M::Gravel); Gravel.When = EStampWhen::OnlyOverSolid; Gravel.RadFrac = 1.3f; Gravel.Y0 = 0.f; Gravel.Y1 = 0.05f; Gravel.Prob = 0.5f; Gravel.Salt = 82; T.Ops.Add(Gravel);
        Out.Add(MoveTemp(T));
    }
    {   // 浮空塔（站在浮空碎島頂）：石塔、頂部火把、入口
        FStructureTemplate T; T.Id = "SkyTower";
        FStampOp Tower = Op(EStampShape::Box, M::Stone_Cobble); Tower.bHollow = true; Tower.HX = 6.f; Tower.HZ = 6.f; Tower.Y0 = -1.0f; Tower.Y1 = 0.f; T.Ops.Add(Tower);
        FStampOp Door = Op(EStampShape::Box, M::Air); Door.OffX = 0.f; Door.OffZ = 0.f; Door.HX = 7.f; Door.HZ = 1.f; Door.Y0 = -0.2f; Door.Y1 = -0.02f; T.Ops.Add(Door);
        FStampOp Beacon = Op(EStampShape::Box, M::Torch); Beacon.HX = 1.f; Beacon.HZ = 1.f; Beacon.Y0 = -1.1f; Beacon.Y1 = -1.0f; T.Ops.Add(Beacon);
        Out.Add(MoveTemp(T));
    }
    // ── 城邦被占領的外觀（疊在 CityState 之上；世界觀相關，之後會調整）──
    // 共通：城牆 3 處缺口、3 間民宅燒毀（灰燼、屋頂破洞）；各占領者再加自己的標記
    auto AddOccupiedCommon = [&](FStructureTemplate& T)
    {
        const float Ang[3] = { 0.52f, 2.62f, 4.54f };                      // 30°、150°、260°
        for (int32 i = 0; i < 3; ++i)
        {
            FStampOp Breach = Op(EStampShape::Box, M::Air); Breach.OffX = FMath::Cos(Ang[i]); Breach.OffZ = FMath::Sin(Ang[i]); Breach.HX = 6.f; Breach.HZ = 6.f; Breach.Y0 = -1.f; Breach.Y1 = -0.04f; T.Ops.Add(Breach);
        }
        const float Burnt[3][2] = { {0.3f, 0.3f}, {-0.3f, -0.3f}, {-0.6f, 0.3f} };   // 與 CityState 民宅位置對應
        for (int32 i = 0; i < 3; ++i)
        {
            FStampOp Ash = Op(EStampShape::Box, M::Ash); Ash.When = EStampWhen::OnlyOverSolid; Ash.OffX = Burnt[i][0]; Ash.OffZ = Burnt[i][1]; Ash.HX = 6.f; Ash.HZ = 5.f; Ash.Y0 = -0.45f; Ash.Y1 = 0.f; Ash.Prob = 0.55f; Ash.Salt = 91 + i; T.Ops.Add(Ash);
            FStampOp Hole = Op(EStampShape::Box, M::Air); Hole.OffX = Burnt[i][0]; Hole.OffZ = Burnt[i][1]; Hole.HX = 6.f; Hole.HZ = 5.f; Hole.Y0 = -0.45f; Hole.Y1 = -0.35f; Hole.Prob = 0.25f; Hole.Salt = 95 + i; T.Ops.Add(Hole);
        }
    };
    {   // 哥布林占領：廣場木柵、營火（火把）、牢籠
        FStructureTemplate T; T.Id = "CityState_Occupied_Goblin";
        AddOccupiedCommon(T);
        FStampOp Palisade = Op(EStampShape::Ring, M::Wood); Palisade.When = EStampWhen::OnlyOverAir; Palisade.RadFrac = 0.35f; Palisade.ThickAbs = 1.f; Palisade.Y0 = -0.3f; Palisade.Y1 = 0.f; T.Ops.Add(Palisade);
        const float Fire[4][2] = { {0.2f,0.2f}, {-0.2f,0.2f}, {0.2f,-0.2f}, {-0.2f,-0.2f} };
        for (int32 i = 0; i < 4; ++i)
        {
            FStampOp F = Op(EStampShape::Box, M::Torch); F.When = EStampWhen::OnlyOverAir; F.OffX = Fire[i][0]; F.OffZ = Fire[i][1]; F.HX = 1.f; F.HZ = 1.f; F.Y0 = -0.04f; F.Y1 = 0.f; T.Ops.Add(F);
        }
        for (int32 i = 0; i < 2; ++i)
        {
            FStampOp Cage = Op(EStampShape::Box, M::Wood); Cage.When = EStampWhen::OnlyOverAir; Cage.bHollow = true; Cage.OffX = 0.12f + 0.12f * i; Cage.OffZ = -0.12f; Cage.HX = 3.f; Cage.HZ = 3.f; Cage.Y0 = -0.2f; Cage.Y1 = 0.f; T.Ops.Add(Cage);
        }
        Out.Add(MoveTemp(T));
    }
    {   // 鬼族占領：黑曜石柱、黑曜石地磚
        FStructureTemplate T; T.Id = "CityState_Occupied_Ghost";
        AddOccupiedCommon(T);
        for (int32 i = 0; i < 6; ++i)
        {
            const float A = i * (2.f * PI / 6.f);
            FStampOp Pillar = Op(EStampShape::Cylinder, M::Obsidian); Pillar.When = EStampWhen::OnlyOverAir; Pillar.OffX = FMath::Cos(A) * 0.3f; Pillar.OffZ = FMath::Sin(A) * 0.3f; Pillar.RadFrac = 0.015f; Pillar.Y0 = -0.4f; Pillar.Y1 = 0.f; T.Ops.Add(Pillar);
        }
        FStampOp Tiles = Op(EStampShape::Cylinder, M::Obsidian); Tiles.When = EStampWhen::OnlyOverSolid; Tiles.RadFrac = 0.5f; Tiles.Y0 = 0.f; Tiles.Y1 = 0.f; Tiles.Prob = 0.25f; Tiles.Salt = 99; T.Ops.Add(Tiles);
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
