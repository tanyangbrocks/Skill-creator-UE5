#include "UFrameKitBox.h"
#include "DiagLog.h"
#include "FrameKitLayout.h"
#include "UiStyleAssets.h"
#include "Engine/Texture2D.h"
#include "Widgets/SLeafWidget.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateBrush.h"

// ── Slate 端：每次繪製依 AllottedGeometry 的大小重新組裝 ──
class SFrameKitBox : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SFrameKitBox) {}
    SLATE_END_ARGS()
    void Construct(const FArguments&, UFrameKitBox* InOwner) { Owner = InOwner; }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1.0, 1.0); }

    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Clip, FSlateWindowElementList& Out, int32 Layer,
                          const FWidgetStyle& Style, bool bParentEnabled) const override
    {
        UFrameKitBox* O = Owner.Get();
        if (!O) { SC_EXIT(RuntimeExit, "檔案", "O"); return Layer; }
        const FVector2f Sz = G.GetLocalSize();
        const float W = Sz.X, H = Sz.Y;
        if (W < 1.f || H < 1.f) { SC_EXIT(RuntimeExit, "檔案", "W_1_f_H_1_f"); return Layer; }
        const FLinearColor Tint = Style.GetColorAndOpacityTint();
        int32 GlowLayer = Layer, CoreLayer = Layer + 1;

        // 一件零件：在貼圖座標 CropMin～CropMax 內取 UV，讓貼圖上的 AnchorTex 落在本地座標 DestAnchor，繞 AnchorTex 旋轉 Angle（弧度，順時針為正）
        auto Draw = [&](const FName& Piece, FVector2f CropMin, FVector2f CropMax, FVector2f AnchorTex, FVector2f DestAnchor, float Angle, int32 L)
        {
            UTexture2D* T = O->GetKitTexture(Piece);
            if (!T) { SC_EXIT(RuntimeExit, "檔案", "T"); return; }
            const FVector2f TexSize(float(T->GetSizeX()), float(T->GetSizeY()));
            FSlateBrush B;
            B.SetResourceObject(T);
            B.ImageSize = FVector2D(TexSize);
            B.DrawAs = ESlateBrushDrawType::Image;
            B.SetUVRegion(FBox2f(CropMin / TexSize, CropMax / TexSize));
            const FVector2f Size = (CropMax - CropMin) / FrameKit::PxPerLogical;
            const FVector2f Rel = (AnchorTex - CropMin) / FrameKit::PxPerLogical;
            const FPaintGeometry PG = G.ToPaintGeometry(Size, FSlateLayoutTransform(DestAnchor - Rel));
            if (FMath::IsNearlyZero(Angle)) FSlateDrawElement::MakeBox(Out, L, PG, &B, ESlateDrawEffect::None, Tint);
            else FSlateDrawElement::MakeRotatedBox(Out, L, PG, &B, ESlateDrawEffect::None, Angle, TOptional<FVector2D>(FVector2D(Rel)), FSlateDrawElement::RelativeToElement, Tint);
        };
        auto DrawWhole = [&](const FName& Piece, FVector2f AnchorTex, FVector2f Dest, float Angle, int32 L)
        {
            UTexture2D* T = O->GetKitTexture(Piece);
            if (!T) { SC_EXIT(RuntimeExit, "檔案", "T"); return; }
            Draw(Piece, FVector2f(0.f, 0.f), FVector2f(float(T->GetSizeX()), float(T->GetSizeY())), AnchorTex, Dest, Angle, L);
        };
        constexpr float PI_2 = UE_HALF_PI;

        if (O->bRing)
        {
            const float D = FMath::Min(W, H);
            const FVector2f C(W * 0.5f, H * 0.5f);
            // 環的整圖依直徑等比縮放：整圖邊長＝ 1056×D÷896（結構外徑 448 貼圖像素）；環與光暈同心，中央保持透明
            const float Side = FrameKit::RingDrawSize(D);
            auto DrawRing = [&](const FName& Piece, int32 L)
            {
                UTexture2D* T = O->GetKitTexture(Piece);
                if (!T) { SC_EXIT(RuntimeExit, "檔案", "T"); return; }
                FSlateBrush B; B.SetResourceObject(T); B.ImageSize = FVector2D(float(T->GetSizeX()), float(T->GetSizeY())); B.DrawAs = ESlateBrushDrawType::Image;
                const FPaintGeometry PG = G.ToPaintGeometry(FVector2f(Side, Side), FSlateLayoutTransform(C - FVector2f(Side * 0.5f, Side * 0.5f)));
                FSlateDrawElement::MakeBox(Out, L, PG, &B, ESlateDrawEffect::None, Tint);
            };
            DrawRing(TEXT("K3_ring_glow"), GlowLayer);
            DrawRing(O->bThickRing ? TEXT("K3_ring_thick") : TEXT("K3_ring_thin"), CoreLayer);
            if (O->bMidDiamonds && D >= 96.f)
            {
                // 八個掛點菱形（一件依 45 度旋轉）：0＝正北、順時針；下尖端壓在結構外徑上，本體朝外
                for (int32 k = 0; k < 8; ++k)
                {
                    const float Th = FMath::DegreesToRadians(45.f * k);
                    DrawWhole(TEXT("K3_mount_diamond"), FVector2f(26.f, 48.f), C + FVector2f(FMath::Sin(Th), -FMath::Cos(Th)) * (D * 0.5f), Th, CoreLayer + 1);
                }
            }
            SC_EXIT(RuntimeExit, "檔案", "O_bRing");
            return CoreLayer + 2;
        }

        if (!FrameKit::Supported(W, H)) { SC_EXIT(RuntimeExit, "檔案", "FrameKit_Supported_W_H"); return Layer; }
        const int32 Tier = O->ForcedTier >= 0 ? O->ForcedTier : FrameKit::PickTier(W, H);
        const FrameKit::FTier& TI = FrameKit::TierOf(Tier);
        const float E = TI.ExtentLogical;
        const FString CornerKey = FString::Printf(TEXT("K1_corner_%s"), TI.Key);
        const FName Corner(*CornerKey), CornerGlow(*(CornerKey + TEXT("_glow")));

        // 四個角（以左上為基準，其餘旋轉；錨點＝貼圖 (40,40)＝外緣結構角）
        struct FCorner { FVector2f P; float A; };
        const FCorner Cs[4] = { { FVector2f(0.f, 0.f), 0.f }, { FVector2f(W, 0.f), PI_2 }, { FVector2f(W, H), 2.f * PI_2 }, { FVector2f(0.f, H), -PI_2 } };
        for (const FCorner& C : Cs) DrawWhole(CornerGlow, FVector2f(40.f, 40.f), C.P, C.A, GlowLayer);
        for (const FCorner& C : Cs) DrawWhole(Corner, FVector2f(40.f, 40.f), C.P, C.A, CoreLayer);

        // 四條邊：起點＝角結構範圍之後；每片 128 邏輯；變體 v1,v2,v3,v2；剩餘用 guard 裁切
        struct FSide { FVector2f Start; FVector2f Dir; float A; float Len; };
        const FSide Ss[4] = { { FVector2f(E, 0.f), FVector2f(1.f, 0.f), 0.f, W - 2.f * E },
                              { FVector2f(W, E), FVector2f(0.f, 1.f), PI_2, H - 2.f * E },
                              { FVector2f(W - E, H), FVector2f(-1.f, 0.f), 2.f * PI_2, W - 2.f * E },
                              { FVector2f(0.f, H - E), FVector2f(0.f, -1.f), -PI_2, H - 2.f * E } };
        for (const FSide& S : Ss)
        {
            int32 Whole = 0; float Rem = 0.f;
            FrameKit::EdgeRun(S.Len, Whole, Rem);
            for (int32 k = 0; k < Whole; ++k)
            {
                const FVector2f Pos = S.Start + S.Dir * (FrameKit::EdgeTileLogical * k);
                const FString Id = FString::Printf(TEXT("K1_edge_v%d"), FrameKit::EdgeVariant(k));
                Draw(FName(*(Id + TEXT("_glow"))), FVector2f(16.f, 0.f), FVector2f(272.f, 88.f), FVector2f(16.f, 40.f), Pos, S.A, GlowLayer);
                Draw(FName(*Id), FVector2f(16.f, 0.f), FVector2f(272.f, 88.f), FVector2f(16.f, 40.f), Pos, S.A, CoreLayer);
            }
            if (Rem > 0.f)
            {
                const FVector2f Pos = S.Start + S.Dir * (FrameKit::EdgeTileLogical * Whole);
                const float Px = 16.f + Rem * FrameKit::PxPerLogical;
                Draw(TEXT("K1_edge_guard_glow"), FVector2f(16.f, 0.f), FVector2f(Px, 88.f), FVector2f(16.f, 40.f), Pos, S.A, GlowLayer);
                Draw(TEXT("K1_edge_guard"), FVector2f(16.f, 0.f), FVector2f(Px, 88.f), FVector2f(16.f, 40.f), Pos, S.A, CoreLayer);
            }
        }

        // 四邊中點的菱形（錨點＝下尖端；本體朝外）
        if (O->bMidDiamonds && FrameKit::ShowMidDiamond(W, H))
        {
            DrawWhole(TEXT("K1_mid_diamond"), FVector2f(26.f, 48.f), FVector2f(W * 0.5f, 0.f), 0.f, CoreLayer + 1);
            DrawWhole(TEXT("K1_mid_diamond"), FVector2f(26.f, 48.f), FVector2f(W, H * 0.5f), PI_2, CoreLayer + 1);
            DrawWhole(TEXT("K1_mid_diamond"), FVector2f(26.f, 48.f), FVector2f(W * 0.5f, H), 2.f * PI_2, CoreLayer + 1);
            DrawWhole(TEXT("K1_mid_diamond"), FVector2f(26.f, 48.f), FVector2f(0.f, H * 0.5f), -PI_2, CoreLayer + 1);
        }
        // 右上如意、左下火焰尾（大小依短邊分檔，不足就不顯示）
        if (O->bOrnaments)
        {
            const int32 Ru = FrameKit::RuyiSize(W, H), Ta = FrameKit::TailSize(W, H);
            if (Ru == 1) DrawWhole(TEXT("K6_ruyi_small"), FVector2f(196.48f, 73.f), FVector2f(W, 0.f), 0.f, CoreLayer + 1);
            else if (Ru == 2) DrawWhole(TEXT("K6_ruyi_large"), FVector2f(316.8f, 112.f), FVector2f(W, 0.f), 0.f, CoreLayer + 1);
            const float Root = 12.f;   // tailRootOverlapPx 24 貼圖像素
            if (Ta == 1) DrawWhole(TEXT("K6_flame_tail_medium"), FVector2f(272.f, 43.8f), FVector2f(Root, H), 0.f, CoreLayer + 1);
            else if (Ta == 2) DrawWhole(TEXT("K6_flame_tail_bold"), FVector2f(400.f, 57.68f), FVector2f(Root, H), 0.f, CoreLayer + 1);
        }
        return CoreLayer + 2;
    }

private:
    TWeakObjectPtr<UFrameKitBox> Owner;
};

UFrameKitBox::UFrameKitBox() { SetVisibility(ESlateVisibility::HitTestInvisible); }

UTexture2D* UFrameKitBox::GetKitTexture(const FName& Piece)
{
    if (TObjectPtr<UTexture2D>* F = TexCache.Find(Piece)) { SC_EXIT(RuntimeExit, "UFrameKitBox::GetKitTexture", "TObjectPtr_UTexture2D_F_TexCache_Find_Piece"); return F->Get(); }
    if (Missing.Contains(Piece)) { SC_EXIT(RuntimeExit, "UFrameKitBox::GetKitTexture", "Missing_Contains_Piece"); return nullptr; }
    UTexture2D* T = UiStyle::Tex(FName(*(FString(TEXT("A_R6_")) + Piece.ToString())));
    if (T) TexCache.Add(Piece, T); else Missing.Add(Piece);
    return T;
}

bool UFrameKitBox::KitAvailable()
{
    return UiStyle::Tex(TEXT("A_R6_K1_corner_r24")) && UiStyle::Tex(TEXT("A_R6_K1_edge_v1")) && UiStyle::Tex(TEXT("A_R6_K1_edge_guard"));
}

TSharedRef<SWidget> UFrameKitBox::RebuildWidget()
{
    Slate = SNew(SFrameKitBox, this);
    return Slate.ToSharedRef();
}

void UFrameKitBox::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren);
    Slate.Reset();
}
