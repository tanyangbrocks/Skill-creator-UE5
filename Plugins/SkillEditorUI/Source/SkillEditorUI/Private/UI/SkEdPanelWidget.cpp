#include "SkEdPanelWidget.h"
#include "DiagLog.h"
#include "SkEdSlateHostWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

namespace
{
	TWeakObjectPtr<USkEdPanelWidget> GPanel;
}

void USkEdPanelWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		USkEdSlateHostWidget* Host = WidgetTree->ConstructWidget<USkEdSlateHostWidget>(USkEdSlateHostWidget::StaticClass(), TEXT("Host"));
		WidgetTree->RootWidget = Host;
	}
}

FReply USkEdPanelWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// 按鍵交給 Slate 面板處理（復原／重做快捷鍵、Esc＝返回，有未儲存變更時會先問）
	if (USkEdSlateHostWidget* Host = Cast<USkEdSlateHostWidget>(WidgetTree ? WidgetTree->RootWidget : nullptr))
	{
		const FReply Reply = Host->ForwardKeyDown(InGeometry, InKeyEvent);
		if (Reply.IsEventHandled())
		{
			SC_EXIT(SkEdExit, "USkEdPanelWidget::NativeOnKeyDown", "Reply_IsEventHandled");
			return Reply;
		}
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

USkEdPanelWidget* USkEdPanelWidget::Open(UWorld* World)
{
	if (GPanel.IsValid())
	{
		SC_EXIT(SkEdExit, "USkEdPanelWidget::Open", "GPanel_IsValid");
		return GPanel.Get();
	}
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		SC_EXIT(SkEdExit, "USkEdPanelWidget::Open", "PC");
		return nullptr;
	}
	USkEdPanelWidget* Panel = CreateWidget<USkEdPanelWidget>(PC, USkEdPanelWidget::StaticClass());
	if (!Panel)
	{
		SC_EXIT(SkEdExit, "USkEdPanelWidget::Open", "Panel");
		return nullptr;
	}
	Panel->AddToViewport(1000);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Panel->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = true;
	GPanel = Panel;
	return Panel;
}

USkEdPanelWidget* USkEdPanelWidget::OpenWith(UWorld* World, const FSpellGraph& Graph, const FSpellGraphContents& Contents, const FString& Name, const FString& LayoutJson)
{
	if (GPanel.IsValid())
	{
		SC_EXIT(SkEdExit, "USkEdPanelWidget::OpenWith", "GPanel_IsValid");
		return GPanel.Get();
	}
	FSkEdHost::FPendingLoad& Pending = FSkEdHost::Pending();
	Pending.bValid = true;
	Pending.Graph = Graph;
	Pending.Contents = Contents;
	Pending.Name = Name;
	Pending.LayoutJson = LayoutJson;
	USkEdPanelWidget* Panel = Open(World);
	if (!Panel)
	{
		Pending = FSkEdHost::FPendingLoad();   // 開不起來就不要留著
	}
	return Panel;
}

void USkEdPanelWidget::Close()
{
	// 遊戲端若綁了「關閉前」處理（播退出動畫），先交給它，等它呼叫 Proceed 才真的關；重複要求關閉只送一次
	static bool bClosing = false;
	if (!GPanel.IsValid() || bClosing) { SC_EXIT(SkEdExit, "USkEdPanelWidget::Close", "GPanel_IsValid_bClosing"); return; }
	if (FSkEdHost::OnBeforeClose().IsBound())
	{
		bClosing = true;
		FSkEdHost::OnBeforeClose().Execute([]() { bClosing = false; USkEdPanelWidget::CloseNow(); });
		SC_EXIT(SkEdExit, "USkEdPanelWidget::Close", "FSkEdHost_OnBeforeClose_IsBound");
		return;
	}
	CloseNow();
}

void USkEdPanelWidget::CloseNow()
{
	if (USkEdPanelWidget* Panel = GPanel.Get())
	{
		if (APlayerController* PC = Panel->GetOwningPlayer())
		{
			PC->SetInputMode(FInputModeGameOnly());
			PC->bShowMouseCursor = false;
		}
		Panel->RemoveFromParent();
	}
	const bool bWasOpen = GPanel.IsValid();
	GPanel.Reset();
	if (bWasOpen)
	{
		FSkEdHost::OnClosed().Broadcast();
	}
}
