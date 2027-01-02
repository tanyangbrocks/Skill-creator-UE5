#include "UStyleAClickFXWidget.h"
#include "ClickFXConfig.h"
#include "UiStyleAssets.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/DrawElements.h"
#include "HAL/IConsoleManager.h"
#include "DiagLog.h"

// 開關與參數（主控台變數，改了立即生效）
static TAutoConsoleVariable<int32> CVarClickFXReduced(TEXT("ui.ClickFX.Reduced"), 0, TEXT("點擊特效低動態：只顯示淡核（0 關 1 開）"));
static TAutoConsoleVariable<float> CVarClickFXSize(TEXT("ui.ClickFX.Size"), ClickFX::DefaultForegroundPx, TEXT("點擊特效前景構圖跨度（設計 px，包規格 64～80）"));

namespace
{
    constexpr int32 InkCount = 3;                 // C04、C05、C06
    constexpr int32 InkArt[InkCount] = { ClickFX::Art_C04, ClickFX::Art_C05, ClickFX::Art_C06 };
    const TCHAR* InkMaskKey[InkCount] = { TEXT("A_clickfx_C04_color_ink_progress"), TEXT("A_clickfx_C05_ink_left_progress"), TEXT("A_clickfx_C06_ink_down_progress") };

    float Clamp01(float X) { return FMath::Clamp(X, 0.f, 1.f); }
    float Sm(float A, float B, float X) { const float Q = Clamp01((X - A) / (B - A)); return Q * Q * (3.f - 2.f * Q); }
    float EaseOut(float X) { return 1.f - FMath::Pow(1.f - Clamp01(X), 3.f); }
    float MixF(float A, float B, float T) { return A + (B - A) * T; }

    FVector2f Bezier(const FVector2f& A, const FVector2f& B, const FVector2f& C, const FVector2f& D, float Q)
    {
        const float U = 1.f - Q;
        return A * (U * U * U) + B * (3.f * U * U * Q) + C * (3.f * U * Q * Q) + D * (Q * Q * Q);
    }

    // runtime.js fairyPosition：Id 0＝左上 C09、1＝右下 C10（原圖座標）
    FVector2f FairyPos(int32 Id, float T, int32 V)
    {
        const FVector2f Start = Id == 0 ? FVector2f(495, 510) : FVector2f(695, 740);
        const FVector2f P1 = Id == 0 ? FVector2f(445, 380) : FVector2f(785, 850);
        const FVector2f P2 = Id == 0 ? FVector2f(330 + V * 10, 355 - V * 5) : FVector2f(890 - V * 8, 945 + V * 5);
        const FVector2f Target = Id == 0 ? FVector2f(287, 283) : FVector2f(975, 875);
        const float Q = EaseOut((T - 75.f) / 80.f);
        FVector2f P = Bezier(Start, P1, P2, Target, Q);
        const float Dr = Sm(155.f, 380.f, T);
        P.X += (Id == 0 ? -85.f : 75.f) * Dr;
        P.Y += (Id == 0 ? -65.f : 40.f) * Dr;
        return P;
    }
}

void UStyleAClickFXWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetVisibility(ESlateVisibility::HitTestInvisible);

    const int32 NArt = UE_ARRAY_COUNT(ClickFX::Arts);
    ArtTex.SetNum(NArt);
    ArtBrush.SetNum(NArt);
    int32 Loaded = 0;
    for (int32 i = 0; i < NArt; ++i)
    {
        ArtTex[i] = UiStyle::Tex(FName(ClickFX::Arts[i].Key));
        if (ArtTex[i])
        {
            ++Loaded;
            ArtBrush[i].DrawAs = ESlateBrushDrawType::Image;
            ArtBrush[i].ImageSize = FVector2D(ArtTex[i]->GetSizeX(), ArtTex[i]->GetSizeY());
            ArtBrush[i].SetResourceObject(ArtTex[i]);
        }
    }
    // 三道筆絲：材質＋進度遮罩（每個事件槽一組，共 EventPoolCap × 3 個 MID）
    UMaterialInterface* InkMat = UiStyle::Mat(FName("M_UI_ClickInk"));
    MaskTex.SetNum(InkCount);
    for (int32 k = 0; k < InkCount; ++k) MaskTex[k] = UiStyle::Tex(FName(InkMaskKey[k]));
    InkMid.SetNum(ClickFX::EventPoolCap * InkCount);
    InkBrush.SetNum(ClickFX::EventPoolCap * InkCount);
    int32 MidOk = 0;
    if (InkMat)
    {
        for (int32 s = 0; s < ClickFX::EventPoolCap; ++s)
            for (int32 k = 0; k < InkCount; ++k)
            {
                const int32 Idx = s * InkCount + k;
                UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(InkMat, this);
                if (!M) { SC_EXIT(RuntimeExit, "UStyleAClickFXWidget::NativeOnInitialized", "M"); continue; }
                if (ArtTex[InkArt[k]]) M->SetTextureParameterValue(TEXT("InkTex"), ArtTex[InkArt[k]]);
                if (MaskTex[k]) M->SetTextureParameterValue(TEXT("MaskTex"), MaskTex[k]);
                M->SetScalarParameterValue(TEXT("TexW"), ArtTex[InkArt[k]] ? (float)ArtTex[InkArt[k]]->GetSizeX() : 1.f);
                InkMid[Idx] = M;
                InkBrush[Idx].DrawAs = ESlateBrushDrawType::Image;
                InkBrush[Idx].ImageSize = ArtTex[InkArt[k]] ? FVector2D(ArtTex[InkArt[k]]->GetSizeX(), ArtTex[InkArt[k]]->GetSizeY()) : FVector2D(64, 64);
                InkBrush[Idx].SetResourceObject(M);
                ++MidOk;
            }
    }
    SC_DIAG(ClickFXDiag, Info, TEXT("初始化：彩色貼圖 %d/%d、遮罩 %d/%d %d/%d %d/%d、筆絲材質=%d、MID=%d/%d"),
        Loaded, NArt, MaskTex[0] ? 1 : 0, 1, MaskTex[1] ? 1 : 0, 1, MaskTex[2] ? 1 : 0, 1, InkMat ? 1 : 0, MidOk, ClickFX::EventPoolCap * InkCount);
}

void UStyleAClickFXWidget::SpawnAtScreen(const FVector2D& ScreenPos)
{
    const double Now = FPlatformTime::Seconds() * 1000.0;
    // runtime.js Manager.spawn：舊前景立即開始 60ms 淡出；水波只留最近 WaterKeepNewest 個，更舊的 80ms 淡出
    for (FEvent& E : Events) if (E.FgRetireMs < 0.0) E.FgRetireMs = Now;
    TArray<int32> Live;
    for (int32 i = 0; i < Events.Num(); ++i)
        if (Events[i].WaterRetireMs < 0.0 && Now - Events[i].StartMs < ClickFX::LifeMs) Live.Add(i);
    while (Live.Num() >= ClickFX::WaterKeepNewest) { Events[Live[0]].WaterRetireMs = Now; Live.RemoveAt(0); }

    // 事件池上限：滿了回收最舊的
    while (Events.Num() >= ClickFX::EventPoolCap) { SlotMask &= ~(1u << Events[0].Slot); Events.RemoveAt(0); }
    int32 SlotIdx = 0;
    while (SlotIdx < ClickFX::EventPoolCap && (SlotMask & (1u << SlotIdx))) ++SlotIdx;
    SlotMask |= (1u << SlotIdx);

    FEvent E;
    E.StartMs = Now;
    E.Pos = FVector2f((float)ScreenPos.X, (float)ScreenPos.Y);
    E.bLocal = false;
    E.Variant = SerialCounter % 3;
    E.Serial = SerialCounter++;
    E.Slot = SlotIdx;
    Events.Add(E);
    SC_DIAG(ClickFXDiag, Info, TEXT("觸發：螢幕座標=(%.0f,%.0f) 變化=%d 槽=%d 池=%d"), ScreenPos.X, ScreenPos.Y, E.Variant, SlotIdx, Events.Num());
}

void UStyleAClickFXWidget::ClearAll()
{
    Events.Reset(); Layers.Reset(); SlotMask = 0;
}

void UStyleAClickFXWidget::LogOnce(const FGeometry& G)
{
    if (bLogged) { SC_EXIT(RuntimeExit, "UStyleAClickFXWidget::LogOnce", "bLogged"); return; }
    bLogged = true;
    const FVector2f Sz = G.GetLocalSize();
    SC_DIAG(ClickFXDiag, Info, TEXT("widget 啟用：區域大小=(%.0f,%.0f) 絕對縮放=%.3f 前景跨度=%.0f 低動態=%d"),
        Sz.X, Sz.Y, G.GetAccumulatedLayoutTransform().GetScale(), CVarClickFXSize.GetValueOnGameThread(), CVarClickFXReduced.GetValueOnGameThread());
}

void UStyleAClickFXWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    LogOnce(MyGeometry);
    const double Now = FPlatformTime::Seconds() * 1000.0;

    // 到期回收（650ms）
    for (int32 i = Events.Num() - 1; i >= 0; --i)
        if (Now - Events[i].StartMs >= ClickFX::LifeMs) { SlotMask &= ~(1u << Events[i].Slot); Events.RemoveAt(i); }
    // 螢幕座標 → 區域座標（只轉一次）
    for (FEvent& E : Events)
        if (!E.bLocal)
        {
            const FVector2f Local = MyGeometry.AbsoluteToLocal(E.Pos);
            SC_DIAG(ClickFXDiag, Info, TEXT("座標換算：螢幕(%.0f,%.0f) → 區域(%.1f,%.1f)；區域大小=(%.0f,%.0f)"), E.Pos.X, E.Pos.Y, Local.X, Local.Y, MyGeometry.GetLocalSize().X, MyGeometry.GetLocalSize().Y);
            E.Pos = Local; E.bLocal = true;
        }
    Layers.SetNum(Events.Num());
    for (int32 i = 0; i < Events.Num(); ++i)
    {
        Layers[i].Rings.Reset(); Layers[i].Trails.Reset(); Layers[i].Draws.Reset();
        BuildEvent(Events[i], Now, Layers[i]);
    }
    if (LastLoggedEvents != Events.Num())
    {
        LastLoggedEvents = Events.Num();
        SC_DIAG(ClickFXDiag, Info, TEXT("活動事件數=%d"), Events.Num());
    }
}

void UStyleAClickFXWidget::BuildEvent(const FEvent& E, double NowMs, FLayer& Out)
{
    using namespace ClickFX;
    const float T = (float)(NowMs - E.StartMs);
    if (T < 0.f || T > LifeMs) { SC_EXIT(RuntimeExit, "UStyleAClickFXWidget::BuildEvent", "T_0_f_T_LifeMs"); return; }
    const int32 V = E.Variant;
    const float S = CVarClickFXSize.GetValueOnGameThread() / ForegroundSpan;       // 原圖單位 → 區域 px
    const float F = E.FgRetireMs < 0.0 ? 1.f : 1.f - Sm((float)E.FgRetireMs, (float)E.FgRetireMs + ForegroundOldFadeMs, (float)NowMs);
    const FVector2f Click = E.Pos;
    const FVector2f O(OriginX, OriginY);

    // 一層貼圖：Pivot 預設為矩形中心；Ink 為原點 O（筆絲繞事件中心縮放）
    auto Add = [&](int32 Art, const float R[4], float Alpha, float Scale, float AngleDeg, int32 InkIdx = -1, float Reveal = 1.f, float Warp = 0.f)
    {
        Alpha = Clamp01(Alpha * F);
        if (Alpha <= 0.f) { SC_EXIT(RuntimeExit, "UStyleAClickFXWidget::BuildEvent", "Alpha_0_f"); return; }
        const FVector2f RectXY(R[0], R[1]), RectWH(R[2], R[3]);
        const FVector2f Pivot = InkIdx >= 0 ? O : RectXY + RectWH * 0.5f;
        const FVector2f PivotScreen = Click + (Pivot - O) * S;
        FDraw D;
        D.Size = RectWH * (S * Scale);
        D.TopLeft = PivotScreen + (RectXY - Pivot) * (S * Scale);
        D.RotPt = PivotScreen - D.TopLeft;
        D.AngleRad = FMath::DegreesToRadians(AngleDeg);
        D.Alpha = Alpha;
        if (InkIdx >= 0)
        {
            const int32 Idx = E.Slot * InkCount + InkIdx;
            if (!InkMid.IsValidIndex(Idx) || !InkMid[Idx]) { SC_EXIT(RuntimeExit, "UStyleAClickFXWidget::BuildEvent", "InkMid_IsValidIndex_Idx_InkMid_Idx"); return; }
            InkMid[Idx]->SetScalarParameterValue(TEXT("Reveal"), Reveal);
            InkMid[Idx]->SetScalarParameterValue(TEXT("Warp"), Warp);
            InkMid[Idx]->SetScalarParameterValue(TEXT("Alpha"), Alpha);
            D.Brush = &InkBrush[Idx];
            D.Alpha = 1.f;                 // 透明度已進材質
        }
        else
        {
            if (!ArtTex.IsValidIndex(Art) || !ArtTex[Art]) { SC_EXIT(RuntimeExit, "UStyleAClickFXWidget::BuildEvent", "ArtTex_IsValidIndex_Art_ArtTex_Art"); return; }
            D.Brush = &ArtBrush[Art];
        }
        Out.Draws.Add(D);
    };
    auto Rect = [&](int32 Art) { return Arts[Art].Rect; };

    // 低動態：只顯示 C01，scale .65、alpha .6×[1−sm(40,100,t)]
    if (CVarClickFXReduced.GetValueOnGameThread() != 0)
    {
        Add(Art_C01, Rect(Art_C01), .6f * (1.f - Sm(40, 100, T)), .65f, 0.f);
        SC_EXIT(RuntimeExit, "UStyleAClickFXWidget::BuildEvent", "CVarClickFXReduced_GetValueOnGameThread_0");
        return;
    }

    // ── 水波（輪廓）：先畫在最底層 ──
    const float WaterFade = E.WaterRetireMs < 0.0 ? 1.f : 1.f - Sm((float)E.WaterRetireMs, (float)E.WaterRetireMs + WaterOldFadeMs, (float)NowMs);
    for (int32 j = 0; j < 3; ++j)
    {
        const float Age = T - WaterSpawnMs[j], Life = LifeMs - WaterSpawnMs[j], Q = Clamp01(Age / Life);
        if (Age < 0.f || Age >= Life) { SC_EXIT(RuntimeExit, "UStyleAClickFXWidget::BuildEvent", "Age_0_f_Age_Life"); continue; }
        FRing R;
        R.Center = Click;
        R.Radius = 4.f + (WaterMaxRadiusPx[j] - 4.f) * (1.f - FMath::Exp(-6.f * Q)) / (1.f - FMath::Exp(-6.f));
        R.Alpha = WaterOpacity * Sm(0, 15, Age) * FMath::Pow(1.f - Q, 1.2f) * WaterFade;
        Out.Rings.Add(R);
    }

    // ── 精靈細尾（在 C13 之前）──
    for (int32 j = 0; j < 2; ++j)
    {
        const float A = Sm(75, 100, T) * (1.f - Sm(285, 440, T));
        if (A * F <= 0.f) { SC_EXIT(RuntimeExit, "UStyleAClickFXWidget::BuildEvent", "A_F_0_f"); continue; }
        FTrail Tr;
        Tr.Alpha = .7f * A * F;
        Tr.Thickness = 1.4f * S;     // 包規格：線寬 1.4 原圖單位；實際只有約 0.1 設計 px，若太細是接入差異，不暗改
        for (int32 k = 0; k < 13; ++k)
        {
            const float Dt = FMath::Max(75.f, T - 55.f + 55.f * k / 12.f);
            const FVector2f Q = FairyPos(j, Dt, V) + (j ? FVector2f(15, 30) : FVector2f(-8, 28));
            Tr.Pts.Add(Click + (Q - O) * S);
        }
        Out.Trails.Add(MoveTemp(Tr));
    }

    // ── 圖層，順序同 runtime.js ──
    Add(Art_C13, Rect(Art_C13), Sm(45, 80, T) * (1.f - Sm(140, 300, T)), MixF(.5f, 1.f, Sm(45, 110, T)), 0.f);
    Add(Art_C01, Rect(Art_C01), Sm(0, 12, T) * (1.f - Sm(60, 145, T)), MixF(.35f, 1.f, Sm(0, 45, T)), 0.f);
    Add(Art_C02, Rect(Art_C02), Sm(35, 55, T) * (1.f - Sm(65, 120, T)), MixF(.55f, 1.f, Sm(35, 65, T)), 0.f);
    const float RingScale = T < 140.f ? MixF(.22f, 1.08f, EaseOut((T - 45.f) / 95.f)) : MixF(1.08f, .9936f, Sm(140, 200, T));
    Add(Art_C03, Rect(Art_C03), Sm(45, 65, T) * (1.f - Sm(140, 320, T)), RingScale, 0.f);
    const float InkDelay[InkCount] = { 55, 50, 60 };
    for (int32 k = 0; k < InkCount; ++k)
    {
        const float Q = Sm(InkDelay[k], 145, T);
        const float A = Sm(InkDelay[k], InkDelay[k] + 18, T) * (1.f - Sm(k == 0 ? 185.f : 165.f, 440, T));
        Add(InkArt[k], Rect(InkArt[k]), A, MixF(.25f, 1.f, Q), 0.f, k, Q, 4.f * FMath::Sin(PI * Sm(140, 320, T)));
    }
    // 四枚幾何（C07×2、C08×2）
    {
        const int32 GeomArt[4] = { Art_C07, Art_C07, Art_C08, Art_C08 };
        const float GeomRect[4][4] = { {718, 277, 68, 68}, {286, 780, 68, 68}, {276, 450, 40, 60}, {940, 571, 51, 77} };
        const float BaseRot[4] = { 0, 70, -35, 0 };
        const float VarAngles[3][4] = { {0, 0, 0, 0}, {12, -8, 9, -10}, {-10, 12, -9, 8} };
        const float LateRot[4] = { 35, -42, 48, -36 };
        const float Qg = EaseOut((T - 45.f) / 65.f), Dr = Sm(110, 360, T), Fac = Qg * (1.f + .18f * Dr);
        for (int32 j = 0; j < 4; ++j)
        {
            const float* R = GeomRect[j];
            const float Cx = R[0] + R[2] / 2.f, Cy = R[1] + R[3] / 2.f;
            const float Cx2 = OriginX + (Cx - OriginX) * Fac, Cy2 = OriginY + (Cy - OriginY) * Fac;
            const float NewRect[4] = { Cx2 - R[2] / 2.f, Cy2 - R[3] / 2.f, R[2], R[3] };
            Add(GeomArt[j], NewRect, Sm(45, 60, T) * (1.f - Sm(220, 410, T)), 1.f - .25f * Dr, BaseRot[j] + VarAngles[V][j] + LateRot[j] * Dr);
        }
    }
    // 兩隻精靈
    for (int32 j = 0; j < 2; ++j)
    {
        const int32 Art = j ? Art_C10 : Art_C09;
        const float* R = Rect(Art);
        const FVector2f P = FairyPos(j, T, V);
        const float A = Sm(75, 100, T) * (1.f - Sm(285, 440, T));
        const float NewRect[4] = { P.X - R[2] / 2.f, P.Y - R[3] / 2.f, R[2], R[3] };
        Add(Art, NewRect, A, MixF(.5f, 1.f, Sm(75, 145, T)), (j ? -9.f : 8.f) * Sm(155, 350, T));
    }
    // 五枚飛墨（C11）
    {
        const float Pos[5][2] = { {468, 535}, {735, 716}, {680, 788}, {486, 566}, {810, 835} };
        const float Wd[5] = { 34, 22, 16, 18, 13 };
        const float Ang[5] = { 15, 170, 65, -50, 120 };
        const float Q = EaseOut((T - 80.f) / 110.f), Dr = Sm(180, 420, T);
        for (int32 j = 0; j < 5; ++j)
        {
            const float X = OriginX + (Pos[j][0] - OriginX) * Q + ((j % 2) ? 12.f : -10.f) * Dr + (V - 1) * j * 2.f;
            const float Y = OriginY + (Pos[j][1] - OriginY) * Q + 15.f * Dr;
            const float R[4] = { X - Wd[j] / 2.f, Y - Wd[j] / 2.f, Wd[j], Wd[j] };
            Add(Art_C11, R, .65f * Sm(80, 110, T) * (1.f - Sm(225, 445, T)), 1.f, Ang[j] + Dr * 30.f);
        }
    }
}

int32 UStyleAClickFXWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
    FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
    const int32 Base = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
    const FPaintGeometry Whole = AllottedGeometry.ToPaintGeometry();
    for (const FLayer& L : Layers)
    {
        // 水波輪廓：C12 剖面（256 取樣，每 8 取一條細環；內半 #B2C3F6、外半 #B7E8F0）
        for (const FRing& R : L.Rings)
        {
            for (int32 i = 0; i < 256; i += 8)
            {
                const float Rr = R.Radius + (i - 127.5f) / 127.5f * ClickFX::WaterRimHalfWidthPx;
                const float A = R.Alpha * ClickFX::WaterProfileAlpha[i] / 255.f;
                if (Rr <= 0.f || A < .002f) { SC_EXIT(RuntimeExit, "UStyleAClickFXWidget::NativePaint", "Rr_0_f_A_002f"); continue; }
                const int32 Seg = FMath::Clamp(FMath::RoundToInt(Rr * 0.8f), 24, 96);
                TArray<FVector2f> Pts;
                Pts.Reserve(Seg + 1);
                for (int32 s = 0; s <= Seg; ++s)
                {
                    const float Th = 2.f * PI * s / Seg;
                    Pts.Add(R.Center + FVector2f(FMath::Cos(Th), FMath::Sin(Th)) * Rr);
                }
                const FLinearColor C = i < 128 ? FLinearColor::FromSRGBColor(FColor(0xB2, 0xC3, 0xF6)) : FLinearColor::FromSRGBColor(FColor(0xB7, 0xE8, 0xF0));
                FSlateDrawElement::MakeLines(OutDrawElements, Base, Whole, Pts, ESlateDrawEffect::None, FLinearColor(C.R, C.G, C.B, A), true, 0.35f);
            }
        }
        // 精靈細尾（#2BD2D1，由尾到身 alpha 線性上升）
        for (const FTrail& Tr : L.Trails)
        {
            const FLinearColor C = FLinearColor::FromSRGBColor(FColor(0x2B, 0xD2, 0xD1));
            for (int32 i = 1; i < Tr.Pts.Num(); ++i)
            {
                TArray<FVector2f> Seg = { Tr.Pts[i - 1], Tr.Pts[i] };
                FSlateDrawElement::MakeLines(OutDrawElements, Base, Whole, Seg, ESlateDrawEffect::None,
                    FLinearColor(C.R, C.G, C.B, Tr.Alpha * i / (float)Tr.Pts.Num()), true, Tr.Thickness);
            }
        }
        for (const FDraw& D : L.Draws)
        {
            if (!D.Brush) { SC_EXIT(RuntimeExit, "UStyleAClickFXWidget::NativePaint", "D_Brush"); continue; }
            FSlateDrawElement::MakeRotatedBox(OutDrawElements, Base, AllottedGeometry.ToPaintGeometry(D.Size, FSlateLayoutTransform(D.TopLeft)),
                D.Brush, ESlateDrawEffect::None, D.AngleRad, TOptional<FVector2f>(D.RotPt), FSlateDrawElement::RelativeToElement, FLinearColor(1.f, 1.f, 1.f, D.Alpha));
        }
    }
    return Base + 1;
}
