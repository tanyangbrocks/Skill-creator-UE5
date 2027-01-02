// 由 scripts/ui-proc/gen_minortransition_header.py 從 GPT config.js 產生，請勿手改。
#pragma once
#include "CoreMinimal.h"

namespace MinorTransition
{
constexpr float CommonW = 2048.0f, CommonH = 1024.0f;   // 共同平面
constexpr float PivotX = 1024.f, PivotY = 512.f;
constexpr float TangentX = 0.9138115486f, TangentY = -0.4061384661f;
constexpr float NormalX = 0.4061384661f, NormalY = 0.9138115486f;
constexpr uint32 RandSeed = 241231;
struct FProfile { float DurationMs; float ClipFrac[4]; float Overscan; float ArtOpacity, InkOpacity, WhiteOpacity, RidgeOpacity; int32 ParticleCount; float ParticleCellPx[2]; float LagBlackMs, LagWhiteMs; float Softness; };
constexpr FProfile ContentProfile = { 350.0f, {0.045f, 0.19f, 0.91f, 0.61f}, 1.16f, 0.76f, 0.62f, 0.85f, 0.95f, 6, {22.0f, 32.0f}, 34.0f, 24.0f, 0.075f };
constexpr FProfile Full = { 450.0f, {0.0f, 0.0f, 1.0f, 1.0f}, 1.22f, 0.8f, 0.68f, 0.9f, 1.0f, 9, {26.0f, 42.0f}, 46.0f, 32.0f, 0.085f };

// 圖層由後到前（依 z）。Key＝貼圖名（/Game/UI/StyleA/Parts/<Key>）；Canvas＝PNG 尺寸；Offset＝在共同平面的位置；Id 供透明度與延遲分派
enum class ELayer : uint8 { Black, White, Smoke, Ridge };
struct FLayerDef { const TCHAR* Key; ELayer Id; float CanvasW, CanvasH; float OffX, OffY; };
constexpr FLayerDef Layers[] = {
    { TEXT("A_minor_ST_03_ink_wake_black"), ELayer::Black, 2048.0f, 1024.0f, 0.0f, 0.0f },   // ST_03
    { TEXT("A_minor_ST_04_ink_flywhite"), ELayer::White, 2048.0f, 1024.0f, 0.0f, 0.0f },   // ST_04
    { TEXT("A_minor_ST_01_smoke_color"), ELayer::Smoke, 2048.0f, 768.0f, 0.0f, 128.0f },   // ST_01
    { TEXT("A_minor_ST_02_front_ridge"), ELayer::Ridge, 2048.0f, 768.0f, 0.0f, 128.0f },   // ST_02
};
constexpr const TCHAR* AtlasKey = TEXT("A_minor_ST_05_geometry_atlas");   // 512×512，2×2 格，每格 256
}
