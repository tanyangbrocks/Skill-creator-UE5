// 採掘規則的 UE 轉接層（2027-01-02；docs/plan-採掘系統.md）：把工具、材質、形狀的遊戲資料餵給純 C++ 的 Mining::（MiningModel.h），
// 並產生「這次按下去要挖的格子」「採集力夠不夠」「要花幾秒」「色塊的形狀與顏色」。高亮與實際採掘共用同一份結果。
#pragma once
#include "CoreMinimal.h"
#include "GridPos.h"
#include "MaterialType.h"
#include "PlacementShape.h"
#include "MiningModel.h"

class FTileWorld3D;
class FPlacedObjectRegistry;
class UInventoryComponent;

namespace MiningAdapter
{
    struct FMineEval
    {
        bool  bValid = false;                 // 有目標、能評估
        Mining::FResult R;                    // 採掘時間、是否被擋、最難挖那格的匹配係數
        TArray<FGridPos> Tiles;               // 要高亮／摧毀的非空格（[0]＝中心格）
        int32 PerfectUnitId = 0;              // >0＝完美移除整個放置物
        Mining::ShapeKind Kind = Mining::ShapeKind::Cube;
        FIntVector MinCell = FIntVector::ZeroValue, MaxCell = FIntVector::ZeroValue;   // 形狀涵蓋的 tile 範圍（含空氣格；色塊用）
        FString BlockedMatName;               // 第一個採集力不夠的材質名稱（提示用）
        float TimeSec() const { return PerfectUnitId > 0 ? Mining::CapPerfectRemove(R.TimeSec) : R.TimeSec; }
    };

    // Inv 可為空（徒手）；SpeedMul＝整體速度倍率（1－疲勞）。CVar Mining.SpeedScale 會再乘上去。
    bool Evaluate(FTileWorld3D* TW, FPlacedObjectRegistry* Reg, const FIntVector& Center, EPlacementShape Shape, float SizeUnits,
                  bool bPerfectRemove, const UInventoryComponent* Inv, float SpeedMul, FMineEval& Out);

    float GlobalSpeedScale();   // Mining.SpeedScale
    Mining::ShapeKind KindOf(EPlacementShape S);
}
