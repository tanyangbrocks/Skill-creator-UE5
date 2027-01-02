#include "UStyleAGrandTransitionSubsystem.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "DiagLog.h"

static TAutoConsoleVariable<int32> CVarGrandEnabled(TEXT("ui.GrandTransition.Enabled"), 1, TEXT("大轉場總開關（0＝不播，直接換畫面）"));
static TAutoConsoleVariable<int32> CVarGrandReduced(TEXT("ui.GrandTransition.Reduced"), 0, TEXT("大轉場低動態（1＝120ms 深靛淡入淡出，無雲、手、光縫）"));

UStyleAGrandTransitionSubsystem* UStyleAGrandTransitionSubsystem::Get(const UObject* WorldContext)
{
    const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
    UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
    return GI ? GI->GetSubsystem<UStyleAGrandTransitionSubsystem>() : nullptr;
}

bool UStyleAGrandTransitionSubsystem::IsActive() const { return Widget && Widget->IsActive(); }

bool UStyleAGrandTransitionSubsystem::Play(EGrandVariant Variant, TFunction<void()> OnCovered, TFunction<bool()> IsReady, TFunction<void()> OnFinished)
{
    if (IsActive()) { SC_DIAG(GrandTransDiag, Info, TEXT("已有轉場進行中，拒絕新請求")); return false; }
    UGameInstance* GI = GetGameInstance();
    if (!Widget && GI) Widget = CreateWidget<UStyleAGrandTransitionWidget>(GI, UStyleAGrandTransitionWidget::StaticClass());
    if (!Widget || !Widget->AssetsOk() || CVarGrandEnabled.GetValueOnGameThread() == 0)
    {
        SC_DIAG(GrandTransDiag, Info, TEXT("降級直接換：widget=%d 資源齊=%d 總開關=%d"), Widget ? 1 : 0, (Widget && Widget->AssetsOk()) ? 1 : 0, CVarGrandEnabled.GetValueOnGameThread());
        if (OnCovered) OnCovered();
        if (OnFinished) OnFinished();
        SC_EXIT(RuntimeExit, "UStyleAGrandTransitionSubsystem::Play", "Widget_Widget_AssetsOk_CVarGrandEnabled_GetValueOnGameTh");
        return true;
    }
    return Widget->Begin(Variant, CVarGrandReduced.GetValueOnGameThread() != 0, MoveTemp(OnCovered), MoveTemp(IsReady), MoveTemp(OnFinished));
}
