#include "UComboWidget.h"
#include "DiagLog.h"
#include "UCombatStateSubsystem.h"
#include "USpellCaster.h"
#include "SpellLoadout.h"
#include "Instruction.h"
#include "EngraveParams.h"
#include "ComboTracker.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/SlateRenderer.h"

namespace
{
    constexpr float PopSeconds = 0.22f;     // 每次累加彈跳（小羊 combo-pop 0.22 秒）
    constexpr float LeaveSeconds = 0.42f;   // 逾時淡出（小羊 0.42 秒）
    constexpr int32 MaxParticles = 240;
    constexpr float NumberSize = 40.f;      // 數字字級（小羊為初版 50%）
    const FName NAME_OnBeat(TEXT("rune_on_beat")), NAME_BeatStreak(TEXT("rune_beat_streak")), NAME_BeatBonus(TEXT("white_beat_bonus"));

    FLinearColor HueToRgb(float HueDeg, float S, float L, float A)
    {
        return FLinearColor::MakeFromHSV8(uint8(FMath::Fmod(HueDeg, 360.f) / 360.f * 255.f), uint8(S * 255.f), uint8(FMath::Clamp(L, 0.f, 1.f) * 255.f)).CopyWithNewOpacity(A);
    }
    void RingPoints(TArray<FVector2D>& Out, FVector2D C, float R, int32 N = 28)
    {
        for (int32 i = 0; i <= N; ++i) { const float A = 2.f * PI * float(i) / float(N); Out.Add(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R); }
    }
}

const UComboWidget::FTierDef* UComboWidget::TierTable(int32& OutNum)
{
    static const FTierDef T[] = {
        {   0, false, false, false, false },   // 0 一般
        {  30, true,  false, false, false },   // 1 紅火
        {  50, true,  true,  false, false },   // 2 藍火
        {  75, true,  true,  false, true  },   // 3 藍火＋金色電弧
        { 100, true,  true,  true,  true  },   // 4 彩色火焰＋金色電弧
    };
    OutNum = UE_ARRAY_COUNT(T);
    return T;
}

void UComboWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetVisibility(ESlateVisibility::Collapsed);   // 沒有連擊時不佔畫面；不擋滑鼠
}

// 目前選中的技能含節拍相關符文或修飾時，取出 BPM 與容許誤差（編譯一份、約每秒檢查一次，選中技能改變時立即重查）
void UComboWidget::RefreshBeatHint()
{
    bBeatHint = false;
    const APawn* P = GetOwningPlayerPawn();
    USpellCaster* Caster = P ? P->FindComponentByClass<USpellCaster>() : nullptr;
    if (!Caster) { SC_EXIT(RuntimeExit, "UComboWidget::RefreshBeatHint", "Caster"); return; }
    const FSpellLoadout& L = Caster->SpellGroups.GetActiveLoadout();
    if (!L.Slots.IsValidIndex(L.ActiveIndex)) { SC_EXIT(RuntimeExit, "UComboWidget::RefreshBeatHint", "L_Slots_IsValidIndex_L_ActiveIndex"); return; }
    const FSpellArray& Spell = L.Slots[L.ActiveIndex];
    if (!Spell.IsValid()) { SC_EXIT(RuntimeExit, "UComboWidget::RefreshBeatHint", "Spell_IsValid"); return; }
    // ① 修飾刻印〔節拍加成〕
    auto Scan = [&](const TArray<FEngraveData>& List)
    {
        for (const FEngraveData& E : List)
            if (E.EngraveId == NAME_BeatBonus)
                if (const FEngraveParamSet* PS = FEngraveParams::Find(E.EngraveId))
                {
                    bBeatHint = true;
                    BeatBpm = FEngraveParams::GetNumber(*PS, E.Params, TEXT("bpm"));
                    BeatTol = FEngraveParams::GetNumber(*PS, E.Params, TEXT("tolerance"));
                }
    };
    for (const FSpellSlot& S : Spell.Slots) Scan(S.LocalEngravings);
    Scan(Spell.GlobalEngravings);
    if (bBeatHint) { SC_EXIT(RuntimeExit, "UComboWidget::RefreshBeatHint", "bBeatHint"); return; }
    // ② 符文：編譯後的指令裡有 ReadRune 讀準拍打擊／連續準拍數
    const TArray<FInstruction> Code = USpellCaster::CompileSpell(Spell);
    for (const FInstruction& I : Code)
        if (I.OpCode == EOpCode::ReadRune)
            if (const FReadRuneArgs* A = I.Payload.GetPtr<FReadRuneArgs>())
                if (A->RuneId == NAME_OnBeat || A->RuneId == NAME_BeatStreak) { SC_EXIT(RuntimeExit, "UComboWidget::RefreshBeatHint", "A_RuneId_NAME_OnBeat_A_RuneId_NAME_BeatStreak"); bBeatHint = true; BeatBpm = A->Num1; BeatTol = A->Num2; return; }
}

void UComboWidget::SpawnFlame(float Dt)
{
    int32 NumT = 0; const FTierDef* T = TierTable(NumT);
    // 沿字面寬度噴火焰粒子（小羊：每幀 6～7 顆 ≈ 360～420 顆／秒；往上竄、搖曳、縮小燃盡）
    SpawnAcc += (Tier >= 4 ? 420.f : 360.f) * Dt;
    const float TextW = 96.f, TextH = NumberSize;
    const FVector2D Origin(WidgetW - 8.f - TextW, 6.f);
    while (SpawnAcc >= 1.f && Particles.Num() < MaxParticles)
    {
        SpawnAcc -= 1.f;
        FParticle P;
        P.P = Origin + FVector2D(FMath::FRand() * TextW, TextH * (0.42f + FMath::FRand() * 0.52f));
        P.V = FVector2D((FMath::FRand() - 0.5f) * 16.f, -(74.f + FMath::FRand() * 92.f) * (Tier >= 3 ? 1.18f : 1.f));
        P.R = 2.4f + FMath::FRand() * 4.6f;
        P.Life = 0.f; P.MaxLife = 0.36f + FMath::FRand() * 0.4f;
        P.Seed = FMath::FRand() * 2.f * PI; P.Hue = FMath::FRand() * 360.f;
        Particles.Add(P);
    }
    if (SpawnAcc > 4.f) SpawnAcc = 0.f;
    (void)T;
}

void UComboWidget::SpawnArcs()
{
    // 75 次以上：金色電弧在字周圍竄動，短命高頻閃爍（小羊：每 70～200 ms 生 2～3 條）
    const int32 N = 2 + FMath::RandRange(0, 1);
    const float TextW = 96.f, TextH = NumberSize;
    const FVector2D Origin(WidgetW - 8.f - TextW, 6.f);
    for (int32 a = 0; a < N; ++a)
    {
        FArc Arc; Arc.Life = 0.f; Arc.MaxLife = 0.12f + FMath::FRand() * 0.08f;
        FVector2D Cur = Origin + FVector2D(FMath::FRand() * TextW, FMath::FRand() * TextH);
        Arc.Pts.Add(Cur);
        for (int32 s = 0; s < 5; ++s) { Cur += FVector2D((FMath::FRand() - 0.5f) * 26.f, (FMath::FRand() - 0.5f) * 22.f); Arc.Pts.Add(Cur); }
        Arcs.Add(MoveTemp(Arc));
    }
}

FLinearColor UComboWidget::FlameColor(float R, float Hue) const
{
    // R：1 剛出生（最亮）→ 0 燃盡
    int32 NumT = 0; const FTierDef* T = TierTable(NumT);
    const FTierDef& D = T[FMath::Clamp(Tier, 0, NumT - 1)];
    if (D.bRainbow) { SC_EXIT(RuntimeExit, "UComboWidget::FlameColor", "D_bRainbow"); return HueToRgb(Hue + float(Now) * 220.f, 0.95f, 0.46f + R * 0.16f, 0.25f + R * 0.7f); }
    if (D.bBlue)
    {
        if (R > 0.78f) { SC_EXIT(RuntimeExit, "UComboWidget::FlameColor", "R_0_78f"); return FLinearColor(1.f, 1.f, 1.f, 0.5f + R * 0.4f); }
        if (R > 0.52f) { SC_EXIT(RuntimeExit, "UComboWidget::FlameColor", "R_0_52f"); return FLinearColor(0.65f, 0.95f, 0.99f, 0.35f + R * 0.5f); }
        if (R > 0.28f) { SC_EXIT(RuntimeExit, "UComboWidget::FlameColor", "R_0_28f"); return FLinearColor(0.22f, 0.73f, 0.97f, 0.3f + R * 0.55f); }
        return FLinearColor(0.15f, 0.39f, 0.92f, FMath::Min(1.f, R * 1.1f));
    }
    if (R > 0.78f) { SC_EXIT(RuntimeExit, "UComboWidget::FlameColor", "R_0_78f"); return FLinearColor(1.f, 0.97f, 0.8f, 0.5f + R * 0.4f); }
    if (R > 0.52f) { SC_EXIT(RuntimeExit, "UComboWidget::FlameColor", "R_0_52f"); return FLinearColor(0.98f, 0.75f, 0.14f, 0.35f + R * 0.5f); }
    if (R > 0.28f) { SC_EXIT(RuntimeExit, "UComboWidget::FlameColor", "R_0_28f"); return FLinearColor(0.98f, 0.45f, 0.09f, 0.3f + R * 0.55f); }
    return FLinearColor(0.86f, 0.15f, 0.15f, FMath::Min(1.f, R * 1.1f));
}

FLinearColor UComboWidget::TextColor() const
{
    int32 NumT = 0; const FTierDef* T = TierTable(NumT);
    const FTierDef& D = T[FMath::Clamp(Tier, 0, NumT - 1)];
    if (D.bRainbow) { SC_EXIT(RuntimeExit, "UComboWidget::TextColor", "D_bRainbow"); return HueToRgb(float(Now) * 160.f, 0.7f, 1.f, 1.f); }
    if (D.bBlue) { SC_EXIT(RuntimeExit, "UComboWidget::TextColor", "D_bBlue"); return FLinearColor(0.75f, 0.92f, 1.f, 1.f); }
    if (D.bFlame) { SC_EXIT(RuntimeExit, "UComboWidget::TextColor", "D_bFlame"); return FLinearColor(1.f, 0.7f, 0.3f, 1.f); }
    return FLinearColor(1.f, 0.95f, 0.72f, 1.f);
}

void UComboWidget::NativeTick(const FGeometry& Geo, float Dt)
{
    Super::NativeTick(Geo, Dt);
    UGameInstance* GI = GetGameInstance();
    UCombatStateSubsystem* Cs = GI ? GI->GetSubsystem<UCombatStateSubsystem>() : nullptr;
    if (!Cs) { SC_EXIT(RuntimeExit, "UComboWidget::NativeTick", "Cs"); return; }
    Now = Cs->ComboNow();
    const Combo::FComboTracker* Trk = Cs->FindCombo(Cs->GetPlayerEntityId());   // 只顯示玩家自己的連擊（敵人、NPC 不顯示）
    const int32 Count = Trk ? Trk->CountAt(Now) : 0;

    // 節拍提示：約每秒重查一次目前選中的技能
    HintRefreshT -= Dt;
    if (HintRefreshT <= 0.f) { HintRefreshT = ShownCount >= 2 ? 1.f : 2.f; RefreshBeatHint(); }   // 編譯技能有成本：顯示中每秒、平時每 2 秒

    if (Count >= 2)
    {
        if (Count != ShownCount || bLeaving)
        {
            if (Count > ShownCount || bLeaving) PopT = 0.f;   // 累加：彈跳一下
            ShownCount = Count; bLeaving = false; LeaveT = 0.f;
            // 這一擊的間隔：判準拍並閃字
            if (Trk && Trk->LastHitTime != LastHitTime)
            {
                const float Gap = Trk->LastGapAt(Now);
                if (Gap > 0.f)
                {
                    RecentGaps.Add(Gap); if (RecentGaps.Num() > 8) RecentGaps.RemoveAt(0);
                    if (bBeatHint) { bFlashOn = Combo::FComboTracker::IsOnBeat(Gap, BeatBpm, BeatTol); FlashT = 0.6f; }
                }
            }
        }
    }
    else if (ShownCount >= 2 && !bLeaving) { bLeaving = true; LeaveT = 0.f; }   // 逾時或被打斷：開始淡出
    if (Trk) LastHitTime = Trk->LastHitTime;
    if (Count == 0 && ShownCount < 2) RecentGaps.Reset();
    Fraction = Trk ? Trk->RemainingFraction(Now) : 0.f;

    if (PopT < PopSeconds) PopT += Dt;
    if (FlashT > 0.f) FlashT -= Dt;
    if (bLeaving) { LeaveT += Dt; if (LeaveT >= LeaveSeconds) { bLeaving = false; ShownCount = 0; Particles.Reset(); Arcs.Reset(); } }

    // 分級
    int32 NumT = 0; const FTierDef* T = TierTable(NumT);
    Tier = 0; for (int32 i = 0; i < NumT; ++i) if (ShownCount >= T[i].MinCount) Tier = i;
    Alpha = bLeaving ? 1.f - LeaveT / LeaveSeconds : 1.f;

    const bool bShow = ShownCount >= 2;
    SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (!bShow) { SC_EXIT(RuntimeExit, "UComboWidget::NativeTick", "bShow"); return; }

    // 火焰粒子
    const FTierDef& D = T[Tier];
    if (D.bFlame && !bLeaving) SpawnFlame(Dt);
    for (int32 i = Particles.Num() - 1; i >= 0; --i)
    {
        FParticle& P = Particles[i];
        P.Life += Dt;
        if (P.Life >= P.MaxLife) { SC_EXIT(RuntimeExit, "UComboWidget::NativeTick", "P_Life_P_MaxLife"); Particles.RemoveAtSwap(i); continue; }
        P.P.X += (P.V.X + FMath::Sin(float(Now) * 12.f + P.Seed) * 26.f) * Dt;
        P.P.Y += P.V.Y * Dt;
        P.V.Y -= 46.f * Dt;   // 火舌越竄越快
    }
    // 電弧
    if (D.bArcs && !bLeaving)
    {
        NextArcIn -= Dt;
        if (NextArcIn <= 0.f) { NextArcIn = 0.07f + FMath::FRand() * 0.13f; SpawnArcs(); }
    }
    for (int32 i = Arcs.Num() - 1; i >= 0; --i) { Arcs[i].Life += Dt; if (Arcs[i].Life >= Arcs[i].MaxLife) Arcs.RemoveAtSwap(i); }
}

int32 UComboWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out,
                                int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
    Layer = Super::NativePaint(Args, Geo, Cull, Out, Layer, Style, bParentEnabled);
    if (ShownCount < 2) { SC_EXIT(RuntimeExit, "UComboWidget::NativePaint", "ShownCount_2"); return Layer; }
    const FPaintGeometry PG = Geo.ToPaintGeometry();
    auto A = [this](FLinearColor C) { C.A *= Alpha; return C; };
    const int32 L0 = Layer + 1;

    // ① 火焰粒子（字後）：火舌＝細長線段，外層顏色＋偏下的亮核心
    for (const FParticle& P : Particles)
    {
        const float R = 1.f - P.Life / P.MaxLife;
        const float Rad = FMath::Max(0.4f, P.R * (0.3f + R * 0.9f));
        const float Len = Rad * (1.5f + (1.f - R) * 0.9f);
        FSlateDrawElement::MakeLines(Out, L0, PG, TArray<FVector2D>{ P.P + FVector2D(0.f, Len), P.P - FVector2D(0.f, Len) }, ESlateDrawEffect::None, A(FlameColor(R, P.Hue)), true, Rad * 1.16f);
        FSlateDrawElement::MakeLines(Out, L0, PG, TArray<FVector2D>{ P.P + FVector2D(0.f, Rad * 1.4f), P.P + FVector2D(0.f, Rad * 0.2f) }, ESlateDrawEffect::None, A(FlameColor(FMath::Min(1.f, R + 0.4f), P.Hue)), true, Rad * 0.6f);
    }

    // ② 數字（彈跳：字級 1→1.35→1）與 COMBO 字樣，右對齊
    const float Pop = PopT < PopSeconds ? 1.f + 0.35f * FMath::Sin(PI * PopT / PopSeconds) : 1.f;
    const FSlateFontInfo NumFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(NumberSize * Pop));
    const FSlateFontInfo LblFont = FCoreStyle::GetDefaultFontStyle("Bold", 13);
    const FString NumStr = FString::FromInt(ShownCount);
    TSharedRef<FSlateFontMeasure> M = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
    const FVector2D NumSize = FVector2D(M->Measure(NumStr, NumFont));
    const FVector2D NumPos(WidgetW - 8.f - NumSize.X, 6.f + (NumberSize - NumSize.Y) * 0.5f);
    const FLinearColor TC = TextColor();
    FSlateDrawElement::MakeText(Out, L0 + 1, Geo.ToPaintGeometry(NumSize, FSlateLayoutTransform(NumPos + FVector2D(2.f, 2.f))), NumStr, NumFont, ESlateDrawEffect::None, A(FLinearColor(0.f, 0.f, 0.f, 0.6f)));
    FSlateDrawElement::MakeText(Out, L0 + 2, Geo.ToPaintGeometry(NumSize, FSlateLayoutTransform(NumPos)), NumStr, NumFont, ESlateDrawEffect::None, A(TC));
    const FString Lbl(TEXT("COMBO"));
    const FVector2D LblSize = FVector2D(M->Measure(Lbl, LblFont));
    FSlateDrawElement::MakeText(Out, L0 + 2, Geo.ToPaintGeometry(LblSize, FSlateLayoutTransform(FVector2D(WidgetW - 8.f - LblSize.X, 6.f + NumberSize + 2.f))), Lbl, LblFont, ESlateDrawEffect::None, A(FLinearColor(1.f, 0.95f, 0.85f, 0.95f)));

    // ③ 計時條：剩餘比例（3 秒流乾＝消散）
    const float BarW = 110.f, BarY = 6.f + NumberSize + 22.f;
    FSlateDrawElement::MakeLines(Out, L0 + 2, PG, TArray<FVector2D>{ FVector2D(WidgetW - 8.f - BarW, BarY), FVector2D(WidgetW - 8.f, BarY) }, ESlateDrawEffect::None, A(FLinearColor(0.f, 0.f, 0.f, 0.45f)), true, 4.f);
    if (Fraction > 0.f)
        FSlateDrawElement::MakeLines(Out, L0 + 3, PG, TArray<FVector2D>{ FVector2D(WidgetW - 8.f - BarW, BarY), FVector2D(WidgetW - 8.f - BarW * (1.f - Fraction), BarY) }, ESlateDrawEffect::None, A(Fraction > 0.33f ? TC : FLinearColor(1.f, 0.3f, 0.25f, 1.f)), true, 4.f);

    // ④ 金色電弧（75 連擊以上）
    for (const FArc& Arc : Arcs)
    {
        const float F = 1.f - Arc.Life / Arc.MaxLife;
        FSlateDrawElement::MakeLines(Out, L0 + 3, PG, Arc.Pts, ESlateDrawEffect::None, A(FLinearColor(1.f, 0.85f, 0.25f, 0.4f + 0.6f * F)), true, 3.2f);
        FSlateDrawElement::MakeLines(Out, L0 + 4, PG, Arc.Pts, ESlateDrawEffect::None, A(FLinearColor(1.f, 1.f, 0.85f, 0.9f * F)), true, 1.2f);
    }

    // ⑤ 節拍提示（只在選中技能含節拍符文／修飾時）：準心外環每拍縮小一次、打在環合上的瞬間最準；最近 8 次間隔條；準拍／偏離閃字
    if (bBeatHint && BeatBpm > 0.f)
    {
        const float Period = 60.f / BeatBpm;
        const FVector2D C(34.f, 42.f);
        const float Elapsed = LastHitTime > -1.0 ? float(Now - LastHitTime) : 0.f;
        const float Frac = FMath::Fmod(Elapsed / Period, 1.f);   // 0＝剛打、1＝下一拍
        TArray<FVector2D> Base; RingPoints(Base, C, 18.f);
        FSlateDrawElement::MakeLines(Out, L0 + 2, PG, Base, ESlateDrawEffect::None, A(FLinearColor(0.85f, 0.85f, 0.9f, 0.55f)), true, 2.f);
        TArray<FVector2D> Close; RingPoints(Close, C, 18.f + 20.f * (1.f - Frac));
        const bool bNear = Frac > 1.f - BeatTol / 100.f || Frac < BeatTol / 100.f;
        FSlateDrawElement::MakeLines(Out, L0 + 3, PG, Close, ESlateDrawEffect::None, A(bNear ? FLinearColor(1.f, 0.85f, 0.2f, 1.f) : FLinearColor(0.7f, 0.85f, 1.f, 0.7f)), true, bNear ? 3.f : 1.6f);
        // 間隔條：高度＝間隔／(2 拍)，綠＝準拍、灰＝偏離
        for (int32 i = 0; i < RecentGaps.Num(); ++i)
        {
            const float G = RecentGaps[i];
            const bool bOn = Combo::FComboTracker::IsOnBeat(G, BeatBpm, BeatTol);
            const float H = FMath::Clamp(G / (2.f * Period), 0.05f, 1.f) * 26.f;
            const float X = 8.f + 7.f * float(i);
            FSlateDrawElement::MakeLines(Out, L0 + 2, PG, TArray<FVector2D>{ FVector2D(X, 100.f), FVector2D(X, 100.f - H) }, ESlateDrawEffect::None, A(bOn ? FLinearColor(0.3f, 0.95f, 0.5f, 0.95f) : FLinearColor(0.6f, 0.6f, 0.65f, 0.7f)), true, 4.f);
        }
        if (FlashT > 0.f)
        {
            const FString Msg = bFlashOn ? TEXT("PERFECT") : TEXT("MISS");
            const FSlateFontInfo FF = FCoreStyle::GetDefaultFontStyle("Bold", bFlashOn ? 15 : 12);
            FLinearColor FC = bFlashOn ? FLinearColor(1.f, 0.85f, 0.2f, 1.f) : FLinearColor(0.7f, 0.7f, 0.75f, 1.f);
            FC.A *= FMath::Clamp(FlashT / 0.3f, 0.f, 1.f);
            FSlateDrawElement::MakeText(Out, L0 + 4, Geo.ToPaintGeometry(FVector2D(80.f, 18.f), FSlateLayoutTransform(FVector2D(6.f, 0.f))), Msg, FF, ESlateDrawEffect::None, A(FC));
        }
    }
    return L0 + 5;
}
