// 外框零件組（第六輪 Phase1，docs/plan-frame-kit.md）的版面純函式：只算「該用哪一檔角、幾片邊、哪些裝飾要不要顯示」，不碰 UObject，可離線測試。
// 座標都是邏輯單位（貼圖是 2 倍，邏輯＝貼圖像素÷2）。規則出處：StyleA_FrameKit_R6_Phase1_v1 的 kit.json rules 與 INTEGRATION.md。
#pragma once
#include "CoreMinimal.h"

namespace FrameKit
{
    constexpr float PxPerLogical = 2.f;
    constexpr float EdgeTileLogical = 128.f;      // 邊的一片：repeatRect 256 貼圖像素
    constexpr float EdgeMinLogical = 32.f;        // 矩形短邊下限

    struct FTier { const TCHAR* Key; float ExtentLogical; float MinPanel; };   // 角的結構範圍（貼圖 32／56／104 像素）
    inline const FTier& TierOf(int32 Index)
    {
        static const FTier T[3] = { { TEXT("r12"), 16.f, 32.f }, { TEXT("r24"), 28.f, 56.f }, { TEXT("r48"), 52.f, 104.f } };
        return T[FMath::Clamp(Index, 0, 2)];
    }
    // 依短邊挑圓角檔（GPT 證明圖的做法：120→r12、200～300→r24、400→r48）；再確認 minPanel 放得下，放不下就降一檔
    inline int32 PickTier(float W, float H)
    {
        const float S = FMath::Min(W, H);
        int32 I = S < 160.f ? 0 : (S < 360.f ? 1 : 2);
        while (I > 0 && S < TierOf(I).MinPanel) { --I; }
        return I;
    }
    inline bool Supported(float W, float H) { return W >= EdgeMinLogical && H >= EdgeMinLogical; }

    // 邊的切片：整片數與剩餘長度（剩餘用 guard 裁切）。L＝該邊結構長度（已扣兩端角的範圍）
    inline void EdgeRun(float L, int32& OutWhole, float& OutRemainder)
    {
        L = FMath::Max(0.f, L);
        OutWhole = FMath::FloorToInt(L / EdgeTileLogical);
        OutRemainder = L - OutWhole * EdgeTileLogical;
        if (OutRemainder < 0.01f) OutRemainder = 0.f;
    }
    // 邊的變體順序 v1,v2,v3,v2（kit.json rules.variantOrder）
    inline int32 EdgeVariant(int32 TileIndex) { static const int32 Ord[4] = { 1, 2, 3, 2 }; return Ord[TileIndex & 3]; }

    inline bool ShowMidDiamond(float W, float H) { return FMath::Min(W, H) >= 96.f; }
    // 右上如意：短邊 ≥180 用小、≥320 用大；不足不顯示。左下火焰尾：≥160 顯示，≥320 用粗
    inline int32 RuyiSize(float W, float H) { const float S = FMath::Min(W, H); return S >= 320.f ? 2 : (S >= 180.f ? 1 : 0); }
    inline int32 TailSize(float W, float H) { const float S = FMath::Min(W, H); return S >= 320.f ? 2 : (S >= 160.f ? 1 : 0); }
    // 圓：整圖邊長（邏輯）＝ 1056 × 直徑 ÷ 896（結構外徑 896 貼圖像素）
    inline float RingDrawSize(float Diameter) { return 1056.f * Diameter / 896.f; }
}
