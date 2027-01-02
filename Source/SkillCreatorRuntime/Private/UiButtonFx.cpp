#include "UiButtonFx.h"
#include "DiagLog.h"
#include "Components/Button.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "UObject/UObjectIterator.h"

namespace
{
    constexpr float HoverScale = 1.07f, PressScale = 0.92f;
    constexpr float Stiffness = 300.f, Damping = 15.f;   // 阻尼比約 0.43：放開時會彈過頭一點再回穩
    TSet<TWeakObjectPtr<UButton>> GAttached;
}

void UUiButtonFxBinder::Init(UButton* InBtn)
{
    Btn = InBtn;
    BaseBg = InBtn->GetBackgroundColor();
    InBtn->SetRenderTransformPivot(FVector2D(0.5, 0.5));
    InBtn->OnHovered.AddDynamic(this, &UUiButtonFxBinder::OnHover);
    InBtn->OnUnhovered.AddDynamic(this, &UUiButtonFxBinder::OnUnhover);
    InBtn->OnPressed.AddDynamic(this, &UUiButtonFxBinder::OnPress);
    InBtn->OnReleased.AddDynamic(this, &UUiButtonFxBinder::OnRelease);
}

void UUiButtonFxBinder::BeginDestroy()
{
    if (Handle.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(Handle); Handle.Reset(); }
    Super::BeginDestroy();
}

void UUiButtonFxBinder::OnHover()   { bHover = true;  EnsureTicking(); }
void UUiButtonFxBinder::OnUnhover() { bHover = false; bPress = false; EnsureTicking(); }
void UUiButtonFxBinder::OnPress()   { bPress = true;  EnsureTicking(); }
void UUiButtonFxBinder::OnRelease() { bPress = false; EnsureTicking(); }

void UUiButtonFxBinder::EnsureTicking()
{
    if (Handle.IsValid()) { SC_EXIT(RuntimeExit, "UUiButtonFxBinder::EnsureTicking", "Handle_IsValid"); return; }
    TWeakObjectPtr<UUiButtonFxBinder> Weak(this);
    Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak](float Dt)
    {
        UUiButtonFxBinder* S = Weak.Get();
        if (!S) { SC_EXIT(RuntimeExit, "UUiButtonFxBinder::EnsureTicking", "S"); return false; }
        if (S->Step(Dt)) { SC_EXIT(RuntimeExit, "UUiButtonFxBinder::EnsureTicking", "S_Step_Dt"); return true; }
        S->Handle.Reset();
        return false;
    }));
}

// 回傳 true＝還在動，繼續下一幀
bool UUiButtonFxBinder::Step(float Dt)
{
    UButton* B = Btn.Get();
    if (!B) { SC_EXIT(RuntimeExit, "UUiButtonFxBinder::Step", "B"); return false; }
    Dt = FMath::Min(Dt, 1.f / 30.f);   // 卡頓時不讓彈簧一次跳太大
    const float Target = bPress ? PressScale : (bHover ? HoverScale : 1.f);
    const float Acc = Stiffness * (Target - Scale) - Damping * Vel;
    Vel += Acc * Dt;
    Scale += Vel * Dt;
    const float GlowTarget = bHover ? 1.f : 0.f;
    Glow = FMath::FInterpTo(Glow, GlowTarget, Dt, 14.f);
    Apply();
    const bool bSettled = FMath::Abs(Target - Scale) < 0.001f && FMath::Abs(Vel) < 0.01f && FMath::Abs(Glow - GlowTarget) < 0.01f;
    if (bSettled)
    {
        Scale = Target; Vel = 0.f; Glow = GlowTarget;
        Apply();
        SC_EXIT(RuntimeExit, "UUiButtonFxBinder::Step", "bSettled");
        return false;
    }
    return true;
}

void UUiButtonFxBinder::Apply()
{
    UButton* B = Btn.Get();
    if (!B) { SC_EXIT(RuntimeExit, "UUiButtonFxBinder::Apply", "B"); return; }
    B->SetRenderScale(FVector2D(Scale, Scale));
    // 發光：按鈕底色往暖色提亮（>1 的值會把原圖暗部一併推亮）
    B->SetBackgroundColor(FLinearColor(BaseBg.R * (1.f + 0.55f * Glow), BaseBg.G * (1.f + 0.38f * Glow), BaseBg.B * (1.f + 0.22f * Glow), BaseBg.A));
}

namespace UiButtonFx
{
    void Attach(UButton* Btn)
    {
        if (!Btn || GAttached.Contains(Btn)) { SC_EXIT(RuntimeExit, "UUiButtonFxBinder::Apply", "Btn_GAttached_Contains_Btn"); return; }
        GAttached.Add(Btn);
        UUiButtonFxBinder* Binder = NewObject<UUiButtonFxBinder>(Btn);
        Binder->Init(Btn);
        for (auto It = GAttached.CreateIterator(); It; ++It) if (!It->IsValid()) It.RemoveCurrent();
    }

    // 每 0.5 秒掃一次場上所有按鈕，沒掛過的自動掛上（涵蓋動態建立的清單列、背包格、NPC／交易視窗等，各畫面不必自己呼叫）
    void EnableAutoAttach()
    {
        static FTSTicker::FDelegateHandle AutoHandle;
        if (AutoHandle.IsValid()) { SC_EXIT(RuntimeExit, "UUiButtonFxBinder::Apply", "AutoHandle_IsValid"); return; }
        AutoHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
        {
            for (TObjectIterator<UButton> It; It; ++It)
            {
                UButton* B = *It;
                if (!B || B->IsTemplate() || B->HasAnyFlags(RF_BeingRegenerated)) { SC_EXIT(RuntimeExit, "UUiButtonFxBinder::Apply", "B_B_IsTemplate_B_HasAnyFlags_RF_BeingRegenerated"); continue; }
                if (!B->GetTypedOuter<UUserWidget>()) { SC_EXIT(RuntimeExit, "UUiButtonFxBinder::Apply", "B_GetTypedOuter_UUserWidget"); continue; }
                Attach(B);
            }
            return true;
        }), 0.5f);
    }

    void AttachAll(UUserWidget* Owner)
    {
        EnableAutoAttach();
        if (!Owner || !Owner->WidgetTree) { SC_EXIT(RuntimeExit, "UUiButtonFxBinder::Apply", "Owner_Owner_WidgetTree"); return; }
        Owner->WidgetTree->ForEachWidget([](UWidget* W) { if (UButton* B = Cast<UButton>(W)) Attach(B); });
    }
}
