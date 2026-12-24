#include "SkEdPanelWidget.h"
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
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

USkEdPanelWidget* USkEdPanelWidget::Open(UWorld* World)
{
	if (GPanel.IsValid())
	{
		return GPanel.Get();
	}
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return nullptr;
	}
	USkEdPanelWidget* Panel = CreateWidget<USkEdPanelWidget>(PC, USkEdPanelWidget::StaticClass());
	if (!Panel)
	{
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

void USkEdPanelWidget::Close()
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
	GPanel.Reset();
}
