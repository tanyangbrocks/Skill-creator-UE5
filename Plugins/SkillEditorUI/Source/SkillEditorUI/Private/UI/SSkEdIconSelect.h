// 圖示彈出選單（原型 openPick／iconSel）：一顆圓形圖示鈕，點開在右側彈出「圖示＋名稱＋副標」的格子選單。
// 欄數：項目 ≤3 取項目數、=4 取 4、其餘 3；每格寬 78。目前值有亮金邊；鎖住的項目變暗、不能選。
// ⚠️ 尚未編譯。
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SComboButton;

struct FSkEdPickItem
{
	FString Value;
	FString Label;
	FString Sub;        // 小字副標（金色）
	FString IconKey;    // 圖示 key（見 SkEdIcons.h）；空＝用文字符號
	FString Glyph;      // 沒有貼圖時的符號（空＝取 Label 第一個字）
	bool bLocked = false;
};

class SSkEdIconSelect : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnPick, const FString& /*Value*/)

	SLATE_BEGIN_ARGS(SSkEdIconSelect) : _Size(26.f), _Ring(0xC9A24A), _Inner(0x3A5AA8), _Outer(0x0F1D4D), _Tip(), _bGlass(false), _NoSub(false) {}
		SLATE_ARGUMENT(TArray<FSkEdPickItem>, Items)
		SLATE_ATTRIBUTE(FString, Current)
		SLATE_ARGUMENT(float, Size)
		SLATE_ARGUMENT(uint32, Ring)
		SLATE_ARGUMENT(uint32, Inner)
		SLATE_ARGUMENT(uint32, Outer)
		SLATE_ARGUMENT(FString, Tip)
		SLATE_ARGUMENT(bool, bGlass)
		SLATE_ARGUMENT(bool, NoSub)          // 選單不顯示副標（原型 subOf 傳空字串）
		SLATE_ATTRIBUTE(FString, DynTip)     // 隨目前值變的提示文字
		SLATE_EVENT(FOnPick, OnPick)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TSharedRef<SWidget> BuildMenu();
	const FSkEdPickItem* ShownItem() const;
	FString TipText;
	bool bNoSub = false;

	TArray<FSkEdPickItem> Items;
	TAttribute<FString> Current;
	uint32 Ring = 0xC9A24A;
	uint32 Inner = 0x3A5AA8;
	uint32 Outer = 0x0F1D4D;
	FOnPick OnPickDelegate;
	TSharedPtr<SComboButton> Combo;
};
