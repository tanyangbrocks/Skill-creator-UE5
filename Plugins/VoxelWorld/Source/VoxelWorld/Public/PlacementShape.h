#pragma once
#include "CoreMinimal.h"

// 玩家放置形狀（對應 Godot PlacementShape.cs R-6a）
enum class EPlacementShape : uint8
{
    Single    = 0,   // 單一 tile
    Cube      = 1,   // N×N×N 立方體
    Sphere    = 2,   // 球形（半徑 R）
    Cylinder  = 3,   // 垂直圓柱（半徑 R，高 H）
    Flat      = 4,   // 平面（N×N，高度 1）
};

struct VOXELWORLD_API FPlacementShape
{
    // 取得指定形狀的所有相對偏移（相對於中心 tile）
    static TArray<FIntVector> GetOffsets(EPlacementShape Shape, int32 Radius);

    // 2026-12-27（使用者定案）：形狀大小以「格」（＝Grain）為單位，並對齊格線。
    // SizeUnits＝邊長（格，可為 0.5、1.5…；球形＝直徑、圓柱＝直徑與高、平面＝邊長）；預設 1 格。
    // 邊長 tile 數＝round(SizeUnits × Grain)，至少 1。Center＝命中（或放置）的那個 tile。
    // 對齊規則：邊長 ≤ 1 格 → 以邊長為間隔對齊（1 格就是整個格子）；邊長 > 1 格 → 以命中點所在格為基準、對齊格線，
    //   超出 1 格的部分偏向 +方向（偶數倍無法置中）。平面只取 Center 所在的那一層。單格形狀永遠只有 Center。
    // 回傳的是「相對 Center 的偏移」（含 (0,0,0)，因為對齊後的範圍必含 Center），呼叫端的寫法與 GetOffsets 相同。
    static TArray<FIntVector> GetAlignedOffsets(EPlacementShape Shape, float SizeUnits, const FIntVector& Center);
    static int32 SizeTiles(float SizeUnits);   // 大小（格）→ 邊長 tile 數

private:
    static TArray<FIntVector> CubeOffsets(int32 Radius);
    static TArray<FIntVector> SphereOffsets(int32 Radius);
    static TArray<FIntVector> CylinderOffsets(int32 Radius, int32 Height);
    static TArray<FIntVector> FlatOffsets(int32 Radius);
};
