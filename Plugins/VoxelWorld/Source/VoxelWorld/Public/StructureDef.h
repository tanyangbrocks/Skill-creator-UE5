#pragma once
#include "CoreMinimal.h"
#include "WorldScale.h"
#include "MaterialType.h"

// 結構（大結構）的資料定義與擺放結果（2026-12-25；docs/plan-biome-structure-generation.md P2-1）。
// 設計：docs/設定-生物群系與地形.md §四、§十、§十一。
// ⚠ 世界觀相關（城邦、占領、哥布林、鬼族…）之後會大調整：演算法只認這些欄位，不認識任何具體結構名稱；
//   改世界觀＝改 FStructureRegistry 的資料列（之後可搬到資料資產），不改演算法。

// 結構整體放大倍率（2026-12-25 你決定「結構整體放大兩倍」）：半徑、垂直半高、占地內的絕對尺寸（牆厚、門寬、屋寬…）、
// 結構格（128→256 格）與區域（1024→2048 格）都乘它；每區域的數量上下限與機率不變，所以「每個區域有幾座」不變、覆蓋比例不變。
namespace StructureScale
{
    // 群系／氣候尺度（2026-12-25 已定：群系放大 2 倍，區域對齊）：氣候噪聲頻率 ÷BiomeMul、結構區域邊長 ×BiomeMul、
    // 各結構每區域數量上下限 ×BiomeMul²（區域面積變 4 倍，維持結構密度）、出生點保護／保證半徑 ×BiomeMul。
    constexpr float BiomeMul = 2.f;
    constexpr float Linear = 2.f * WorldScale::GrainScale;   // 結構整體放大 ×2（2026-12-25 已定），再乘 Grain 倍率：任何尺度都隨 Grain 縮放
}

// 結構所在的層：地表（站在地面）／地下（深度比例內的空腔）／空中（浮空碎島群）
// 層：地表（站在地面）／地下（深度比例內的空腔）／空中（站在浮空碎島頂）／海床（站在海底，需要水深）
enum class EStructureLayer : uint8 { Surface, Underground, Sky, Seabed };

// 跨類型距離：與另一種結構（以 Id 指定）中心點水平距離至少幾個「結構格」（1 結構格＝128 格）
struct FStructureCrossDistance
{
    FName OtherId;
    int32 Cells = 0;
};

struct VOXELWORLD_API FStructureDef
{
    FName           Id;
    const TCHAR*    DisplayName = TEXT("");
    FName           OwnerFaction = NAME_None;    // None＝獨立；之後可填世界觀勢力 Id
    FName           TemplateId   = NAME_None;    // 蓋章用的模板 Id（P3）
    EStructureLayer Layer        = EStructureLayer::Surface;

    // ── 硬條件（先條件、後機率）──
    TArray<FName>   BiomeIds;                    // 空＝任何群系；地下結構看「中心點正上方」的地表群系
    float           DepthMin = 0.f, DepthMax = 0.f;   // 地下：世界高度的比例（0～1）；中心 Y 一定在自然地表以下
    int32           MaxHeightDelta = 0;          // 地表：占地範圍內地表高度差上限（格）；0＝不檢查
    int32           MinWaterDepth = 0;           // 海床層：中心點水深至少幾格
    int32           SpawnProtectRadius = 0;      // 出生點周圍這麼多格內不生成（0＝不限）
    int32           SpawnGuaranteeRadius = 0;    // 出生點這麼多格內保證至少一座（0＝不保證）
    int32           GuaranteeRelaxFactor = 1;    // 保證找不到合格位置時，把 MaxHeightDelta 放寬幾倍再試

    // ── 尺寸 ──
    int32           RadiusMin = 16, RadiusMax = 16;   // 占地半徑（tile，不是格；Grain 6 時 6 tile＝1 格。2026-12-27 更正，原註解誤寫「格」）
    int32           HalfHeight = 8;                   // 占地垂直半高（tile，同上）

    // ── 數量與機率 ──
    int32           RegionMin = 0, RegionMax = 1;     // 每個區域（1024×1024 格）的數量下限／上限
    int32           MinEligibleForMin = 1;            // 區域內合格單元數 ≥ 這個值，下限才生效
    int32           SpacingCells = 2;                 // 間距（結構格）；單元邊長＝間距×128 格，每單元最多 1 座
    float           UnitProb = 0.2f;                  // 每個合格單元擲中的機率；≥ 1＝合格即放
    int32           Priority = 100;                   // 越小越先放；跨類距離與占地不重疊以先放的為準

    // 跨類距離（只需寫在其中一方；兩邊取較大者）
    TArray<FStructureCrossDistance> CrossDistances;

    // ── 遠景（docs/plan-lod-terrain.md 階段 4；世界觀相關資料，之後會調整，演算法只認欄位）──
    bool            bDrawInFarView = false;                       // 遠圈要不要畫簡化方塊（只有地表／空中層有意義）
    EMaterialType   FarMat         = EMaterialType::Stone_Cobble; // 遠景方塊用的材質（沿用既有材質，顏色接近計畫採用的遠景色）
    EMaterialType   FarMatOccupied = EMaterialType::Red_Clay;     // 被占領時的遠景材質（偏暗紅）；占領狀態接上遠景前先不使用
};

// 一座實際擺放的結構
struct FStructurePlacement
{
    FName       DefId;
    FName       StructureId;     // 穩定 Id：由定義 Id＋單元座標組成（存檔的結構狀態用它）
    FIntVector  Center = FIntVector::ZeroValue;   // 世界格座標（X、Z 水平；Y 向下增大）
    int32       Radius = 0;
    int32       HalfHeight = 0;
    uint32      SortKey = 0;     // 取捨用的固定優先值（越小越優先保留）
    bool        bForced = false; // 出生點保證的那一座（不會被上限拿掉）
};
