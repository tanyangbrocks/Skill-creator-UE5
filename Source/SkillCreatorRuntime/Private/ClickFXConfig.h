// 由 scripts/ui-proc/gen_clickfx_header.py 從 GPT config.json 產生，請勿手改。
#pragma once
#include "CoreMinimal.h"

namespace ClickFX
{
constexpr float OriginX = 600.0f, OriginY = 650.0f;
constexpr float ForegroundSpan = 1050.0f;   // 前景構圖跨度（原圖單位）
constexpr float DefaultForegroundPx = 80.0f;
constexpr float LifeMs = 650.0f;
constexpr int32 EventPoolCap = 6;
constexpr int32 WaterKeepNewest = 2;
constexpr float ForegroundOldFadeMs = 60.0f;
constexpr float WaterOldFadeMs = 80.0f;
constexpr float WaterSpawnMs[3] = {0.0f, 40.0f, 90.0f};
constexpr float WaterMaxRadiusPx[3] = {110.0f, 100.0f, 88.0f};
constexpr float WaterRimHalfWidthPx = 1.8f;
constexpr float WaterOpacity = 0.32f;
constexpr float WaterRefractionAmpPx = 1.5f;
constexpr float WaterRefractionCapPx = 2.0f;
constexpr uint8 WaterProfileAlpha[256] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 4, 4, 5, 5, 6, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 17, 18, 20, 22, 24, 26, 28, 30, 33, 35, 38, 41, 44, 47, 51, 54, 58, 62, 66, 70, 74, 79, 83, 88, 93, 98, 103, 108, 113, 119, 124, 130, 135, 141, 147, 153, 158, 164, 170, 175, 181, 186, 192, 197, 202, 207, 212, 217, 221, 225, 229, 233, 237, 240, 243, 245, 248, 250, 252, 253, 254, 255, 255, 255, 255, 254, 253, 252, 250, 248, 245, 243, 240, 237, 233, 229, 225, 221, 217, 212, 207, 202, 197, 192, 186, 181, 175, 170, 164, 158, 153, 147, 141, 135, 130, 124, 119, 113, 108, 103, 98, 93, 88, 83, 79, 74, 70, 66, 62, 58, 54, 51, 47, 44, 41, 38, 35, 33, 30, 28, 26, 24, 22, 20, 18, 17, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 6, 5, 5, 4, 4, 3, 3, 3, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

struct FArt { const TCHAR* Key; float Rect[4]; };   // Key＝貼圖名（/Game/UI/StyleA/Parts/<Key>）；Rect＝原圖 draw rect（x,y,w,h）
constexpr FArt Arts[] = {
    { TEXT("A_clickfx_C01_core"), {548.0f, 598.0f, 104.0f, 104.0f} },   // C01_core
    { TEXT("A_clickfx_C02_flash"), {472.0f, 522.0f, 256.0f, 256.0f} },   // C02_flash
    { TEXT("A_clickfx_C03_tech_ring"), {250.0f, 300.0f, 700.0f, 700.0f} },   // C03_tech_ring
    { TEXT("A_clickfx_C04_color_ink"), {583.0f, 205.0f, 552.0f, 460.0f} },   // C04_color_ink
    { TEXT("A_clickfx_C05_ink_left"), {70.0f, 548.0f, 545.0f, 145.0f} },   // C05_ink_left
    { TEXT("A_clickfx_C06_ink_down"), {598.0f, 650.0f, 330.0f, 250.0f} },   // C06_ink_down
    { TEXT("A_clickfx_C07_triangle"), {718.0f, 277.0f, 68.0f, 68.0f} },   // C07_triangle
    { TEXT("A_clickfx_C08_diamond"), {940.0f, 571.0f, 51.0f, 77.0f} },   // C08_diamond
    { TEXT("A_clickfx_C09_fairy_upper"), {232.0f, 228.0f, 110.0f, 110.0f} },   // C09_fairy_upper
    { TEXT("A_clickfx_C10_fairy_lower"), {915.0f, 810.0f, 120.0f, 130.0f} },   // C10_fairy_lower
    { TEXT("A_clickfx_C11_ink_fleck"), {440.0f, 505.0f, 60.0f, 60.0f} },   // C11_ink_fleck
    { TEXT("A_clickfx_C13_white_orbits"), {344.0f, 394.0f, 512.0f, 512.0f} },   // C13_white_orbits
};
constexpr int32 Art_C01 = 0;
constexpr int32 Art_C02 = 1;
constexpr int32 Art_C03 = 2;
constexpr int32 Art_C04 = 3;
constexpr int32 Art_C05 = 4;
constexpr int32 Art_C06 = 5;
constexpr int32 Art_C07 = 6;
constexpr int32 Art_C08 = 7;
constexpr int32 Art_C09 = 8;
constexpr int32 Art_C10 = 9;
constexpr int32 Art_C11 = 10;
constexpr int32 Art_C13 = 11;
}
