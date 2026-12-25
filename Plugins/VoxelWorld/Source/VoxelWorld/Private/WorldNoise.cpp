#include "WorldNoise.h"

FWorldNoise::FWorldNoise(int32 InSeed, int32 InWorldHeight)
    : Seed(InSeed), WorldHeight(InWorldHeight)
{
    // 高度圖：FBm 4 octave、freq 0.001（G-9：對應 Godot MapGenerator3D.cs:70-74；4 octave 是為了讓 GreedyMesher 能合併）
    HN.SetSeed(Seed);
    HN.SetFrequency(0.001f);
    HN.SetFractalType(FastNoiseLite::FractalType::FBm);
    HN.SetFractalOctaves(4);
    HN.SetFractalLacunarity(2.f);
    HN.SetFractalGain(0.5f);

    // 溫度、濕度（BIO-2）：seed 由 Seed 衍生
    TN.SetSeed(Seed ^ 0xFEEDF00D);
    TN.SetFrequency(0.0003f);
    TN.SetFractalType(FastNoiseLite::FractalType::FBm);
    TN.SetFractalOctaves(3);
    TN.SetFractalLacunarity(2.f);
    TN.SetFractalGain(0.5f);

    HN2.SetSeed(Seed ^ 0xC0FFEE01);
    HN2.SetFrequency(0.0005f);
    HN2.SetFractalType(FastNoiseLite::FractalType::FBm);
    HN2.SetFractalOctaves(3);
    HN2.SetFractalLacunarity(2.f);
    HN2.SetFractalGain(0.5f);

    // 品種噪聲（2026-12-25 新增）：頻率比氣候高一些，讓同一氣候帶裡出現成塊的品種分區
    VN.SetSeed(Seed ^ 0x51A7F00D);
    VN.SetFrequency(0.0012f);
    VN.SetFractalType(FastNoiseLite::FractalType::FBm);
    VN.SetFractalOctaves(2);
    VN.SetFractalLacunarity(2.f);
    VN.SetFractalGain(0.5f);
}

int32 FWorldNoise::SurfaceY(int32 WX, int32 WZ) const
{
    const float V = RawHeight((float)WX, (float)WZ);
    // G-10：worldH×0.30 ＋ n×(worldH×0.08)，夾在 15%～45% 深度
    return FMath::Clamp(
        (int32)(WorldHeight * 0.30f + V * WorldHeight * 0.08f),
        (int32)(WorldHeight * 0.15f), (int32)(WorldHeight * 0.45f));
}
