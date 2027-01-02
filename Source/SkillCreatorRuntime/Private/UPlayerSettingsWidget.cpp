#include "UPlayerSettingsWidget.h"
#include "DiagLog.h"
#include "ActivityHooks.h"
#include "UInputSettingsWidget.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/CheckBox.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ComboBoxString.h"
#include "Components/Slider.h"
#include "Components/Button.h"
#include "SkillGraphicsSettings.h"
#include "UGfxAdvancedWidget.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/Engine.h"

void UPlayerSettingsWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    // Stage 4 完整實作；目前先建立基本骨架（操作細節 checkboxes）
    auto* Root = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
    WidgetTree->RootWidget = Root;

    // ── 操作細節 ──────────────────────────────────────────────────
    auto AddLabel = [&](const FString& Text)
    {
        auto* Lbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        Lbl->SetText(FText::FromString(Text));
        Lbl->SetColorAndOpacity(FSlateColor(FLinearColor(0.1f, 0.1f, 0.2f)));
        UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(Root->AddChild(Lbl));
        if (S) S->SetPadding(FMargin(20.f, 16.f, 0.f, 4.f));
    };
    auto AddCheck = [&](const FString& Text, TObjectPtr<UCheckBox>& OutCheck)
    {
        auto* Row = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass());
        Row->SetCheckedState(ECheckBoxState::Unchecked);
        // Label as content
        auto* Lbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        Lbl->SetText(FText::FromString(Text));
        Lbl->SetColorAndOpacity(FSlateColor(FLinearColor(0.1f, 0.1f, 0.2f)));
        Row->SetContent(Lbl);
        UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(Root->AddChild(Row));
        if (S) S->SetPadding(FMargin(28.f, 4.f));
        OutCheck = Row;
    };

    AddLabel(TEXT("◎ 操作細節"));
    AddCheck(TEXT("長按連放"), HoldCheck);
    AddCheck(TEXT("完美移除放置"), PerfectCheck);
    AddCheck(TEXT("活動紀錄（左下角顯示附近的人做了什麼，按 ; 展開覆盤）"), ActivityCheck);
    if (ActivityCheck)
    {
        ActivityCheck->SetCheckedState(ActivityHooks::IsHistoryEnabled() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
        ActivityCheck->OnCheckStateChanged.AddDynamic(this, &UPlayerSettingsWidget::OnActivityToggled);
    }
    AddCheck(TEXT("活動紀錄同時寫入檔案（Saved/ActivityLogs，可長時間覆盤）"), ActivityFileCheck);
    if (ActivityFileCheck)
    {
        ActivityFileCheck->SetCheckedState(ActivityHooks::IsFileLogEnabled() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
        ActivityFileCheck->OnCheckStateChanged.AddDynamic(this, &UPlayerSettingsWidget::OnActivityFileToggled);
    }

    if (HoldCheck)
        HoldCheck->OnCheckStateChanged.AddDynamic(this, &UPlayerSettingsWidget::OnHoldToggled);
    if (PerfectCheck)
        PerfectCheck->OnCheckStateChanged.AddDynamic(this, &UPlayerSettingsWidget::OnPerfectToggled);

    // ── 鍵位設定（嵌入 UInputSettingsWidget）────────────────────────
    AddLabel(TEXT("◎ 鍵位設定"));

    APlayerController* PC = GetOwningPlayer();
    if (PC)
    {
        KeybindSection = CreateWidget<UInputSettingsWidget>(PC, UInputSettingsWidget::StaticClass());
        if (KeybindSection)
        {
            UVerticalBoxSlot* KS = Cast<UVerticalBoxSlot>(Root->AddChild(KeybindSection));
            if (KS)
            {
                KS->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
                KS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            }
        }
    }

    // ── 畫面設定（第三區）────────────────────────────────────────────
    BuildGraphicsSection(Root);
}

void UPlayerSettingsWidget::SyncState(bool bHold, bool bPerfect)
{
    if (HoldCheck)
        HoldCheck->SetCheckedState(bHold   ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
    if (PerfectCheck)
        PerfectCheck->SetCheckedState(bPerfect ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
}

void UPlayerSettingsWidget::OnHoldToggled(bool b)
{
    OnHoldToPlaceChanged.ExecuteIfBound(b);
}

void UPlayerSettingsWidget::OnActivityToggled(bool b)
{
    ActivityHooks::SetHistoryEnabled(b);
}

void UPlayerSettingsWidget::OnActivityFileToggled(bool b)
{
    ActivityHooks::SetFileLogEnabled(b);
}

void UPlayerSettingsWidget::OnPerfectToggled(bool b)
{
    OnPerfectRemoveChanged.ExecuteIfBound(b);
}

// ============================================================
// 畫面設定
// ============================================================
namespace
{
    FString ResToStr(const FIntPoint& R) { return FString::Printf(TEXT("%dx%d"), R.X, R.Y); }
    bool StrToRes(const FString& S, FIntPoint& Out)
    {
        FString L, R;
        if (!S.Split(TEXT("x"), &L, &R)) { SC_EXIT(RuntimeExit, "UPlayerSettingsWidget::OnPerfectToggled", "S_Split_TEXT_x_L_R"); return false; }
        Out = FIntPoint(FCString::Atoi(*L), FCString::Atoi(*R));
        return Out.X > 0 && Out.Y > 0;
    }
    const TCHAR* ModeNames[3] = { TEXT("視窗"), TEXT("無邊框全螢幕"), TEXT("全螢幕") };
    EWindowMode::Type ModeFromIndex(int32 I) { return I == 2 ? EWindowMode::Fullscreen : (I == 1 ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed); }
    int32 ModeToIndex(EWindowMode::Type M) { return M == EWindowMode::Fullscreen ? 2 : (M == EWindowMode::WindowedFullscreen ? 1 : 0); }
}

void UPlayerSettingsWidget::BuildGraphicsSection(UVerticalBox* Root)
{
    const FSlateColor Ink(FLinearColor(0.1f, 0.1f, 0.2f));
    auto AddLabel = [&](const FString& Text, float Top = 16.f)
    {
        auto* Lbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        Lbl->SetText(FText::FromString(Text));
        Lbl->SetColorAndOpacity(Ink);
        if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(Root->AddChild(Lbl))) S->SetPadding(FMargin(20.f, Top, 0.f, 4.f));
        return Lbl;
    };
    auto AddRowText = [&](const FString& Text)
    {
        auto* Lbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        Lbl->SetText(FText::FromString(Text));
        Lbl->SetColorAndOpacity(Ink);
        if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(Root->AddChild(Lbl))) S->SetPadding(FMargin(28.f, 6.f, 0.f, 0.f));
        return Lbl;
    };

    AddLabel(TEXT("◎ 畫面設定"));
    PresetText = AddRowText(TEXT("畫質預設檔"));

    // 預設檔按鈕
    {
        auto* Row = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());   // 垂直堆疊三顆按鈕（避免再引入水平框）
        const TCHAR* Names[3] = { TEXT("低（省效能）"), TEXT("中"), TEXT("高") };
        UButton* Btns[3];
        for (int32 i = 0; i < 3; ++i)
        {
            Btns[i] = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
            auto* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
            T->SetText(FText::FromString(Names[i]));
            Btns[i]->SetContent(T);
            if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(Row->AddChild(Btns[i]))) S->SetPadding(FMargin(0.f, 2.f));
        }
        Btns[0]->OnClicked.AddDynamic(this, &UPlayerSettingsWidget::OnPresetLow);
        Btns[1]->OnClicked.AddDynamic(this, &UPlayerSettingsWidget::OnPresetMid);
        Btns[2]->OnClicked.AddDynamic(this, &UPlayerSettingsWidget::OnPresetHigh);
        if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(Root->AddChild(Row))) S->SetPadding(FMargin(28.f, 4.f, 20.f, 4.f));
    }

    AddRowText(TEXT("視窗解析度"));
    ResCombo = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass());
    {
        TArray<FIntPoint> Rs;
        UKismetSystemLibrary::GetSupportedFullscreenResolutions(Rs);
        TArray<FIntPoint> Win; UKismetSystemLibrary::GetConvenientWindowedResolutions(Win);
        Rs.Append(Win);
        Rs.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X > B.X : A.Y > B.Y; });
        TSet<FString> Seen;
        for (const FIntPoint& R : Rs) { const FString S = ResToStr(R); if (!Seen.Contains(S)) { Seen.Add(S); ResCombo->AddOption(S); } }
    }
    ResCombo->OnSelectionChanged.AddDynamic(this, &UPlayerSettingsWidget::OnResChanged);
    if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(Root->AddChild(ResCombo))) S->SetPadding(FMargin(28.f, 2.f, 20.f, 2.f));

    AddRowText(TEXT("視窗模式"));
    ModeCombo = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass());
    for (const TCHAR* N : ModeNames) ModeCombo->AddOption(N);
    ModeCombo->OnSelectionChanged.AddDynamic(this, &UPlayerSettingsWidget::OnModeChanged);
    if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(Root->AddChild(ModeCombo))) S->SetPadding(FMargin(28.f, 2.f, 20.f, 2.f));

    ScaleText = AddRowText(TEXT("算繪解析度"));
    ScaleSlider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass());
    ScaleSlider->SetMinValue(0.5f); ScaleSlider->SetMaxValue(1.0f); ScaleSlider->SetStepSize(0.05f);
    ScaleSlider->OnValueChanged.AddDynamic(this, &UPlayerSettingsWidget::OnScaleChanged);
    if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(Root->AddChild(ScaleSlider))) S->SetPadding(FMargin(28.f, 2.f, 20.f, 2.f));

    auto AddCheck = [&](const FString& Text, TObjectPtr<UCheckBox>& Out)
    {
        auto* Row = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass());
        auto* Lbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        Lbl->SetText(FText::FromString(Text)); Lbl->SetColorAndOpacity(Ink);
        Row->SetContent(Lbl);
        if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(Root->AddChild(Row))) S->SetPadding(FMargin(28.f, 4.f));
        Out = Row;
    };
    AddCheck(TEXT("TSR 抗鋸齒（關閉改用較省的 FXAA）"), TsrCheck);
    AddCheck(TEXT("陰影"), ShadowCheck);
    AddCheck(TEXT("體積雲（關閉可明顯省效能）"), CloudCheck);
    TsrCheck->OnCheckStateChanged.AddDynamic(this, &UPlayerSettingsWidget::OnTsrToggled);
    ShadowCheck->OnCheckStateChanged.AddDynamic(this, &UPlayerSettingsWidget::OnShadowToggled);
    CloudCheck->OnCheckStateChanged.AddDynamic(this, &UPlayerSettingsWidget::OnCloudToggled);

    // 「進階」按鈕：彈出面板列出所有單項畫面／效能開關
    {
        auto* B = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
        auto* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        T->SetText(FText::FromString(TEXT("進階…（逐項開關動態模糊、SSR、AO 等）")));
        B->SetContent(T);
        B->OnClicked.AddDynamic(this, &UPlayerSettingsWidget::OnAdvancedClicked);
        if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(Root->AddChild(B))) S->SetPadding(FMargin(28.f, 10.f, 20.f, 4.f));
    }

    RefreshGraphicsControls();
}

void UPlayerSettingsWidget::OnAdvancedClicked()
{
    TWeakObjectPtr<UPlayerSettingsWidget> Self(this);
    UGfxAdvancedWidget::Open(GetOwningPlayer(), [Self]() { if (Self.IsValid()) Self->RefreshGraphicsControls(); });
}

void UPlayerSettingsWidget::RefreshGraphicsControls()
{
    bSyncingGfx = true;
    const FSkillGraphics::FState S = FSkillGraphics::Load();
    if (UGameUserSettings* GUS = GEngine ? GEngine->GetGameUserSettings() : nullptr)
    {
        if (ResCombo)  ResCombo->SetSelectedOption(ResToStr(GUS->GetScreenResolution()));
        if (ModeCombo) ModeCombo->SetSelectedIndex(ModeToIndex(GUS->GetFullscreenMode()));
    }
    if (ScaleSlider) ScaleSlider->SetValue(S.RenderScale);
    if (ScaleText)   ScaleText->SetText(FText::FromString(FString::Printf(TEXT("算繪解析度　%.0f%%"), S.RenderScale * 100.f)));
    if (TsrCheck)    TsrCheck->SetCheckedState(S.bTSR ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
    if (ShadowCheck) ShadowCheck->SetCheckedState(S.bShadows ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
    if (CloudCheck)  CloudCheck->SetCheckedState(S.bClouds ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
    if (PresetText)
    {
        static const TCHAR* PN[4] = { TEXT("低"), TEXT("中"), TEXT("高"), TEXT("自訂") };
        PresetText->SetText(FText::FromString(FString::Printf(TEXT("畫質預設檔（目前：%s%s）"), PN[FMath::Clamp(S.Preset, 0, 3)], FSkillGraphics::AdvOverrideCount(S) > 0 ? *FString::Printf(TEXT("，另有 %d 項進階自訂"), FSkillGraphics::AdvOverrideCount(S)) : TEXT(""))));
    }
    bSyncingGfx = false;
}

void UPlayerSettingsWidget::ApplyGfxStateFromControls(int32 Preset)
{
    FSkillGraphics::FState S = FSkillGraphics::Load();   // 先取現有值，遠景距離等這頁沒有控制項的欄位才不會被重設
    S.Preset      = Preset;
    S.RenderScale = ScaleSlider ? ScaleSlider->GetValue() : 1.f;
    S.bTSR        = TsrCheck ? TsrCheck->IsChecked() : true;
    S.bShadows    = ShadowCheck ? ShadowCheck->IsChecked() : true;
    S.bClouds     = CloudCheck ? CloudCheck->IsChecked() : true;
    FSkillGraphics::Save(S);
    FSkillGraphics::Apply(S);
    RefreshGraphicsControls();
}

void UPlayerSettingsWidget::OnResChanged(FString Item, ESelectInfo::Type)
{
    if (bSyncingGfx) { SC_EXIT(RuntimeExit, "UPlayerSettingsWidget::OnResChanged", "bSyncingGfx"); return; }
    FIntPoint R;
    UGameUserSettings* GUS = GEngine ? GEngine->GetGameUserSettings() : nullptr;
    if (!GUS || !StrToRes(Item, R)) { SC_EXIT(RuntimeExit, "UPlayerSettingsWidget::OnResChanged", "GUS_StrToRes_Item_R"); return; }
    GUS->SetScreenResolution(R);
    GUS->ApplyResolutionSettings(false);
    GUS->SaveConfig();
}

void UPlayerSettingsWidget::OnModeChanged(FString, ESelectInfo::Type)
{
    if (bSyncingGfx || !ModeCombo) { SC_EXIT(RuntimeExit, "UPlayerSettingsWidget::OnModeChanged", "bSyncingGfx_ModeCombo"); return; }
    UGameUserSettings* GUS = GEngine ? GEngine->GetGameUserSettings() : nullptr;
    if (!GUS) { SC_EXIT(RuntimeExit, "UPlayerSettingsWidget::OnModeChanged", "GUS"); return; }
    GUS->SetFullscreenMode(ModeFromIndex(ModeCombo->GetSelectedIndex()));
    GUS->ApplyResolutionSettings(false);
    GUS->SaveConfig();
}

void UPlayerSettingsWidget::OnScaleChanged(float) { if (!bSyncingGfx) ApplyGfxStateFromControls(FSkillGraphics::Custom); }
void UPlayerSettingsWidget::OnTsrToggled(bool)    { if (!bSyncingGfx) ApplyGfxStateFromControls(FSkillGraphics::Custom); }
void UPlayerSettingsWidget::OnShadowToggled(bool) { if (!bSyncingGfx) ApplyGfxStateFromControls(FSkillGraphics::Custom); }
void UPlayerSettingsWidget::OnCloudToggled(bool)  { if (!bSyncingGfx) ApplyGfxStateFromControls(FSkillGraphics::Custom); }

static void ApplyPresetToState(int32 Preset)
{
    const FSkillGraphics::FState S = FSkillGraphics::PresetState(Preset);
    FSkillGraphics::Save(S);
    FSkillGraphics::Apply(S);
}
void UPlayerSettingsWidget::OnPresetLow()  { ApplyPresetToState(FSkillGraphics::Low);  RefreshGraphicsControls(); }
void UPlayerSettingsWidget::OnPresetMid()  { ApplyPresetToState(FSkillGraphics::Mid);  RefreshGraphicsControls(); }
void UPlayerSettingsWidget::OnPresetHigh() { ApplyPresetToState(FSkillGraphics::High); RefreshGraphicsControls(); }
