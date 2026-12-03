#include "USandboxHUDWidget.h"
#include "ASandboxWaveSpawner.h"
#include "ASkillCreatorCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "GameFramework/PlayerController.h"

// ── layout 輔助 ──────────────────────────────────────────────────────────

static UTextBlock* MakeText(UWidgetTree* WT, const FString& Str,
    float FontSize = 18.f, FLinearColor Color = FLinearColor::White)
{
    UTextBlock* T = WT->ConstructWidget<UTextBlock>();
    T->SetText(FText::FromString(Str));
    FSlateFontInfo Font = T->GetFont();
    Font.Size = (int32)FontSize;
    T->SetFont(Font);
    T->SetColorAndOpacity(FSlateColor(Color));
    return T;
}

static UButton* MakeButton(UWidgetTree* WT, const FString& Label, float FontSize = 20.f)
{
    UButton* Btn = WT->ConstructWidget<UButton>();
    UTextBlock* BtnText = WT->ConstructWidget<UTextBlock>();
    BtnText->SetText(FText::FromString(Label));
    FSlateFontInfo Font = BtnText->GetFont();
    Font.Size = (int32)FontSize;
    BtnText->SetFont(Font);
    BtnText->SetColorAndOpacity(FSlateColor(FLinearColor::Black));
    if (UButtonSlot* BS = Cast<UButtonSlot>(Btn->AddChild(BtnText)))
    {
        BS->SetPadding(FMargin(30.f, 10.f));
        BS->SetHorizontalAlignment(HAlign_Center);
        BS->SetVerticalAlignment(VAlign_Center);
    }
    return Btn;
}

static UOverlay* MakeSolidOverlay(UWidgetTree* WT, FLinearColor BgColor, UWidget* Content)
{
    UOverlay* Ov = WT->ConstructWidget<UOverlay>();
    // 半透明背景
    UBorder* Bg = WT->ConstructWidget<UBorder>();
    Bg->SetBrushColor(BgColor);
    if (UOverlaySlot* OS = Cast<UOverlaySlot>(Ov->AddChild(Bg)))
    {
        OS->SetHorizontalAlignment(HAlign_Fill);
        OS->SetVerticalAlignment(VAlign_Fill);
    }
    if (UOverlaySlot* OS = Cast<UOverlaySlot>(Ov->AddChild(Content)))
    {
        OS->SetHorizontalAlignment(HAlign_Center);
        OS->SetVerticalAlignment(VAlign_Center);
    }
    return Ov;
}

// ── NativeOnInitialized ──────────────────────────────────────────────────

void USandboxHUDWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    BuildLayout();
    ShowStartScreen();
}

void USandboxHUDWidget::BuildLayout()
{
    UWidgetTree* WT = WidgetTree;

    // 根 canvas
    UCanvasPanel* Canvas = WT->ConstructWidget<UCanvasPanel>();
    WT->RootWidget = Canvas;

    // ── 遊戲中 HUD ──────────────────────────────────────────────────
    {
        GameHUD = WT->ConstructWidget<UOverlay>();

        // 頂部橫條：半透明黑底
        UBorder* TopBar = WT->ConstructWidget<UBorder>();
        TopBar->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.5f));
        UHorizontalBox* HBox = WT->ConstructWidget<UHorizontalBox>();

        // HP 區（左）
        UVerticalBox* HpArea = WT->ConstructWidget<UVerticalBox>();
        HpBar  = WT->ConstructWidget<UProgressBar>();
        HpBar->SetFillColorAndOpacity(FLinearColor(0.9f, 0.1f, 0.1f));
        HpText = MakeText(WT, TEXT("100 / 100"), 14.f);
        HpArea->AddChild(HpBar);
        HpArea->AddChild(HpText);
        if (UHorizontalBoxSlot* HS = Cast<UHorizontalBoxSlot>(HBox->AddChild(HpArea)))
        {
            HS->SetPadding(FMargin(12.f, 6.f));
            HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        }

        // 波次（中）
        WaveText = MakeText(WT, TEXT("第 1 波 / 10"), 20.f, FLinearColor(1.f, 0.9f, 0.3f));
        if (UHorizontalBoxSlot* HS = Cast<UHorizontalBoxSlot>(HBox->AddChild(WaveText)))
        {
            HS->SetPadding(FMargin(12.f, 8.f));
            HS->SetHorizontalAlignment(HAlign_Center);
            HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        }

        // 敵人數（右）
        EnemyText = MakeText(WT, TEXT("敵人: 0"), 18.f, FLinearColor(1.f, 0.5f, 0.f));
        if (UHorizontalBoxSlot* HS = Cast<UHorizontalBoxSlot>(HBox->AddChild(EnemyText)))
        {
            HS->SetPadding(FMargin(12.f, 8.f));
            HS->SetHorizontalAlignment(HAlign_Right);
        }

        if (UBorderSlot* BS = Cast<UBorderSlot>(TopBar->AddChild(HBox)))
        {
            BS->SetPadding(FMargin(0.f));
            BS->SetHorizontalAlignment(HAlign_Fill);
        }
        if (UOverlaySlot* OS = Cast<UOverlaySlot>(GameHUD->AddChild(TopBar)))
        {
            OS->SetHorizontalAlignment(HAlign_Fill);
            OS->SetVerticalAlignment(VAlign_Top);
        }

        // 底部操作提示
        UTextBlock* Hint = MakeText(WT,
            TEXT("1~0 = 施放技能  T = 開技能編輯器  WASD = 移動  Space = 跳躍"),
            13.f, FLinearColor(0.8f, 0.8f, 0.8f));
        UBorder* HintBg = WT->ConstructWidget<UBorder>();
        HintBg->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.4f));
        if (UBorderSlot* BS = Cast<UBorderSlot>(HintBg->AddChild(Hint)))
        {
            BS->SetPadding(FMargin(8.f, 4.f));
            BS->SetHorizontalAlignment(HAlign_Left);
        }
        if (UOverlaySlot* OS = Cast<UOverlaySlot>(GameHUD->AddChild(HintBg)))
        {
            OS->SetHorizontalAlignment(HAlign_Left);
            OS->SetVerticalAlignment(VAlign_Bottom);
            OS->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
        }
    }

    // ── 開始畫面 ────────────────────────────────────────────────────
    {
        UVerticalBox* VBox = WT->ConstructWidget<UVerticalBox>();
        UTextBlock* Title  = MakeText(WT, TEXT("技能沙盒"), 56.f, FLinearColor(1.f, 0.95f, 0.5f));
        UTextBlock* Sub    = MakeText(WT,
            TEXT("用積木設計技能，存活十波怪潮"), 20.f);
        UTextBlock* Ctrl   = MakeText(WT,
            TEXT("T = 技能編輯器  |  1~0 = 施放  |  WASD / Space = 移動"), 15.f,
            FLinearColor(0.75f, 0.75f, 0.75f));
        StartBtn = MakeButton(WT, TEXT("開始遊戲"), 22.f);
        StartBtn->OnClicked.AddDynamic(this, &USandboxHUDWidget::OnStartClicked);

        auto AddV = [&](UWidget* W, float PadTop = 12.f) {
            if (UVerticalBoxSlot* VS = Cast<UVerticalBoxSlot>(VBox->AddChild(W)))
            {
                VS->SetPadding(FMargin(0.f, PadTop, 0.f, 0.f));
                VS->SetHorizontalAlignment(HAlign_Center);
            }
        };
        AddV(Title, 0.f);
        AddV(Sub, 16.f);
        AddV(Ctrl, 8.f);
        AddV(StartBtn, 32.f);

        StartScreen = MakeSolidOverlay(WT, FLinearColor(0.f, 0.f, 0.1f, 0.85f), VBox);
    }

    // ── 死亡畫面 ────────────────────────────────────────────────────
    {
        UVerticalBox* VBox = WT->ConstructWidget<UVerticalBox>();
        UTextBlock* Title  = MakeText(WT, TEXT("陣亡"), 56.f, FLinearColor(0.9f, 0.1f, 0.1f));
        DeathWaveText      = MakeText(WT, TEXT("撐過第 0 波"), 24.f);
        BestWaveText       = MakeText(WT, TEXT("最高紀錄：0 波"), 18.f,
                                 FLinearColor(0.75f, 0.75f, 0.75f));
        RetryBtn = MakeButton(WT, TEXT("再試一次"), 22.f);
        RetryBtn->OnClicked.AddDynamic(this, &USandboxHUDWidget::OnRetryClicked);

        auto AddV = [&](UWidget* W, float PadTop = 12.f) {
            if (UVerticalBoxSlot* VS = Cast<UVerticalBoxSlot>(VBox->AddChild(W)))
            {
                VS->SetPadding(FMargin(0.f, PadTop, 0.f, 0.f));
                VS->SetHorizontalAlignment(HAlign_Center);
            }
        };
        AddV(Title, 0.f);
        AddV(DeathWaveText, 16.f);
        AddV(BestWaveText, 6.f);
        AddV(RetryBtn, 28.f);

        DeathScreen = MakeSolidOverlay(WT, FLinearColor(0.f, 0.f, 0.f, 0.75f), VBox);
    }

    // ── 通關畫面 ────────────────────────────────────────────────────
    {
        UVerticalBox* VBox  = WT->ConstructWidget<UVerticalBox>();
        UTextBlock* Title   = MakeText(WT, TEXT("通關！"), 60.f, FLinearColor(0.3f, 1.f, 0.3f));
        UTextBlock* Sub     = MakeText(WT, TEXT("撐過了全部十波怪潮"), 22.f);
        VictoryRetryBtn = MakeButton(WT, TEXT("再玩一次"), 22.f);
        VictoryRetryBtn->OnClicked.AddDynamic(this, &USandboxHUDWidget::OnVictoryRetryClicked);

        auto AddV = [&](UWidget* W, float PadTop = 12.f) {
            if (UVerticalBoxSlot* VS = Cast<UVerticalBoxSlot>(VBox->AddChild(W)))
            {
                VS->SetPadding(FMargin(0.f, PadTop, 0.f, 0.f));
                VS->SetHorizontalAlignment(HAlign_Center);
            }
        };
        AddV(Title, 0.f);
        AddV(Sub, 16.f);
        AddV(VictoryRetryBtn, 32.f);

        VictoryScreen = MakeSolidOverlay(WT, FLinearColor(0.f, 0.1f, 0.f, 0.8f), VBox);
    }

    // ── 把四個層加到 Canvas ─────────────────────────────────────────
    auto AddFull = [&](UWidget* W) {
        if (UCanvasPanelSlot* CS = Cast<UCanvasPanelSlot>(Canvas->AddChild(W)))
        {
            CS->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
            CS->SetOffsets(FMargin(0.f));
            CS->SetAlignment(FVector2D(0.f, 0.f));
        }
    };
    AddFull(GameHUD);
    AddFull(StartScreen);
    AddFull(DeathScreen);
    AddFull(VictoryScreen);
}

// ── 畫面切換 ────────────────────────────────────────────────────────────

void USandboxHUDWidget::ShowStartScreen()
{
    if (GameHUD)      GameHUD->SetVisibility(ESlateVisibility::Hidden);
    if (StartScreen)  StartScreen->SetVisibility(ESlateVisibility::Visible);
    if (DeathScreen)  DeathScreen->SetVisibility(ESlateVisibility::Hidden);
    if (VictoryScreen) VictoryScreen->SetVisibility(ESlateVisibility::Hidden);
}

void USandboxHUDWidget::ShowGameHUD()
{
    if (GameHUD)      GameHUD->SetVisibility(ESlateVisibility::HitTestInvisible);
    if (StartScreen)  StartScreen->SetVisibility(ESlateVisibility::Hidden);
    if (DeathScreen)  DeathScreen->SetVisibility(ESlateVisibility::Hidden);
    if (VictoryScreen) VictoryScreen->SetVisibility(ESlateVisibility::Hidden);
}

void USandboxHUDWidget::ShowDeathScreen(int32 WaveSurvived)
{
    BestWave = FMath::Max(BestWave, WaveSurvived);
    if (DeathWaveText) DeathWaveText->SetText(
        FText::FromString(FString::Printf(TEXT("撐過第 %d 波"), WaveSurvived)));
    if (BestWaveText) BestWaveText->SetText(
        FText::FromString(FString::Printf(TEXT("最高紀錄：%d 波"), BestWave)));

    if (GameHUD)       GameHUD->SetVisibility(ESlateVisibility::Hidden);
    if (DeathScreen)   DeathScreen->SetVisibility(ESlateVisibility::Visible);
    if (VictoryScreen) VictoryScreen->SetVisibility(ESlateVisibility::Hidden);
}

void USandboxHUDWidget::ShowVictoryScreen()
{
    if (GameHUD)       GameHUD->SetVisibility(ESlateVisibility::Hidden);
    if (DeathScreen)   DeathScreen->SetVisibility(ESlateVisibility::Hidden);
    if (VictoryScreen) VictoryScreen->SetVisibility(ESlateVisibility::Visible);
}

void USandboxHUDWidget::SetWaveSpawner(ASandboxWaveSpawner* Spawner)
{
    CachedSpawner = Spawner;
}

// ── Tick：即時更新 HUD 數字 ──────────────────────────────────────────────

void USandboxHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    if (!GameHUD || GameHUD->GetVisibility() == ESlateVisibility::Hidden) return;

    // HP
    if (HpBar || HpText)
    {
        APlayerController* PC = GetOwningPlayer();
        if (PC)
        {
            if (ASkillCreatorCharacter* Char = Cast<ASkillCreatorCharacter>(PC->GetPawn()))
            {
                const float Hp    = Char->GetHp();
                const float MaxHp = Char->GetMaxHp();
                if (HpBar)  HpBar->SetPercent(MaxHp > 0.f ? Hp / MaxHp : 0.f);
                if (HpText) HpText->SetText(FText::FromString(
                    FString::Printf(TEXT("%.0f / %.0f"), Hp, MaxHp)));
            }
        }
    }

    // 波次 & 敵人
    if (CachedSpawner.IsValid())
    {
        if (WaveText) WaveText->SetText(FText::FromString(
            FString::Printf(TEXT("第 %d 波 / %d"), CachedSpawner->GetCurrentWave(), 10)));
        if (EnemyText) EnemyText->SetText(FText::FromString(
            FString::Printf(TEXT("敵人: %d"), CachedSpawner->GetAliveCount())));
    }
}

// ── 按鈕回呼 ────────────────────────────────────────────────────────────

void USandboxHUDWidget::OnStartClicked()
{
    ShowGameHUD();

    // 開始波次
    if (CachedSpawner.IsValid())
        CachedSpawner->StartWaves();

    // 切回 GameOnly 輸入
    if (APlayerController* PC = GetOwningPlayer())
        PC->SetInputMode(FInputModeGameOnly());
}

void USandboxHUDWidget::OnRetryClicked()
{
    if (UWorld* W = GetWorld())
        UGameplayStatics::OpenLevel(W, FName(*W->GetMapName()), true);
}

void USandboxHUDWidget::OnVictoryRetryClicked()
{
    OnRetryClicked();
}
