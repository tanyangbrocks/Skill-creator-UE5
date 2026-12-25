#pragma once
#include "CoreMinimal.h"
#include "MaterialType.h"
#include "StructureDef.h"

// 結構模板（2026-12-25；docs/plan-biome-structure-generation.md P3-1）。
// 一個模板 ＝ 一串「圖元操作」，全部是座標的純函數（給世界座標與該格目前材質，回傳要不要改、改成什麼），
// 所以每個 chunk 可以獨立蓋自己那一份，跨 chunk 自然接縫。不需要任何美術資產；之後可換成 .vox。
// ⚠ 世界觀相關的模板（城邦、哥布林據點…）之後會大調整：模板是資料，改資料列即可。
//
// 座標：相對於結構中心；X、Z 水平；Y 向下增大（正＝比中心低，負＝比中心高）。
// 尺寸以結構的 Radius（水平）與 HalfHeight（垂直）為單位的「比例」，或明寫的「格」。

enum class EStampShape : uint8
{
    Ellipsoid,        // 橢球：RX、RY、RZ（比例）
    EllipsoidShell,   // 橢球殼：外形同上，殼厚 ThickAbs（格）
    Cylinder,         // 圓柱：RadFrac（比例）、Y0～Y1（HalfHeight 的比例）
    Ring,             // 環（牆）：外半徑 RadFrac、厚 ThickAbs（格）、Y0～Y1
    Box,              // 長方體：半尺寸 HX、HZ（bFracSize 時為 Radius 的比例，否則格）、HY（格）；Y0～Y1 為垂直範圍
};

enum class EStampWhen : uint8
{
    Always,           // 無條件覆寫
    OnlyOverSolid,    // 只覆寫「蓋章前原本」是固體（含粉末）的格（先前的操作挖空了也算，方便做洞壁殼層）
    OnlyOverAir,      // 只覆寫「目前（含前面操作的結果）」是空氣的格
};

struct FStampOp
{
    EStampShape   Shape = EStampShape::Ellipsoid;
    EMaterialType Mat   = EMaterialType::Air;      // Air＝挖空
    EStampWhen    When  = EStampWhen::Always;
    float OffX = 0.f, OffZ = 0.f;                  // 中心偏移（Radius 的比例）
    float OffY = 0.f;                              // 橢球的垂直偏移（HalfHeight 的比例；負＝上方）
    float RX = 1.f, RY = 1.f, RZ = 1.f;            // 橢球半徑比例
    float RadFrac = 1.f;                           // 圓柱／環外半徑（Radius 的比例）
    float ThickAbs = 1.f;                          // 環厚度／橢球殼厚（格）
    float Y0 = 0.f, Y1 = 0.f;                      // 垂直範圍（HalfHeight 的比例；負＝上方）
    float HX = 0.f, HY = 0.f, HZ = 0.f;            // 長方體半尺寸
    bool  bFracSize = false;                       // HX、HZ 是否為 Radius 的比例
    bool  bHollow = false;                         // 長方體只留殼（牆、地板、屋頂各 1 格）
    float Prob = 1.f;                              // 散布機率（座標雜湊決定）
    uint32 Salt = 0;
};

struct FStructureTemplate
{
    FName Id;
    TArray<FStampOp> Ops;      // 依序套用，後面的覆蓋前面的
    bool bOverwriteWater = false;   // 允許覆蓋水體（沉船這類在水裡的結構才開）
};

class VOXELWORLD_API FStructureTemplateRegistry
{
public:
    static const FStructureTemplate* Find(FName TemplateId);
    static TArray<FStructureTemplate> BuildDefaultTemplates();
};

// 求值：這個世界座標的格，結構模板要把它變成什麼材質？回傳 false＝不動。
// OriginalMat＝該格目前的材質（用於 OnlyOverSolid／OnlyOverAir）。
VOXELWORLD_API bool EvalStructureCell(const FStructureTemplate& T, const FStructurePlacement& P,
                                      int32 WX, int32 WY, int32 WZ, EMaterialType OriginalMat, uint32 Seed,
                                      EMaterialType& OutMat);
