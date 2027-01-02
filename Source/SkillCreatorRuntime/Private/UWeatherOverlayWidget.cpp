#include "UWeatherOverlayWidget.h"
#include "DiagLog.h"
#include "UWeatherSubsystem.h"
#include "Engine/World.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace { constexpr int32 MaxDrops = 700; }

void UWeatherOverlayWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetVisibility(ESlateVisibility::HitTestInvisible);   // 不擋任何輸入
}

void UWeatherOverlayWidget::OnLightning(float DistUnits)
{
    Flash = FMath::Clamp(1.f - DistUnits / 60.f, 0.35f, 1.f);   // 越近越亮（距離單位：格）
}

void UWeatherOverlayWidget::NativeTick(const FGeometry& Geo, float Dt)
{
    Super::NativeTick(Geo, Dt);
    UWeatherSubsystem* WS = GetWorld() ? GetWorld()->GetSubsystem<UWeatherSubsystem>() : nullptr;
    if (!WS) { SC_EXIT(RuntimeExit, "UWeatherOverlayWidget::NativeTick", "WS"); return; }
    if (!bBound) { bBound = true; WS->OnLightning.AddUObject(this, &UWeatherOverlayWidget::OnLightning); }
    Time += Dt;
    const Weather::FSample& S = WS->GetCurrent();
    const float TargetOutdoor = WS->IsPlayerExposed() ? 1.f : 0.f;
    OutdoorMix = FMath::FInterpTo(OutdoorMix, TargetOutdoor, Dt, 2.f);
    PrecipKind = S.PrecipKind;
    PrecipIntensity = S.PrecipIntensity;
    WindSpeed = S.WindSpeed;
    const FVector2D W2 = WS->GetWindVector();
    Wind = FVector2D(W2.X * FMath::Clamp(S.WindSpeed / 20.f, 0.f, 1.f) * 0.5f, 0.f);   // 只取水平分量讓雨雪斜飄
    // 天色與霧：能見度低→蒙一層霧；雲量與降水→整體變暗
    Haze = FMath::Clamp((1.f - S.Visibility) * 0.7f, 0.f, 0.6f);
    Dim = FMath::Clamp(S.CloudCover * 0.18f + S.PrecipIntensity * 0.12f, 0.f, 0.35f) * (S.bIsDay ? 1.f : 0.5f);
    HazeColor = PrecipKind == 3 ? FLinearColor(0.78f, 0.6f, 0.32f, 1.f) : (PrecipKind == 2 ? FLinearColor(0.92f, 0.94f, 1.f, 1.f) : FLinearColor(0.6f, 0.65f, 0.72f, 1.f));
    Flash = FMath::Max(0.f, Flash - Dt * 5.f);   // 閃光約 0.2 秒衰減

    // 粒子：雨（快、細長、順風斜）、雪（慢、晃）、沙塵（橫飛）
    const float Amount = PrecipIntensity * OutdoorMix;
    const float Rate = PrecipKind == 1 ? 520.f : PrecipKind == 2 ? 160.f : PrecipKind == 3 ? 300.f : 0.f;   // 每秒生成數（強度 1 時）
    if (PrecipKind != 0 && Amount > 0.02f)
    {
        Spawn += Rate * Amount * Dt;
        while (Spawn >= 1.f && Drops.Num() < MaxDrops)
        {
            Spawn -= 1.f;
            FDrop D; D.Seed = FMath::FRand() * 6.28318f;
            if (PrecipKind == 3) { D.P = FVector2D(-0.05f, FMath::FRand()); D.Speed = FMath::FRandRange(0.9f, 1.6f); D.Len = FMath::FRandRange(0.03f, 0.08f); }
            else { D.P = FVector2D(FMath::FRandRange(-0.15f, 1.05f), -0.05f); D.Speed = PrecipKind == 1 ? FMath::FRandRange(1.1f, 1.7f) : FMath::FRandRange(0.12f, 0.3f); D.Len = PrecipKind == 1 ? FMath::FRandRange(0.02f, 0.05f) : 0.f; }
            Drops.Add(D);
        }
        if (Spawn > 3.f) Spawn = 0.f;
    }
    for (int32 i = Drops.Num() - 1; i >= 0; --i)
    {
        FDrop& D = Drops[i];
        if (PrecipKind == 3) { D.P.X += (D.Speed + Wind.X * 2.f) * Dt; D.P.Y += FMath::Sin(Time * 3.f + D.Seed) * 0.02f * Dt; }
        else if (PrecipKind == 2) { D.P.Y += D.Speed * Dt; D.P.X += (Wind.X * 1.5f + FMath::Sin(Time * 1.5f + D.Seed) * 0.05f) * Dt; }
        else { D.P.Y += D.Speed * Dt; D.P.X += Wind.X * 1.2f * Dt; }
        const bool bOut = D.P.Y > 1.05f || D.P.X > 1.1f || D.P.X < -0.2f;
        if (bOut || PrecipKind == 0) Drops.RemoveAtSwap(i);
    }
}

int32 UWeatherOverlayWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out,
                                         int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
    Layer = Super::NativePaint(Args, Geo, Cull, Out, Layer, Style, bParentEnabled);
    const FVector2D Size = Geo.GetLocalSize();
    if (Size.X <= 1.f || Size.Y <= 1.f) { SC_EXIT(RuntimeExit, "UWeatherOverlayWidget::NativePaint", "Size_X_1_f_Size_Y_1_f"); return Layer; }
    const FSlateBrush* White = FCoreStyle::Get().GetBrush("GenericWhiteBox");
    auto Fill = [&](FLinearColor C, int32 L)
    {
        if (C.A <= 0.003f) { SC_EXIT(RuntimeExit, "UWeatherOverlayWidget::NativePaint", "C_A_0_003f"); return; }
        FSlateDrawElement::MakeBox(Out, L, Geo.ToPaintGeometry(), White, ESlateDrawEffect::None, C);
    };
    const int32 L0 = Layer + 1;
    // 天色：整體變暗（室內淡出）
    Fill(FLinearColor(0.02f, 0.03f, 0.06f, Dim * OutdoorMix), L0);
    // 霧／沙塵／雪霾
    FLinearColor Hz = HazeColor; Hz.A = Haze * OutdoorMix;
    Fill(Hz, L0 + 1);
    // 粒子
    if (PrecipKind != 0 && PrecipIntensity * OutdoorMix > 0.02f)
    {
        const FVector2D Slant(Wind.X * 0.06f, 0.f);
        for (const FDrop& D : Drops)
        {
            const FVector2D P(D.P.X * Size.X, D.P.Y * Size.Y);
            if (PrecipKind == 1)
            {
                const FVector2D Tail = P - FVector2D(Slant.X * Size.X + Wind.X * 6.f, D.Len * Size.Y);
                FSlateDrawElement::MakeLines(Out, L0 + 2, Geo.ToPaintGeometry(), TArray<FVector2D>{ Tail, P }, ESlateDrawEffect::None, FLinearColor(0.75f, 0.82f, 0.95f, 0.55f * OutdoorMix), true, 1.2f);
            }
            else if (PrecipKind == 2)
            {
                FSlateDrawElement::MakeLines(Out, L0 + 2, Geo.ToPaintGeometry(), TArray<FVector2D>{ P, P + FVector2D(0.5f, 0.5f) }, ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, 0.85f * OutdoorMix), true, 3.f);
            }
            else
            {
                const FVector2D Tail = P - FVector2D(D.Len * Size.X * (1.f + WindSpeed / 25.f), 0.f);
                FSlateDrawElement::MakeLines(Out, L0 + 2, Geo.ToPaintGeometry(), TArray<FVector2D>{ Tail, P }, ESlateDrawEffect::None, FLinearColor(0.85f, 0.7f, 0.4f, 0.45f * OutdoorMix), true, 1.6f);
            }
        }
    }
    // 閃電白閃（室內也看得到一點）
    Fill(FLinearColor(1.f, 1.f, 1.f, Flash * (0.35f + 0.5f * OutdoorMix)), L0 + 3);
    return L0 + 4;
}
