#include "WorldNoise.h"
#include "DiagLog.h"
#include "WorldScale.h"
#include "StructureDef.h"

FWorldNoise::FWorldNoise(int32 InSeed, int32 InWorldHeight, FIntPoint InSpawnXZ)
    : SpawnXZ(InSpawnXZ), Seed(InSeed), WorldHeight(InWorldHeight)
{
    // 噪聲頻率是「每 tile」的值，以 Grain 16 為基準；Grain 變大時除以 GrainScale，地形與群系的實際尺寸（公尺）不變
    const float Fq = 1.f / WorldScale::GrainScale;
    const float Fc = Fq / StructureScale::BiomeMul;   // 氣候類噪聲（溫度、濕度、品種、海洋、浮空島群範圍）再 ÷BiomeMul：群系放大 2 倍（2026-12-25 已定）
    // 高度圖：FBm 4 octave、freq 0.001（G-9：對應 Godot MapGenerator3D.cs:70-74；4 octave 是為了讓 GreedyMesher 能合併）
    HN.SetSeed(Seed);
    HN.SetFrequency(0.001f * Fq);
    HN.SetFractalType(FastNoiseLite::FractalType::FBm);
    HN.SetFractalOctaves(4);
    HN.SetFractalLacunarity(2.f);
    HN.SetFractalGain(0.5f);

    // 溫度、濕度（BIO-2）：seed 由 Seed 衍生
    TN.SetSeed(Seed ^ 0xFEEDF00D);
    TN.SetFrequency(0.0003f * Fc);
    TN.SetFractalType(FastNoiseLite::FractalType::FBm);
    TN.SetFractalOctaves(3);
    TN.SetFractalLacunarity(2.f);
    TN.SetFractalGain(0.5f);

    HN2.SetSeed(Seed ^ 0xC0FFEE01);
    HN2.SetFrequency(0.0005f * Fc);
    HN2.SetFractalType(FastNoiseLite::FractalType::FBm);
    HN2.SetFractalOctaves(3);
    HN2.SetFractalLacunarity(2.f);
    HN2.SetFractalGain(0.5f);

    // 品種噪聲（2026-12-25 新增）：頻率比氣候高一些，讓同一氣候帶裡出現成塊的品種分區
    VN.SetSeed(Seed ^ 0x51A7F00D);
    VN.SetFrequency(0.0012f * Fc);
    VN.SetFractalType(FastNoiseLite::FractalType::FBm);
    VN.SetFractalOctaves(2);
    VN.SetFractalLacunarity(2.f);
    VN.SetFractalGain(0.5f);

    // 海洋區（低頻）、浮空碎島群範圍（低頻）、島嶼遮罩（中頻）
    ON.SetSeed(Seed ^ 0x0CEA5001);
    ON.SetFrequency(0.0006f * Fc);
    ON.SetFractalType(FastNoiseLite::FractalType::FBm);
    ON.SetFractalOctaves(3);
    ON.SetFractalLacunarity(2.f);
    ON.SetFractalGain(0.5f);

    SK.SetSeed(Seed ^ 0x5CA1AB1E);
    SK.SetFrequency(0.0005f * Fc);
    SK.SetFractalType(FastNoiseLite::FractalType::FBm);
    SK.SetFractalOctaves(2);
    SK.SetFractalLacunarity(2.f);
    SK.SetFractalGain(0.5f);

    IM.SetSeed(Seed ^ 0x15AD1500);
    IM.SetFrequency(0.015f * Fq);   // 2026-12-25 結構 ×2，島也放大一倍（頻率減半）
    IM.SetFractalType(FastNoiseLite::FractalType::FBm);
    IM.SetFractalOctaves(2);
    IM.SetFractalLacunarity(2.f);
    IM.SetFractalGain(0.5f);
}

int32 FWorldNoise::SurfaceY(int32 WX, int32 WZ) const
{
    const float V = RawHeight((float)WX, (float)WZ);
    // G-10：worldH×0.30 ＋ n×(worldH×0.08)，夾在 15%～45% 深度
    return FMath::Clamp(
        (int32)(WorldHeight * 0.30f + V * WorldHeight * 0.08f),
        (int32)(WorldHeight * 0.15f), (int32)(WorldHeight * 0.45f));
}

// ── 海洋 ─────────────────────────────────────────────────────────────────
float FWorldNoise::OceanFactor(int32 WX, int32 WZ) const
{
    const float Oc = ON.GetNoise((float)WX, (float)WZ);
    if (Oc < 0.30f) { SC_EXIT(VoxelExit, "FWorldNoise::OceanFactor", "Oc_0_30f"); return 0.f; }
    const float T = Temperature((float)WX, (float)WZ);
    if (T < 0.2f) { SC_EXIT(VoxelExit, "FWorldNoise::OceanFactor", "T_0_2f"); return 0.f; }
    const float F  = FMath::Clamp((Oc - 0.30f) / 0.25f, 0.f, 1.f);
    const float TF = FMath::Clamp((T - 0.2f) / 0.15f, 0.f, 1.f);
    const double DX = (double)WX - SpawnXZ.X, DZ = (double)WZ - SpawnXZ.Y;
    const float D = (float)FMath::Sqrt(DX * DX + DZ * DZ);
    const float Fade = FMath::Clamp((D - 512.f * WorldScale::GrainScale) / (512.f * WorldScale::GrainScale), 0.f, 1.f);   // 出生點 512 格內沒有海
    return F * TF * Fade;
}

int32 FWorldNoise::SeabedY(int32 WX, int32 WZ) const
{
    const int32 Surf = SurfaceY(WX, WZ);
    const float F = OceanFactor(WX, WZ);
    return F > 0.f ? Surf + (int32)(F * 60.f * WorldScale::GrainScale) : Surf;           // 海洋區地表最多下沉 60 格
}

int32 FWorldNoise::WaterDepth(int32 WX, int32 WZ) const
{
    if (OceanFactor(WX, WZ) <= 0.f) { SC_EXIT(VoxelExit, "FWorldNoise::WaterDepth", "OceanFactor_WX_WZ_0_f"); return 0; }
    const int32 D = SeabedY(WX, WZ) - SeaLevelY();
    return D >= (int32)(4 * WorldScale::GrainScale) ? D : 0;
}

// ── 浮空碎島 ──────────────────────────────────────────────────────────────
bool FWorldNoise::IsSkyZone(int32 WX, int32 WZ) const
{
    return SK.GetNoise((float)WX, (float)WZ) > 0.45f;
}

int32 FWorldNoise::IslandBottomY(int32 WX, int32 WZ) const
{
    if (!IsSkyZone(WX, WZ)) { SC_EXIT(VoxelExit, "FWorldNoise::IslandBottomY", "IsSkyZone_WX_WZ"); return -1; }
    const float M = IslandRaw(WX, WZ);
    if (M <= 0.35f) { SC_EXIT(VoxelExit, "FWorldNoise::IslandBottomY", "M_0_35f"); return -1; }
    const int32 Thick = FMath::Clamp((int32)((M - 0.35f) * 45.f * WorldScale::GrainScale), (int32)(2 * WorldScale::GrainScale), (int32)(14 * WorldScale::GrainScale));   // 越靠島中心越厚
    return IslandTopY() + Thick;
}
