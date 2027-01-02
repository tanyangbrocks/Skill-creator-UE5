#include "UStyleATitleArtWidget.h"
#include "DiagLog.h"
#include "UiStyleAssets.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Blueprint/WidgetTree.h"

namespace
{
    struct FTitleLayerDef { const TCHAR* Key; float L, T, W, H, AnchorX, AnchorY; int32 Z; float UvL, UvT, UvW, UvH; const TCHAR* Id; };
    const FTitleLayerDef kLayers[] = {
#include "TitleArtLayers.inc"
    };

    float Smooth(float A, float B, float X) { const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f); return T * T * (3.f - 2.f * T); }
}

void UStyleATitleArtWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>();
    Box->SetWidthOverride(CanvasW);
    Box->SetHeightOverride(CanvasH);
    UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
    Box->SetContent(Canvas);
    WidgetTree->RootWidget = Box;

    int32 Idx = 0;
    for (const FTitleLayerDef& D : kLayers)
    {
        UImage* Img = WidgetTree->ConstructWidget<UImage>();
        UTexture2D* Tex = UiStyle::Tex(D.Key);
        FSlateBrush B;
        B.SetResourceObject(Tex);
        B.DrawAs = ESlateBrushDrawType::Image;
        B.ImageSize = FVector2D(D.W, D.H);
        if (Tex && D.UvW > 0.f)   // 光點共用一張圖，只取 8x8 子區
        {
            const float TW = Tex->GetSizeX(), TH = Tex->GetSizeY();
            B.SetUVRegion(FBox2D(FVector2D(D.UvL / TW, D.UvT / TH), FVector2D((D.UvL + D.UvW) / TW, (D.UvT + D.UvH) / TH)));
        }
        Img->SetBrush(B);
        Img->SetVisibility(ESlateVisibility::HitTestInvisible);
        Img->SetRenderTransformPivot(FVector2D((D.AnchorX - D.L) / D.W, (D.AnchorY - D.T) / D.H));   // 樞紐＝(anchor_canvas-draw_rect.xy)/draw_rect.wh
        Img->SetRenderOpacity(0.f);
        if (UCanvasPanelSlot* S = Canvas->AddChildToCanvas(Img))
        {
            S->SetAutoSize(false);
            S->SetAnchors(FAnchors(0.f, 0.f, 0.f, 0.f));
            S->SetPosition(FVector2D(D.L, D.T));
            S->SetSize(FVector2D(D.W, D.H));
            S->SetZOrder(D.Z);
        }
        FLayerRt R; R.Img = Img; R.Id = D.Id; R.Base = FVector2D(D.L, D.T); R.Index = Idx++;
        Layers.Add(R);
    }
    SC_DIAG(TitleDiag, Info, TEXT("標題美術建立：%d 個圖層"), Layers.Num());
}

void UStyleATitleArtWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    Time += InDeltaTime;
    const float t = Time;
    constexpr float TwoPi = 2.f * PI;
    static const float ShardPeriod[6] = { 9.f, 10.f, 7.f, 9.f, 11.f, 8.f };
    static const float ShardAmp[6]    = { 1.f, 1.f, 3.f, 3.f, 3.f, 3.f };

    for (const FLayerRt& R : Layers)
    {
        if (!R.Img) { SC_EXIT(RuntimeExit, "UStyleATitleArtWidget::NativeTick", "R_Img"); continue; }
        const FString& Id = R.Id;
        float Fade = Smooth(0.55f, 1.45f, t);   // 其餘圖層
        float Alpha = 1.f, Angle = 0.f;
        FVector2D Off = FVector2D::ZeroVector;

        if (Id == TEXT("G01_lettering")) Fade = Smooth(0.f, 0.65f, t);
        else if (Id == TEXT("G02_deity")) { Fade = Smooth(0.85f, 1.6f, t); Alpha = 0.97f + 0.03f * FMath::Sin(TwoPi * t / 14.f); }
        else if (Id == TEXT("G03_fissure")) Fade = Smooth(1.2f, 1.85f, t);
        else if (Id == TEXT("G04_puncture")) Fade = Smooth(1.4f, 1.9f, t);
        else if (Id == TEXT("G06_pearl")) { Fade = Smooth(0.8f, 1.3f, t); Alpha = 0.925f + 0.075f * FMath::Sin(TwoPi * t / 5.5f); }
        else if (Id == TEXT("V02_halo_inner")) Angle = FMath::Fmod(t, 120.f) / 120.f * 360.f;   // 順時針 120 秒一圈
        else if (Id.StartsWith(TEXT("G05_shard_")))
        {
            const int32 J = FMath::Clamp(FCString::Atoi(*Id.RightChop(10)) - 1, 0, 5);
            Fade = Smooth(1.65f + 0.07f * (J + 1), 2.35f, t);
            const float In = Smooth(0.f, 1.f, t);   // 第一秒 smoothstep 進入
            const float Ph = TwoPi * t / ShardPeriod[J] + J;
            Off = FVector2D(ShardAmp[J] * FMath::Sin(Ph), ShardAmp[J] * 0.6f * FMath::Cos(Ph)) * In;
        }
        else if (Id.StartsWith(TEXT("G07_fairy_")))
        {
            const int32 J = FCString::Atoi(*Id.RightChop(10)) - 1;
            Fade = Smooth(1.85f, 2.45f, t);
            const float In = Smooth(0.f, 1.f, t);
            Off = FVector2D(1.5f * FMath::Sin(TwoPi * t / 8.f + 2.f * J), 2.5f * FMath::Sin(TwoPi * t / 10.f + 2.f * J)) * In;
        }
        else if (Id.StartsWith(TEXT("V04_mote_")))
        {
            static const float MoteT[6] = { 5.f, 6.f, 7.f, 5.5f, 6.5f, 8.f };
            const int32 J = FMath::Clamp(FCString::Atoi(*Id.RightChop(9)) - 1, 0, 5);
            Alpha = 0.8f + 0.2f * FMath::Sin(TwoPi * t / MoteT[J] + J);
            Fade = Smooth(1.85f, 2.45f, t);
        }
        R.Img->SetRenderOpacity(Fade * Alpha);
        R.Img->SetRenderTranslation(Off);
        R.Img->SetRenderTransformAngle(Angle);
    }
    if (!bLogged && t > 3.f)
    {
        bLogged = true;
        SC_DIAG(TitleDiag, Info, TEXT("標題美術已播放 %.1f 秒，圖層 %d"), t, Layers.Num());
    }
}
