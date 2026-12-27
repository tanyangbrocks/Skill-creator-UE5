#include "UCraftingCardWidget.h"
#include "ItemRegistry.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/SizeBox.h"
#include "SlateBrushHelpers.h"
#include "UGameAssetRegistry.h"
#include "Engine/Texture2D.h"
#include "UObject/Class.h"
#include "UObject/StrongObjectPtr.h"

// 加工選單圖示：先查素材登記表，再退回慣例路徑 /Game/Icons/ICO_{名稱}；結果快取（含「查不到」）。
// 2026-12-27：先前加工卡片只畫黃色純色塊。查法與背包、熱鍵欄相同（那兩處各有一份私有函式）。
static UTexture2D* CraftIconFor(EItemId Id)
{
    static TMap<EItemId, TStrongObjectPtr<UTexture2D>> Cache;
    if (Id == EItemId::None) return nullptr;
    if (const TStrongObjectPtr<UTexture2D>* Hit = Cache.Find(Id)) return Hit->Get();
    UTexture2D* Tex = nullptr;
    if (const UEnum* E = StaticEnum<EItemId>())
    {
        const FString Name = E->GetNameStringByValue((int64)Id);
        if (!Name.IsEmpty() && Name != TEXT("None"))
        {
            if (const UGameAssetRegistry* Reg = UGameAssetRegistry::Get()) Tex = Reg->ResolveItemIcon(FName(*Name));
            if (!Tex) Tex = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Icons/ICO_%s.ICO_%s"), *Name, *Name));
        }
    }
    Cache.Add(Id, TStrongObjectPtr<UTexture2D>(Tex));
    return Tex;
}

static void ApplyCraftIcon(UBorder* B, EItemId Id)
{
    if (!B) return;
    if (UTexture2D* Tex = CraftIconFor(Id))
    {
        FSlateBrush Brush;
        Brush.SetResourceObject(Tex);
        Brush.ImageSize = FVector2D(36.f, 36.f);
        Brush.DrawAs = ESlateBrushDrawType::Image;
        Brush.TintColor = FSlateColor(FLinearColor::White);
        B->SetBrush(Brush);
    }
    else
    {
        B->SetBrush(MakeSolidBrush(FLinearColor(0.85f, 0.75f, 0.15f)));   // 沒有圖示才用黃色佔位
    }
}

void UCraftingCardWidget::Setup(EItemId InItemId, TFunction<void(EItemId)> InOnClicked)
{
    ItemId    = InItemId;
    OnClicked = MoveTemp(InOnClicked);
    ApplyCraftIcon(IconBorder, InItemId);
    UE_LOG(LogTemp, Log, TEXT("[CraftIconDiag] 加工卡片 item=%d 圖示=%s"), (int32)InItemId, CraftIconFor(InItemId) ? TEXT("有") : TEXT("無（黃點佔位）"));
}

void UCraftingCardWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    constexpr float CardS = 40.f;

    USizeBox* SizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
    SizeBox->SetWidthOverride(CardS);
    SizeBox->SetHeightOverride(CardS);
    WidgetTree->RootWidget = SizeBox;

    UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
    Btn->OnClicked.AddDynamic(this, &UCraftingCardWidget::HandleClicked);
    SizeBox->AddChild(Btn);

    IconBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
    IconBorder->SetBrush(MakeSolidBrush(FLinearColor(0.85f, 0.75f, 0.15f)));
    IconBorder->SetPadding(FMargin(2.f));
    Btn->AddChild(IconBorder);
}

bool UCraftingCardWidget::IsUnderMouse() const
{
    if (!GetCachedWidget().IsValid()) return false;
    return IsHovered();
}

void UCraftingCardWidget::HandleClicked()
{
    if (OnClicked) OnClicked(ItemId);
}
