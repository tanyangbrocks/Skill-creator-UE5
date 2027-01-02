#include "UStyleAClickFXSubsystem.h"
#include "UStyleAClickFXWidget.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/UserWidget.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "HAL/IConsoleManager.h"
#include "DiagLog.h"

static TAutoConsoleVariable<int32> CVarClickFXEnabled(TEXT("ui.ClickFX.Enabled"), 1, TEXT("點擊特效總開關（0 關 1 開）"));
// 預設只在滑鼠游標顯示時播（標題、面板、選單）；遊戲內戰鬥點擊（游標隱藏）不播。設 0 則任何左鍵都播。
static TAutoConsoleVariable<int32> CVarClickFXOnlyWithCursor(TEXT("ui.ClickFX.OnlyWithCursor"), 1, TEXT("只在顯示滑鼠游標時播放點擊特效（0 否 1 是）"));
static constexpr int32 ClickFXZOrder = 20000;     // 軟體游標之下、其餘 UI 之上

class FClickFXInputProcessor : public IInputProcessor
{
public:
    explicit FClickFXInputProcessor(UStyleAClickFXSubsystem* InOwner) : Owner(InOwner) {}
    virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
    virtual const TCHAR* GetDebugName() const override { return TEXT("ClickFXInputProcessor"); }
    virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent& E) override
    {
        if (E.GetEffectingButton() == EKeys::LeftMouseButton && Owner.IsValid()) Owner->OnLeftMouseDown(E);
        return false;   // 不攔截
    }
private:
    TWeakObjectPtr<UStyleAClickFXSubsystem> Owner;
};

void UStyleAClickFXSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (FSlateApplication::IsInitialized())
    {
        Processor = MakeShared<FClickFXInputProcessor>(this);
        FSlateApplication::Get().RegisterInputPreProcessor(Processor);
    }
    SC_DIAG(ClickFXDiag, Info, TEXT("子系統啟動，輸入預處理器=%d"), Processor.IsValid() ? 1 : 0);
}

void UStyleAClickFXSubsystem::Deinitialize()
{
    if (Processor.IsValid() && FSlateApplication::IsInitialized()) FSlateApplication::Get().UnregisterInputPreProcessor(Processor);
    Processor.Reset();
    if (Widget && Widget->IsInViewport()) Widget->RemoveFromParent();
    Widget = nullptr;
    Super::Deinitialize();
}

void UStyleAClickFXSubsystem::OnLeftMouseDown(const FPointerEvent& E)
{
    if (CVarClickFXEnabled.GetValueOnGameThread() == 0) { SC_EXIT(RuntimeExit, "UStyleAClickFXSubsystem::OnLeftMouseDown", "CVarClickFXEnabled_GetValueOnGameThread_0"); return; }
    UGameInstance* GI = GetGameInstance();
    if (!GI) { SC_EXIT(RuntimeExit, "UStyleAClickFXSubsystem::OnLeftMouseDown", "GI"); return; }
    if (CVarClickFXOnlyWithCursor.GetValueOnGameThread() != 0)
    {
        APlayerController* PC = GI->GetFirstLocalPlayerController();
        if (!PC || !PC->bShowMouseCursor) { SC_EXIT(RuntimeExit, "UStyleAClickFXSubsystem::OnLeftMouseDown", "PC_PC_bShowMouseCursor"); return; }
    }
    // 換頁／換關後舊 widget 會被移出視窗；不在視窗上就重建
    if (!Widget || !Widget->IsInViewport())
    {
        Widget = CreateWidget<UStyleAClickFXWidget>(GI, UStyleAClickFXWidget::StaticClass());
        if (Widget) Widget->AddToViewport(ClickFXZOrder);
        SC_DIAG(ClickFXDiag, Info, TEXT("建立 widget=%d 在視窗=%d"), Widget ? 1 : 0, (Widget && Widget->IsInViewport()) ? 1 : 0);
    }
    if (Widget) Widget->SpawnAtScreen(E.GetScreenSpacePosition());
}
