#include "UVisionOverlayWidget.h"
#include "DiagLog.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Math/RandomStream.h"
#include "SlateBrushHelpers.h"

namespace
{
    // 讓子元件鋪滿整個畫面
    void FillScreen(UWidget* W)
    {
        if (!W) { SC_EXIT(RuntimeExit, "檔案", "W"); return; }
        if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(W->Slot))
        {
            S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
            S->SetOffsets(FMargin(0.f));
        }
    }

    float Approach(float Cur, float Target, float UpPerSec, float DownPerSec, float Dt)
    {
        if (Cur < Target) { SC_EXIT(RuntimeExit, "檔案", "Cur_Target"); return FMath::Min(Target, Cur + UpPerSec * Dt); }
        return FMath::Max(Target, Cur - DownPerSec * Dt);
    }
}

// 程序化黑團貼圖：N 顆 metaball，半徑 5%～18%，純黑、不透明度 0.95、邊緣柔化。
UTexture2D* UVisionOverlayWidget::MakeBlobTexture(int32 Seed, int32 BlobCount)
{
    constexpr int32 N = 256;
    UTexture2D* Tex = UTexture2D::CreateTransient(N, N, PF_B8G8R8A8);
    if (!Tex) { SC_EXIT(RuntimeExit, "UVisionOverlayWidget::MakeBlobTexture", "Tex"); return nullptr; }

    struct FBlob { float X; float Y; float R; };
    TArray<FBlob> Blobs;
    FRandomStream Rng(Seed);
    for (int32 i = 0; i < BlobCount; ++i)
        Blobs.Add({ static_cast<float>(Rng.FRandRange(0.08f, 0.92f)), static_cast<float>(Rng.FRandRange(0.08f, 0.92f)), static_cast<float>(Rng.FRandRange(0.05f, 0.18f)) });

    TArray<FColor> Pixels;
    Pixels.SetNumUninitialized(N * N);
    for (int32 y = 0; y < N; ++y)
    {
        for (int32 x = 0; x < N; ++x)
        {
            const float U = (x + 0.5f) / N;
            const float V = (y + 0.5f) / N;
            float Field = 0.f;
            for (const FBlob& B : Blobs)
            {
                const float Dx = U - B.X, Dy = V - B.Y;
                Field += (B.R * B.R) / (Dx * Dx + Dy * Dy + 1e-5f);
            }
            // Field >= 1 為團內；0.85～1.15 之間做柔邊
            const float A = FMath::Clamp((Field - 0.85f) / 0.30f, 0.f, 1.f);
            Pixels[y * N + x] = FColor(0, 0, 0, (uint8)FMath::RoundToInt(A * 0.95f * 255.f));
        }
    }

    FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
    void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
    FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
    Mip.BulkData.Unlock();
    Tex->UpdateResource();
    return Tex;
}

void UVisionOverlayWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetVisibility(ESlateVisibility::HitTestInvisible);   // 不擋任何輸入

    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
    WidgetTree->RootWidget = Root;

    // 霧：下層模糊＋上層白色半透明
    FogBlur = WidgetTree->ConstructWidget<UBackgroundBlur>(UBackgroundBlur::StaticClass(), TEXT("FogBlur"));
    FogBlur->SetBlurStrength(0.f);
    Root->AddChild(FogBlur);
    FillScreen(FogBlur);
    FogBlur->SetVisibility(ESlateVisibility::Collapsed);

    FogTint = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("FogTint"));
    FogTint->SetBrush(MakeSolidBrush(FLinearColor(0.949f, 0.965f, 0.980f, 0.f)));
    Root->AddChild(FogTint);
    FillScreen(FogTint);
    FogTint->SetVisibility(ESlateVisibility::Collapsed);

    // 黑團：兩張程序化貼圖，各約 15% 遮蔽
    BlobTexA = MakeBlobTexture(11, 4);
    BlobTexB = MakeBlobTexture(23, 4);
    BlackA = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("BlackA"));
    BlackB = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("BlackB"));
    if (BlobTexA) BlackA->SetBrushFromTexture(BlobTexA, true);
    if (BlobTexB) BlackB->SetBrushFromTexture(BlobTexB, true);
    for (UImage* Img : { BlackA.Get(), BlackB.Get() })
    {
        Root->AddChild(Img);
        FillScreen(Img);
        Img->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.f));
        Img->SetVisibility(ESlateVisibility::Collapsed);
    }

    // 失明：整片黑
    BlindCover = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BlindCover"));
    BlindCover->SetBrush(MakeSolidBrush(FLinearColor(0.f, 0.f, 0.f, 0.f)));
    Root->AddChild(BlindCover);
    FillScreen(BlindCover);
    BlindCover->SetVisibility(ESlateVisibility::Collapsed);
}

void UVisionOverlayWidget::SetVisionState(bool bInFog, int32 InBlackLayers, bool bInBlind)
{
    bFogTarget   = bInFog;
    BlackTarget  = FMath::Clamp(InBlackLayers, 0, 3);
    bBlindTarget = bInBlind;
}

void UVisionOverlayWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    // 淡入／淡出：霧 0.2 秒進、0.5 秒出；黑 0.15 秒進、0.4 秒出；失明 0.1 秒進、0.3 秒出
    FogAlpha    = Approach(FogAlpha,    bFogTarget ? 1.f : 0.f,       5.f,   2.f,   InDeltaTime);
    BlackAAlpha = Approach(BlackAAlpha, BlackTarget >= 1 ? 1.f : 0.f, 6.67f, 2.5f,  InDeltaTime);
    BlackBAlpha = Approach(BlackBAlpha, BlackTarget >= 2 ? 1.f : 0.f, 6.67f, 2.5f,  InDeltaTime);
    BlindAlpha  = Approach(BlindAlpha,  bBlindTarget ? 1.f : 0.f,     10.f,  3.33f, InDeltaTime);
    DriftTime  += InDeltaTime;

    const bool bFogOn = FogAlpha > 0.001f;
    FogBlur->SetVisibility(bFogOn ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    FogTint->SetVisibility(bFogOn ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (bFogOn)
    {
        FogBlur->SetBlurStrength(6.f * FogAlpha);
        FogTint->SetBrush(MakeSolidBrush(FLinearColor(0.949f, 0.965f, 0.980f, 0.5f * FogAlpha)));
    }

    // 黑團緩慢飄移（約 3% 螢幕高度／秒的幅度，兩層方向不同）
    const FVector2D Vp = MyGeometry.GetLocalSize();
    const float Amp = Vp.Y * 0.03f;
    auto UpdateBlack = [&](UImage* Img, float Alpha, float Phase)
    {
        const bool bOn = Alpha > 0.001f;
        Img->SetVisibility(bOn ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        if (!bOn) { SC_EXIT(RuntimeExit, "UVisionOverlayWidget::NativeTick", "bOn"); return; }
        Img->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, Alpha));
        Img->SetRenderTranslation(FVector2D(FMath::Sin(DriftTime * 0.9f + Phase) * Amp,
                                            FMath::Cos(DriftTime * 0.7f + Phase) * Amp));
    };
    UpdateBlack(BlackA, BlackAAlpha, 0.f);
    UpdateBlack(BlackB, BlackBAlpha, 2.1f);

    const bool bBlindOn = BlindAlpha > 0.001f;
    BlindCover->SetVisibility(bBlindOn ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (bBlindOn)
        BlindCover->SetBrush(MakeSolidBrush(FLinearColor(0.f, 0.f, 0.f, BlindAlpha)));
}
