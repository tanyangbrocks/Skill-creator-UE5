#include "UI/SSkEdPanel.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "UI/SkEdUiBase.h"

#include <algorithm>
#include <map>

#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformApplicationMisc.h"
#include "InputCoreTypes.h"
#include "Misc/DateTime.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SNullWidget.h"
#include "UI/SkEdIcons.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include "Model/SkEdLayoutDoc.h"
#include "Model/SkEdRunes.h"
#include "Model/SkEdStyle.h"
#include "Model/SkEdValidate.h"

#include "SkEdHostApi.h"
#include "UI/SSkEdCanvas.h"
#include "UI/SSkEdIcon.h"
#include "UI/SSkEdIconSelect.h"
#include "UI/SkEdSlotParts.h"
#include "UI/SkEdChrome.h"
#include "UI/SkEdDocument.h"
#include "UI/SkEdDragDrop.h"
#include "UI/SkEdPaint.h"
#include "UI/SkEdTip.h"
#include "DiagLog.h"

using namespace SkEdUI;

namespace
{
	// 介面小圖示（原型的 svg 線稿）：貼圖在就畫貼圖並染色；貼圖不在就用文字符號頂替
	TSharedRef<SWidget> UiIcon(const TCHAR* Key, const TCHAR* FallbackText, float Size, const FLinearColor& Color)
	{
		if (const FSlateBrush* B = SkEdUI::FindIconBrush(FString(Key)))
		{
			SC_EXIT(SkEdExit, "檔案", "const_FSlateBrush_B_SkEdUI_FindIconBrush_FString_Key");
			return SNew(SBox).WidthOverride(Size).HeightOverride(Size)[SNew(SImage).Image(B).ColorAndOpacity(Color)];
		}
		return SNew(STextBlock).Text(FText::FromString(FallbackText)).Font(Font(static_cast<int32>(Size * 0.8f), true)).ColorAndOpacity(FSlateColor(Color));
	}

	// 第五輪原圖分離圖示（A_R5_ui_*）：載得到就畫貼圖（原色、不染色），找不到用文字符號頂替
	TSharedRef<SWidget> R5Icon(const TCHAR* Name, const TCHAR* FallbackText, float Size, const FLinearColor& FallbackColor = FLinearColor::White)
	{
		float Asp = 1.f;
		if (const FSlateBrush* B = SkEdUI::R5Part(Name, &Asp))
		{
			return SNew(SBox).WidthOverride(Size).HeightOverride(Size)
				[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(B)]];
		}
		return SNew(STextBlock).Text(FText::FromString(FallbackText)).Font(Font(static_cast<int32>(Size * 0.8f), true)).ColorAndOpacity(FSlateColor(FallbackColor));
	}

	uint32 MixRgb(uint32 A, uint32 B, float T)
	{
		auto Ch = [&](int Shift) { return static_cast<uint32>(FMath::Clamp(FMath::RoundToInt(((A >> Shift) & 0xFF) * (1.f - T) + ((B >> Shift) & 0xFF) * T), 0, 255)); };
		return (Ch(16) << 16) | (Ch(8) << 8) | Ch(0);
	}

	FString PanelText(const std::string& S) { return SkEd::ToFString(S); }
	FText PanelFText(const FString& S) { return FText::FromString(S); }
	const FLinearColor ColGold(0.85f, 0.72f, 0.41f, 1.f);
	const FLinearColor ColDim(0.7f, 0.76f, 0.9f, 1.f);

	constexpr float LeftWidth = SkEd::Style::LeftPanelWidth;      // 272
	constexpr float RightWidth = SkEd::Style::RightPanelWidth;    // 340
	constexpr float TopHeight = SkEd::Style::TopBarHeight;        // 50

	// 一個動作／修飾需要的玩家等級：有選項的取最低的選項等級，沒有選項取本身等級（修飾本身沒有等級欄位，視為 1）
	int ActionNeedLevel(const SkEd::CatalogAction* Def)
	{
		if (!Def) { SC_EXIT(SkEdExit, "檔案", "Def"); return 1; }
		if (Def->Options.empty()) { SC_EXIT(SkEdExit, "檔案", "Def_Options_empty"); return Def->Level; }
		int Lowest = Def->Options.front().Level;
		for (const SkEd::CatalogOption& O : Def->Options) Lowest = std::min(Lowest, O.Level);
		return Lowest;
	}
	int ModNeedLevel(const SkEd::CatalogMod* Def)
	{
		if (!Def || Def->Options.empty()) { SC_EXIT(SkEdExit, "檔案", "Def_Def_Options_empty"); return 1; }
		int Lowest = Def->Options.front().Level;
		for (const SkEd::CatalogOption& O : Def->Options) Lowest = std::min(Lowest, O.Level);
		return Lowest;
	}

	// 修飾 id → 群組代號（顏色與手風琴分組；與原型 MODGROUPS 相同）
	struct FGroupDef { const char* Prefix; const TCHAR* Name; uint32 Rgb; };
	const FGroupDef Groups[] = {
		{ "white_", TEXT("傷害"), 0xFF4F9A }, { "orange_", TEXT("控制"), 0xFF9A3C }, { "blue_", TEXT("改造"), 0x5A8DFF },
		{ "red_", TEXT("侵略"), 0xFF5A5A }, { "green_", TEXT("輔助"), 0x5FCF8F }, { "purple_", TEXT("額外操作"), 0xB07AFF },
		{ "yellow_", TEXT("限制"), 0xFFD84A } };
	int GroupOf(const std::string& ModId)
	{
		if (ModId.rfind("attach_buff", 0) == 0) { SC_EXIT(SkEdExit, "檔案", "ModId_rfind_attach_buff_0_0"); return 4; }
		if (ModId.rfind("attach_", 0) == 0) { SC_EXIT(SkEdExit, "檔案", "ModId_rfind_attach__0_0"); return 3; }
		if (ModId.rfind("yellow_chant", 0) == 0) { SC_EXIT(SkEdExit, "檔案", "ModId_rfind_yellow_chant_0_0"); return 5; }
		for (int I = 0; I < 7; ++I) if (ModId.rfind(Groups[I].Prefix, 0) == 0) return I;
		return 6;
	}
}

// ── 小元件 ────────────────────────────────────────────────────────

TSharedRef<SWidget> SSkEdPanel::MakeLabel(const FString& Text, int32 Size, FLinearColor Color)
{
	return SNew(STextBlock).Text(PanelFText(Text)).Font(Font(Size)).ColorAndOpacity(FSlateColor(Color)).AutoWrapText(true);
}

TSharedRef<SWidget> SSkEdPanel::MakeButton(const FString& Label, TFunction<void()> OnClick, TAttribute<bool> bEnabled, bool bHighlight)
{
	return SNew(SButton)
		.IsEnabled(bEnabled)
		.ButtonColorAndOpacity(bHighlight ? FLinearColor(0.9f, 0.55f, 0.2f, 1.f) : FLinearColor(0.25f, 0.3f, 0.55f, 1.f))
		.ContentPadding(FMargin(8.f, 3.f))
		.OnClicked_Lambda([OnClick]()
		{
			OnClick();
			return FReply::Handled();
		})
		[
			SNew(STextBlock).Text(PanelFText(Label)).Font(Font(12))
		];
}

// ── 對話框 ────────────────────────────────────────────────────────

void SSkEdPanel::ShowDialogWidget(const FString& Title, TSharedRef<SWidget> Body, const TArray<FDialogButton>& Buttons)
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (const FDialogButton& B : Buttons)
	{
		TFunction<void()> Callback = B.Value;
		Row->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[
				MakeButton(B.Key, [this, Callback]()
				{
					CloseDialog();
					if (Callback)
					{
						Callback();
					}
				})
			];
	}
	// 內容先放著，由計時器換上去（不在按鈕處理函式裡直接換掉正在處理的按鈕）
	PendingModal = SNew(SBox).WidthOverride(440.f)
		[
			SNew(SBorder).Padding(FMargin(16.f))
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.07f, 0.1f, 0.26f, 1.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
					[
						SNew(STextBlock).Text(PanelFText(Title)).Font(Font(15, true)).ColorAndOpacity(FSlateColor(ColGold))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Body]
					+ SVerticalBox::Slot().AutoHeight()[Row]
				]
		];
	bModalOpen = true;
}

void SSkEdPanel::ShowDialog(const FString& Title, const TArray<FString>& Lines, const TArray<FDialogButton>& Buttons)
{
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
	for (const FString& Line : Lines)
	{
		Body->AddSlot().AutoHeight().Padding(0.f, 1.f)[MakeLabel(Line, 12)];
	}
	ShowDialogWidget(Title, Body, Buttons);
}

void SSkEdPanel::CloseDialog()
{
	bModalOpen = false;
	bModalClearPending = true;
	PendingModal.Reset();
}

void SSkEdPanel::DeferClose()
{
	// 面板被關掉時整個 Slate 樹會被釋放，所以不在按鈕處理函式裡直接關，延到下一個畫面更新
	FSimpleDelegate Close = OnCloseDelegate;
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateLambda([Close](double, float)
	{
		Close.ExecuteIfBound();
		return EActiveTimerReturnType::Stop;
	}));
}

void SSkEdPanel::RequestClose()
{
	if (!Doc->bDirty)
	{
		DeferClose();
		SC_EXIT(SkEdExit, "SSkEdPanel::RequestClose", "Doc_bDirty");
		return;
	}
	ShowDialog(TEXT("離開編輯器"), { TEXT("有未儲存的變更。") },
		{
			FDialogButton(TEXT("儲存並離開"), [this]() { DoSave([this]() { DeferClose(); }); }),
			FDialogButton(TEXT("捨棄變更"), [this]() { DeferClose(); }),
			FDialogButton(TEXT("取消"), nullptr),
		});
}

void SSkEdPanel::DoSave(TFunction<void()> OnSuccess)
{
	const TArray<FString> Errors = Doc->TrySave();
	if (Errors.Num() == 0)
	{
		if (OnSuccess)
		{
			OnSuccess();
		}
		SC_EXIT(SkEdExit, "SSkEdPanel::DoSave", "Errors_Num_0");
		return;
	}
	TArray<FString> Lines;
	for (const FString& E : Errors)
	{
		Lines.Add(FString(TEXT("• ")) + E);
	}
	ShowDialog(TEXT("⚠ 儲存失敗"), Lines, { FDialogButton(TEXT("關閉"), nullptr) });
}

void SSkEdPanel::ShowNameDice()
{
	const uint32 Seed = static_cast<uint32>(FDateTime::UtcNow().GetTicks() & 0xFFFFFFFF) + static_cast<uint32>(DiceSeed++);
	const std::vector<std::string> Names = SkEd::SuggestNames(Seed, 5);
	TArray<FDialogButton> Buttons;
	for (const std::string& Name : Names)
	{
		const FString Picked = PanelText(Name);
		Buttons.Add(FDialogButton(Picked, [this, Picked]()
		{
			Doc->SkillName = Picked;
			Doc->bDirty = true;
			Doc->Touch();
		}));
	}
	Buttons.Add(FDialogButton(TEXT("再抽一次"), [this]() { ShowNameDice(); }));
	Buttons.Add(FDialogButton(TEXT("取消"), nullptr));
	ShowDialog(TEXT("隨機名字"), { TEXT("點一個名字採用，也可以再抽一次，或自己填寫。") }, Buttons);
}

void SSkEdPanel::ShowSettings()
{
	TSharedPtr<FSkEdDocument> D = Doc;
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
		[
			SNew(SCheckBox)
				.IsChecked_Lambda([D]() { return D->bShowGrid ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([D](ECheckBoxState State) { D->bShowGrid = State == ECheckBoxState::Checked; D->Touch(); })
				[
					SNew(STextBlock).Text(PanelFText(TEXT("顯示格線"))).Font(Font(12))
				]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)[MakeLabel(FString::Printf(TEXT("玩家等級：%d（由遊戲提供，這裡不能改）"), D->PlayerLevel), 12, ColDim)]
		+ SVerticalBox::Slot().AutoHeight()[MakeLabel(FString::Printf(TEXT("整個技能的 MP 種類上限：%d"), D->ManaTypeLimit), 12, ColDim)];
	ShowDialogWidget(TEXT("編輯器設定"), Body, { FDialogButton(TEXT("關閉"), nullptr) });
}


// ── 彈出訊息、計時器 ──────────────────────────────────────────────

void SSkEdPanel::RebuildToasts()
{
	if (!ToastBox.IsValid())
	{
		SC_EXIT(SkEdExit, "SSkEdPanel::RebuildToasts", "ToastBox_IsValid");
		return;
	}
	int32 Signature = Doc->Toasts.Num();
	for (const FSkEdToast& T : Doc->Toasts)
	{
		Signature = HashCombine(Signature, GetTypeHash(T.Text));
	}
	if (Signature == ToastSignature)
	{
		SC_EXIT(SkEdExit, "SSkEdPanel::RebuildToasts", "Signature_ToastSignature");
		return;
	}
	ToastSignature = Signature;
	ToastBox->ClearChildren();
	ToastWidgets.Reset();
	// 原型 .msg：金邊深藍底、白金字；錯誤與警告同樣式（只有字不同）
	for (const FSkEdToast& T : Doc->Toasts)
	{
		TSharedRef<SBorder> ToastW = SNew(SBorder).BorderImage(RoundBrush(8.f)).BorderBackgroundColor(Rgb(0xE08A52)).Padding(1.f)
				[
					SNew(SBorder).BorderImage(RoundBrush(7.f)).BorderBackgroundColor(Rgb(0x120A2C, 0.96f)).Padding(FMargin(12.f, 5.f))
					[
						SNew(STextBlock).Text(PanelFText(T.Text)).Font(Font(13)).ColorAndOpacity(FSlateColor(Rgb(0xFFEEC4)))
					]
				];
		ToastBox->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 0.f, 0.f, 8.f)[ToastW];
		ToastWidgets.Add(TPair<TWeakPtr<SWidget>, double>(ToastW, T.Expire - 2.0));
	}
}

// [TextFit] 走一遍元件樹，找 STextBlock：①想要的大小比實際分到的大（被擠壓或截斷）②超出最近的外框（SBorder／SButton）
// ③外框裡只有這一段文字，但中心與外框中心差超過 4px（歪掉）。每 4 秒跑一次，每種問題只記一次。
namespace
{
	void TextFitVisit(SWidget& W, const SWidget* Frame, int32 Depth, TSet<FString>& Seen, int32& Budget, TMap<const SWidget*, int32>& TextCount)
	{
		if (Depth > 60 || Budget <= 0) { SC_EXIT(SkEdExit, "SSkEdPanel::RebuildToasts", "Depth_60_Budget_0"); return; }
		const FName Type = W.GetType();
		const bool bFrame = Type == FName("SBorder") || Type == FName("SButton");
		if (Type == FName("STextBlock"))
		{
			const FGeometry G = W.GetTickSpaceGeometry();
			const FVector2D Sz = G.GetAbsoluteSize(), Pos = G.GetAbsolutePosition(), Des = W.GetDesiredSize() * G.Scale;
			const FString Txt = StaticCastSharedRef<STextBlock>(W.AsShared()).Get().GetText().ToString().Left(20);
			if (Sz.X > 1.0 && Sz.Y > 1.0 && !Txt.IsEmpty())
			{
				auto Log = [&](const TCHAR* Kind, double A, double B)
				{
					const FString Key = FString::Printf(TEXT("%s|%s|%.0f|%.0f"), Kind, *Txt, Sz.X, Sz.Y);
					if (Seen.Contains(Key)) { SC_EXIT(SkEdExit, "SSkEdPanel::RebuildToasts", "Seen_Contains_Key"); return; }
					Seen.Add(Key); --Budget;
					SC_DIAG(TextFit, Warn, TEXT("%s：「%s」文字區 %.0fx%.0f 想要 %.0fx%.0f 位置(%.0f,%.0f) 數值 %.1f／%.1f"), Kind, *Txt, Sz.X, Sz.Y, Des.X, Des.Y, Pos.X, Pos.Y, A, B);
				};
				if (Des.X > Sz.X + 1.5 || Des.Y > Sz.Y + 1.5) { Log(TEXT("被擠壓或截斷"), Des.X - Sz.X, Des.Y - Sz.Y); }
				if (Frame)
				{
					const FGeometry FG = Frame->GetTickSpaceGeometry();
					const FVector2D FS = FG.GetAbsoluteSize(), FP = FG.GetAbsolutePosition();
					const double OL = FP.X - Pos.X, OR = Pos.X + Sz.X - (FP.X + FS.X), OT = FP.Y - Pos.Y, OB = Pos.Y + Sz.Y - (FP.Y + FS.Y);
					if (OL > 1.5 || OR > 1.5 || OT > 1.5 || OB > 1.5) { Log(TEXT("超出外框"), FMath::Max(OL, OR), FMath::Max(OT, OB)); }
					else if (TextCount.FindRef(Frame) == 1)
					{
						const double Dx = (Pos.X + Sz.X * 0.5) - (FP.X + FS.X * 0.5), Dy = (Pos.Y + Sz.Y * 0.5) - (FP.Y + FS.Y * 0.5);
						if (FMath::Abs(Dx) > 4.0 * G.Scale || FMath::Abs(Dy) > 4.0 * G.Scale) { Log(TEXT("沒在外框中央"), Dx, Dy); }
					}
				}
			}
		}
		if (FChildren* Ch = W.GetChildren())
		{
			for (int32 I = 0; I < Ch->Num(); ++I) { TextFitVisit(const_cast<SWidget&>(Ch->GetChildAt(I).Get()), bFrame ? &W : Frame, Depth + 1, Seen, Budget, TextCount); }
		}
	}
	void TextFitCount(const SWidget& W, const SWidget* Frame, int32 Depth, TMap<const SWidget*, int32>& Count)
	{
		if (Depth > 60) { SC_EXIT(SkEdExit, "SSkEdPanel::RebuildToasts", "Depth_60"); return; }
		const FName Type = W.GetType();
		if (Type == FName("STextBlock") && Frame) { Count.FindOrAdd(Frame)++; }
		const bool bFrame = Type == FName("SBorder") || Type == FName("SButton");
		if (FChildren* Ch = const_cast<SWidget&>(W).GetChildren())
		{
			for (int32 I = 0; I < Ch->Num(); ++I) { TextFitCount(Ch->GetChildAt(I).Get(), bFrame ? &W : Frame, Depth + 1, Count); }
		}
	}
}

EActiveTimerReturnType SSkEdPanel::PanelTimer(double, float Dt)
{
	const double Now = FSkEdDocument::Now();
	TickAnimations(Now, Dt);
	{
		static double LastAudit = 0.0;
		static TSet<FString> Seen;
		if (Now - LastAudit > 4.0)
		{
			LastAudit = Now;
			int32 Budget = 60;
			TMap<const SWidget*, int32> Count;
			TextFitCount(*this, nullptr, 0, Count);
			TextFitVisit(*this, nullptr, 0, Seen, Budget, Count);
		}
	}
	Doc->Toasts.RemoveAll([Now](const FSkEdToast& T) { return T.Expire <= Now; });
	RebuildToasts();
	if (PendingModal.IsValid() && ModalHolder.IsValid())
	{
		ModalHolder->SetContent(PendingModal.ToSharedRef());
		PendingModal.Reset();
		bModalClearPending = false;
	}
	else if (bModalClearPending && !bModalOpen && ModalHolder.IsValid())
	{
		ModalHolder->SetContent(SNullWidget::NullWidget);
		bModalClearPending = false;
	}
	if (EngraveSub == 0 && ContextDefineName() != LastContextSel) bPaletteDirty = true;   // 選到不同的定義圖騰：重建動作清單，好依情境展開
	if (bPaletteDirty && PaletteHolder.IsValid())
	{
		// 清單切換：先滑出（0.1s），換內容後再滑入
		if (!bPaletteSwitchPending || Now - PaletteSwitchStart >= 0.1)
		{
			bPaletteDirty = false;
			PaletteHolder->SetContent(BuildPaletteContent());
			bPaletteSwitchSwapped = true;
		}
	}
	return EActiveTimerReturnType::Continue;
}

float SSkEdPanel::LeftEff() const
{
	const float E = 1.f - FMath::Pow(1.f - FMath::Clamp(LeftSlide, 0.f, 1.f), 3.f);
	return LeftWidth * E;
}

void SSkEdPanel::StartPaletteSwitch(int32 Dir)
{
	bPaletteSwitchPending = true;
	bPaletteSwitchSwapped = false;
	PaletteSwitchDir = Dir;
	PaletteSwitchStart = FSkEdDocument::Now();
}

void SSkEdPanel::TickAnimations(double Now, float Dt)
{
	// 左面板收合／展開（約 0.3s）
	const float Target = bLeftCollapsed ? 0.f : 1.f;
	if (!FMath::IsNearlyEqual(LeftSlide, Target))
	{
		const float Step = Dt / 0.3f;
		LeftSlide = LeftSlide < Target ? FMath::Min(Target, LeftSlide + Step) : FMath::Max(Target, LeftSlide - Step);
	}
	if (LeftRoot.IsValid())
	{
		const float Off = -(LeftWidth - LeftEff());
		if (FMath::Abs(Off) > 0.01f) { LeftRoot->SetRenderTransform(FSlateRenderTransform(FVector2D(Off, 0.0))); }
		else { LeftRoot->SetRenderTransform(TOptional<FSlateRenderTransform>()); }
	}
	// 清單切換滑動：0～0.1s 滑出並淡出，0.1～0.2s 滑入並淡入（原型 200ms）
	if (PaletteHolder.IsValid() && bPaletteSwitchPending)
	{
		const double Age = Now - PaletteSwitchStart;
		if (Age >= 0.2 && bPaletteSwitchSwapped)
		{
			bPaletteSwitchPending = false;
			PaletteHolder->SetRenderTransform(TOptional<FSlateRenderTransform>());
			PaletteHolder->SetRenderOpacity(1.f);
		}
		else
		{
			const float U = Age < 0.1 ? static_cast<float>(Age / 0.1) : 1.f - static_cast<float>((Age - 0.1) / 0.1);
			const float E = FMath::Clamp(U, 0.f, 1.f);
			PaletteHolder->SetRenderTransform(FSlateRenderTransform(FVector2D((Age < 0.1 ? -1.f : 1.f) * PaletteSwitchDir * 40.f * E, 0.0)));
			PaletteHolder->SetRenderOpacity(1.f - E);
		}
	}
	// 選取節點改變 → 右面板淡入（原型 rfade 0.45s，由下往上 8px）
	const SkEd::Node* Sel = Doc->Selected();
	const int32 SelId = Sel ? Sel->Id : 0;
	if (SelId != LastSelectedId)
	{
		if (LastSelectedId != -999) { RightFadeStart = Now; }
		LastSelectedId = SelId;
	}
	if (RightDyn.IsValid())
	{
		const float T = static_cast<float>((Now - RightFadeStart) / 0.45);
		if (T < 1.f)
		{
			const float E = 1.f - FMath::Pow(1.f - FMath::Clamp(T, 0.f, 1.f), 2.f);
			RightDyn->SetRenderOpacity(E);
			RightDyn->SetRenderTransform(FSlateRenderTransform(FVector2D(0.0, 8.0 * (1.f - E))));
		}
		else if (RightDyn->GetRenderOpacity() < 1.f)
		{
			RightDyn->SetRenderOpacity(1.f);
			RightDyn->SetRenderTransform(TOptional<FSlateRenderTransform>());
		}
	}
	// 提示訊息：由右側滑入並淡入（0.3s）
	for (const TPair<TWeakPtr<SWidget>, double>& Entry : ToastWidgets)
	{
		if (const TSharedPtr<SWidget> W = Entry.Key.Pin())
		{
			const float T = FMath::Clamp(static_cast<float>((Now - Entry.Value) / 0.3), 0.f, 1.f);
			const float E = 1.f - FMath::Pow(1.f - T, 3.f);
			W->SetRenderOpacity(E);
			W->SetRenderTransform(FSlateRenderTransform(FVector2D((1.f - E) * 40.f, 0.0)));
		}
	}
}

std::string SSkEdPanel::ContextDefineName() const
{
	const SkEd::Node* N = Doc->Graph.FindNode(Doc->SelectedNode);
	return (N && N->Kind == "Define") ? N->Name : std::string();
}

void SSkEdPanel::MarkPaletteDirty()
{
	bPaletteDirty = true;
}

void SSkEdPanel::MarkInspectorDirty()
{
	// 不在按鈕處理函式裡直接重建（會把正在處理的按鈕銷毀），延到下一個畫面更新
	if (!bInspectorTimerPending)
	{
		bInspectorTimerPending = true;
		RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SSkEdPanel::RebuildInspectorTimer));
	}
}

EActiveTimerReturnType SSkEdPanel::RebuildInspectorTimer(double, float)
{
	bInspectorTimerPending = false;
	RebuildInspector();
	return EActiveTimerReturnType::Stop;
}

// ── 左側清單 ──────────────────────────────────────────────────────

void SSkEdPanel::ClickAddEngraving(bool bAction, const std::string& Id)
{
	SkEd::Node* N = Doc->Selected();
	if (!N)
	{
		Doc->PushToast(TEXT("把刻印拖到節點裡的縫隙；或先選一個節點再點刻印，會加在最後面"));
		SC_EXIT(SkEdExit, "SSkEdPanel::ClickAddEngraving", "N");
		return;
	}
	const SkEd::OpResult Result = bAction
		? SkEd::InsertAction(Doc->Graph, N->Id, SkEd::MakeAction(Id, Doc->Catalog), -1, Doc->Catalog)
		: SkEd::InsertMod(Doc->Graph, N->Id, SkEd::MakeMod(Id, Doc->Catalog), -1, Doc->Catalog);
	if (Doc->Report(Result))
	{
		Doc->Commit();
	}
	else
	{
		Doc->Touch();
	}
}

TSharedRef<SWidget> SSkEdPanel::BuildPaletteContent()
{
	// 第三個分頁「符文」（2026-01-01）：不用新的子分頁，直接重用分析頁那段程式，只是改列符文（PaletteTab == 2 時 Sub 視為 3）
	const bool bRuneTab = (PaletteTab == 2);
	const int32 Sub = bRuneTab ? 3 : EngraveSub;
	TSharedPtr<FSkEdDocument> D = Doc;
	TSharedPtr<SSkEdCanvas> C = Canvas;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);

	// 搜尋：只留名稱含搜尋字的磚（不分大小寫）；沒有搜尋字就全留
	auto FilterTiles = [this](const TArray<TSharedRef<SWidget>>& In) -> TArray<TSharedRef<SWidget>>
	{
		if (SearchText.IsEmpty()) { SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "SearchText_IsEmpty"); return In; }
		TArray<TSharedRef<SWidget>> Out;
		for (const TSharedRef<SWidget>& T : In)
		{
			if (T->GetType() != FName(TEXT("SSkEdTile")) || StaticCastSharedRef<SSkEdTile>(T)->GetLabelText().Contains(SearchText, ESearchCase::IgnoreCase)) Out.Add(T);
		}
		return Out;
	};
	auto Grid = [FilterTiles](const TArray<TSharedRef<SWidget>>& InTiles) -> TSharedRef<SWidget>
	{
		const TArray<TSharedRef<SWidget>> Tiles = FilterTiles(InTiles);
		TSharedRef<SGridPanel> G = SNew(SGridPanel).FillColumn(0, 1.f).FillColumn(1, 1.f);
		for (int32 I = 0; I < Tiles.Num(); ++I)
		{
			G->AddSlot(I % 2, I / 2).Padding(5.f)[Tiles[I]];
		}
		return G;
	};
	// 依情境展開（2026-12-31）：選到某個定義圖騰時，若它回應的名字是某個容器動作的〔呼叫此容器〕名字，自動展開那個容器的專屬動作（只在選取改變時展開一次；其他容器維持玩家手動的開合）
	if (Sub == 0)
	{
		const std::string Ctx = ContextDefineName();
		if (!Ctx.empty() && Ctx != LastContextSel)
		{
			for (const SkEd::Node& N : D->Graph.Nodes)
			{
				static const std::vector<SkEd::Act> kNoActs;
				const auto CIt = D->Graph.Contents.find(N.Id);
				const std::vector<SkEd::Act>& Acts = CIt == D->Graph.Contents.end() ? kNoActs : CIt->second.Actions;
				for (const SkEd::Act& A : Acts)
				{
					if (SkEd::ContainerNameOf(A) != Ctx) { SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "SkEd_ContainerNameOf_A_Ctx"); continue; }
					const char* Kind = A.Id == "act_projectile" ? "projectile" : A.Id == "act_zone" ? "zone" : A.Id.rfind("act_technique", 0) == 0 ? "technique"
						: A.Id == "act_summon" ? "summon" : A.Id == "act_attach_mark" ? "mark" : nullptr;
					if (Kind) OpenGroups.Add(FString(TEXT("動作:")) + FString(UTF8_TO_TCHAR(Kind)));
				}
			}
		}
		LastContextSel = Ctx;
	}
	// 搜尋框（每個分頁都有）：輸入後按 Enter 套用；清空再按 Enter 還原
	Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SEditableTextBox).Text(FText::FromString(SearchText)).HintText(FText::FromString(TEXT("搜尋（Enter）")))
				.OnTextCommitted_Lambda([this](const FText& T, ETextCommit::Type) { const FString V = T.ToString().TrimStartAndEnd(); if (V != SearchText) { SearchText = V; MarkPaletteDirty(); } })
		];
	// 手風琴：標題條（群組色漸層、▸ 箭頭）＋可收合的內容
	auto Accordion = [this, FilterTiles](const FString& Key, const FString& Label, uint32 Col, const TArray<TSharedRef<SWidget>>& Tiles, TFunction<TSharedRef<SWidget>(const TArray<TSharedRef<SWidget>>&)> MakeGrid) -> TSharedRef<SWidget>
	{
		if (!SearchText.IsEmpty() && FilterTiles(Tiles).Num() == 0) { SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "SearchText_IsEmpty_FilterTiles_Tiles_Num_0"); return SNullWidget::NullWidget; }
		const bool bOpen = OpenGroups.Contains(Key) || !SearchText.IsEmpty();   // 搜尋時全部展開
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		V->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 3.f)
			[
				SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
					.OnClicked_Lambda([this, Key]() { if (OpenGroups.Contains(Key)) OpenGroups.Remove(Key); else { OpenGroups.Add(Key); AccordionOpenTime.Add(Key, FSkEdDocument::Now()); } MarkPaletteDirty(); return FReply::Handled(); })
					[
						SNew(SBorder).BorderImage(RoundBrush(14.f)).BorderBackgroundColor(Rgb(Col, 0.55f)).Padding(1.f)
						[
							SNew(SBorder).BorderImage(RoundBrush(13.f)).BorderBackgroundColor(Rgb(MixRgb(Col, 0x1E3782, 0.72f), 0.8f)).Padding(FMargin(12.f, 7.f))   // 原型：群組色 18~34% 混進深藍
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
								[
									SNew(STextBlock).Text(PanelFText(bOpen ? TEXT("▾") : TEXT("▸"))).Font(Font(13)).ColorAndOpacity(FSlateColor(Rgb(0xFFFFFF, 0.85f)))
								]
								+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
								[
									SNew(STextBlock).Text(PanelFText(Label)).Font(Font(13, true)).ColorAndOpacity(FSlateColor(FLinearColor::White))
								]
							]
						]
					]
			];
		if (bOpen)
		{
			TSharedRef<SWidget> Inner = MakeGrid(Tiles);
			TWeakPtr<SWidget> WeakInner = Inner;
			// 展開動畫（原型 0.32s，0fr→1fr）：外層依動畫進度限制高度並裁切
			V->AddSlot().AutoHeight()
				[
					SNew(SBox).Clipping(EWidgetClipping::ClipToBounds)
						.MaxDesiredHeight_Lambda([this, Key, WeakInner]() -> FOptionalSize
						{
							const double* Started = AccordionOpenTime.Find(Key);
							if (!Started) { SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "Started"); return FOptionalSize(); }
							const float T = static_cast<float>((FSkEdDocument::Now() - *Started) / 0.32);
							if (T >= 1.f) { SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "T_1_f"); return FOptionalSize(); }
							const TSharedPtr<SWidget> W = WeakInner.Pin();
							const float Full = W.IsValid() ? static_cast<float>(W->GetDesiredSize().Y) : 0.f;
							const float E = 1.f - FMath::Pow(1.f - FMath::Clamp(T, 0.f, 1.f), 3.f);
							return FOptionalSize(FMath::Max(1.f, Full * E));
						})
						[Inner]
				];
		}
		return V;
	};

	if (PaletteTab == 0)
	{
		struct FEntry { const TCHAR* Label; const TCHAR* Desc; const char* Kind; const char* Structure; const TCHAR* IconKey; uint32 Rgb; };
		static const FEntry Entries[] = {
			{ TEXT("能量圖騰"), TEXT("入口；選 MP 類型"), "Energy", "", TEXT("emb:Energy"), 0xFFE16E },
			{ TEXT("定義圖騰"), TEXT("可重用片段"), "Define", "", TEXT("emb:Define"), 0xB48CFF },
			{ TEXT("如果"), TEXT("成立／不成立"), "Structure", "If", TEXT("emb:If"), 0x78BEFF },
			{ TEXT("重複"), TEXT("次數、條件、對附近每個"), "Structure", "Repeat", TEXT("emb:Repeat"), 0x6EE6A0 },
			{ TEXT("分流"), TEXT("隨機、輪流、單雙"), "Structure", "Branch", TEXT("emb:Branch"), 0xFFA564 },
			{ TEXT("執行"), TEXT("放動作刻印"), "Structure", "Execute", TEXT("emb:Execute"), 0xFF6E50 },
			{ TEXT("選擇"), TEXT("玩家選一支"), "Structure", "Choice", TEXT("emb:Choice"), 0xD796FF },
			{ TEXT("使用條件"), TEXT("接在門檻埠"), "Structure", "Require", TEXT("emb:Require"), 0xFFCD5A },
			{ TEXT("改造"), TEXT("接在改造埠；放多段發動、可儲存式、不可打斷、快速取消"), "Structure", "Modify", TEXT("emb:Require"), 0xB78CFF },   // 圖示暫用使用條件的，之後補專屬圖示
		};
		TArray<TSharedRef<SWidget>> Tiles;
		for (const FEntry& E : Entries)
		{
			const std::string Kind = E.Kind, Structure = E.Structure;
			const FString Label = E.Label;
			Tiles.Add(SNew(SSkEdTile).Style(SSkEdTile::EStyle::Totem).Label(Label).Tip(Label + TEXT("\n") + E.Desc).IconKey(E.IconKey).Group(E.Rgb)
				.OnClick(SSkEdTile::FOnClick::CreateLambda([C, Kind, Structure]() { C->AddNodeNearCenter(Kind, Structure); }))
				.MakeDragOp(SSkEdTile::FMakeDragOp::CreateLambda([Kind, Structure, Label]() -> TSharedPtr<FDragDropOperation>
				{
					return FSkEdDragOp::New(FSkEdDragOp::EType::Totem, Kind, Structure, 0, Label);
				})));
		}
		Box->AddSlot().AutoHeight()[Grid(Tiles)];
		SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "PaletteTab_0");
		return Box;
	}

	if (Sub <= 1)
	{
		// 動作分頁（2026-12-31）：現有動作歸「通用動作」；容器專屬動作按容器分成 toggle（容器順序、顏色與「特殊修飾」一致）。
		// 流程刻印頁（Sub==1）只列通用流程刻印；容器專屬的流程動作（投射物分裂、等待命中）放在動作頁的容器 toggle 裡。
		auto MakeActionTile = [this, D](const std::string& Id, const SkEd::CatalogAction* Def) -> TSharedRef<SWidget>
		{
			const int Need = ActionNeedLevel(Def);
			const bool bLocked = D->IsLocked(Need);
			int Pt = Def->Ap;
			if (!Def->Options.empty())
			{
				Pt = Def->Options.front().Ap;
				for (const SkEd::CatalogOption& O : Def->Options) Pt = std::min(Pt, O.Ap);
			}
			FString Tip = PanelText(Def->Name) + (Def->Options.empty() ? FString() : FString(TEXT("（選單）")));
			if (!Def->bFlow) Tip += FString::Printf(TEXT("\n%dpt"), Pt);
			if (!Def->Container.empty()) Tip += TEXT("\n容器專屬動作：放在回應這個容器的定義圖騰裡才有意義");
			if (Need > 1) Tip += FString::Printf(TEXT(" 需要 LV%d"), Need);
			if (bLocked) Tip += TEXT("\n玩家等級不足");
			const FString Label = PanelText(Def->Name);
			const std::string ItemId = Id;
			return SNew(SSkEdTile).Style(Def->bFlow ? SSkEdTile::EStyle::Flow : SSkEdTile::EStyle::Action).Label(Label).Tip(Tip)
				.IconKey(PanelText(Id)).Glyph(Label.Left(1)).bLocked(bLocked)
				.OnClick(SSkEdTile::FOnClick::CreateLambda([this, ItemId]() { ClickAddEngraving(true, ItemId); }))
				.MakeDragOp(SSkEdTile::FMakeDragOp::CreateLambda([D, ItemId, Label]() -> TSharedPtr<FDragDropOperation>
				{
					TSharedRef<FSkEdDragOp> Op = FSkEdDragOp::New(FSkEdDragOp::EType::Action, "", ItemId, 0, Label);
					Op->Begin(D);
					return Op;
				}));
		};
		TArray<TSharedRef<SWidget>> Tiles;
		std::map<std::string, TArray<TSharedRef<SWidget>>> ByContainer;
		for (const std::string& Id : D->Catalog.ActionIds())
		{
			const SkEd::CatalogAction* Def = D->Catalog.FindAction(Id);
			if (!Def || Def->bFlow != (Sub == 1))
			{
				// 動作頁也要收容器專屬的流程動作
				if (!(Def && Sub == 0 && !Def->Container.empty())) { SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "Def_Sub_0_Def_Container_empty"); continue; }
			}
			if (!Def->Container.empty())
			{
				if (Sub == 0) ByContainer[Def->Container].Add(MakeActionTile(Id, Def));
				SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "Def_Container_empty");
				continue;
			}
			Tiles.Add(MakeActionTile(Id, Def));
		}
		if (Sub == 0)
		{
			Box->AddSlot().AutoHeight()[Accordion(TEXT("動作:通用"), TEXT("通用動作"), 0xE08A2C, Tiles, Grid)];
			struct FKind { const char* Kind; const TCHAR* Name; uint32 Rgb; };
			static const FKind Kinds[] = {
				{ "technique", TEXT("戰技專屬動作"), 0xC98A4B }, { "projectile", TEXT("投射物專屬動作"), 0x35D6C4 },
				{ "zone", TEXT("領域專屬動作"), 0x4FA3E8 }, { "summon", TEXT("召喚物專屬動作"), 0x8FCB5A },
				{ "mark", TEXT("標記專屬動作"), 0xE06FA0 }, { "form", TEXT("型態專屬動作"), 0xD9B24A } };
			for (const FKind& K : Kinds)
			{
				const auto It = ByContainer.find(K.Kind);
				if (It == ByContainer.end() || It->second.Num() == 0) { SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "It_ByContainer_end_It_second_Num_0"); continue; }
				Box->AddSlot().AutoHeight()[Accordion(FString(TEXT("動作:")) + FString(UTF8_TO_TCHAR(K.Kind)), K.Name, K.Rgb, It->second, Grid)];
			}
		}
		else
		{
			Box->AddSlot().AutoHeight()[Grid(Tiles)];
		}
		SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "Sub_1");
		return Box;
	}

	if (Sub == 4)
	{
		// 改造類刻印（2026-12-28 獨立成一類，和運算刻印同級）：只能放在「改造」圖騰
		TArray<TSharedRef<SWidget>> Tiles;
		for (const std::string& Id : D->Catalog.RemodelIds())
		{
			const SkEd::CatalogMod* Def = D->Catalog.FindMod(Id);
			if (!Def) { SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "Def"); continue; }
			const int Need = ModNeedLevel(Def);
			const bool bLocked = D->IsLocked(Need);
			int Pt = Def->Ap;
			if (!Def->Options.empty())
			{
				Pt = Def->Options.front().Ap;
				for (const SkEd::CatalogOption& O : Def->Options) Pt = std::min(Pt, O.Ap);
			}
			FString Tip = PanelText(Def->Name) + (Def->Options.empty() ? FString() : FString(TEXT("（選單）"))) + FString::Printf(TEXT("\n%s%dpt\n只能放在「改造」圖騰"), Def->bRestriction ? TEXT("+") : TEXT(""), Pt);
			if (Need > 1) Tip += FString::Printf(TEXT(" 需要 LV%d"), Need);
			if (bLocked) Tip += TEXT("\n玩家等級不足");
			const FString Label = PanelText(Def->Name);
			const std::string ItemId = Id;
			Tiles.Add(SNew(SSkEdTile).Style(SSkEdTile::EStyle::Mod).Group(0xB78CFF).Label(Label).Tip(Tip)
				.IconKey(FString(TEXT("mod:")) + PanelText(Id)).Glyph(TEXT("改")).bLocked(bLocked)
				.OnClick(SSkEdTile::FOnClick::CreateLambda([this, ItemId]() { ClickAddEngraving(false, ItemId); }))
				.MakeDragOp(SSkEdTile::FMakeDragOp::CreateLambda([D, ItemId, Label]() -> TSharedPtr<FDragDropOperation>
				{
					TSharedRef<FSkEdDragOp> Op = FSkEdDragOp::New(FSkEdDragOp::EType::Mod, "", ItemId, 0, Label);
					Op->Begin(D);
					return Op;
				})));
		}
		if (Tiles.Num() > 0) Box->AddSlot().AutoHeight()[Accordion(TEXT("改造類"), TEXT("改造類刻印"), 0xB78CFF, Tiles, Grid)];
		SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "Sub_4");
		return Box;
	}

	if (Sub == 5)
	{
		// 特殊修飾（2026-12-28）：戰技／投射物／領域／召喚物／標記，各一個手風琴；沒有刻印的種類顯示空列
		struct FKindDef { const char* Kind; const TCHAR* Name; uint32 Rgb; const TCHAR* Glyph; };
		static const FKindDef Kinds[] = {
			{ "technique", TEXT("戰技修飾"), 0xC98A4B, TEXT("技") }, { "projectile", TEXT("投射物修飾"), 0x35D6C4, TEXT("射") },
			{ "zone", TEXT("領域修飾"), 0x4FA3E8, TEXT("域") }, { "summon", TEXT("召喚物修飾"), 0x8FCB5A, TEXT("召") },
			{ "mark", TEXT("標記修飾"), 0xE06FA0, TEXT("標") }, { "form", TEXT("型態修飾"), 0xD9B24A, TEXT("型") } };
		for (const FKindDef& K : Kinds)
		{
			TArray<TSharedRef<SWidget>> Tiles;
			for (const std::string& Id : D->Catalog.ModIds())
			{
				const SkEd::CatalogMod* Def = D->Catalog.FindMod(Id);
				if (!Def || SkEd::Style::SpecialModKind(Id) != K.Kind) { SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "Def_SkEd_Style_SpecialModKind_Id_K_Kind"); continue; }
				const int Need = ModNeedLevel(Def);
				const bool bLocked = D->IsLocked(Need);
				int Pt = Def->Ap;
				if (!Def->Options.empty())
				{
					Pt = Def->Options.front().Ap;
					for (const SkEd::CatalogOption& O : Def->Options) Pt = std::min(Pt, O.Ap);
				}
				FString Tip = PanelText(Def->Name) + (Def->Options.empty() ? FString() : FString(TEXT("（選單）"))) + FString::Printf(TEXT("\n%s%dpt"), Def->bRestriction ? TEXT("+") : TEXT(""), Pt);
				if (Need > 1) Tip += FString::Printf(TEXT(" 需要 LV%d"), Need);
				if (bLocked) Tip += TEXT("\n玩家等級不足");
				if (Def->bUnimplemented) Tip += TEXT("\n尚未實作：放了也沒有效果");
				const FString Label = PanelText(Def->Name);
				const std::string ItemId = Id;
				Tiles.Add(SNew(SSkEdTile).Style(SSkEdTile::EStyle::Mod).Group(K.Rgb).Label(Label).Tip(Tip)
					.IconKey(FString(TEXT("mod:")) + PanelText(Id)).Glyph(K.Glyph).bLocked(bLocked || Def->bUnimplemented)
					.OnClick(SSkEdTile::FOnClick::CreateLambda([this, ItemId]() { ClickAddEngraving(false, ItemId); }))
					.MakeDragOp(SSkEdTile::FMakeDragOp::CreateLambda([D, ItemId, Label]() -> TSharedPtr<FDragDropOperation>
					{
						TSharedRef<FSkEdDragOp> Op = FSkEdDragOp::New(FSkEdDragOp::EType::Mod, "", ItemId, 0, Label);
						Op->Begin(D);
						return Op;
					})));
			}
			if (Tiles.Num() == 0)
			{
				Tiles.Add(SNew(SSkEdTile).Style(SSkEdTile::EStyle::Mod).Group(K.Rgb).Label(TEXT("（尚無刻印）")).Tip(FString(K.Name) + TEXT("\n目前還沒有刻印")).Glyph(K.Glyph).bLocked(true));
			}
			Box->AddSlot().AutoHeight()[Accordion(K.Name, K.Name, K.Rgb, Tiles, Grid)];
		}
		SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "Sub_5");
		return Box;
	}

	if (Sub == 2)
	{
		for (int G = 0; G < 7; ++G)
		{
			TArray<TSharedRef<SWidget>> Tiles;
			for (const std::string& Id : D->Catalog.ModIds())
			{
				const SkEd::CatalogMod* Def = D->Catalog.FindMod(Id);
				if (!Def || GroupOf(Id) != G || !SkEd::Style::SpecialModKind(Id).empty())
				{
					SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "Def_GroupOf_Id_G_SkEd_Style_SpecialModKind_Id_empty");
					continue;
				}
				const int Need = ModNeedLevel(Def);
				const bool bLocked = D->IsLocked(Need);
				int Pt = Def->Ap;
				if (!Def->Options.empty())
				{
					Pt = Def->Options.front().Ap;
					for (const SkEd::CatalogOption& O : Def->Options) Pt = std::min(Pt, O.Ap);
				}
				FString Tip = PanelText(Def->Name) + (Def->Options.empty() ? FString() : FString(TEXT("（選單）"))) + FString::Printf(TEXT("\n%s%dpt"), Def->bRestriction ? TEXT("+") : TEXT(""), Pt);
				if (Need > 1) Tip += FString::Printf(TEXT(" 需要 LV%d"), Need);
				if (bLocked) Tip += TEXT("\n玩家等級不足");
				if (Def->bUnimplemented) Tip += TEXT("\n尚未實作：放了也沒有效果");
				const FString Label = PanelText(Def->Name);
				const std::string ItemId = Id;
				Tiles.Add(SNew(SSkEdTile).Style(SSkEdTile::EStyle::Mod).Group(Groups[G].Rgb).Label(Label).Tip(Tip)
					.IconKey(FString(TEXT("mod:")) + PanelText(Id)).Glyph(FString(1, &(TEXT("⚔⛓⚙☠❦✦⚠")[G]))).bLocked(bLocked || Def->bUnimplemented)
					.OnClick(SSkEdTile::FOnClick::CreateLambda([this, ItemId]() { ClickAddEngraving(false, ItemId); }))
					.MakeDragOp(SSkEdTile::FMakeDragOp::CreateLambda([D, ItemId, Label]() -> TSharedPtr<FDragDropOperation>
					{
						TSharedRef<FSkEdDragOp> Op = FSkEdDragOp::New(FSkEdDragOp::EType::Mod, "", ItemId, 0, Label);
						Op->Begin(D);
						return Op;
					})));
			}
			if (Tiles.Num() > 0)
			{
				Box->AddSlot().AutoHeight()[Accordion(Groups[G].Name, Groups[G].Name, Groups[G].Rgb, Tiles, Grid)];
			}
		}
		SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "Sub_2");
		return Box;
	}

	// 分析：運算刻印，分「運算」「對象」兩組；只能拖進條件欄位的插槽
	struct FCalc { const TCHAR* Key; const TCHAR* Label; const TCHAR* Type; const TCHAR* Icon; };
	static const FCalc Operations[] = {
		{ TEXT("cmp"), TEXT("比較"), TEXT("條件"), TEXT("calc:cmp") }, { TEXT("logic"), TEXT("邏輯運算"), TEXT("條件"), TEXT("calc:logic") },
		{ TEXT("bin"), TEXT("四則運算"), TEXT("數值／座標"), TEXT("calc:bin") }, { TEXT("dist"), TEXT("距離"), TEXT("數值"), TEXT("calc:dist") },
		{ TEXT("comp"), TEXT("座標分量"), TEXT("數值"), TEXT("calc:comp") }, { TEXT("coord"), TEXT("座標"), TEXT("座標"), TEXT("calc:coord") },
		{ TEXT("epos"), TEXT("實體位置"), TEXT("座標"), TEXT("calc:epos") } };
	// 符文（2026-01-01，docs/plan-技能符文.md R6）：沒有插槽、只有選單／文字／數字的值，只能拖進插槽。依輸出型別分四組；
	// 取變數、目前世代、本幀受到傷害本來就是這類東西，沿用舊鍵放進對應的組。符文的清單來自 SkEd::AllRunes()（與引擎登記表由測試對照）。
	static const FCalc ExtraNumber[] = { { TEXT("var"), TEXT("取變數"), TEXT("數值"), TEXT("calc:var") }, { TEXT("gen"), TEXT("目前世代"), TEXT("數值"), TEXT("calc:var") } };
	static const FCalc ExtraCond[] = { { TEXT("hurt"), TEXT("本幀受到傷害"), TEXT("條件"), TEXT("calc:hurt") } };
	auto CalcTiles = [D](const FCalc* Items, int32 Count, bool bTodo, SSkEdTile::EStyle Style = SSkEdTile::EStyle::Calc, uint32 Group = 0xFFFFFF) -> TArray<TSharedRef<SWidget>>
	{
		TArray<TSharedRef<SWidget>> Tiles;
		for (int32 I = 0; I < Count; ++I)
		{
			const FString Label = Items[I].Label;
			const std::string Key = SkEd::ToStd(FString(Items[I].Key));
			Tiles.Add(SNew(SSkEdTile).Style(Style).Group(Group).Label(Label).Tip(Label + TEXT("\n") + Items[I].Type)
				.IconKey(Items[I].Icon).Glyph(Label.Left(1))
				.OnClick(SSkEdTile::FOnClick::CreateLambda([D]() { D->PushToast(TEXT("把它拖進條件欄位的插槽裡")); }))
				.MakeDragOp(SSkEdTile::FMakeDragOp::CreateLambda([Key, Label]() -> TSharedPtr<FDragDropOperation>
				{
					return FSkEdDragOp::New(FSkEdDragOp::EType::Calc, "", Key, 0, Label);
				})));
		}
		if (bTodo)
		{
			Tiles.Add(SNew(SSkEdTile).Style(SSkEdTile::EStyle::Calc).Label(TEXT("列表取值")).Tip(TEXT("列表取值\n還沒做")).Glyph(TEXT("列")).bLocked(true));
		}
		return Tiles;
	};
	if (!bRuneTab)
	{
		Box->AddSlot().AutoHeight()[Accordion(TEXT("分析:運算"), TEXT("運算"), 0xC9FF7A, CalcTiles(Operations, 7, true), Grid)];
		SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "bRuneTab");
		return Box;
	}
	auto RuneTiles = [D, &CalcTiles](char Type, const FCalc* Extra, int32 ExtraCount) -> TArray<TSharedRef<SWidget>>
	{
		// 符文的主題色＝輸出型別色（與插槽框色一致）：實體粉、數值黃、座標紫、條件綠；徽記是六角形，和刻印的圓形徽記分得出來
		const uint32 Col = Type == 'e' ? 0xFF7AC8 : Type == 'n' ? 0xFFE14D : Type == 'v' ? 0xB58CFF : 0x4DFFA0;
		TArray<TSharedRef<SWidget>> Tiles = CalcTiles(Extra, ExtraCount, false, SSkEdTile::EStyle::Rune, Col);
		const TCHAR* TypeText = Type == 'e' ? TEXT("實體") : Type == 'n' ? TEXT("數值") : Type == 'v' ? TEXT("座標") : TEXT("條件");
		for (const SkEd::RuneInfo& R : SkEd::AllRunes())
		{
			if (R.Type != Type)
			{
				SC_EXIT(SkEdExit, "SSkEdPanel::BuildPaletteContent", "R_Type_Type");
				continue;
			}
			const FString Label = SkEd::ToFString(R.Name);
			const std::string Key = std::string("rune:") + R.Id;
			Tiles.Add(SNew(SSkEdTile).Style(SSkEdTile::EStyle::Rune).Group(Col).Label(Label).Tip(Label + TEXT("\n符文・") + TypeText)
				.IconKey(SkEd::ToFString(Key)).Glyph(Label.Left(1))
				.OnClick(SSkEdTile::FOnClick::CreateLambda([D]() { D->PushToast(TEXT("符文只能拖進刻印的插槽裡")); }))
				.MakeDragOp(SSkEdTile::FMakeDragOp::CreateLambda([Key, Label]() -> TSharedPtr<FDragDropOperation>
				{
					return FSkEdDragOp::New(FSkEdDragOp::EType::Calc, "", Key, 0, Label);
				})));
		}
		return Tiles;
	};
	Box->AddSlot().AutoHeight()[Accordion(TEXT("分析:符文實體"), TEXT("符文・實體"), 0xFF7AC8, RuneTiles('e', nullptr, 0), Grid)];
	Box->AddSlot().AutoHeight()[Accordion(TEXT("分析:符文數值"), TEXT("符文・數值"), 0xFFE14D, RuneTiles('n', ExtraNumber, 2), Grid)];
	Box->AddSlot().AutoHeight()[Accordion(TEXT("分析:符文座標"), TEXT("符文・座標"), 0xB58CFF, RuneTiles('v', nullptr, 0), Grid)];
	Box->AddSlot().AutoHeight()[Accordion(TEXT("分析:符文條件"), TEXT("符文・條件"), 0x4DFFA0, RuneTiles('b', ExtraCond, 1), Grid)];
	return Box;
}

TSharedRef<SWidget> SSkEdPanel::BuildLeftPanel()
{
	PaletteHolder = SNew(SBox)[BuildPaletteContent()];
	TSharedRef<SWidget> Body =
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(10.f, 10.f, 10.f, 8.f)
		[
			SNew(SBox).Padding(FMargin(4.f))
			[
				SNew(SSkEdSwitch).LabelA(TEXT("圖騰")).LabelB(TEXT("刻印")).LabelC(TEXT("符文"))
					.Value_Lambda([this]() { return PaletteTab; })
					.OnPick(SSkEdSwitch::FOnPick::CreateLambda([this](int32 V) { if (PaletteTab != V) { StartPaletteSwitch(V > PaletteTab ? 1 : -1); PaletteTab = V; MarkPaletteDirty(); } }))
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(10.f, 0.f, 10.f, 0.f)
		[
			SNew(SScrollBox).ScrollBarVisibility(EVisibility::Collapsed)
				+ SScrollBox::Slot()[PaletteHolder.ToSharedRef()]
		];
	// 半透明藍色漸層底（原型三色垂直漸層；這裡用單色＋上下兩層近似）、右緣一條細亮線
	return SNew(SBox).WidthOverride(LeftWidth)
		[
			SNew(SSkEdDropZone).OnDelete(SSkEdDropZone::FOnDelete::CreateLambda([this](const FSkEdDragOp& Op) { return Canvas->DeleteDraggedEngraving(Op); }))
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SSkEdVGradient)]
				+ SOverlay::Slot().HAlign(HAlign_Right)[SNew(SBox).WidthOverride(1.f)[SNew(SBorder).BorderImage(RoundBrush(0.f)).BorderBackgroundColor(Rgb(0xD2B8F5, 0.3f))]]
				+ SOverlay::Slot()[Body]
			]
		];
}

// ── 頂列（無底，元素浮在畫面上） ───────────────────────────────────

TSharedRef<SWidget> SSkEdPanel::BuildTopBar()
{
	TSharedPtr<FSkEdDocument> D = Doc;
	auto Glyph = [](const TCHAR* Text, int32 Size = 16) -> TSharedRef<SWidget>
	{
		return SNew(STextBlock).Text(FText::FromString(Text)).Font(Font(Size)).ColorAndOpacity(FSlateColor(FLinearColor::White));
	};

	// 形態：單顆圓形圖示鈕，彈出圖示選單（原型 #formSel／FORMS）
	TArray<FSkEdPickItem> FormItems;
	{
		const TCHAR* Vals[] = { TEXT("Instant"), TEXT("Declare"), TEXT("Passive") };
		const TCHAR* Labs[] = { TEXT("瞬發"), TEXT("宣告"), TEXT("被動") };
		const TCHAR* Subs[] = { TEXT("立刻結算，MP ×0.8"), TEXT("有反應窗口，MP ×1.0"), TEXT("持續生效，MP ×1.5") };
		for (int I = 0; I < 3; ++I)
		{
			FSkEdPickItem It; It.Value = Vals[I]; It.Label = Labs[I]; It.Sub = Subs[I]; It.IconKey = FString(TEXT("form:")) + Vals[I]; FormItems.Add(It);
		}
	}

	auto Dot = [this, D](int32 Index) -> TSharedRef<SWidget>
	{
		return SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(FMargin(3.f))
			.ToolTip(MakeTip(FString::Printf(TEXT("技能組 %d（各組是獨立的圖）"), Index + 1)))
			.OnClicked_Lambda([D, Index]() { D->SwitchGroup(Index); return FReply::Handled(); })
			[
				SNew(SBox).WidthOverride(14.f).HeightOverride(14.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot().Padding(TAttribute<FMargin>::CreateLambda([D, Index]() { return D->ActiveGroup == Index ? FMargin(0.f) : FMargin(2.5f); }))
					[
						SNew(SImage).Image(RoundBrush(7.f))
							.ColorAndOpacity_Lambda([D, Index]()
							{
								const bool bOn = D->ActiveGroup == Index;
								const bool bHas = D->GroupHasContent(Index);
								return FSlateColor(Rgb(bOn ? 0xFFFFFF : (bHas ? 0xE8C24C : 0xA9D4FF), bOn ? 1.f : (bHas ? 0.85f : 0.55f)));
							})
					]
				]
			];
	};

	return SAssignNew(TopBarHolder, SBox).HeightOverride(TopHeight).Padding(FMargin(0.f, 0.f, RightWidth, 0.f)).Visibility(EVisibility::SelfHitTestInvisible)
		[
			SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
			// 左：返回、名稱（右緣對齊左面板右緣）、骰子
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(FMargin(12.f, 0.f, 0.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(SSkEdGlassButton).Tip(TEXT("返回")).OnClicked(FSimpleDelegate::CreateLambda([this]() { RequestClose(); }))[R5Icon(TEXT("A_R5_ui_back"), TEXT("↩"), 24.f)]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(SBox).WidthOverride(218.f)
					[
						// Style A 輸入欄（A_input_field_v1，九宮格）；找不到貼圖才退回舊的淡紫細框
						SNew(SBorder).BorderImage(SkEdUI::StylePart(TEXT("A_input_field_v1"), FMargin(0.f)) ? SkEdUI::StylePart(TEXT("A_input_field_v1"), FMargin(0.f)) : RoundBrush(5.f))
							.BorderBackgroundColor(SkEdUI::StylePart(TEXT("A_input_field_v1"), FMargin(0.f)) ? FLinearColor::White : Rgb(0xE0CCFA, 0.3f)).Padding(1.f)
						[
							SNew(SBorder).BorderImage(RoundBrush(4.f)).BorderBackgroundColor(SkEdUI::StylePart(TEXT("A_input_field_v1"), FMargin(0.f)) ? Rgb(0x000000, 0.f) : Rgb(0xFFFFFF, 0.1f)).Padding(FMargin(12.f, 4.f))
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[R5Icon(TEXT("A_R5_ui_flame_badge"), TEXT(""), 20.f)]
								+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
								[
								SNew(SEditableText)
										.Text_Lambda([D]() { return PanelFText(D->SkillName); })
										.HintText(PanelFText(TEXT("輸入技能整構名稱（必填）")))
										.Font(Font(13))
										.ColorAndOpacity(FSlateColor(FLinearColor::White))
										.OnTextChanged_Lambda([D](const FText& NewText)
										{
											if (D->SkillName != NewText.ToString())
											{
												D->SkillName = NewText.ToString();
												D->bDirty = true;
											}
										})
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)[R5Icon(TEXT("A_R5_ui_pencil"), TEXT(""), 16.f)]
							]
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SSkEdGlassButton).Tip(TEXT("隨機抽名字")).OnClicked(FSimpleDelegate::CreateLambda([this]() { ShowNameDice(); }))[Glyph(TEXT("🎲"), 15)]
				]
				// 麵包屑（原型 #crumb：「技能名 › 主圖」，淡色；視窗寬 ≤1700 隱藏）
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)
				[
					SNew(STextBlock)
						.Text_Lambda([D]() { return PanelFText((D->SkillName.IsEmpty() ? FString(TEXT("（未命名）")) : D->SkillName) + TEXT(" › 主圖")); })
						.Font(Font(12)).ColorAndOpacity(FSlateColor(Rgb(0xE0CCFA, 0.6f)))
						.Visibility_Lambda([this]() { return (TopBarHolder.IsValid() && TopBarHolder->GetCachedGeometry().GetLocalSize().X + RightWidth > 1700.f) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				]
			]
			// 形態圖示鈕：在名稱區與中央群組之間的空間置中（原型 alignForm）
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center)
			.Padding(TAttribute<FMargin>::CreateLambda([this]()
			{
				// 頂列實際寬 ＝ 容器寬 − 右側 340（容器的右 Padding 也算在幾何裡）；中央群組（上一步、重做、小珠）約 178 寬
				const float W = TopBarHolder.IsValid() ? static_cast<float>(TopBarHolder->GetCachedGeometry().GetLocalSize().X) - RightWidth : 1000.f;
				const float Lw = LeftEff();
				const float DiceRight = 12.f + 34.f + 8.f + 218.f + 8.f + 34.f;
				const float MidLeft = Lw + (W - Lw) * 0.5f - 89.f;
				return FMargin(std::max(DiceRight + 20.f, (DiceRight + MidLeft) * 0.5f - 17.f), 0.f, 0.f, 0.f);
			}))
			[
				SNew(SSkEdIconSelect).Items(FormItems).Current_Lambda([D]() { return PanelText(D->Graph.Form); }).Size(34.f).NoSub(true)
					.DynTip_Lambda([D]() { return FString::Printf(TEXT("形態：%s（點擊切換）"), D->Graph.Form == "Declare" ? TEXT("宣告（有反應窗口，MP ×1.0）") : D->Graph.Form == "Passive" ? TEXT("被動（持續生效，MP ×1.5）") : TEXT("瞬發（立刻結算，MP ×0.8）")); })
					.OnPick(SSkEdIconSelect::FOnPick::CreateLambda([D](const FString& V) { D->Graph.Form = SkEd::ToStd(V); D->Commit(); }))
			]
			// 中：上一步、五顆技能組小珠、重做（在中間區水平中央）
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			.Padding(TAttribute<FMargin>::CreateLambda([this]() { return FMargin(LeftEff(), 0.f, 0.f, 0.f); }))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 2.f, 0.f)
				[
					SNew(SSkEdGlassButton).Tip(TEXT("上一步（Ctrl+Z）")).OnClicked(FSimpleDelegate::CreateLambda([D]() { D->Undo(); }))[R5Icon(TEXT("A_R5_ui_undo"), TEXT("↶"), 24.f)]
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SSkEdGlassButton).Tip(TEXT("重做（Ctrl+Y）")).OnClicked(FSimpleDelegate::CreateLambda([D]() { D->Redo(); }))[R5Icon(TEXT("A_R5_ui_redo"), TEXT("↷"), 24.f)]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[Dot(0)] + SHorizontalBox::Slot().AutoWidth()[Dot(1)] + SHorizontalBox::Slot().AutoWidth()[Dot(2)]
					+ SHorizontalBox::Slot().AutoWidth()[Dot(3)] + SHorizontalBox::Slot().AutoWidth()[Dot(4)]
				]
							]
			// 右：範例、設定
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 14.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(SSkEdGlassButton).Width(52.f).Tip(TEXT("載入示範圖")).OnClicked(FSimpleDelegate::CreateLambda([this]() { LoadSample(); }))[SNew(SHorizontalBox)+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f,0.f,4.f,0.f)[R5Icon(TEXT("A_R5_ui_book"), TEXT(""), 20.f)]+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Glyph(TEXT("範例"), 13)]]
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SSkEdGlassButton).Width(78.f).Tip(TEXT("設定")).OnClicked(FSimpleDelegate::CreateLambda([this]() { ShowSettings(); }))[SNew(SHorizontalBox)+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f,0.f,4.f,0.f)[R5Icon(TEXT("A_R5_ui_gear"), TEXT(""), 20.f)]+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Glyph(TEXT("設定"), 13)]]
				]
			]
		];
}

void SSkEdPanel::LoadSample()
{
	// 原型 sample()：血量低時的反擊（能量[法道]→如果→成立：執行(劍技)／不成立：執行(扇形)／之後：執行(衝刺)；門檻：使用條件）
	TSharedPtr<FSkEdDocument> D = Doc;
	SkEd::Graph G;
	auto Add = [&G](const char* Kind, const char* Structure) -> SkEd::Node*
	{
		const SkEd::OpResult R = SkEd::AddNode(G, Kind, Structure, 0.f, 0.f);
		return G.FindNode(R.Id);
	};
	SkEd::Node* E = Add("Energy", "");
	if (!E) { SC_EXIT(SkEdExit, "SSkEdPanel::LoadSample", "E"); return; }
	E->X = 80.f; E->Y = 60.f; E->Mana = { "mo_fa" };
	G.Entry = E->Id; G.BaseMp = 20;
	const int EIdEarly = E->Id;
	const int RqIdEarly = SkEd::AddNode(G, "Structure", "Require", 0.f, 0.f).Id;
	const int IfIdEarly = SkEd::AddNode(G, "Structure", "If", 0.f, 0.f).Id;
	const int X1IdEarly = SkEd::AddNode(G, "Structure", "Execute", 0.f, 0.f).Id;
	const int X2IdEarly = SkEd::AddNode(G, "Structure", "Execute", 0.f, 0.f).Id;
	const int X3IdEarly = SkEd::AddNode(G, "Structure", "Execute", 0.f, 0.f).Id;
	E = G.FindNode(EIdEarly);
	SkEd::Node* Rq = G.FindNode(RqIdEarly);
	SkEd::Node* If = G.FindNode(IfIdEarly);
	SkEd::Node* X1 = G.FindNode(X1IdEarly);
	SkEd::Node* X2 = G.FindNode(X2IdEarly);
	SkEd::Node* X3 = G.FindNode(X3IdEarly);
	if (!Rq || !If || !X1 || !X2 || !X3) { SC_EXIT(SkEdExit, "SSkEdPanel::LoadSample", "Rq_If_X1_X2_X3"); return; }
	// AddNode 會讓 G.Nodes 重新配置，先前拿到的指標全部失效：用 id 重新取得
	{
		const int EId = E->Id, RqId = Rq->Id, IfId = If->Id, X1Id = X1->Id, X2Id = X2->Id, X3Id = X3->Id;
		E = G.FindNode(EId); Rq = G.FindNode(RqId); If = G.FindNode(IfId); X1 = G.FindNode(X1Id); X2 = G.FindNode(X2Id); X3 = G.FindNode(X3Id);
	}
	G.Contents[Rq->Id].Cond = SkEd::MakeCmp(SkEd::MakeAttr(SkEd::MakeSelfEntity(), "血量"), ">", SkEd::MakeConst(100));
	G.Contents[If->Id].Cond = SkEd::MakeCmp(SkEd::MakeAttr(SkEd::MakeNearestEntity(0, 10), "血量"), "<", SkEd::MakeConst(50));
	auto Act = [&D](const char* Id, const char* Option) { SkEd::Act A = SkEd::MakeAction(Id, D->Catalog); if (Option && *Option) A.Option = Option; return A; };
	{ SkEd::Act A = Act("act_technique", "sword"); SkEd::Mod M = SkEd::MakeMod("white_dmg", D->Catalog); M.Points = 3; A.Mods.push_back(M); G.Contents[X1->Id].Actions.push_back(A); }
	{ SkEd::Act A = Act("act_area", "fan"); SkEd::Mod M = SkEd::MakeMod("attach_element", D->Catalog); M.Option = "火"; M.Points = 2; A.Mods.push_back(M); G.Contents[X2->Id].Actions.push_back(A); }
	G.Contents[X3->Id].Actions.push_back(Act("act_dash", ""));
	SkEd::ConnectNodes(G, E->Id, "Gate", Rq->Id);
	SkEd::ConnectNodes(G, E->Id, "Out", If->Id);
	SkEd::ConnectNodes(G, If->Id, "Then", X1->Id);
	SkEd::ConnectNodes(G, If->Id, "Else", X2->Id);
	SkEd::ConnectNodes(G, If->Id, "After", X3->Id);
	for (SkEd::Node& N : G.Nodes) { SkEd::DefaultMeasure(N); }
	SkEd::RelayoutGraph(G, SkEd::MeasureFn());
	D->Graph = G;
	D->SkillName = TEXT("範例：血量低時的反擊");
	D->SelectedNode = E->Id;
	D->Commit();
	Canvas->ResetView();
}

// ── 右側面板 ──────────────────────────────────────────────────────

void SSkEdPanel::RebuildInspector()
{
	if (!RightDyn.IsValid() || !Doc.IsValid())
	{
		SC_EXIT(SkEdExit, "SSkEdPanel::RebuildInspector", "RightDyn_IsValid_Doc_IsValid");
		return;
	}
	Doc->EnsureCaches();
	TSharedPtr<FSkEdDocument> D = Doc;
	RightDyn->ClearChildren();
	if (RightTop.IsValid())
	{
		RightTop->ClearChildren();
		// 最高解鎖（示意圖：圓章右側第一行）
		RightTop->AddSlot().AutoHeight().Padding(0.f, 4.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[R5Icon(TEXT("A_R5_ui_mountain"), TEXT(""), 20.f)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(PanelFText(FString::Printf(TEXT("最高解鎖 LV%d"), SkEd::MaxRequiredLevel(D->Graph, D->Catalog)))).Font(Font(12)).ColorAndOpacity(FSlateColor(Rgb(0xEADCFB)))]
			];
	}

	// MP 消耗：最大消耗 MP 的圖示（點開看各 MP 的分攤）＋基礎 MP 輸入
	const std::vector<SkEd::MpEntry> Mp = SkEd::MpList(D->Graph, D->Catalog);
	const FString TopKey = Mp.empty() ? FString() : FString(TEXT("mana:")) + PanelText(Mp.front().Key);
	RightTop->AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SComboButton).HasDownArrow(false).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
					.MenuPlacement(MenuPlacement_MenuLeft)
					.OnGetMenuContent_Lambda([D]() -> TSharedRef<SWidget>
					{
						const std::vector<SkEd::MpEntry> List = SkEd::MpList(D->Graph, D->Catalog);
						TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
						if (List.empty())
						{
							V->AddSlot().AutoHeight()[SNew(STextBlock).Text(PanelFText(TEXT("還沒有指定 MP 類型"))).Font(Font(12)).ColorAndOpacity(FSlateColor(Rgb(0xD6C8F0)))];
						}
						for (const SkEd::MpEntry& E : List)
						{
							V->AddSlot().AutoHeight().Padding(0.f, 4.f)
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[SNew(SSkEdIcon).Key(FString(TEXT("mana:")) + PanelText(E.Key)).Size(28.f).bGlowHover(false)]
									+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(STextBlock).Text(PanelFText(PanelText(E.Name))).Font(Font(13)).ColorAndOpacity(FSlateColor(Rgb(0xFFEEC4)))]
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f, 0.f, 0.f)[SNew(STextBlock).Text(PanelFText(FString::SanitizeFloat(E.Value))).Font(Font(13, true)).ColorAndOpacity(FSlateColor(Rgb(0xFFE9A8)))]
								];
						}
						return SkEdUI::StylePopupFrame(SNew(SBox).MinDesiredWidth(190.f)[V], 12.f, FMargin(10.f, 8.f));
					})
					.ButtonContent()
					[
						SNew(SSkEdIcon).Key(TopKey).Glyph(TEXT("◆")).Size(26.f)
							.Tip(Mp.empty() ? FString(TEXT("還沒有指定 MP 類型")) : FString::Printf(TEXT("最大消耗：%s（點開看各 MP）"), *PanelText(Mp.front().Name)))
					]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[R5Icon(TEXT("A_R5_ui_mp_drop"), TEXT(""), 18.f)] + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(PanelFText(TEXT("MP 消耗"))).Font(Font(13)).ColorAndOpacity(FSlateColor(FLinearColor::White))]]
			+ SHorizontalBox::Slot().FillWidth(1.f)[SNullWidget::NullWidget]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SSkEdNumBox).Value(FString::FromInt(D->Graph.BaseMp)).Hint(TEXT("0～9999")).Width(64.f)
					.OnCommit(SSkEdNumBox::FOnText::CreateLambda([D](const FString& V) { D->Graph.BaseMp = FMath::Clamp(FCString::Atoi(*V), 0, 9999); D->Commit(); }))
			]
		];

	bool bNoMana = false;
	for (const SkEd::Node& N : D->Graph.Nodes) { if (N.Kind == "Energy" && N.Mana.empty()) bNoMana = true; }
	if (bNoMana)
	{
		RightTop->AddSlot().AutoHeight().Padding(0.f, 4.f)
			[
				SNew(STextBlock).Text(PanelFText(TEXT("△ 有能量圖騰未指定 MP"))).Font(Font(12)).ColorAndOpacity(FSlateColor(Rgb(0xFFD84A)))
			];
	}
	// 狀態列：✓／✗ 數字／△ 數字
	int Errors = 0, Warnings = 0;
	for (const SkEd::Issue& I : D->IssueCache) { (I.Severity == 'e' ? Errors : Warnings)++; }
	TSharedRef<SHorizontalBox> Status = SNew(SHorizontalBox);
	auto Mark = [&Status](const TCHAR* Glyph, uint32 Col, const FString& Num)
	{
		const TCHAR* Key = Glyph[0] == TEXT('✗') ? TEXT("ui:err") : Glyph[0] == TEXT('✓') ? TEXT("ui:ok") : TEXT("ui:warn");
		Status->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[Glyph[0] == TEXT('✓') && SkEdUI::R5Part(TEXT("A_R5_ui_check")) ? R5Icon(TEXT("A_R5_ui_check"), Glyph, 22.f) : UiIcon(Key, Glyph, 20.f, Rgb(Col))];
		if (!Num.IsEmpty())
		{
			Status->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[SNew(STextBlock).Text(PanelFText(Num)).Font(Font(13, true)).ColorAndOpacity(FSlateColor(Rgb(Col)))];
		}
	};
	if (Errors > 0) Mark(TEXT("✗"), 0xFF8A8A, FString::FromInt(Errors)); else Mark(TEXT("✓"), 0x6FF0A0, FString());
	if (Warnings > 0) Mark(TEXT("△"), 0xFFD84A, FString::FromInt(Warnings));
	Status->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(PanelFText(Errors ? TEXT("有錯誤") : Warnings ? TEXT("有警告") : TEXT("沒有錯誤"))).Font(Font(12)).ColorAndOpacity(FSlateColor(Rgb(0xCFE0FF)))];
	RightTop->AddSlot().AutoHeight().Padding(0.f, 4.f)[Status];

	// 摘要
	RightDyn->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[R5Icon(TEXT("A_R5_ui_summary"), TEXT(""), 20.f)]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(STextBlock).Text(PanelFText(TEXT("技能整構摘要"))).Font(Font(12, true)).ColorAndOpacity(FSlateColor(Rgb(0xF4C7A0)))]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SSkEdGlassButton).Width(30.f).Height(30.f).Radius(15.f).bOn_Lambda([this]() { return bJsonOpen; }).Tip(TEXT("版面 JSON（匯出／匯入）"))
					.OnClicked(FSimpleDelegate::CreateLambda([this]() { bJsonOpen = !bJsonOpen; }))
					[UiIcon(TEXT("ui:json"), TEXT("{ }"), 18.f, FLinearColor::White)]
			]
		];
	const auto Lines = SkEd::DescribeGraph(D->Graph, D->Catalog);
	if (Lines.empty())
	{
		RightDyn->AddSlot().AutoHeight()[SNew(STextBlock).Text(PanelFText(TEXT("（還沒有內容）"))).Font(Font(12)).ColorAndOpacity(FSlateColor(Rgb(0xA89CC4)))];
	}
	for (const auto& Line : Lines)
	{
		RightDyn->AddSlot().AutoHeight().Padding(FMargin(static_cast<float>(Line.first) * 14.f, 1.f, 0.f, 1.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0.f, 3.f, 6.f, 0.f)[SNew(STextBlock).Text(PanelFText(TEXT("◆"))).Font(Font(8)).ColorAndOpacity(FSlateColor(Rgb(0xFFA564)))]   // 示意圖的橘色菱形項目符號
				+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(STextBlock).Text(PanelFText(PanelText(Line.second))).Font(Font(12)).ColorAndOpacity(FSlateColor(Rgb(0xE2DAF2))).AutoWrapText(true)]
			];
	}
}

TSharedRef<SWidget> SSkEdPanel::BuildRightPanel()
{
	TSharedPtr<FSkEdDocument> D = Doc;
	RightDyn = SNew(SVerticalBox).Visibility(EVisibility::SelfHitTestInvisible);
	RightTop = SNew(SVerticalBox).Visibility(EVisibility::SelfHitTestInvisible);
	// 原型 #right{pointer-events:none}、子元素才收滑鼠：空白處的點擊要穿透到畫布
	return SAssignNew(RightRoot, SBox).WidthOverride(RightWidth).Visibility(EVisibility::SelfHitTestInvisible)
		[
			SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
			// 背景模糊：原型 backdrop-filter: blur(10px)，遮罩讓左側 30% 漸隱；Slate 的 SBackgroundBlur 沒有遮罩，所以只模糊右側 70%
			+ SOverlay::Slot().Padding(FMargin(RightWidth * 0.3f, 0.f, 0.f, 0.f))[SNew(SBackgroundBlur).BlurStrength(10.f).bApplyAlphaToBlur(false)[SNullWidget::NullWidget]]
			+ SOverlay::Slot()[SNew(SSkEdFog)]
			+ SOverlay::Slot()
			[
				SNew(SVerticalBox).Visibility(EVisibility::SelfHitTestInvisible)
				+ SVerticalBox::Slot().AutoHeight().Padding(18.f, 6.f, 18.f, 0.f)
				[
					SNew(SHorizontalBox).Visibility(EVisibility::SelfHitTestInvisible)   // 示意圖：圓章在左，右邊疊「最高解鎖／MP 消耗／錯誤狀態」三行
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SSkEdApBadge).Document(D)]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)[RightTop.ToSharedRef()]
				]
				+ SVerticalBox::Slot().FillHeight(1.f).Padding(18.f, 0.f, 18.f, 0.f)
				[
					SNew(SScrollBox).ScrollBarVisibility(EVisibility::Collapsed).Visibility(EVisibility::SelfHitTestInvisible)
					+ SScrollBox::Slot()
					[
						SNew(SVerticalBox).Visibility(EVisibility::SelfHitTestInvisible)
						+ SVerticalBox::Slot().AutoHeight()[RightDyn.ToSharedRef()]
						// JSON 區：點 { } 鈕才出現
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
						[
							SNew(SBox).Visibility_Lambda([this]() { return bJsonOpen ? EVisibility::Visible : EVisibility::Collapsed; })
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(SBox).HeightOverride(110.f)
									[
										SAssignNew(JsonBox, SMultiLineEditableTextBox).Font(Font(11)).AutoWrapText(true)
									]
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
									[
										MakeButton(TEXT("匯出版面"), [this]()
										{
											const FString Text = PanelText(SkEd::SerializeLayout(Doc->Graph));
											JsonBox->SetText(PanelFText(Text));
											FPlatformApplicationMisc::ClipboardCopy(*Text);
											Doc->PushToast(TEXT("已複製版面 JSON"));
										})
									]
									+ SHorizontalBox::Slot().AutoWidth()
									[
										MakeButton(TEXT("套用上面的 JSON"), [this]()
										{
											std::vector<std::string> Warn;
											std::string Err;
											if (SkEd::ApplyLayout(SkEd::ToStd(JsonBox->GetText().ToString()), Doc->Graph, Warn, Err))
											{
												Doc->Commit();
												Doc->PushToast(TEXT("已匯入"));
											}
											else
											{
												Doc->PushToast(FString(TEXT("JSON 讀不了：")) + PanelText(Err), true);
											}
										})
									]
								]
							]
						]
					]
				]
				// 底部：米白圓角「儲存技能整構」
				+ SVerticalBox::Slot().AutoHeight().Padding(18.f, 8.f, 18.f, 14.f)
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
						.OnClicked_Lambda([this]() { DoSave([this]() { DeferClose(); }); return FReply::Handled(); })   // 儲存成功→不跳訊息，直接回技能整構列表
						[
							SNew(SBox).WidthOverride(300.f).HeightOverride(84.f).HAlign(HAlign_Fill)   // 整張圖 3.6:1（720×200）；HAlign 要 Fill，Center 會讓內容縮成文字寬，環只剩一小圈（2027-01-01 使用者截圖）
							[
								SNew(SBorder).BorderImage(SkEdUI::FlameButtonBrush() ? SkEdUI::FlameButtonBrush() : RoundBrush(20.f))   // 橘火按鈕（A_R3_confirm_flame_ring）；找不到才用米白圓角
									.BorderBackgroundColor(SkEdUI::FlameButtonBrush() ? FLinearColor::White : Rgb(0xECE5D8)).Padding(FMargin(0.f, 0.f, 0.f, 4.f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
									[
										SNew(STextBlock).Text(PanelFText(TEXT("儲存技能整構"))).Font(Font(20, true)).ColorAndOpacity(FSlateColor(SkEdUI::FlameButtonBrush() ? Rgb(0xFFF2DC) : Rgb(0x4A4A58)))
									]
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
									[
										// 第五輪原圖分離的儲存箭頭（A_R5_save_arrow）：只疊在橘火按鈕上，不重畫外框；載不到就不顯示
										SkEdUI::R5Part(TEXT("A_R5_save_arrow")) ? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(46.f).HeightOverride(28.f)[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(SkEdUI::R5Part(TEXT("A_R5_save_arrow")))]])
											: SNullWidget::NullWidget
									]
								]
							]
						]
				]
			]
		];
}

FReply SSkEdPanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.IsControlDown() && InKeyEvent.GetKey() == EKeys::Z && !InKeyEvent.IsShiftDown())
	{
		Doc->Undo();
		SC_EXIT(SkEdExit, "SSkEdPanel::OnKeyDown", "InKeyEvent_IsControlDown_InKeyEvent_GetKey_EKeys_Z_InKey");
		return FReply::Handled();
	}
	if (InKeyEvent.IsControlDown() && (InKeyEvent.GetKey() == EKeys::Y || (InKeyEvent.GetKey() == EKeys::Z && InKeyEvent.IsShiftDown())))
	{
		Doc->Redo();
		SC_EXIT(SkEdExit, "SSkEdPanel::OnKeyDown", "InKeyEvent_IsControlDown_InKeyEvent_GetKey_EKeys_Y_InKey");
		return FReply::Handled();
	}
	if (InKeyEvent.GetKey() == EKeys::Escape && !bModalOpen)
	{
		RequestClose();
		SC_EXIT(SkEdExit, "SSkEdPanel::OnKeyDown", "InKeyEvent_GetKey_EKeys_Escape_bModalOpen");
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

void SSkEdPanel::Construct(const FArguments& InArgs)
{
	OnCloseDelegate = InArgs._OnClose;
	Doc = MakeShared<FSkEdDocument>();
	{
		// 素材載入診斷（2027-01-01）：逐項列出技能編輯器用到的 Style A 零件是否載入成功，打包版沒進 cook 的話這裡會寫 0
		static const TCHAR* Parts[] = { TEXT("A_R3_confirm_flame_ring"), TEXT("A_rep_node_short_v1"), TEXT("A_rep_ruyi_corner_v1"), TEXT("A_orb_ring_v2"), TEXT("A_orb_stars_v1"),
			TEXT("A_orb_interior_v2"), TEXT("A_orb_grid_v1"), TEXT("A_orb_plus_v2"), TEXT("A_background_v1"), TEXT("A_mist_v1"), TEXT("A_mist_v2"),
			TEXT("A_edge_stroke_top_v1"), TEXT("A_edge_stroke_bottom_v1"), TEXT("A_grand_T08_diamond"), TEXT("A_grand_T09_triangle"), TEXT("A_grand_T10_orbit"),
			TEXT("A_button_pill_normal_v1"), TEXT("A_button_pill_hover_v1"), TEXT("A_button_pill_pressed_v1"), TEXT("A_input_field_v1"), TEXT("A_tab_bar_v1") };
		FString Line; int32 Ok = 0;
		for (const TCHAR* N : Parts) { const bool bOk = SkEdUI::StylePart(N) != nullptr; Ok += bOk ? 1 : 0; Line += FString::Printf(TEXT(" %s=%d"), N, bOk ? 1 : 0); }
		SC_DIAG(SkEdAssetDiag, Warn, TEXT("Style A 零件載入 %d/%d：%s"), Ok, static_cast<int32>(UE_ARRAY_COUNT(Parts)), *Line);
		// 第五輪原圖分離素材（A_R5_*）：全部 41 件逐一嘗試載入，列出載不到的
		{
			static const TCHAR* R5Names[] = { TEXT("bg_top"), TEXT("bg_bottom"), TEXT("bg_corner_left"), TEXT("bg_corner_right"), TEXT("geo_folded_wire_surface"), TEXT("geo_orbit_large"), TEXT("geo_orbit_small"),
				TEXT("geo_polyhedron_octa"), TEXT("geo_polyhedron_slender"), TEXT("node_dash"), TEXT("save_arrow"), TEXT("tab_idle"), TEXT("tab_selected"),
				TEXT("ui_back"), TEXT("ui_book"), TEXT("ui_check"), TEXT("ui_flame_badge"), TEXT("ui_gear"), TEXT("ui_mountain"), TEXT("ui_mp_drop"), TEXT("ui_pencil"), TEXT("ui_redo"), TEXT("ui_reset_view"), TEXT("ui_summary"), TEXT("ui_undo") };
			static const TCHAR* Totems[] = { TEXT("branch"), TEXT("conditions"), TEXT("definition"), TEXT("energy"), TEXT("execute"), TEXT("if"), TEXT("repeat"), TEXT("select") };
			int32 R5Ok = 0, R5All = 0; FString Miss;
			auto Try = [&](const FString& N) { ++R5All; if (SkEdUI::R5Part(*N)) { ++R5Ok; } else { Miss += TEXT(" ") + N; } };
			for (const TCHAR* N : R5Names) { Try(FString(TEXT("A_R5_")) + N); }
			for (const TCHAR* N : Totems) { Try(FString(TEXT("A_R5_totem_")) + N); Try(FString(TEXT("A_R5_totem_")) + N + TEXT("_selected")); }
			SC_DIAG(SkEdAssetDiag, Warn, TEXT("第五輪素材（A_R5_*）載入 %d/%d，載不到：%s"), R5Ok, R5All, Miss.IsEmpty() ? TEXT("（無）") : *Miss);
		}
	}
	{
		// 遊戲端若在開面板前載入了既有技能，這裡接手
		FSkEdHost::FPendingLoad& Pending = FSkEdHost::Pending();
		if (Pending.bValid)
		{
			Doc->LoadFromEngine(Pending.Graph, Pending.Contents, Pending.Name, Pending.LayoutJson);
			Pending = FSkEdHost::FPendingLoad();
		}
	}
	OpenGroups.Add(TEXT("分析:運算"));
	OpenGroups.Add(TEXT("分析:符文實體"));
	OpenGroups.Add(TEXT("分析:符文數值"));
	OpenGroups.Add(TEXT("分析:符文座標"));
	OpenGroups.Add(TEXT("分析:符文條件"));
	Canvas = SNew(SSkEdCanvas).Document(Doc);
	Canvas->SetRightInset(RightWidth + 12.f);
	Canvas->SetLeftInsetFn([this]() { return LeftEff(); });
	ToastBox = SNew(SVerticalBox);
	ModalHolder = SNew(SBox);
	Doc->OnChanged.AddSP(this, &SSkEdPanel::MarkInspectorDirty);
	Doc->OnRequestClearAll = [this]()
	{
		ShowDialog(TEXT("⚠ 清空整張圖"), { TEXT("要清空這個技能組的所有節點嗎？（清空後可用「上一步」還原）") },
			{ FDialogButton(TEXT("取消"), nullptr), FDialogButton(TEXT("確定清空"), [this]() { Doc->ClearAll(); }) });
	};

	// 子分頁圓鈕（行動／流程／修飾／分析／改造）：在左面板右緣外側直排
	TSharedRef<SVerticalBox> Chips = SNew(SVerticalBox);
	{
		// 索引：0 行動、1 流程、2 通用修飾、3 分析、4 改造、5 特殊修飾；顯示順序把「特殊」排在「通用」後面
		const TCHAR* Names[] = { TEXT("行動"), TEXT("流程"), TEXT("通用"), TEXT("分析"), TEXT("改造"), TEXT("特殊") };
		const TCHAR* Tips[] = { TEXT("行動"), TEXT("流程"), TEXT("通用修飾"), TEXT("分析"), TEXT("改造"), TEXT("特殊修飾") };
		const uint32 Cols[] = { 0x66D9FF, 0xFF7AB8, 0xA89CC4, 0xC9FF7A, 0xB78CFF, 0x4FA3E8 };
		static const int32 Order[] = { 0, 1, 2, 5, 3, 4 };
		for (int32 Pos = 0; Pos < 6; ++Pos)
		{
			const int32 I = Order[Pos];
			Chips->AddSlot().AutoHeight().Padding(6.f, 0.f, 0.f, 8.f)
				[
					SNew(SSkEdIcon).Key(FString(TEXT("sub:")) + Names[I]).Glyph(Names[I]).Size(34.f).Ring(Cols[I]).Inner(Cols[I]).Outer(0x0B1640).IconRgb(Cols[I])
						.bOn_Lambda([this, I]() { return EngraveSub == I; }).Tip(Tips[I])
						.OnClicked(FSimpleDelegate::CreateLambda([this, I]() { if (EngraveSub != I) { StartPaletteSwitch(I > EngraveSub ? 1 : -1); } EngraveSub = I; MarkPaletteDirty(); }))
				];
		}
	}

	ChildSlot
	[
		SNew(SOverlay)
		// 畫布：整個畫面（左右面板疊在上面）
		+ SOverlay::Slot()[Canvas.ToSharedRef()]
		// 頂列
		+ SOverlay::Slot().VAlign(VAlign_Top)[BuildTopBar()]
		// 左面板（頂列下方；可收合）
		+ SOverlay::Slot().HAlign(HAlign_Left).Padding(FMargin(0.f, TopHeight, 0.f, 0.f))
		[
			SAssignNew(LeftRoot, SBox).Visibility_Lambda([this]() { return (bLeftCollapsed && LeftSlide <= 0.001f) ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })
			[BuildLeftPanel()]
		]
		// 子分頁圓鈕：只在「刻印」分頁、左面板展開時
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
		.Padding(TAttribute<FMargin>::CreateLambda([this]() { return FMargin(LeftEff() + 6.f, TopHeight + 68.f, 0.f, 0.f); }))
		[
			SNew(SBox).Visibility_Lambda([this]() { return (!bLeftCollapsed && LeftSlide >= 0.999f && PaletteTab == 1) ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
			[Chips]
		]
		// 收合鈕：貼在面板右緣
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
		.Padding(TAttribute<FMargin>::CreateLambda([this]() { return FMargin(LeftEff(), 58.f, 0.f, 0.f); }))
		[
			SNew(SSkEdEdgeTab).bFlipped_Lambda([this]() { return bLeftCollapsed; }).Tip(TEXT("收合／展開面板"))
				.OnClicked(FSimpleDelegate::CreateLambda([this]() { bLeftCollapsed = !bLeftCollapsed; }))
		]
		// 右面板（疊在畫布右側）
		+ SOverlay::Slot().HAlign(HAlign_Right)[BuildRightPanel()]
		// 彈出訊息：右上、右面板左側
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, 62.f, RightWidth + 12.f, 0.f))
		[
			SNew(SBox).Visibility(EVisibility::HitTestInvisible).MaxDesiredWidth(340.f)[ToastBox.ToSharedRef()]
		]
		// 對話框（有開才顯示，擋住底下的操作）
		+ SOverlay::Slot()
		[
			SNew(SBorder)
				.Visibility_Lambda([this]() { return bModalOpen ? EVisibility::Visible : EVisibility::Collapsed; })
				.BorderImage(RoundBrush(0.f))
				.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.55f))
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					ModalHolder.ToSharedRef()
				]
		]
	];
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SSkEdPanel::PanelTimer));
	RebuildInspector();
	Doc->PopNewIssues(true);
}
