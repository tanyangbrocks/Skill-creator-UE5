#pragma once
// HUD 版面計算（純函數；docs/plan-hud-ui-layout.md §二）
// 單位＝設計像素（螢幕寬高要傳「已除過 DPI 縮放」的值）。座標原點在左上，Y 向下。
#include "CoreMinimal.h"

namespace HudLayout
{
    struct FRect
    {
        float X = 0.f, Y = 0.f, W = 0.f, H = 0.f;
        float Right()  const { return X + W; }
        float Bottom() const { return Y + H; }
        bool  Overlaps(const FRect& O) const { return X < O.Right() && O.X < Right() && Y < O.Bottom() && O.Y < Bottom(); }
    };

    struct FParams
    {
        float M = 16.f;              // 邊距（環與小地圖離螢幕邊緣）
        float G = 12.f;              // 面板間距（面板與環／小地圖／生存條之間、面板與中央欄之間）
        float g = 8.f;               // 物品欄與加工面板之間的小間距
        float S = 120.f;             // 環與小地圖邊長（兩者相同）
        float SurvivalTopFromBottom = 230.f;   // 左下生存條頂端離螢幕下緣的距離
        float MinCell = 44.f;        // 物品欄格子最小邊長
        float MinCraftH = 120.f;     // 加工面板最小高度
        int32 TotalSlots = 30;       // 物品欄格子總數（熱鍵列＋背包）
        float HeaderH = 22.f;        // 物品欄標題列高度
    };

    struct FResult
    {
        FRect Ring, Map, Quest, Equip, Inventory, Crafting;
        FRect QuestHidden, EquipHidden, InventoryHidden, CraftingHidden;   // 收起位置（螢幕外），滑動動畫用
        int32 InvCols = 0, InvRows = 0;
        float InvCell = 0.f;   // 格子邊長（正方形）；格子區在 Inventory 矩形內置中，標題列在上方
    };

    SKILLCREATORCORE_API FResult Compute(float ScreenW, float ScreenH, const FParams& P = FParams());
}
