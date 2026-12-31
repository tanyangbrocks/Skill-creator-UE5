#pragma once
// 投射物分裂規則（純函數，docs/設定-定義圖騰與呼叫.md §六）：飛行中的投射物飛裂成 N 個。
// 數量 2～12（預設 3）、散開 30°（總角度）、每個傷害＝原傷害÷N、世代上限 2（原投射物＝第 0 代）、MP 成本 3＋N。
#include "CoreMinimal.h"

namespace ProjectileSplit
{
    constexpr int32 MinPieces     = 2;
    constexpr int32 MaxPieces     = 12;
    constexpr int32 DefaultPieces = 3;
    constexpr int32 MaxGeneration = 2;       // 系統上限：到達的投射物不再執行定義圖騰（不能再分裂）【我補的】
    constexpr float SpreadDegrees = 30.f;    // 新投射物相對原方向的總散開角度（圓錐全角）

    ABILITYSYSTEM_API int32 ClampPieces(float N);                 // 四捨五入並夾在 2～12
    ABILITYSYSTEM_API float DamageEach(float Damage, int32 N);    // 原傷害÷N，總傷害不變
    ABILITYSYSTEM_API int32 MpCost(int32 N);                      // 3＋N
    inline bool CanRunDefine(int32 Generation) { return Generation < MaxGeneration; }   // 世代 < 上限才會（再）執行定義圖騰

    // N 個方向：沿著原方向 Forward 的圓錐（全角 SpreadDeg）均勻分佈在一圈上；回傳單位向量
    ABILITYSYSTEM_API TArray<FVector> Directions(const FVector& Forward, int32 N, float SpreadDeg = SpreadDegrees);
}
