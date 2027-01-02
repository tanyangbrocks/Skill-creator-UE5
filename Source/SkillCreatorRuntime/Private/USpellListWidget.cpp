#include "USpellListWidget.h"
#include "DiagLog.h"
#include "USpellCircleWidget.h"
#include "ASkillCreatorCharacter.h"
#include "USpellCaster.h"
#include "SpellArray.h"
#include "SpellLoadout.h"
#include "SpellGroup.h"
#include "SpellDescriptionGenerator.h"
#include "ElementType.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/SizeBox.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "SlateBrushHelpers.h"
#include "UiStyleAssets.h"
#include "UUiGeoDecoWidget.h"
#include "UUiFxPageWidget.h"
#include "UiButtonFx.h"

static constexpr float GCircleSize    = 260.f;
static constexpr float GCircleSpacing =  22.f;
static constexpr int32 GMaxGroups     =   5;


// A_15：1~5 小槽＝圓角小方框；作用中橘邊
static FButtonStyle DotStyle(bool bActive)
{
    FSlateBrush B; B.DrawAs = ESlateBrushDrawType::RoundedBox;
    B.TintColor = FSlateColor(bActive ? FLinearColor(1.f, 0.55f, 0.30f, 0.30f) : FLinearColor(0.06f, 0.03f, 0.20f, 0.55f));
    B.OutlineSettings.CornerRadii = FVector4(8.f, 8.f, 8.f, 8.f);
    B.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
    B.OutlineSettings.Color = FSlateColor(bActive ? FLinearColor(1.f, 0.68f, 0.40f, 1.f) : FLinearColor(0.82f, 0.45f, 0.78f, 0.7f));   // 未選：低亮紫紅；選中：亮橘（檢查表 A15 #21-25）
    B.OutlineSettings.Width = bActive ? 2.2f : 1.3f;
    FButtonStyle St; St.SetNormal(B); St.SetHovered(B); St.SetPressed(B); St.NormalPadding = FMargin(0.f); St.PressedPadding = FMargin(0.f);
    return St;
}

// A15 技能槽：優先用材質（選中亮橘框＋外暈、未選低亮紫紅邊）；找不到材質退回 DotStyle
static FButtonStyle DotStyleFor(UObject* Outer, bool bActive)
{
    FSlateBrush B;
    if (!UiStyle::EnergyBrush(Outer, FVector2D(44.f, 44.f), bActive ? 7 : 8, B)) { SC_EXIT(RuntimeExit, "DotStyleFor", "UiStyle_EnergyBrush_Outer_FVector2D_44_f_44_f_bActive_7_"); return DotStyle(bActive); }
    FButtonStyle St; St.SetNormal(B); St.SetHovered(B); St.SetPressed(B); St.NormalPadding = FMargin(0.f); St.PressedPadding = FMargin(0.f);
    return St;
}

// ─── 工具 ────────────────────────────────────────────────────────────────────

// 2026-12-27：新技能面板（節點圖）存出來的技能沒有舊式插槽（Slots 為空），FSpellArray::IsValid() 會判定為空，
// 以致儲存後列表不顯示。節點圖技能只要有名稱和圖檔就算「有技能」；能不能施放另外看積木樹。
static bool SpellPresent(const FSpellArray& S)
{
    return S.IsValid() || (!S.Name.IsEmpty() && S.HasGraphDoc());
}
static FString SpellProse(const FSpellArray& S)
{
    if (S.IsValid()) { SC_EXIT(RuntimeExit, "SpellProse", "S_IsValid"); return FSpellDescriptionGenerator::GenerateProse(S); }
    const bool bCastable = S.Blocks.IsValid() && !S.Blocks->IsEmpty();
    return bCastable ? TEXT("節點圖技能") : TEXT("節點圖技能（圖已存，但還不能施放：圖有缺漏，例如缺條件刻印）");
}

ASkillCreatorCharacter* USpellListWidget::GetOwnerCharacter() const
{
    APlayerController* PC = GetOwningPlayer();
    return PC ? Cast<ASkillCreatorCharacter>(PC->GetPawn()) : nullptr;
}

bool USpellListWidget::IsAtLimit(const FSpellLoadout& Loadout) const
{
    return CountActiveNamed(Loadout) >= FSpellLoadout::MaxSlots
        && Loadout.PassiveSpells.Num() >= FSpellLoadout::MaxPassiveSlots;
}

int32 USpellListWidget::CountActiveNamed(const FSpellLoadout& Loadout) const
{
    int32 Count = 0;
    for (int32 i = 0; i < FSpellLoadout::MaxSlots; ++i)
        if (Loadout.Slots.IsValidIndex(i) && SpellPresent(Loadout.Slots[i])) ++Count;
    return Count;
}

// ─── 初始化 ──────────────────────────────────────────────────────────────────

void USpellListWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    BuildLayout();
    UiButtonFx::AttachAll(this);   // 共用按鈕特效（放大、發光、點擊彈跳）
    RefreshSpellList();
}

// ─── BuildLayout ─────────────────────────────────────────────────────────────
// 對應 Godot SpellListUI.cs:62-243 BuildUI()

void USpellListWidget::BuildLayout()
{
    // Root：CanvasPanel（浮動 Tooltip 需要 CanvasPanelSlot 定位）
    RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>();
    WidgetTree->RootWidget = RootCanvas;

    // A_15 程序幾何（v9 #32 背景大橢球、#36~39 四個菱片、#40 星點）；座標＝1586×992 原圖，換成本頁（第二列以下）的比例
    {
        auto PageRect = [](float X, float Y, float W, float H)
        {
            const float X0 = 22.2f, Y0 = 86.3f, PW = 1544.8f, PH = 884.9f;
            return FAnchors((X - X0) / PW, (Y - Y0) / PH, (X + W - X0) / PW, (Y + H - Y0) / PH);
        };
        auto AddGeo = [&](UUiGeoDecoWidget::EKind K, FLinearColor C, float Ph, float Sp, float X, float Y, float W, float H)
        {
            UUiGeoDecoWidget* D = CreateWidget<UUiGeoDecoWidget>(this, UUiGeoDecoWidget::StaticClass());
            if (!D) { SC_EXIT(RuntimeExit, "USpellListWidget::BuildLayout", "D"); return; }
            D->Setup(K, C, Ph, Sp);
            RootCanvas->AddChild(D);
            if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(D->Slot)) { S->SetAnchors(PageRect(X, Y, W, H)); S->SetOffsets(FMargin(0.f)); }
        };
        // GPT「A14／A15 效果數值補訂 v1」：霧（烘好的整頁遮罩）＋整頁幾何／曲面網／星點
        // 第三輪 R3-3：三件紫白絲帶霧取代原本的整頁均勻霧（native 座標，A15 配置見 layout.json components.fog）
        {
            struct FR3Fog { const TCHAR* Key; float X, Y, W, H, Op; };
            const FR3Fog Fogs[] = { { TEXT("A_R3_fog_top_ribbon"), 0.f, 0.f, 1586.f, 220.f, 1.f }, { TEXT("A_R3_fog_bottom_left_ribbon"), 22.f, 550.f, 560.f, 420.f, 1.f }, { TEXT("A_R3_fog_left_ribbon"), 22.f, 0.f, 140.f, 992.f, 1.f } };
            for (const FR3Fog& F : Fogs)
                if (UImage* Fog = UiStyle::TexImage(WidgetTree, F.Key, FVector2D(F.W, F.H)))
                {
                    Fog->SetVisibility(ESlateVisibility::HitTestInvisible); Fog->SetRenderOpacity(F.Op);
                    RootCanvas->AddChild(Fog);
                    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Fog->Slot)) { S->SetAnchors(PageRect(F.X, F.Y, F.W, F.H)); S->SetOffsets(FMargin(0.f)); }
                }
        }
        if (UUiFxPageWidget* Fx = CreateWidget<UUiFxPageWidget>(this, UUiFxPageWidget::StaticClass()))
        {
            Fx->SetupPage(15, FVector4(22.2, 86.3, 1544.8, 884.9));
            RootCanvas->AddChild(Fx);
            if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Fx->Slot)) { S->SetAnchors(PageRect(22.2f, 86.3f, 1544.8f, 884.9f)); S->SetOffsets(FMargin(0.f)); }
        }
        if (UImage* Ink = UiStyle::TexImage(WidgetTree, TEXT("A_v2_A15_bottom_ink"), FVector2D(718.f, 267.f)))   // GPT 更正補件 v2：A15 下緣墨帶（draw_rect 864,724,718,267）
        {
            Ink->SetVisibility(ESlateVisibility::HitTestInvisible);
            RootCanvas->AddChild(Ink);
            if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Ink->Slot))
            {   // 面板全屏後，伸出框外的部分要收進螢幕（保持大小、貼齊右下角）
                FAnchors A = PageRect(864.f, 724.f, 718.f, 267.f);
                if (A.Maximum.X > 1.f) { A.Minimum.X -= A.Maximum.X - 1.f; A.Maximum.X = 1.f; }
                if (A.Maximum.Y > 1.f) { A.Minimum.Y -= A.Maximum.Y - 1.f; A.Maximum.Y = 1.f; }
                S->SetAnchors(A); S->SetOffsets(FMargin(0.f));
            }
        }
        {   // #35 底帶細橘線（左 317 寬），在底帶位置
            UBorder* Ln = WidgetTree->ConstructWidget<UBorder>();
            Ln->SetBrushColor(FLinearColor(1.f, 0.62f, 0.38f, 0.8f)); Ln->SetVisibility(ESlateVisibility::HitTestInvisible);
            RootCanvas->AddChild(Ln);
            if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Ln->Slot)) { S->SetAnchors(FAnchors(0.f, 0.992f, 0.205f, 0.992f)); S->SetOffsets(FMargin(0.f, 0.f, 0.f, 1.5f)); }
        }
    }

    // ── 整體背景 + 主 VBox ────────────────────────────────────────────────────
    // 對應 Godot SpellListUI.cs:64-71 ColorRect bg(0.08,0.08,0.12,0.97) + VBoxContainer
    UBorder* MainBg = WidgetTree->ConstructWidget<UBorder>();
    MainBg->SetBrush(MakeSolidBrush(FLinearColor(0.f, 0.f, 0.f, 0.f)));   // A_15：底色由面板負責
    MainBg->SetPadding(FMargin(0.f));
    RootCanvas->AddChild(MainBg);
    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(MainBg->Slot))
    {
        S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
        S->SetOffsets(FMargin(0.f));
    }

    UVerticalBox* MainVBox = WidgetTree->ConstructWidget<UVerticalBox>();
    MainBg->AddChild(MainVBox);

    // ── 標題列（Header）──────────────────────────────────────────────────────
    // 對應 Godot SpellListUI.cs:73-122 header PanelContainer + HBoxContainer
    UBorder* Header = WidgetTree->ConstructWidget<UBorder>();
    Header->SetBrush(MakeSolidBrush(FLinearColor::FromSRGBColor(FColor(30, 22, 92, 60))));   // A_15：第二列薄帶，近透明
    Header->SetPadding(FMargin(0.f));
    {
        USizeBox* HeaderSize = WidgetTree->ConstructWidget<USizeBox>();
        HeaderSize->SetMinDesiredHeight(58.f);
        HeaderSize->SetContent(Header);
        if (UVerticalBoxSlot* S = MainVBox->AddChildToVerticalBox(HeaderSize))
            S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
    }

    UHorizontalBox* HeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    Header->AddChild(HeaderRow);

    // Spacer 24px
    {
        USizeBox* Sp = WidgetTree->ConstructWidget<USizeBox>();
        Sp->SetWidthOverride(24.f);
        if (UHorizontalBoxSlot* S = HeaderRow->AddChildToHorizontalBox(Sp))
            S->SetVerticalAlignment(VAlign_Center);
    }

    // 標題 "技能創建空間"（Godot SpellListUI.cs:88-92）
    {
        UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>();
        Title->SetText(FText::FromString(TEXT("技能創建空間")));
        FSlateFontInfo F = UiStyle::SerifFont(23, Title->GetFont()); Title->SetFont(F);
        Title->SetColorAndOpacity(FSlateColor(FLinearColor::White));
        // A_15：標題底下是一整件雲紋框（左端圓、下緣橘光、右端小捲，與選中頁籤同一素材 R_tab_capsule_A15_v1）；框與字放同一個容器，字多寡或框大小改了雲紋一起動
        const float FrameH = 85.f, FrameW = 240.f;   // 第三輪 R3-2：開放式雲紋框，資產 480x150 畫成 240x85（含上接線與下緣光暈），固定不縮放
        USizeBox* FrameBox = WidgetTree->ConstructWidget<USizeBox>();
        FrameBox->SetWidthOverride(FrameW); FrameBox->SetHeightOverride(FrameH);
        UOverlay* FrameOv = WidgetTree->ConstructWidget<UOverlay>();
        FrameBox->SetContent(FrameOv);
        if (UImage* Fr = UiStyle::TexImage(WidgetTree, TEXT("A_R3_A15_title_open_frame"), FVector2D(FrameW, FrameH)))
        {
            Fr->SetColorAndOpacity(FLinearColor(1.35f, 1.3f, 1.3f, 1.f)); Fr->SetVisibility(ESlateVisibility::HitTestInvisible);   // 舊框的提亮沿用，示意圖橘光比現在亮
            if (UOverlaySlot* OS = FrameOv->AddChildToOverlay(Fr)) { OS->SetHorizontalAlignment(HAlign_Fill); OS->SetVerticalAlignment(VAlign_Fill); }
        }
        if (UOverlaySlot* OS = FrameOv->AddChildToOverlay(Title)) { OS->SetHorizontalAlignment(HAlign_Center); OS->SetVerticalAlignment(VAlign_Center); }
        if (UHorizontalBoxSlot* S = HeaderRow->AddChildToHorizontalBox(FrameBox))
        {
            S->SetVerticalAlignment(VAlign_Center);
            S->SetPadding(FMargin(0.f, 0.f, 0.f, 14.f));   // 示意圖標題框比現在高約 7 px
        }
    }

    // Spacer 16px
    {
        USizeBox* Sp = WidgetTree->ConstructWidget<USizeBox>();
        Sp->SetWidthOverride(16.f);
        if (UHorizontalBoxSlot* S = HeaderRow->AddChildToHorizontalBox(Sp))
            S->SetVerticalAlignment(VAlign_Center);
    }

    // 技能組圓點（1~5 數字按鈕，Godot SpellListUI.cs:94-111）
    {
        UHorizontalBox* DotBox = WidgetTree->ConstructWidget<UHorizontalBox>();
        GroupDotButtons.SetNum(GMaxGroups);
        for (int32 gi = 0; gi < GMaxGroups; ++gi)
        {
            UButton* Dot = WidgetTree->ConstructWidget<UButton>();
            Dot->SetStyle(DotStyleFor(this, false));

            UTextBlock* Num = WidgetTree->ConstructWidget<UTextBlock>();
            Num->SetText(FText::FromString(FString::FromInt(gi + 1)));
            FSlateFontInfo NF = Num->GetFont(); NF.Size = 13; Num->SetFont(NF);
            Num->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.90f, 0.78f)));
            Dot->AddChild(Num);

            // AddDynamic 是巨集，不能用陣列變數（會把 "GroupHandlers[gi]" 當字面字串導致 assert）
            switch (gi)
            {
            case 0: Dot->OnClicked.AddDynamic(this, &USpellListWidget::OnGroupBtn0Clicked); break;
            case 1: Dot->OnClicked.AddDynamic(this, &USpellListWidget::OnGroupBtn1Clicked); break;
            case 2: Dot->OnClicked.AddDynamic(this, &USpellListWidget::OnGroupBtn2Clicked); break;
            case 3: Dot->OnClicked.AddDynamic(this, &USpellListWidget::OnGroupBtn3Clicked); break;
            case 4: Dot->OnClicked.AddDynamic(this, &USpellListWidget::OnGroupBtn4Clicked); break;
            default: break;
            }

            USizeBox* DotSize = WidgetTree->ConstructWidget<USizeBox>();
            DotSize->SetWidthOverride (44.f);   // 34 + 外暈留邊 5×2（EnergyBrush Inset 5）；示意圖槽比原本大約 1.2 倍
            DotSize->SetHeightOverride(44.f);
            DotSize->SetContent(Dot);

            if (UHorizontalBoxSlot* S = DotBox->AddChildToHorizontalBox(DotSize))
            {
                S->SetPadding(FMargin(0.f));
                S->SetVerticalAlignment(VAlign_Center);
            }
            GroupDotButtons[gi] = Dot;
        }
        if (UHorizontalBoxSlot* S = HeaderRow->AddChildToHorizontalBox(DotBox))
            S->SetVerticalAlignment(VAlign_Center);
    }

    // ExpandFill 彈性空白
    {
        USizeBox* Filler = WidgetTree->ConstructWidget<USizeBox>();
        if (UHorizontalBoxSlot* S = HeaderRow->AddChildToHorizontalBox(Filler))
        {
            S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            S->SetVerticalAlignment(VAlign_Center);
        }
    }

    // 提示文字 "點擊圓球編輯技能　E 關閉"（Godot SpellListUI.cs:115-119）
    {
        UTextBlock* Hint = WidgetTree->ConstructWidget<UTextBlock>();
        Hint->SetText(FText::FromString(TEXT("點擊圓球編輯技能　E 關閉")));
        FSlateFontInfo HF = UiStyle::SerifFont(12, Hint->GetFont()); Hint->SetFont(HF);
        Hint->SetColorAndOpacity(FSlateColor(FLinearColor(0.88f, 0.84f, 0.98f)));
        if (UHorizontalBoxSlot* S = HeaderRow->AddChildToHorizontalBox(Hint))
            S->SetVerticalAlignment(VAlign_Center);
    }

    // Spacer 24px
    {
        USizeBox* Sp = WidgetTree->ConstructWidget<USizeBox>();
        Sp->SetWidthOverride(24.f);
        if (UHorizontalBoxSlot* S = HeaderRow->AddChildToHorizontalBox(Sp))
            S->SetVerticalAlignment(VAlign_Center);
    }

    // ── 圓球捲動區（CircleArea）──────────────────────────────────────────────
    // 對應 Godot SpellListUI.cs:124-163
    {
        UBorder* CircleAreaBg = WidgetTree->ConstructWidget<UBorder>();
        CircleAreaBg->SetBrush(MakeSolidBrush(FLinearColor(0.04f, 0.03f, 0.12f, 0.35f)));
        CircleAreaBg->SetPadding(FMargin(0.f));
        if (UVerticalBoxSlot* S = MainVBox->AddChildToVerticalBox(CircleAreaBg))
        {
            S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            S->SetVerticalAlignment(VAlign_Fill);
        }

        // Overlay 把 ScrollBox 垂直置中（對應 Godot inner VBox + ExpandFill 上下）
        UOverlay* CenterOverlay = WidgetTree->ConstructWidget<UOverlay>();
        if (UBorderSlot* BS = Cast<UBorderSlot>(CircleAreaBg->AddChild(CenterOverlay)))
        {
            BS->SetHorizontalAlignment(HAlign_Fill);
            BS->SetVerticalAlignment(VAlign_Fill);
        }

        // ScrollBox 水平捲動，高度鎖定 CircleSize+44
        UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
        Scroll->SetOrientation(EOrientation::Orient_Horizontal);
        Scroll->SetScrollBarVisibility(ESlateVisibility::Collapsed);

        USizeBox* ScrollSize = WidgetTree->ConstructWidget<USizeBox>();
        ScrollSize->SetMinDesiredHeight(GCircleSize + 44.f);
        ScrollSize->SetContent(Scroll);

        if (UOverlaySlot* OS = CenterOverlay->AddChildToOverlay(ScrollSize))
        {
            OS->SetHorizontalAlignment(HAlign_Fill);
            OS->SetVerticalAlignment(VAlign_Center);
        }

        // CircleRow（RebuildCircles 每次清空再填）
        CircleRow = WidgetTree->ConstructWidget<UHorizontalBox>();
        if (UScrollBoxSlot* SBS = Cast<UScrollBoxSlot>(Scroll->AddChild(CircleRow)))
            SBS->SetPadding(FMargin(28.f, 0.f, 28.f, 0.f));
    }

    // ── 底部欄（Footer）──────────────────────────────────────────────────────
    // 對應 Godot SpellListUI.cs:166-200
    {
        UBorder* Footer = WidgetTree->ConstructWidget<UBorder>();
        Footer->SetBrush(MakeSolidBrush(FLinearColor::FromSRGBColor(FColor(30, 22, 92, 60))));
        Footer->SetPadding(FMargin(0.f));

        USizeBox* FooterSize = WidgetTree->ConstructWidget<USizeBox>();
        FooterSize->SetMinDesiredHeight(38.f);
        FooterSize->SetContent(Footer);
        if (UVerticalBoxSlot* S = MainVBox->AddChildToVerticalBox(FooterSize))
            S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));

        UHorizontalBox* FootRow = WidgetTree->ConstructWidget<UHorizontalBox>();
        Footer->AddChild(FootRow);

        // Spacer 24px
        {
            USizeBox* Sp = WidgetTree->ConstructWidget<USizeBox>();
            Sp->SetWidthOverride(24.f);
            if (UHorizontalBoxSlot* S = FootRow->AddChildToHorizontalBox(Sp))
                S->SetVerticalAlignment(VAlign_Center);
        }

        // "主動上限 N　被動上限 M"（Godot SpellListUI.cs:181-188）
        {
            UTextBlock* CapLbl = WidgetTree->ConstructWidget<UTextBlock>();
            CapLbl->SetText(FText::FromString(
                FString::Printf(TEXT("主動上限 %d　被動上限 %d"),
                                FSpellLoadout::MaxSlots, FSpellLoadout::MaxPassiveSlots)));
            FSlateFontInfo CF = UiStyle::SerifFont(15, CapLbl->GetFont()); CapLbl->SetFont(CF);
            CapLbl->SetColorAndOpacity(FSlateColor(FLinearColor(0.88f, 0.84f, 0.98f)));
            if (UHorizontalBoxSlot* S = FootRow->AddChildToHorizontalBox(CapLbl))
                S->SetVerticalAlignment(VAlign_Center);
        }

        // ExpandFill 彈性空白
        {
            USizeBox* Filler = WidgetTree->ConstructWidget<USizeBox>();
            if (UHorizontalBoxSlot* S = FootRow->AddChildToHorizontalBox(Filler))
            {
                S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
                S->SetVerticalAlignment(VAlign_Center);
            }
        }

        // 暫時訊息 Label（Godot SpellListUI.cs:192-198 _msgLabel，3 秒後消失）
        {
            MsgLabel = WidgetTree->ConstructWidget<UTextBlock>();
            MsgLabel->SetText(FText::GetEmpty());
            FSlateFontInfo MF = MsgLabel->GetFont(); MF.Size = 13; MsgLabel->SetFont(MF);
            MsgLabel->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.85f, 0.3f)));
            MsgLabel->SetVisibility(ESlateVisibility::Hidden);
            if (UHorizontalBoxSlot* S = FootRow->AddChildToHorizontalBox(MsgLabel))
                S->SetVerticalAlignment(VAlign_Center);
        }

        // Spacer 24px
        {
            USizeBox* Sp = WidgetTree->ConstructWidget<USizeBox>();
            Sp->SetWidthOverride(24.f);
            if (UHorizontalBoxSlot* S = FootRow->AddChildToHorizontalBox(Sp))
                S->SetVerticalAlignment(VAlign_Center);
        }
    }

    // ── 浮動 Tooltip（Godot SpellListUI.cs:215-243）────────────────────────────
    // 靠 NativeTick 在 CanvasPanel 內追蹤滑鼠位置
    {
        TooltipPanel = WidgetTree->ConstructWidget<UBorder>();
        TooltipPanel->SetBrush(MakeSolidBrush(FLinearColor(0.08f, 0.06f, 0.20f, 0.96f)));
        TooltipPanel->SetPadding(FMargin(12.f, 8.f));
        TooltipPanel->SetVisibility(ESlateVisibility::Hidden);
        RootCanvas->AddChild(TooltipPanel);
        if (UCanvasPanelSlot* TS = Cast<UCanvasPanelSlot>(TooltipPanel->Slot))
        {
            TS->SetAutoSize(true);
            TS->SetZOrder(20);
            TS->SetPosition(FVector2D(-9999.f, -9999.f));
        }

        TooltipLabel = WidgetTree->ConstructWidget<UTextBlock>();
        TooltipLabel->SetAutoWrapText(true);
        FSlateFontInfo TF = TooltipLabel->GetFont(); TF.Size = 13; TooltipLabel->SetFont(TF);
        TooltipLabel->SetColorAndOpacity(FSlateColor(FLinearColor::White));
        TooltipPanel->AddChild(TooltipLabel);
    }
}

// ─── RebuildCircles ───────────────────────────────────────────────────────────
// 對應 Godot SpellListUI.cs:249-297 RebuildCircles()
// 每次 RefreshSpellList 時全清再重建，只渲染「真的存在」的技能

void USpellListWidget::RebuildCircles()
{
    if (!CircleRow) { SC_EXIT(RuntimeExit, "USpellListWidget::RebuildCircles", "CircleRow"); return; }
    CircleRow->ClearChildren();

    ASkillCreatorCharacter* Char = GetOwnerCharacter();
    if (!Char || !Char->SpellCasterComp) { SC_EXIT(RuntimeExit, "USpellListWidget::RebuildCircles", "Char_Char_SpellCasterComp"); return; }

    const FSpellLoadout& Loadout = Char->SpellCasterComp->SpellGroups.GetActiveLoadout();

    // ── 主動技能圓球（Godot SpellListUI.cs:261-273）──────────────────────────
    for (int32 i = 0; i < FSpellLoadout::MaxSlots; ++i)
    {
        if (!Loadout.Slots.IsValidIndex(i)) { SC_EXIT(RuntimeExit, "USpellListWidget::RebuildCircles", "Loadout_Slots_IsValidIndex_i"); continue; }
        const FSpellArray& Spell = Loadout.Slots[i];
        if (!SpellPresent(Spell)) { SC_EXIT(RuntimeExit, "USpellListWidget::RebuildCircles", "SpellPresent_Spell"); continue; }

        FString Prose   = SpellProse(Spell);
        FString TipText = FString::Printf(TEXT("%s\n\n%s"), *Spell.Name, *Prose);

        USpellCircleWidget* Circle = CreateWidget<USpellCircleWidget>(
            GetOwningPlayer(), USpellCircleWidget::StaticClass());
        if (!Circle) { SC_EXIT(RuntimeExit, "USpellListWidget::RebuildCircles", "Circle"); continue; }

        int32 CapturedIdx = i;
        Circle->SetupSpell(
            Spell.Name, TipText,
            /*bIsPassive=*/false, /*bIsOverLimit=*/false,
            [this, CapturedIdx, WeakCircle = TWeakObjectPtr<USpellCircleWidget>(Circle)]()
            {
                if (USpellCircleWidget* C = WeakCircle.Get()) { LastOrbCenterAbs = FVector2D(C->GetCachedGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f))); bHasOrbCenter = true; }
                OnSlotClicked.ExecuteIfBound(CapturedIdx);
            },
            [this](const FString& T)  { ShowTooltip(T); },
            [this]()                   { HideTooltip();  }
        );

        if (UHorizontalBoxSlot* S = CircleRow->AddChildToHorizontalBox(Circle))
            S->SetPadding(FMargin(0.f, 0.f, GCircleSpacing, 0.f));
    }

    // ── 被動技能圓球（Godot SpellListUI.cs:275-287）──────────────────────────
    // 點擊被動圓球目前只顯示提示訊息（對應 Godot Stage 2 PassiveSpellClicked 未實作完整編輯）
    for (int32 pi = 0; pi < Loadout.PassiveSpells.Num(); ++pi)
    {
        const FSpellArray& Spell = Loadout.PassiveSpells[pi];
        if (!Spell.IsValid()) { SC_EXIT(RuntimeExit, "USpellListWidget::RebuildCircles", "Spell_IsValid"); continue; }

        FString Prose   = FSpellDescriptionGenerator::GenerateProse(Spell);
        FString TipText = FString::Printf(TEXT("%s\n\n%s"), *Spell.Name, *Prose);
        bool bOver = pi >= FSpellLoadout::MaxPassiveSlots;

        USpellCircleWidget* Circle = CreateWidget<USpellCircleWidget>(
            GetOwningPlayer(), USpellCircleWidget::StaticClass());
        if (!Circle) { SC_EXIT(RuntimeExit, "USpellListWidget::RebuildCircles", "Circle"); continue; }

        Circle->SetupSpell(
            Spell.Name, TipText,
            /*bIsPassive=*/true, bOver,
            [this]() { ShowMsg(TEXT("被動技能暫不支援編輯")); },
            [this](const FString& T)  { ShowTooltip(T); },
            [this]()                   { HideTooltip();  }
        );

        if (UHorizontalBoxSlot* S = CircleRow->AddChildToHorizontalBox(Circle))
            S->SetPadding(FMargin(0.f, 0.f, GCircleSpacing, 0.f));
    }

    // ── 「+」新增圓球（Godot SpellListUI.cs:290-296）───────────────────────
    if (!IsAtLimit(Loadout))
    {
        USpellCircleWidget* AddCircle = CreateWidget<USpellCircleWidget>(
            GetOwningPlayer(), USpellCircleWidget::StaticClass());
        if (AddCircle)
        {
            AddCircle->SetupAdd([this, WeakAdd = TWeakObjectPtr<USpellCircleWidget>(AddCircle)]()
            {
                if (USpellCircleWidget* C = WeakAdd.Get()) { LastOrbCenterAbs = FVector2D(C->GetCachedGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f))); bHasOrbCenter = true; }
                OnAddSpellRequested.ExecuteIfBound();
            });
            CircleRow->AddChildToHorizontalBox(AddCircle);
        }
    }
}

// ─── RefreshGroupDots ─────────────────────────────────────────────────────────
// 對應 Godot SpellListUI.cs:48-56 RefreshGroupDots()（Modulate 亮藍 vs 灰）

void USpellListWidget::RefreshGroupDots()
{
    ASkillCreatorCharacter* Char = GetOwnerCharacter();
    int32 Active = Char && Char->SpellCasterComp
                 ? Char->SpellCasterComp->SpellGroups.ActiveGroupIndex : 0;

    for (int32 gi = 0; gi < GMaxGroups; ++gi)
    {
        if (!GroupDotButtons.IsValidIndex(gi) || !GroupDotButtons[gi]) { SC_EXIT(RuntimeExit, "USpellListWidget::RefreshGroupDots", "GroupDotButtons_IsValidIndex_gi_GroupDotButtons_gi"); continue; }
        GroupDotButtons[gi]->SetStyle(DotStyleFor(this, gi == Active));
    }
}

// ─── RefreshSpellList ─────────────────────────────────────────────────────────

void USpellListWidget::RefreshSpellList()
{
    ASkillCreatorCharacter* Char = GetOwnerCharacter();
    if (!Char || !Char->SpellCasterComp) { SC_EXIT(RuntimeExit, "USpellListWidget::RefreshSpellList", "Char_Char_SpellCasterComp"); return; }

    // 更新 CachedSlots（維持 GetCachedSlots() 公開 API 的資料正確性）
    const FSpellGroup&   Group   = Char->SpellCasterComp->SpellGroups;
    const FSpellLoadout& Loadout = Group.GetActiveLoadout();

    CachedSlots.Reset(FSpellLoadout::MaxSlots);
    for (int32 i = 0; i < FSpellLoadout::MaxSlots; ++i)
    {
        FSpellSlotDisplayInfo Info;
        Info.SlotIndex    = i;
        Info.bIsActiveSlot = (i == Loadout.ActiveIndex);
        if (Loadout.Slots.IsValidIndex(i))
        {
            const FSpellArray& S = Loadout.Slots[i];
            Info.bIsEmpty   = !SpellPresent(S);
            Info.bIsPassive = S.IsPassive();
            if (!Info.bIsEmpty)
            {
                Info.SpellName      = S.Name;
                Info.BaseMpCost     = S.BaseMpCost;
                Info.StructuredDesc = FSpellDescriptionGenerator::GenerateStructured(S);
            }
        }
        else { Info.bIsEmpty = true; }
        CachedSlots.Add(MoveTemp(Info));
    }

    RebuildCircles();
    RefreshGroupDots();
}

// ─── Public API ──────────────────────────────────────────────────────────────

int32 USpellListWidget::GetActiveGroupIndex() const
{
    ASkillCreatorCharacter* Char = GetOwnerCharacter();
    return Char && Char->SpellCasterComp
         ? Char->SpellCasterComp->SpellGroups.ActiveGroupIndex : 0;
}

void USpellListWidget::SetActiveGroup(int32 GroupIndex)
{
    ASkillCreatorCharacter* Char = GetOwnerCharacter();
    if (!Char || !Char->SpellCasterComp) { SC_EXIT(RuntimeExit, "USpellListWidget::SetActiveGroup", "Char_Char_SpellCasterComp"); return; }
    Char->SpellCasterComp->SpellGroups.SetActiveGroup(GroupIndex);
    RefreshSpellList();
}

// ─── 5 個組別按鈕 UFUNCTION ──────────────────────────────────────────────────

void USpellListWidget::OnGroupBtn0Clicked() { SetActiveGroup(0); }
void USpellListWidget::OnGroupBtn1Clicked() { SetActiveGroup(1); }
void USpellListWidget::OnGroupBtn2Clicked() { SetActiveGroup(2); }
void USpellListWidget::OnGroupBtn3Clicked() { SetActiveGroup(3); }
void USpellListWidget::OnGroupBtn4Clicked() { SetActiveGroup(4); }

// ─── Tooltip ─────────────────────────────────────────────────────────────────

void USpellListWidget::ShowTooltip(const FString& Text)
{
    if (!TooltipPanel || !TooltipLabel) { SC_EXIT(RuntimeExit, "USpellListWidget::ShowTooltip", "TooltipPanel_TooltipLabel"); return; }
    TooltipLabel->SetText(FText::FromString(Text));
    TooltipPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void USpellListWidget::HideTooltip()
{
    if (TooltipPanel) TooltipPanel->SetVisibility(ESlateVisibility::Hidden);
}

// ─── ShowMsg ─────────────────────────────────────────────────────────────────
// 對應 Godot SpellListUI.cs:334-339 ShowMsg()（底部欄暫時訊息，3 秒後消失）

void USpellListWidget::ShowMsg(const FString& Msg)
{
    if (!MsgLabel) { SC_EXIT(RuntimeExit, "USpellListWidget::ShowMsg", "MsgLabel"); return; }
    MsgLabel->SetText(FText::FromString(Msg));
    MsgLabel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    MsgTimer = 3.f;
}

// ─── NativeTick ──────────────────────────────────────────────────────────────
// Tooltip 位置跟滑鼠（對應 Godot SpellListUI.cs:341-358 _Process）
// 訊息計時器倒數

void USpellListWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    // Tooltip 跟隨滑鼠
    if (TooltipPanel && TooltipPanel->GetVisibility() == ESlateVisibility::HitTestInvisible)
    {
        if (APlayerController* PC = GetOwningPlayer())
        {
            float MX, MY;
            PC->GetMousePosition(MX, MY);
            if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(TooltipPanel->Slot))
                S->SetPosition(FVector2D(MX, MY) + FVector2D(14.f, 14.f));
        }
    }

    // 訊息倒數（對應 Godot SpellListUI.cs:342-348）
    if (MsgTimer > 0.f)
    {
        MsgTimer -= InDeltaTime;
        if (MsgTimer <= 0.f && MsgLabel)
            MsgLabel->SetVisibility(ESlateVisibility::Hidden);
    }
}
