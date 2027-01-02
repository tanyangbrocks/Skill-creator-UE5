#include "UCraftingPanelWidget.h"
#include "DiagLog.h"
#include "UQuestSubsystem.h"
#include "UCraftingCardWidget.h"
#include "UInventoryComponent.h"
#include "RecipeRegistry.h"
#include "ItemRegistry.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "SlateBrushHelpers.h"
#include "UiStyleAssets.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/ScaleBox.h"
#include "Components/OverlaySlot.h"

void UCraftingPanelWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    // Shift 展開的完整加工面板：可捲動圖卡列表，預設 Collapsed，由 ASkillCreatorHUD::ToggleCraftingPanel 控制。
    // 位置在提示圖卡（x=10, 44px 寬）右側（x=60），垂直置中。
    // GPT 左側面板框（leftpanel_frame 1049×1499）顯示 340×486；孔洞（來源 110,142–803,1206）換算後 = 內容區 224×345，距框左上 (35.6,46)
    constexpr float FrameW = 340.f, FrameH = 486.f;
    constexpr float PanelW = 224.f, PanelH = 345.f;
    constexpr float FrameX = 30.f, FrameY = -243.f;
    constexpr float HoleX = 35.6f, HoleY = 46.f;

    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
    WidgetTree->RootWidget = Root;

    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("CraftPanel"));
    Panel->SetBrush(MakeSolidBrush(FLinearColor(0.05f, 0.08f, 0.06f, 0.85f)));
    Panel->SetPadding(FMargin(6.f));
    Root->AddChild(Panel);
    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Panel->Slot))
    {
        S->SetAnchors(FAnchors(0.f, 0.5f, 0.f, 0.5f));
        S->SetPosition(FVector2D(FrameX + HoleX, FrameY + HoleY));
        S->SetSize(FVector2D(PanelW, PanelH));
        S->SetAlignment(FVector2D::ZeroVector);
    }

    UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
    // 外框是面板的子元件（疊在捲動內容上方、不擋點擊）：面板被版面重排、滑入滑出時框一起動。
    // 外擴量由 scripts/ui-proc/measure_frame_fit.py 量出：框圖 1049×1499、洞孔 (111,141)-(912,1347)，顯示縮放 340/1049 → 左 36、上 46、右 44、下 49
    UOverlay* PanelOv = WidgetTree->ConstructWidget<UOverlay>();
    if (UOverlaySlot* SS = PanelOv->AddChildToOverlay(Scroll)) { SS->SetHorizontalAlignment(HAlign_Fill); SS->SetVerticalAlignment(VAlign_Fill); }
    if (UImage* Frame = UiStyle::TexImage(WidgetTree, TEXT("B_leftpanel_frame_v1"), FVector2D(FrameW, FrameH)))
    {
        Frame->SetVisibility(ESlateVisibility::HitTestInvisible);
        // 九宮格：框圖是 1049×1499 直式，面板被版面重排成橫式時整張拉伸會變形（2027-01-01 使用者截圖）。
        // 可拉伸邊界由 scripts/ui-proc/find_nineslice.py 量（容差 6：左 136 上 169 右 164 下 161 px），
        // 四個角與邊緣花紋維持原比例，只拉中間；外面包 UScaleBox 0.324 讓角落以顯示尺寸 340/1049 畫（九宮格邊界以貼圖實際像素計）
        {
            FSlateBrush B = Frame->GetBrush();
            B.DrawAs = ESlateBrushDrawType::Box;
            B.Margin = FMargin(136.f / 1049.f, 169.f / 1499.f, 164.f / 1049.f, 161.f / 1499.f);
            Frame->SetBrush(B);
        }
        UScaleBox* FrameScale = WidgetTree->ConstructWidget<UScaleBox>();
        FrameScale->SetStretch(EStretch::UserSpecified);
        FrameScale->SetUserSpecifiedScale(340.f / 1049.f);
        FrameScale->SetContent(Frame);
        if (UOverlaySlot* FS = PanelOv->AddChildToOverlay(FrameScale))
        { FS->SetHorizontalAlignment(HAlign_Fill); FS->SetVerticalAlignment(VAlign_Fill); FS->SetPadding(FMargin(-36.f - 6.f, -46.f - 6.f, -44.f - 6.f, -49.f - 6.f)); }
    }
    Panel->AddChild(PanelOv);

    Grid = WidgetTree->ConstructWidget<UWrapBox>(UWrapBox::StaticClass());
    Grid->SetExplicitWrapSize(true);
    Grid->SetWrapSize(PanelW - 12.f);
    Scroll->AddChild(Grid);

    TooltipPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("CraftTooltip"));
    TooltipPanel->SetBrush(MakeSolidBrush(FLinearColor(0.05f, 0.05f, 0.12f, 0.95f)));
    TooltipPanel->SetPadding(FMargin(8.f, 4.f));
    TooltipPanel->SetVisibility(ESlateVisibility::Hidden);
    Root->AddChild(TooltipPanel);

    TooltipText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    {
        FSlateFontInfo F = TooltipText->GetFont(); F.Size = 11; TooltipText->SetFont(F);
    }
    TooltipText->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.92f, 0.75f)));
    TooltipPanel->AddChild(TooltipText);
}

// 蒐集「可用素材池」= 玩家 Inventory.Slots + （若有寶箱）寶箱 Inventory.Slots，依 ItemId 加總
static void AccumulatePool(const UInventoryComponent* Inv, TMap<EItemId, int32>& Pool)
{
    if (!Inv) { SC_EXIT(RuntimeExit, "AccumulatePool", "Inv"); return; }
    for (const FItemStack& S : Inv->Slots)
        if (!S.IsEmpty())
            Pool.FindOrAdd(S.ItemId) += S.Count;
}

void UCraftingPanelWidget::RefreshCraftable(UInventoryComponent* InPlayerInv, UInventoryComponent* InChestInv, uint8 StationMask)
{
    PlayerInv = InPlayerInv;
    ChestInv  = InChestInv;
    LastStationMask = StationMask;

    TMap<EItemId, int32> Pool;
    AccumulatePool(InPlayerInv, Pool);
    AccumulatePool(InChestInv, Pool);

    TArray<EItemId> Craftable;
    CraftIndex.Reset();
    const TArray<FRecipeEntry>& All = FRecipeRegistry::GetAll();
    for (int32 ri = 0; ri < All.Num(); ++ri)
    {
        const FRecipeEntry& Recipe = All[ri];
        if (CraftIndex.Contains(Recipe.Output)) { SC_EXIT(RuntimeExit, "UCraftingPanelWidget::RefreshCraftable", "CraftIndex_Contains_Recipe_Output"); continue; }
        if (Recipe.Stations & ~StationMask) { SC_EXIT(RuntimeExit, "UCraftingPanelWidget::RefreshCraftable", "Recipe_Stations_StationMask"); continue; }
        bool bCanCraft = true;
        for (const FRecipeInput& In : Recipe.Inputs)
        {
            const int32* Have = Pool.Find(In.ItemId);
            if (!Have || *Have < In.Count) { SC_EXIT(RuntimeExit, "UCraftingPanelWidget::RefreshCraftable", "Have_Have_In_Count"); bCanCraft = false; break; }
        }
        if (bCanCraft) { Craftable.Add(Recipe.Output); CraftIndex.Add(Recipe.Output, ri); }
    }

    // 只在清單真的變動時才重建 widget tree（避免每幀 ClearChildren，
    // 同本次稽核發現的 RebuildList 同類問題教訓）
    if (Craftable != CachedCraftable)
    {
        CachedCraftable = Craftable;
        RebuildCards(Craftable);
    }
}

void UCraftingPanelWidget::RebuildCards(const TArray<EItemId>& Craftable)
{
    if (!Grid) { SC_EXIT(RuntimeExit, "UCraftingPanelWidget::RebuildCards", "Grid"); return; }
    Grid->ClearChildren();
    Cards.Reset();

    for (EItemId Id : Craftable)
    {
        UCraftingCardWidget* Card = CreateWidget<UCraftingCardWidget>(this);
        Card->Setup(Id, [this](EItemId Output) { OnCardClicked(Output); });
        if (UWrapBoxSlot* S = Grid->AddChildToWrapBox(Card))
            S->SetPadding(FMargin(2.f));
        Cards.Add(Card);
    }
}

void UCraftingPanelWidget::OnCardClicked(EItemId Output)
{
    const int32* Ri = CraftIndex.Find(Output);
    if (!Ri || !FRecipeRegistry::GetAll().IsValidIndex(*Ri)) { SC_EXIT(RuntimeExit, "UCraftingPanelWidget::OnCardClicked", "Ri_FRecipeRegistry_GetAll_IsValidIndex_Ri"); return; }
    const FRecipeEntry* Recipe = &FRecipeRegistry::GetAll()[*Ri];

    UInventoryComponent* P = PlayerInv.Get();
    if (!P) { SC_EXIT(RuntimeExit, "UCraftingPanelWidget::OnCardClicked", "P"); return; }

    for (const FRecipeInput& In : Recipe->Inputs)
        ConsumeFromPools(In.ItemId, In.Count);

    P->TryAdd(Recipe->Output, Recipe->OutputCount);
    if (UQuestSubsystem* QS = UQuestSubsystem::Get(this)) QS->NotifyCraft(Recipe->Output, Recipe->OutputCount);   // 任務：合成事件

    // 觸發即時重算（玩家手上消耗品數量已變，下一次 RefreshCraftable 自然會用新池子重算；
    // 這裡先用目前快取的 Inv 立即重算一次，避免畫面要等下一個 Tick 才更新）
    RefreshCraftable(PlayerInv.Get(), ChestInv.Get(), LastStationMask);
}

void UCraftingPanelWidget::ConsumeFromPools(EItemId Id, int32 Count)
{
    // 規格：「優先消耗玩家身上的素材」，數量不足的差額再從寶箱補
    UInventoryComponent* P = PlayerInv.Get();
    UInventoryComponent* C = ChestInv.Get();
    int32 Remaining = Count;

    if (P)
    {
        for (int32 i = 0; i < P->Slots.Num() && Remaining > 0; ++i)
        {
            if (P->Slots[i].ItemId != Id || P->Slots[i].IsEmpty()) { SC_EXIT(RuntimeExit, "UCraftingPanelWidget::ConsumeFromPools", "P_Slots_i_ItemId_Id_P_Slots_i_IsEmpty"); continue; }
            const int32 Take = FMath::Min(Remaining, P->Slots[i].Count);
            P->Consume(i, Take);
            Remaining -= Take;
        }
    }
    if (C)
    {
        for (int32 i = 0; i < C->Slots.Num() && Remaining > 0; ++i)
        {
            if (C->Slots[i].ItemId != Id || C->Slots[i].IsEmpty()) { SC_EXIT(RuntimeExit, "UCraftingPanelWidget::ConsumeFromPools", "C_Slots_i_ItemId_Id_C_Slots_i_IsEmpty"); continue; }
            const int32 Take = FMath::Min(Remaining, C->Slots[i].Count);
            C->Consume(i, Take);
            Remaining -= Take;
        }
    }
}

void UCraftingPanelWidget::NativeTick(const FGeometry& Geo, float Delta)
{
    Super::NativeTick(Geo, Delta);

    // Hover tooltip（名稱＋所需素材清單）
    for (const TObjectPtr<UCraftingCardWidget>& Card : Cards)
    {
        if (Card && Card->IsUnderMouse())
        {
            const EItemId Id = Card->GetItemId();
            FString Text = FItemRegistry::Get(Id).DisplayName.ToString();
            if (const int32* Ri = CraftIndex.Find(Id))
                if (FRecipeRegistry::GetAll().IsValidIndex(*Ri))
                {
                    Text += TEXT("\n需要：");
                    for (const FRecipeInput& In : FRecipeRegistry::GetAll()[*Ri].Inputs)
                        Text += FString::Printf(TEXT(" %s×%d"), *FItemRegistry::Get(In.ItemId).DisplayName.ToString(), In.Count);
                }
            if (TooltipText) TooltipText->SetText(FText::FromString(Text));
            if (TooltipPanel)
            {
                TooltipPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
                if (APlayerController* PC = GetOwningPlayer())
                {
                    float MX, MY; PC->GetMousePosition(MX, MY);
                    if (UCanvasPanelSlot* TS = Cast<UCanvasPanelSlot>(TooltipPanel->Slot))
                        TS->SetPosition(FVector2D(MX + 14.f, MY + 14.f));
                }
            }
            SC_EXIT(RuntimeExit, "UCraftingPanelWidget::NativeTick", "Card_Card_IsUnderMouse");
            return;
        }
    }
    if (TooltipPanel) TooltipPanel->SetVisibility(ESlateVisibility::Hidden);
}
