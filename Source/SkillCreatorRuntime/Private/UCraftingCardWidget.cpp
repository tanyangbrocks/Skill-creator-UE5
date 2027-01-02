#include "UCraftingCardWidget.h"
#include "ItemRegistry.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/SizeBox.h"
#include "SlateBrushHelpers.h"
#include "UGameAssetRegistry.h"
#include "Engine/Texture2D.h"
#include "UObject/Class.h"
#include "UObject/StrongObjectPtr.h"
#include "DiagLog.h"

// 加工選單圖示：先查素材登記表，再退回慣例路徑 /Game/Icons/ICO_{名稱}；結果快取（含「查不到」）。
// 2026-12-27：先前加工卡片只畫黃色純色塊。查法與背包、熱鍵欄相同（那兩處各有一份私有函式）。
static UTexture2D* CraftIconFor(EItemId Id)
{
    static TMap<EItemId, TStrongObjectPtr<UTexture2D>> Cache;
    if (Id == EItemId::None) { SC_DECISION_CHANGE(UiExit, "CraftIconFor", false, "Id_EItemId_None", TEXT("")); return nullptr; }
    if (const TStrongObjectPtr<UTexture2D>* Hit = Cache.Find(Id)) { SC_DECISION_CHANGE(UiExit, "CraftIconFor", false, "const_TStrongObjectPtr_UTexture2D_Hit_Cache_Find_Id", TEXT("")); return Hit->Get(); }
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

static void ApplyCraftIcon(UImage* Img, EItemId Id)
{
    if (!Img) { SC_DECISION_CHANGE(UiExit, "ApplyCraftIcon", false, "Img", TEXT("")); return; }
    FSlateBrush Brush;
    if (UTexture2D* Tex = CraftIconFor(Id))
    {
        Brush.SetResourceObject(Tex);
        Brush.ImageSize = FVector2D(32.f, 32.f);
        Brush.DrawAs = ESlateBrushDrawType::Image;
        Brush.TintColor = FSlateColor(FLinearColor::White);
    }
    else
    {
        Brush = MakeSolidBrush(FLinearColor(0.85f, 0.75f, 0.15f));   // 沒有圖示才用黃色佔位
    }
    Img->SetBrush(Brush);
}

void UCraftingCardWidget::Setup(EItemId InItemId, TFunction<void(EItemId)> InOnClicked)
{
    ItemId    = InItemId;
    OnClicked = MoveTemp(InOnClicked);
    ApplyCraftIcon(IconImage, InItemId);
    SC_DIAG(CraftIconDiag, Info, TEXT("加工卡片 item=%d 圖示=%s"), (int32)InItemId, CraftIconFor(InItemId) ? TEXT("有") : TEXT("無（黃點佔位）"));
}

void UCraftingCardWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    constexpr float CardS = 40.f;

    USizeBox* SizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
    SizeBox->SetWidthOverride(CardS);
    SizeBox->SetHeightOverride(CardS);
    WidgetTree->RootWidget = SizeBox;

    // 2026-12-27：原本「按鈕裡放一個 Border 當圖示」，加工列表裡只看到一堆咖啡色點（同一個物品在背包和熱鍵欄圖示都正常）。
    // 改成：按鈕自己畫深色底（滑過變亮），裡面放一個 Image 顯示圖示；按鈕樣式明確指定，不吃預設樣式。
    UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
    FButtonStyle Style;
    Style.SetNormal(MakeSolidBrush(FLinearColor(0.10f, 0.12f, 0.16f, 0.95f)));
    Style.SetHovered(MakeSolidBrush(FLinearColor(0.22f, 0.26f, 0.34f, 0.95f)));
    Style.SetPressed(MakeSolidBrush(FLinearColor(0.32f, 0.36f, 0.46f, 0.95f)));
    Style.SetNormalPadding(FMargin(0.f));
    Style.SetPressedPadding(FMargin(0.f));
    Btn->SetStyle(Style);
    Btn->OnClicked.AddDynamic(this, &UCraftingCardWidget::HandleClicked);
    SizeBox->AddChild(Btn);

    IconImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
    IconImage->SetDesiredSizeOverride(FVector2D(32.f, 32.f));
    Btn->AddChild(IconImage);
    if (UPanelSlot* S = IconImage->Slot) { if (UButtonSlot* BS = Cast<UButtonSlot>(S)) { BS->SetPadding(FMargin(4.f)); BS->SetHorizontalAlignment(HAlign_Center); BS->SetVerticalAlignment(VAlign_Center); } }
}

bool UCraftingCardWidget::IsUnderMouse() const
{
    if (!GetCachedWidget().IsValid()) { SC_DECISION_CHANGE(UiExit, "UCraftingCardWidget::IsUnderMouse", false, "GetCachedWidget_IsValid", TEXT("")); return false; }
    return IsHovered();
}

void UCraftingCardWidget::HandleClicked()
{
    if (OnClicked) OnClicked(ItemId);
}
