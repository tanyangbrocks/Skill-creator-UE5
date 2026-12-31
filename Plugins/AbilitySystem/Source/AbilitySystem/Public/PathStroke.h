#pragma once
// 自訂路徑（戰技修飾「自訂路徑」，docs/設定-戰技與投射物修飾.md）：玩家畫的一筆線，存成文字「前,側;前,側;…」。
// 座標與尺寸無關：前＝0～1（沿面向往前）、側＝−1～1（以面向為準，正＝右）；執行時再乘上實際長度（格→tile）。
// 純函數，不依賴遊戲（外掛規則）。
#include "CoreMinimal.h"

namespace PathStroke
{
    constexpr int32 MaxPoints = 16;        // 存檔／執行最多保留的點數【我補的】
    ABILITYSYSTEM_API TArray<FVector2D> Parse(const FString& Text);
    ABILITYSYSTEM_API FString Serialize(const TArray<FVector2D>& Pts);
    // 依弧長均勻重採樣成最多 MaxPoints 個點，並夾進合法範圍；少於 2 個點回傳空陣列
    ABILITYSYSTEM_API TArray<FVector2D> Resample(const TArray<FVector2D>& Pts, int32 MaxCount = MaxPoints);
    // 點到折線的最短距離（同單位）
    ABILITYSYSTEM_API float DistanceToPolyline(const TArray<FVector2D>& Poly, const FVector2D& P);
}
