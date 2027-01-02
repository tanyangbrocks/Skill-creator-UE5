#include "UStyleACursorWidget.h"
#include "UiStyleAssets.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "DiagLog.h"

namespace
{
    constexpr float CursorSize = 48.f;                 // manifest.json logical_size
    const FVector2D Hotspot(3.0, 3.0);                 // manifest.json hotspot_pixels
    constexpr float MovingHoldSeconds = 0.10f;         // README：最後一次移動後約 100ms 回靜止

    // 可互動的 Slate 控件（只有「實際指到已啟用的可互動項目」才算懸停，不是碰到任何面板就亮）
    // 技能編輯器自繪控制項中「可點」的幾種（GetCursor 是 protected，無法詢問它們自己宣告的手形游標，改用型別名單）
    bool IsSkEdClickable(const FName Type)
    {
        static const TSet<FName> Names = { FName(TEXT("SSkEdTile")), FName(TEXT("SSkEdGlassButton")), FName(TEXT("SSkEdSwitch")) };
        return Names.Contains(Type);
    }
    bool IsInteractiveType(const FName Type)
    {
        static const FName Names[] = { FName("SButton"), FName("SCheckBox"), FName("SSlider"), FName("SComboButton"), FName("SSpinBox<float>"), FName("SSpinBox<int32>") };
        for (const FName& N : Names) if (Type == N) return true;
        return false;
    }
}

void UStyleACursorWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    const TCHAR* Keys[4] = { TEXT("A_cursor_idle"), TEXT("A_cursor_moving"), TEXT("A_cursor_hover"), TEXT("A_cursor_pressed") };
    for (int32 i = 0; i < 4; ++i) Tex[i] = UiStyle::Tex(FName(Keys[i]));

    USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>();
    Box->SetWidthOverride(CursorSize);
    Box->SetHeightOverride(CursorSize);
    Img = WidgetTree->ConstructWidget<UImage>();
    Img->SetVisibility(ESlateVisibility::HitTestInvisible);
    // 引擎畫軟體游標時是把 widget「中心」對在滑鼠位置（SViewport.cpp：位置 − 桌面大小×0.5），不是左上角。
    // 所以要讓熱點（尖端）落在滑鼠位置，圖要往右下移「中心 − 熱點」：(24,24) − (3,3) = (21,21)。
    // 舊寫法 −Hotspot 假設左上角對滑鼠，結果尖端落在滑鼠左上 24px、游標圖中央反而在點擊點（2027-01-01 實測回報）。
    Img->SetRenderTranslation(FVector2D(CursorSize * 0.5f, CursorSize * 0.5f) - Hotspot);
    Box->SetContent(Img);
    WidgetTree->RootWidget = Box;
    SetVisibility(ESlateVisibility::HitTestInvisible);
    ApplyState(EState::Idle);
}

void UStyleACursorWidget::ApplyState(EState NewState)
{
    State = NewState;
    if (!Img) { SC_EXIT(RuntimeExit, "UStyleACursorWidget::ApplyState", "Img"); return; }
    UTexture2D* T = Tex[static_cast<int32>(NewState)];
    FSlateBrush B;
    B.DrawAs = ESlateBrushDrawType::Image;
    B.ImageSize = FVector2D(CursorSize, CursorSize);
    if (T) B.SetResourceObject(T);
    Img->SetBrush(B);
}

void UStyleACursorWidget::UpdateState(float DeltaSeconds)
{
    if (!FSlateApplication::IsInitialized()) { SC_EXIT(RuntimeExit, "UStyleACursorWidget::UpdateState", "FSlateApplication_IsInitialized"); return; }
    FSlateApplication& App = FSlateApplication::Get();
    const FVector2D Pos = App.GetCursorPos();
    if (LastPos.X < 0.0 || !Pos.Equals(LastPos, 0.5)) { SinceMove = 0.f; } else { SinceMove += DeltaSeconds; }
    LastPos = Pos;

    // 懸停：滑鼠底下的控件鏈中，有已啟用的可互動控件
    bool bHoverInteractive = false;
    const FWidgetPath Path = App.LocateWindowUnderMouse(Pos, App.GetInteractiveTopLevelWindows(), false);
    if (Path.IsValid())
    {
        for (int32 i = Path.Widgets.Num() - 1; i >= 0; --i)
        {
            const TSharedRef<SWidget>& W = Path.Widgets[i].Widget;
            // 技能編輯器等自繪 Slate 控制項（SSkEd*）不是 SButton，但它們自己宣告「手形游標」＝可點，也算可互動（2027-01-01）
            if (IsInteractiveType(W->GetType()) || IsSkEdClickable(W->GetType())) { SC_EXIT(RuntimeExit, "UStyleACursorWidget::UpdateState", "IsInteractiveType_W_GetType_IsSkEdClickable_W_GetType"); bHoverInteractive = W->IsEnabled(); break; }
        }
    }
    const bool bDown = App.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton);

    EState Want = EState::Idle;
    if (bHoverInteractive && bDown) Want = EState::Pressed;
    else if (bHoverInteractive) Want = EState::Hover;
    else if (SinceMove < MovingHoldSeconds) Want = EState::Moving;

    if (Want != State)
    {
        ApplyState(Want);
        SC_DIAG(CursorDiag, Info, TEXT("游標狀態 → %d（0靜止 1移動 2懸停 3按下）位置=(%.0f,%.0f) 底下可互動=%d 左鍵=%d"),
               static_cast<int32>(Want), Pos.X, Pos.Y, bHoverInteractive ? 1 : 0, bDown ? 1 : 0);
    }
    if (!bLogged)
    {
        bLogged = true;
        SC_DIAG(CursorDiag, Info, TEXT("游標 widget 啟用；貼圖 idle=%d moving=%d hover=%d pressed=%d；視窗層數=%d"),
               Tex[0] ? 1 : 0, Tex[1] ? 1 : 0, Tex[2] ? 1 : 0, Tex[3] ? 1 : 0, Path.IsValid() ? Path.Widgets.Num() : -1);
    }
}
