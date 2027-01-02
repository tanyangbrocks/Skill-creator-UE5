#include "UPlayerPanelWidget.h"
#include "DiagLog.h"
#include "UiAnimator.h"
#include "UStatsWidget.h"
#include "UEmotionWidget.h"
#include "USpellListWidget.h"
#include "UOccupationWidget.h"
#include "UInnerWorldWidget.h"
#include "UGuideWidget.h"
#include "UCompendiumWidget.h"
#include "UPlayerSettingsWidget.h"
#include "CharacterStats.h"
#include "UEquipmentComponent.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/Spacer.h"
#include "Components/SizeBox.h"
#include "Blueprint/WidgetTree.h"
#include "UiStyleAssets.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Components/Image.h"
#include "Blueprint/UserWidget.h"
#include "UUiGeoDecoWidget.h"
#include "UUiFxPageWidget.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "UStyleAMinorTransitionWidget.h"
#include "UiButtonFx.h"

// ── 色彩常數 ─────────────────────────────────────────────────────────────────
static const FLinearColor kPanelBg      = FLinearColor::FromSRGBColor(FColor(9, 8, 36, 247));   // A_14：深靛藍黑（sRGB 指定）
static const FLinearColor kHeaderBg     { 0.06f, 0.04f, 0.17f, 0.35f };   // A_15：分頁列近乎透明，只靠選中分頁的橘框
static const FLinearColor kTabActive    { 1.00f, 0.84f, 0.66f, 1.00f };
static const FLinearColor kTabInactive  { 0.72f, 0.68f, 0.88f, 1.00f };
static const FLinearColor kUnderlineOn  { 1.00f, 0.60f, 0.32f, 0.95f };   // 選中頁籤：底緣橘色光線（v9 A14／A15 皆無膠囊框）
static const FLinearColor kUnderlineOff { 0.00f, 0.00f, 0.00f, 0.00f };
static const FLinearColor kCircleBg     { 0.20f, 0.14f, 0.40f, 1.00f };
static const FLinearColor kDivider      { 0.95f, 0.55f, 0.35f, 0.70f };
static const FLinearColor kContentBg    = FLinearColor::FromSRGBColor(FColor(26, 22, 84, 204));   // A_14 中央靛藍（量測：示意圖中央約 24,20,75）
static const FLinearColor kContentBgA15 = FLinearColor::FromSRGBColor(FColor(0, 0, 50, 255));   // A_15 中央較暗（量測：示意圖約 12,12,64；霧層另加約 +15）

// ── NativeOnInitialized ────────────────────────────────────────────────────

void UPlayerPanelWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    BuildLayout();
    UiButtonFx::AttachAll(this);   // 共用按鈕特效（放大、發光、點擊彈跳）
    CreateSubWidgets();
    int32 StartPage = 0;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PanelPage="), StartPage) && StartPage >= 0 && StartPage <= 3)   // 截圖／測試用：直接開某一頁
        SwitchPage(static_cast<EPage>(StartPage));
    else
        SwitchPage(EPage::Stats);
}

// ── 建構 ────────────────────────────────────────────────────────────────────

void UPlayerPanelWidget::BuildLayout()
{
    // 面板範圍（佔視窗的比例）只在這一處定義；底板、霧、裝飾、外框全部由它換算，要改大小或全屏只改這四個值（使用者 2026-12-31：全屏）
    static constexpr float PanelL = 0.f, PanelT = 0.f, PanelR = 1.f, PanelB = 1.f;
    // Root canvas（由 ASkillCreatorHUD::BeginPlay 透過 SetAnchorsInViewport 撐滿視窗）
    auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
    WidgetTree->RootWidget = Root;

    // 整體背景 Border（佔滿 canvas，留 2% 邊距）
    auto* BG = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
    {   // A_14：深藍黑底、圓角、外圍一圈細橘邊
        FSlateBrush B; B.DrawAs = ESlateBrushDrawType::RoundedBox; B.TintColor = FSlateColor(FLinearColor(kPanelBg.R, kPanelBg.G, kPanelBg.B, 1.f));   // 不透明（雲端：完全遮住遊戲畫面）
        B.OutlineSettings.CornerRadii = FVector4(26.f, 26.f, 26.f, 26.f);
        B.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        B.OutlineSettings.Color = FSlateColor(FLinearColor(1.f, 0.62f, 0.4f, 0.6f)); B.OutlineSettings.Width = 1.5f;
        BG->SetBrush(B);
    }
    BG->SetPadding(FMargin(0.f));
    {
        auto* CSlot = Cast<UCanvasPanelSlot>(Root->AddChild(BG));
        CSlot->SetAnchors(FAnchors(PanelL, PanelT, PanelR, PanelB));
        CSlot->SetOffsets(FMargin(0.f));
        CSlot->SetAlignment(FVector2D::ZeroVector);
    }

    // A 風格裝飾（GPT A_14 示意圖）：薄霧、左下／右下水墨雲、飄散幾何；全部不擋點擊，畫在內容之上
    {
        auto AddDeco = [&](UWidget* W, FAnchors A, FVector2D Pos, FVector2D Size, FVector2D Align)
        {
            if (!W) { SC_EXIT(RuntimeExit, "UPlayerPanelWidget::BuildLayout", "W"); return; }
            W->SetVisibility(ESlateVisibility::HitTestInvisible);
            if (auto* S = Cast<UCanvasPanelSlot>(Root->AddChild(W)))
            { S->SetAnchors(A); S->SetPosition(Pos); S->SetSize(Size); S->SetAlignment(Align); S->SetZOrder(2); }
        };
        // 流動霧（A_mist_v1／v2 上下兩條）已拿掉：第三輪三件絲帶霧取代，示意圖沒有整條厚霧（2026-12-31 並排比對，下緣一團厚霧）
        // GPT A12／A13／A14 上緣細雲絲（各一條獨立素材，不重複、不鏡射；2172×272 取樣比 ≈ 8:1）
        {   // 頂帶右上粗筆：位置依 GPT 補訂 v1 的 draw_rect（A14：x990 y-18 w480 h118，alpha .9，不轉不流動）
            if (UImage* Wp = UiStyle::TexImage(WidgetTree, TEXT("A_wisp_right_v1"), FVector2D(760.f, 95.f)))
            {
                auto MX = [](float v) { return PanelL + (v - 22.2f) / 1544.8f * (PanelR - PanelL); };
                auto MY = [](float v) { return PanelT + (v - 16.9f) / 954.3f * (PanelB - PanelT); };
                Wp->SetVisibility(ESlateVisibility::HitTestInvisible);
                Wp->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.9f));
                Root->AddChild(Wp); NonStatsGeo.Add(Wp);   // bind-ok: T 面板整頁裝飾，錨點用面板座標比例換算，面板本身不被 HUD 版面重排；背景層不需跟隨元件
                if (auto* WS = Cast<UCanvasPanelSlot>(Wp->Slot)) { WS->SetAnchors(FAnchors(MX(990.f), MY(-18.f), MX(1470.f), MY(100.f))); WS->SetOffsets(FMargin(0.f)); WS->SetZOrder(2); }
            }
        }
        AddDeco(UiStyle::TexImage(WidgetTree, TEXT("A_wisp_mid_v1"), FVector2D(900.f, 112.f)), FAnchors((PanelL + PanelR) * 0.5f, PanelB, (PanelL + PanelR) * 0.5f, PanelB), FVector2D(0.f, -6.f), FVector2D(900.f, 112.f), FVector2D(0.5f, 1.f));
        { UImage* LC = UiStyle::RuyiLayer(WidgetTree, this, TEXT("A_corner_left_3_v1"), FVector2D(380.f, 190.f), 0.9f, 0.8f); AddDeco(LC, FAnchors(PanelL, PanelB, PanelL, PanelB), FVector2D(0.f, 24.f), FVector2D(380.f, 190.f), FVector2D(0.f, 1.f)); if (LC) Page0Geo.Add(LC); }
        // GPT「A14／A15 依原圖更正補件 v2」：下緣墨帶（A14 版）、A14 頂筆、薄紫外框；draw_rect 見 layout.json（1586×992 原圖座標）
        {
            auto MX = [](float v) { return PanelL + (v - 22.2f) / 1544.8f * (PanelR - PanelL); };
            auto MY = [](float v) { return PanelT + (v - 16.9f) / 954.3f * (PanelB - PanelT); };
            auto Put = [&](const TCHAR* Key, float X, float Y, float W, float H, int32 Z, bool bPage0)
            {
                UImage* Im = UiStyle::TexImage(WidgetTree, Key, FVector2D(W, H));
                if (!Im) { SC_EXIT(RuntimeExit, "UPlayerPanelWidget::BuildLayout", "Im"); return; }
                Im->SetVisibility(ESlateVisibility::HitTestInvisible);
                Root->AddChild(Im); if (bPage0) Page0Geo.Add(Im);   // bind-ok: T 面板整頁裝飾，錨點用面板座標比例換算，面板本身不被 HUD 版面重排；背景層不需跟隨元件
                if (auto* S = Cast<UCanvasPanelSlot>(Im->Slot))
                {   // 全屏後面板邊緣就是螢幕邊緣：示意圖裡伸出框外的墨帶要整塊收進螢幕內（保持大小、貼齊邊），不被切掉（使用者 2026-12-31：底部雲紋跑版）
                    float L = MX(X), T = MY(Y), R = MX(X + W), B = MY(Y + H);
                    if (R > PanelR) { L -= R - PanelR; R = PanelR; }
                    if (B > PanelB) { T -= B - PanelB; B = PanelB; }
                    if (L < PanelL) { R += PanelL - L; L = PanelL; }
                    if (T < PanelT) { B += PanelT - T; T = PanelT; }
                    S->SetAnchors(FAnchors(L, T, R, B)); S->SetOffsets(FMargin(0.f)); S->SetZOrder(Z);
                }
            };
            Put(TEXT("A_v2_A14_bottom_ink"), 864.f, 724.f, 718.f, 267.f, 2, true);
            Put(TEXT("A_v2_A14_top_ink"), 759.f, -16.f, 652.f, 157.f, 2, true);
            if (UTexture2D* Edge = UiStyle::Tex(TEXT("A_v2_panel_edge")))
            {
                UImage* E = WidgetTree->ConstructWidget<UImage>();
                FSlateBrush B; B.DrawAs = ESlateBrushDrawType::Box; B.ImageSize = FVector2D(1552.f, 962.f);
                B.Margin = FMargin(40.f / 1552.f, 40.f / 962.f, 40.f / 1552.f, 40.f / 962.f); B.SetResourceObject(Edge);
                E->SetBrush(B); E->SetVisibility(ESlateVisibility::HitTestInvisible);
                Root->AddChild(E);   // bind-ok: T 面板整頁裝飾，錨點用面板座標比例換算，面板本身不被 HUD 版面重排；背景層不需跟隨元件
                if (auto* S = Cast<UCanvasPanelSlot>(E->Slot)) { S->SetAnchors(FAnchors(MX(19.f), MY(13.f), MX(19.f + 1552.f), MY(13.f + 962.f))); S->SetOffsets(FMargin(0.f)); S->SetZOrder(3); }
            }
        }

        // A_14 程序幾何（v9 #28~33：淡波面、雙錐、斜環、多面體、菱片）。座標為 1586×992 原圖，換算到面板錨點
        auto RefRect = [](float X, float Y, float W, float H)
        {
            auto MX = [](float v) { return PanelL + (v - 22.2f) / 1544.8f * (PanelR - PanelL); };
            auto MY = [](float v) { return PanelT + (v - 16.9f) / 954.3f * (PanelB - PanelT); };
            return FAnchors(MX(X), MY(Y), MX(X + W), MY(Y + H));
        };
        auto AddGeo = [&](UUiGeoDecoWidget::EKind K, FLinearColor C, float Ph, float Sp, float X, float Y, float W, float H)
        {
            UUiGeoDecoWidget* D = CreateWidget<UUiGeoDecoWidget>(this, UUiGeoDecoWidget::StaticClass());
            if (!D) { SC_EXIT(RuntimeExit, "UPlayerPanelWidget::BuildLayout", "D"); return; }
            D->Setup(K, C, Ph, Sp);
            Root->AddChild(D); Page0Geo.Add(D);
            if (auto* S = Cast<UCanvasPanelSlot>(D->Slot)) { S->SetAnchors(RefRect(X, Y, W, H)); S->SetOffsets(FMargin(0.f)); S->SetZOrder(1); }
        };
        // 改用 GPT「A14／A15 效果數值補訂 v1」：整頁一個控件，畫幾何、曲面網、斜環、星點（UiEffectsParams.h）
        // 第三輪 R3-3：三件紫白絲帶霧取代原本的整頁均勻霧（A14 配置見 layout.json components.fog：上緣下移 25、不透明度 .9／.85／.8）
        {
            struct FR3Fog { const TCHAR* Key; float X, Y, W, H, Op; };
            const FR3Fog Fogs[] = { { TEXT("A_R3_fog_top_ribbon"), 0.f, -25.f, 1586.f, 220.f, 0.9f }, { TEXT("A_R3_fog_bottom_left_ribbon"), 22.f, 550.f, 560.f, 420.f, 0.85f }, { TEXT("A_R3_fog_left_ribbon"), 22.f, 0.f, 140.f, 992.f, 0.8f } };
            for (const FR3Fog& F : Fogs)
                if (UImage* Fog = UiStyle::TexImage(WidgetTree, F.Key, FVector2D(F.W, F.H)))
                {
                    Fog->SetVisibility(ESlateVisibility::HitTestInvisible); Fog->SetRenderOpacity(F.Op);
                    Root->AddChild(Fog); Page0Geo.Add(Fog);   // bind-ok: T 面板整頁裝飾，錨點用面板座標比例換算，面板本身不被 HUD 版面重排；背景層不需跟隨元件
                    if (auto* S = Cast<UCanvasPanelSlot>(Fog->Slot)) { S->SetAnchors(RefRect(F.X, F.Y, F.W, F.H)); S->SetOffsets(FMargin(0.f)); S->SetZOrder(1); }
                }
        }
        if (UUiFxPageWidget* Fx = CreateWidget<UUiFxPageWidget>(this, UUiFxPageWidget::StaticClass()))
        {
            Fx->SetupPage(14, FVector4(22.2, 16.9, 1544.8, 954.3));
            Root->AddChild(Fx); Page0Geo.Add(Fx);
            if (auto* S = Cast<UCanvasPanelSlot>(Fx->Slot)) { S->SetAnchors(RefRect(22.2f, 16.9f, 1544.8f, 954.3f)); S->SetOffsets(FMargin(0.f)); S->SetZOrder(1); }
        }
    }

    // 主 VBox（填滿 BG）
    auto* VBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
    BG->SetContent(VBox);

    BuildNormalHeader(VBox);
    BuildPageHeader(VBox);

    // 分隔線（USizeBox 控高度 2px）
    auto* DividerBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
    DividerBox->SetMinDesiredHeight(2.f);
    auto* Divider = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
    Divider->SetBrushColor(kDivider);
    Divider->SetPadding(FMargin(0.f));
    DividerBox->SetContent(Divider);
    {
        auto* S = Cast<UVerticalBoxSlot>(VBox->AddChild(DividerBox));
        if (S) { S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic)); S->SetHorizontalAlignment(HAlign_Fill); }
    }

    BuildContentArea(VBox);
}

// ── 一般頁首（4 Tab + 3 圓形按鈕） ─────────────────────────────────────────

void UPlayerPanelWidget::BuildNormalHeader(UVerticalBox* Root)
{
    // Header 背景（USizeBox 控最小高度 72px）
    auto* NHBox_SizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
    NHBox_SizeBox->SetMinDesiredHeight(72.f);
    {
        auto* S = Cast<UVerticalBoxSlot>(Root->AddChild(NHBox_SizeBox));
        if (S) { S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic)); S->SetHorizontalAlignment(HAlign_Fill); S->SetPadding(FMargin(18.f, 10.f, 18.f, 4.f)); }   // 示意圖：頁籤列是縮進的圓角膠囊容器
    }
    auto* HdrBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
    {   // 頁首帶頂緣與面板外框的圓角連續（檢查表 A14／A15 #3：頂緣不可是方角）
        FSlateBrush HB; HB.DrawAs = ESlateBrushDrawType::RoundedBox; HB.TintColor = FSlateColor(kHeaderBg);
        HB.OutlineSettings.CornerRadii = FVector4(34.f, 34.f, 34.f, 34.f);
        HB.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        HB.OutlineSettings.Color = FSlateColor(FLinearColor(0.62f, 0.40f, 0.88f, 0.60f)); HB.OutlineSettings.Width = 1.3f;   // 紫粉細邊（A14／A15）
        HdrBorder->SetBrush(HB);
    }
    HdrBorder->SetPadding(FMargin(0.f));
    NHBox_SizeBox->SetContent(HdrBorder);
    NormalHeaderBox = NHBox_SizeBox;

    auto* HBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
    HdrBorder->SetContent(HBox);
    NormalHeader = HBox;

    // ── 4 個 Tab 按鈕 ────────────────────────────────────────────────────
    static const TCHAR* TabNames[] = { TEXT("個人資訊面板"), TEXT("職業能力"), TEXT("技能創建空間"), TEXT("內部空間") };
    for (int32 i = 0; i < 4; ++i)
    {
        if (i > 0)
        {   // A_14 #15~17：頁籤細分隔（淡紫豎線 1.6×28.8）
            UUiGeoDecoWidget* Dv = CreateWidget<UUiGeoDecoWidget>(this, UUiGeoDecoWidget::StaticClass());
            if (Dv)
            {
                Dv->Setup(UUiGeoDecoWidget::Divider, FLinearColor(0.88f, 0.52f, 0.82f, 0.6f));   // 粉紫，不偏灰（檢查表 A14 #15-17）
                auto* DB = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
                DB->SetWidthOverride(2.f); DB->SetHeightOverride(30.f); DB->SetContent(Dv);
                auto* HS = Cast<UHorizontalBoxSlot>(HBox->AddChild(DB));
                if (HS) { HS->SetVerticalAlignment(VAlign_Center); HS->SetPadding(FMargin(6.f, 0.f)); }
            }
        }
        // 每個 Tab = VBox（按鈕 + 底線）
        auto* TabVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
        {
            auto* HS = Cast<UHorizontalBoxSlot>(HBox->AddChild(TabVBox));
            if (HS) { HS->SetSize(FSlateChildSize(ESlateSizeRule::Automatic)); HS->SetVerticalAlignment(VAlign_Bottom); }
        }

        // 透明按鈕
        auto* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
        FButtonStyle BtnStyle = Btn->GetStyle();
        BtnStyle.Normal.DrawAs   = ESlateBrushDrawType::NoDrawType;
        BtnStyle.Hovered.DrawAs  = ESlateBrushDrawType::NoDrawType;
        BtnStyle.Pressed.DrawAs  = ESlateBrushDrawType::NoDrawType;
        BtnStyle.NormalPadding = FMargin(22.f, 8.f); BtnStyle.PressedPadding = FMargin(22.f, 8.f);
        Btn->SetStyle(BtnStyle);
        // AddDynamic 是巨集，必須在編譯期字串化函式名，不能用陣列索引
        switch (i)
        {
            case 0: Btn->OnClicked.AddDynamic(this, &UPlayerPanelWidget::OnTabStats);       break;
            case 1: Btn->OnClicked.AddDynamic(this, &UPlayerPanelWidget::OnTabOccupation);  break;
            case 2: Btn->OnClicked.AddDynamic(this, &UPlayerPanelWidget::OnTabSpellEditor); break;
            case 3: Btn->OnClicked.AddDynamic(this, &UPlayerPanelWidget::OnTabInnerWorld);  break;
        }
        {
            auto* Ov = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
            Ov->AddChildToOverlay(Btn);
            // 頁籤選中筆觸：GPT r2 整件成品（不再拼小捲）。TabRuyi[i*2]＝A15 膠囊輪廓、[i*2+1]＝A14 一體底線，選中時依頁面擇一顯示
            const float NChars = (i == 0 || i == 2) ? 6.f : 4.f;
            // 筆觸放進 Canvas（Canvas 的期望大小是 0，不撐開頁籤）：選中與否頁籤高度、文字位置都不變，膠囊以文字為中心（使用者 2026-12-31：選中頁籤文字偏離）
            UCanvasPanel* StrokeCv = WidgetTree->ConstructWidget<UCanvasPanel>();
            StrokeCv->SetVisibility(ESlateVisibility::HitTestInvisible);
            USizeBox* StrokeCap = WidgetTree->ConstructWidget<USizeBox>();   // Canvas 的期望大小會含子圖（實測選中頁籤被撐高、文字上飄）：用 SizeBox 把期望大小壓到 1，實際排版仍填滿頁籤
            StrokeCap->SetMaxDesiredWidth(1.f); StrokeCap->SetMaxDesiredHeight(1.f); StrokeCap->SetContent(StrokeCv);
            if (auto* CS = Ov->AddChildToOverlay(StrokeCap)) { CS->SetHorizontalAlignment(HAlign_Fill); CS->SetVerticalAlignment(VAlign_Fill); }
            auto MakeStroke = [&](const TCHAR* Key, FVector2D Src, float H, float FixedL, float FixedR, float Width, bool bCenter) -> UImage*
            {   // FixedL／FixedR 是來源像素；顯示固定寬＝來源×(H／Src.Y)。ImageSize 直接設成目標尺寸（DesiredSizeOverride 實測沒生效），邊界依目標寬換算成比例
                const float Sc = H / Src.Y;
                UImage* Im = UiStyle::TexImage(WidgetTree, Key, FVector2D(Width, H));
                if (!Im) { SC_EXIT(RuntimeExit, "UPlayerPanelWidget::BuildNormalHeader", "Im"); return nullptr; }
                Im->SetVisibility(ESlateVisibility::Collapsed);
                FSlateBrush B = Im->GetBrush(); B.DrawAs = ESlateBrushDrawType::Box;
                // Slate 九宮格：Margin 是「佔貼圖寬度的比例」，固定段畫出來的像素寬＝Margin×ImageSize。
                // 原本把 Margin 寫成「固定段像素÷畫面寬」，固定段被擠成一塊矩形、左側延展尾巴消失（使用者 2026-12-31 指出頁籤橘線後有方塊）
                B.ImageSize = FVector2D(Src.X * Sc, H);
                B.Margin = FMargin(FixedL / Src.X, 0.f, FixedR / Src.X, 0.f);
                if (FixedL <= 0.f)   // 左側沒有固定段（A14 橘線）：九宮格只畫出右側捲頭，左邊漸淡尾巴出不來；改整張直接畫，長度取來源等比
                {
                    B.DrawAs = ESlateBrushDrawType::Image; B.Margin = FMargin(0.f);   // 長度維持呼叫端給的寬（頁籤寬＋30）
                    H = Width * Src.Y / Src.X; B.ImageSize = FVector2D(Width, H);   // 等比縮：只縮寬不縮高會把橘線拉成粗帶（使用者 2026-12-31 看到頁籤橘線左端像被切齊）
                }   // 只有中段（尾）水平延展，不拉 Y
                Im->SetBrush(B);
                Im->SetColorAndOpacity(FLinearColor(1.35f, 1.3f, 1.3f, 1.f));   // 示意圖的橘輪廓與底邊光更亮（並排放大裁圖：我們偏淡）
                if (auto* OS = Cast<UCanvasPanelSlot>(StrokeCv->AddChild(Im)))
                {
                    OS->SetAutoSize(false); OS->SetSize(FVector2D(Width, H));
                    if (bCenter) { OS->SetAnchors(FAnchors(0.5f, 0.5f)); OS->SetAlignment(FVector2D(0.5f, 0.5f)); OS->SetPosition(FVector2D::ZeroVector); }
                    else { OS->SetAnchors(FAnchors(1.f, 1.f)); OS->SetAlignment(FVector2D(1.f, 1.f)); OS->SetPosition(FVector2D(30.f, 16.f)); }   // 右下對齊，超出右緣 30、下緣 16
                }
                return Im;
            };
            TabRuyi.Add(MakeStroke(TEXT("R_tab_capsule_A15_v1"), FVector2D(640.f, 96.f), 80.f, 96.f, 144.f, FMath::Max(260.f, NChars * 17.f + 140.f), true));
            // A14：512×64，右 40％（204.8）固定、左 60％尾可水平延展，目標高 36（s＝0.5625）；長度＝頁籤寬＋30
            TabRuyi.Add(MakeStroke(TEXT("R_tab_stroke_A14_v1"), FVector2D(512.f, 64.f), 36.f, 0.f, 204.8f, NChars * 17.f + 44.f + 30.f, false));
            auto* VS = Cast<UVerticalBoxSlot>(TabVBox->AddChild(Ov));
            if (VS) { VS->SetSize(FSlateChildSize(ESlateSizeRule::Automatic)); VS->SetPadding(FMargin(4.f, 10.f, 4.f, 8.f)); }
        }
        TabButtons.Add(Btn);

        // Tab 文字
        auto* Lbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        Lbl->SetText(FText::FromString(TabNames[i]));
        Lbl->SetColorAndOpacity(FSlateColor(kTabInactive));
        FSlateFontInfo Font = UiStyle::SerifFont(17, Lbl->GetFont());
        Lbl->SetFont(Font);
        Btn->SetContent(Lbl);

        // 底線（3px 高，用 USizeBox 控高度）
        auto* ULBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
        ULBox->SetHeightOverride(9.f);
        auto* UL = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
        UL->SetBrushColor(kUnderlineOff);
        UL->SetPadding(FMargin(0.f));
        ULBox->SetContent(UL);
        {
            auto* VS = Cast<UVerticalBoxSlot>(TabVBox->AddChild(ULBox));
            if (VS) { VS->SetSize(FSlateChildSize(ESlateSizeRule::Automatic)); VS->SetHorizontalAlignment(HAlign_Fill); }
        }
        TabUnderlines.Add(UL);
    }

    // Spacer（把右側按鈕推到右邊）
    auto* Spacer = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
    {
        auto* HS = Cast<UHorizontalBoxSlot>(HBox->AddChild(Spacer));
        if (HS) HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    }

    // ── 3 個圓形按鈕 ─────────────────────────────────────────────────────
    struct { const TCHAR* Label; void(UPlayerPanelWidget::*Fn)(); } Circles[] = {
        { TEXT("引導"), &UPlayerPanelWidget::OnGuideClicked      },
        { TEXT("圖鑑"), &UPlayerPanelWidget::OnCompendiumClicked },
        { TEXT("設定"), &UPlayerPanelWidget::OnSettingsClicked   },
    };
    for (int32 j = 0; j < 3; ++j)
    {
        auto& C = Circles[j];
        auto* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
        FButtonStyle BS = Btn->GetStyle();
        auto MkPill = [](FLinearColor Fill, FLinearColor Edge)
        {
            FSlateBrush B; B.DrawAs = ESlateBrushDrawType::RoundedBox; B.TintColor = FSlateColor(Fill);
            B.OutlineSettings.CornerRadii = FVector4(20.f, 20.f, 20.f, 20.f);
            B.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
            B.OutlineSettings.Color = FSlateColor(Edge); B.OutlineSettings.Width = 1.5f; return B;
        };
        BS.Normal  = MkPill(FLinearColor(0.08f, 0.05f, 0.20f, 0.45f), FLinearColor(1.f, 0.62f, 0.38f, 0.85f));
        BS.Hovered = MkPill(FLinearColor(0.30f, 0.16f, 0.40f, 0.65f), FLinearColor(1.f, 0.82f, 0.60f, 1.f));
        BS.Pressed = MkPill(FLinearColor(0.12f, 0.07f, 0.24f, 0.75f), FLinearColor(1.f, 0.5f, 0.3f, 1.f));
        {   // Style A 材質按鈕（圓角框＋紫粉外框＋暗靛內暈），找不到材質就維持上面的程式畫圓角框
            FSlateBrush B0, B1, B2; const FVector2D Sz(76.f, 44.f);
            if (UiStyle::EnergyBrush(this, Sz, 0, B0) && UiStyle::EnergyBrush(this, Sz, 1, B1) && UiStyle::EnergyBrush(this, Sz, 2, B2))
            { BS.Normal = B0; BS.Hovered = B1; BS.Pressed = B2; }
        }
        Btn->SetStyle(BS);
        switch (j)
        {
            case 0: Btn->OnClicked.AddDynamic(this, &UPlayerPanelWidget::OnGuideClicked);      break;
            case 1: Btn->OnClicked.AddDynamic(this, &UPlayerPanelWidget::OnCompendiumClicked); break;
            case 2: Btn->OnClicked.AddDynamic(this, &UPlayerPanelWidget::OnSettingsClicked);   break;
        }

        auto* Lbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        Lbl->SetText(FText::FromString(C.Label));
        Lbl->SetColorAndOpacity(FSlateColor(FLinearColor::White));
        Lbl->SetJustification(ETextJustify::Center);
        FSlateFontInfo F = UiStyle::SerifFont(16, Lbl->GetFont()); Lbl->SetFont(F);
        Btn->SetContent(Lbl);

        // USizeBox 固定 64×64，內包 Border + Button
        auto* Frame = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
        Frame->SetWidthOverride(76.f);
        Frame->SetHeightOverride(44.f);
        auto* FrameBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
        FrameBorder->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.f));
        FrameBorder->SetPadding(FMargin(0.f));
        FrameBorder->SetContent(Btn);
        {   // 第 16 項：引導按鈕下緣短收筆（A20）；第 17 項：設定按鈕外右上角小雲（A21）。64 寬等比
            UOverlay* FO = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
            FO->AddChildToOverlay(FrameBorder);
            const TCHAR* CKey = j == 0 ? TEXT("A_v3_button_finish") : (j == 2 ? TEXT("A_v3_outer_corner") : nullptr);
            if (CKey)
                if (UImage* Cn = UiStyle::TexImage(WidgetTree, CKey, j == 0 ? FVector2D(64.f, 20.f) : FVector2D(48.f, 27.f)))
                {
                    Cn->SetVisibility(ESlateVisibility::HitTestInvisible);
                    if (auto* OS = FO->AddChildToOverlay(Cn))
                    {
                        OS->SetHorizontalAlignment(j == 0 ? HAlign_Left : HAlign_Right);
                        OS->SetVerticalAlignment(j == 0 ? VAlign_Bottom : VAlign_Top);
                        OS->SetPadding(j == 0 ? FMargin(4.f, 0.f, 0.f, -12.f) : FMargin(0.f, -14.f, -16.f, 0.f));
                    }
                }
            Frame->SetContent(FO);
        }
        {
            auto* HS = Cast<UHorizontalBoxSlot>(HBox->AddChild(Frame));
            if (HS) { HS->SetSize(FSlateChildSize(ESlateSizeRule::Automatic)); HS->SetPadding(FMargin(4.f, 4.f)); HS->SetVerticalAlignment(VAlign_Center); }
        }
    }
}

// ── 子頁頁首（← 返回 + 標題） ────────────────────────────────────────────

void UPlayerPanelWidget::BuildPageHeader(UVerticalBox* Root)
{
    auto* PHBox_SizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
    PHBox_SizeBox->SetMinDesiredHeight(72.f);
    PHBox_SizeBox->SetVisibility(ESlateVisibility::Collapsed);
    {
        auto* S = Cast<UVerticalBoxSlot>(Root->AddChild(PHBox_SizeBox));
        if (S) { S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic)); S->SetHorizontalAlignment(HAlign_Fill); }
    }
    auto* HdrBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
    {   // 頁首帶頂緣與面板外框的圓角連續（檢查表 A14／A15 #3：頂緣不可是方角）
        FSlateBrush HB; HB.DrawAs = ESlateBrushDrawType::RoundedBox; HB.TintColor = FSlateColor(kHeaderBg);
        HB.OutlineSettings.CornerRadii = FVector4(26.f, 26.f, 0.f, 0.f);   // 左上、右上、右下、左下
        HB.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        HdrBorder->SetBrush(HB);
    }
    HdrBorder->SetPadding(FMargin(12.f, 0.f));
    PHBox_SizeBox->SetContent(HdrBorder);
    PageHeaderBox = PHBox_SizeBox;

    auto* HBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
    HdrBorder->SetContent(HBox);
    PageHeader = HBox;

    // 返回按鈕
    BackButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
    FButtonStyle BS = BackButton->GetStyle();
    BS.Normal.DrawAs  = ESlateBrushDrawType::NoDrawType;
    BS.Hovered.DrawAs = ESlateBrushDrawType::NoDrawType;
    BS.Pressed.DrawAs = ESlateBrushDrawType::NoDrawType;
    BackButton->SetStyle(BS);
    BackButton->OnClicked.AddDynamic(this, &UPlayerPanelWidget::OnBackClicked);
    {
        auto* HS = Cast<UHorizontalBoxSlot>(HBox->AddChild(BackButton));
        if (HS) { HS->SetSize(FSlateChildSize(ESlateSizeRule::Automatic)); HS->SetVerticalAlignment(VAlign_Center); HS->SetPadding(FMargin(8.f, 0.f, 16.f, 0.f)); }
    }
    auto* BackLbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    BackLbl->SetText(FText::FromString(TEXT("← 返回")));
    FSlateFontInfo BF = BackLbl->GetFont(); BF.Size = 16; BackLbl->SetFont(BF);
    BackLbl->SetColorAndOpacity(FSlateColor(kTabActive));
    BackButton->SetContent(BackLbl);

    // 標題
    PageTitle = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    PageTitle->SetText(FText::FromString(TEXT("")));
    FSlateFontInfo TF = PageTitle->GetFont(); TF.Size = 18; PageTitle->SetFont(TF);
    PageTitle->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.90f, 0.78f)));
    {
        auto* HS = Cast<UHorizontalBoxSlot>(HBox->AddChild(PageTitle));
        if (HS) { HS->SetSize(FSlateChildSize(ESlateSizeRule::Automatic)); HS->SetVerticalAlignment(VAlign_Center); }
    }
}

// ── 內容區（7 個頁容器，逐一建立，切換時用 ContentArea->SetContent() 替換） ──

void UPlayerPanelWidget::BuildContentArea(UVerticalBox* Root)
{
    auto* ContentBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
    ContentBorder->SetBrushColor(kContentBg);
    ContentBorder->SetPadding(FMargin(0.f));
    {
        auto* S = Cast<UVerticalBoxSlot>(Root->AddChild(ContentBorder));
        if (S) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
    }

    // 建立 7 個空白頁容器（Stage 3 填入真實子 Widget 之前為空白 Border）
    static const TCHAR* PlaceholderTexts[] = {
        TEXT("個人資訊面板"),
        TEXT("職業能力"),
        TEXT("技能創建空間"),
        TEXT("內部空間"),
        TEXT("引導"),
        TEXT("圖鑑"),
        TEXT("設定"),
    };
    for (int32 i = 0; i < 7; ++i)
    {
        auto* Page = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
        Page->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.f));
        Page->SetPadding(FMargin(0.f));
        Page->SetHorizontalAlignment(HAlign_Fill); Page->SetVerticalAlignment(VAlign_Fill);   // 頁面容器填滿內容區，不依內容期望寬度排版（全屏後技能創建空間頁右側被切）
        PageContainers.Add(Page);
    }

    // 初始顯示 Stats（頁 0）
    ContentStack = WidgetTree->ConstructWidget<UOverlay>();
    ContentBorder->SetContent(ContentStack);
    if (UOverlaySlot* S0 = ContentStack->AddChildToOverlay(PageContainers[0])) { S0->SetHorizontalAlignment(HAlign_Fill); S0->SetVerticalAlignment(VAlign_Fill); }
    ShownPageIdx = 0;

    // 保存 ContentArea 指標供 SwitchPage 使用
    // （利用 PageContainers[0] 的 parent 往上找 ContentBorder）
    // 直接存成成員
    ContentAreaBorder = ContentBorder;
    ContentAreaBorder->SetHorizontalAlignment(HAlign_Fill); ContentAreaBorder->SetVerticalAlignment(VAlign_Fill);
}

void UPlayerPanelWidget::CreateSubWidgets()
{
    APlayerController* PC = GetOwningPlayer();
    if (!PC) { SC_EXIT(RuntimeExit, "UPlayerPanelWidget::CreateSubWidgets", "PC"); return; }

    // 建立各 Tab 的子 Widget，塞進對應的 PageContainer
    // Tab 0: 個人資訊面板
    StatsContent = CreateWidget<UStatsWidget>(PC, UStatsWidget::StaticClass());
    // 情緒面板（情緒系統，2026-12-31；和「內部空間（舊名心象空間）」是兩回事）：和數值並排
    UEmotionWidget* EmotionContent = CreateWidget<UEmotionWidget>(PC, UEmotionWidget::StaticClass());
    if (StatsContent && PageContainers.IsValidIndex(0))
    {
        // 數值元件內部的框以「自身寬度×0.2」定位，所以必須讓它和頁面同寬（疊在底層、不吃點擊）；情緒圖疊在上層、左邊讓出數值框的位置
        UOverlay* Row = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
        StatsContent->SetVisibility(ESlateVisibility::HitTestInvisible);
        if (UOverlaySlot* S = Row->AddChildToOverlay(StatsContent)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
        // 情緒圖改用錨點定位：數值框是頁寬×0.2，固定 260 單位在 DPI 縮放下會蓋到框（2026-01-01 打包比對發現情緒文字壓在框上）
        if (EmotionContent)
        {
            UCanvasPanel* EmoCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
            if (UCanvasPanelSlot* ES = EmoCanvas->AddChildToCanvas(EmotionContent)) { ES->SetAnchors(FAnchors(0.22f, 0.f, 1.f, 1.f)); ES->SetOffsets(FMargin(0.f)); }
            if (UOverlaySlot* S = Row->AddChildToOverlay(EmoCanvas)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
        }
        PageContainers[0]->SetContent(Row);
    }

    // Tab 1: 職業能力（空白佔位）
    OccupationContent = CreateWidget<UOccupationWidget>(PC, UOccupationWidget::StaticClass());
    if (OccupationContent && PageContainers.IsValidIndex(1))
        PageContainers[1]->SetContent(OccupationContent);

    // Tab 2: 技能創建空間
    SpellListContent = CreateWidget<USpellListWidget>(PC, USpellListWidget::StaticClass());
    if (SpellListContent && PageContainers.IsValidIndex(2))
        PageContainers[2]->SetContent(SpellListContent);

    // Tab 3: 內部空間（空白佔位）
    InnerWorldContent = CreateWidget<UInnerWorldWidget>(PC, UInnerWorldWidget::StaticClass());
    if (InnerWorldContent && PageContainers.IsValidIndex(3))
        PageContainers[3]->SetContent(InnerWorldContent);

    // 引導 / 圖鑑 / 設定（全版頁面）
    GuideContent = CreateWidget<UGuideWidget>(PC, UGuideWidget::StaticClass());
    if (GuideContent && PageContainers.IsValidIndex(4))
        PageContainers[4]->SetContent(GuideContent);

    CompendiumContent = CreateWidget<UCompendiumWidget>(PC, UCompendiumWidget::StaticClass());
    if (CompendiumContent && PageContainers.IsValidIndex(5))
        PageContainers[5]->SetContent(CompendiumContent);

    SettingsContent = CreateWidget<UPlayerSettingsWidget>(PC, UPlayerSettingsWidget::StaticClass());
    if (SettingsContent && PageContainers.IsValidIndex(6))
        PageContainers[6]->SetContent(SettingsContent);
}

// ── 頁面切換 ──────────────────────────────────────────────────────────────

void UPlayerPanelWidget::SwitchPage(EPage Page)
{
    if (ContentAreaBorder) ContentAreaBorder->SetBrushColor(Page == EPage::SpellEditor ? kContentBgA15 : kContentBg);
    CurrentPage = Page;

    // 是 Tab 頁（0~3）還是子頁（4~6）
    const bool bIsTabPage = (int32)Page <= 3;
    if (bIsTabPage) LastTabPage = Page;

    // 切換 Header
    if (NormalHeaderBox)
        NormalHeaderBox->SetVisibility(bIsTabPage ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (PageHeaderBox)
        PageHeaderBox->SetVisibility(bIsTabPage ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);

    // 子頁標題
    if (!bIsTabPage && PageTitle)
    {
        static const TCHAR* SubTitles[] = { TEXT("引導"), TEXT("圖鑑"), TEXT("設定") };
        PageTitle->SetText(FText::FromString(SubTitles[(int32)Page - 4]));
    }

    // 頁籤底線滑動：從舊頁籤的位置滑到新頁籤（版面還沒算好時直接就位）
    const int32 OldIdx = (int32)PrevPageForSlide;
    SlideIdx = -1;
    if (bIsTabPage && OldIdx != (int32)Page && OldIdx <= 3 && TabUnderlines.IsValidIndex(OldIdx) && TabUnderlines.IsValidIndex((int32)Page))
    {
        const FGeometry OldG = TabUnderlines[OldIdx]->GetCachedGeometry(), NewG = TabUnderlines[(int32)Page]->GetCachedGeometry();
        const float Sc = FMath::Max(0.01f, NewG.GetAccumulatedLayoutTransform().GetScale());
        if (NewG.GetLocalSize().X > 0.f)
        {
            SlideFromX = (OldG.GetAbsolutePosition().X - NewG.GetAbsolutePosition().X) / Sc;
            SlideIdx = (int32)Page; SlideT = 0.f;
            // 滑動的是看得見的膠囊圖（TabRuyi[頁*2]）。原本移動的是 NoDrawType 的 9px 底線，所以畫面上完全沒有滑動（2027-01-01 查出）
            if (TabRuyi.IsValidIndex(SlideIdx * 2) && TabRuyi[SlideIdx * 2]) TabRuyi[SlideIdx * 2]->SetRenderTranslation(FVector2D(SlideFromX, 0.f));
        }
    }
    PrevPageForSlide = Page;

    // 內容：優先用小轉場（靈墨輕拂，內容版）；播不了時退回舊的淡出→換內容→淡入（版面還沒算好時直接換）
    if (ContentStack && PageContainers.IsValidIndex((int32)Page) && ShownPageIdx != (int32)Page && ContentStack->GetCachedGeometry().GetLocalSize().X > 8.f)
    {
        FadePhase = 0; if (ContentAreaBorder) ContentAreaBorder->SetRenderOpacity(1.f);
        if (!MinorTrans) MinorTrans = CreateWidget<UStyleAMinorTransitionWidget>(GetOwningPlayer(), UStyleAMinorTransitionWidget::StaticClass());
        if (MinorTrans)
        {
            MinorTrans->FinishNow();   // 上一段還在播就先收尾（會更新 ShownPageIdx）
            const int32 PrevShownIdx = ShownPageIdx, NewIdx = (int32)Page;
            if (Page == EPage::SpellEditor && SpellListContent) SpellListContent->RefreshSpellList();   // 新頁要先整理好，retainer 才畫得到
            MinorTrans->Play(ContentStack, ContentStack, PageContainers[PrevShownIdx], PageContainers[NewIdx], UStyleAMinorTransitionWidget::EMode::Content, NewIdx >= PrevShownIdx ? 1 : -1,
                [this, PrevShownIdx, NewIdx]() { if (ContentStack && PageContainers.IsValidIndex(PrevShownIdx) && PrevShownIdx != NewIdx) ContentStack->RemoveChild(PageContainers[PrevShownIdx]); ShownPageIdx = NewIdx; });
        }
        else ApplyPageContent(Page);
    }
    else if (ContentAreaBorder && ContentAreaBorder->GetCachedGeometry().GetLocalSize().X > 0.f)
    {
        PendingPage = Page; FadePhase = 1; FadeT = 0.f;
    }
    else
    {
        ApplyPageContent(Page);
    }

    for (UWidget* G : Page0Geo) if (G) G->SetVisibility(Page == EPage::Stats ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    for (UWidget* G : NonStatsGeo) if (G) G->SetVisibility(Page == EPage::Stats ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);

    // 更新 Tab 底線高亮
    UpdateTabHighlight();
}

void UPlayerPanelWidget::ApplyPageContent(EPage Page)
{
    if (MinorTrans) MinorTrans->FinishNow();
    if (ContentStack && PageContainers.IsValidIndex((int32)Page))
    {
        ContentStack->ClearChildren();
        if (UOverlaySlot* S = ContentStack->AddChildToOverlay(PageContainers[(int32)Page])) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
        ShownPageIdx = (int32)Page;
    }
    // 切換到技能創建空間時刷新圓球列表
    if (Page == EPage::SpellEditor && SpellListContent)
        SpellListContent->RefreshSpellList();
}

void UPlayerPanelWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    constexpr float SlideDur = 0.2f, HalfFade = 0.06f;   // 頁籤滑動 0.2 秒；內容淡出、淡入各 0.06 秒（合計 0.12 秒）
    if (SlideIdx >= 0 && TabRuyi.IsValidIndex(SlideIdx * 2) && TabRuyi[SlideIdx * 2])
    {
        SlideT += InDeltaTime;
        const float K = FUiAnimator::EaseOut(FMath::Clamp(SlideT / SlideDur, 0.f, 1.f));
        TabRuyi[SlideIdx * 2]->SetRenderTranslation(FVector2D(FMath::Lerp(SlideFromX, 0.f, K), 0.f));
        if (SlideT >= SlideDur) { TabRuyi[SlideIdx * 2]->SetRenderTranslation(FVector2D::ZeroVector); SlideIdx = -1; }
    }
    if (FadePhase != 0 && ContentAreaBorder)
    {
        FadeT += InDeltaTime;
        if (FadePhase == 1)
        {
            ContentAreaBorder->SetRenderOpacity(1.f - FMath::Clamp(FadeT / HalfFade, 0.f, 1.f));
            if (FadeT >= HalfFade) { ApplyPageContent(PendingPage); FadePhase = 2; FadeT = 0.f; }
        }
        else
        {
            ContentAreaBorder->SetRenderOpacity(FMath::Clamp(FadeT / HalfFade, 0.f, 1.f));
            if (FadeT >= HalfFade) { ContentAreaBorder->SetRenderOpacity(1.f); FadePhase = 0; }
        }
    }
}

void UPlayerPanelWidget::UpdateTabHighlight()
{
    const bool bIsTabPage = (int32)CurrentPage <= 3;
    for (int32 i = 0; i < TabButtons.Num() && i < TabUnderlines.Num(); ++i)
    {
        const bool bActive = bIsTabPage && (i == (int32)CurrentPage);
        if (auto* Lbl = Cast<UTextBlock>(TabButtons[i]->GetContent()))
            Lbl->SetColorAndOpacity(FSlateColor(bActive ? kTabActive : kTabInactive));
        FSlateBrush TabMatBrush; bool bTabMat = false;
        // 2026-12-31 並排比對：示意圖頁籤沒有填色方塊，選中只有一條連續筆觸（尾＋捲，見 TabRuyi 的上捲圖），所以不再畫材質方塊與橫線
        bTabMat = false;
        {   // 選中頁籤：粗亮橘光帶（圓角＋外暈），位置在文字正下方（v9 A14 #4：橘色下劃筆）
            FSlateBrush Bar;
            if (false)
            {
                Bar.DrawAs = ESlateBrushDrawType::RoundedBox;
                Bar.TintColor = FSlateColor(FLinearColor(1.f, 0.70f, 0.42f, 1.f));
                Bar.OutlineSettings.CornerRadii = FVector4(4.f, 4.f, 4.f, 4.f);
                Bar.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
                Bar.OutlineSettings.Color = FSlateColor(FLinearColor(1.f, 0.45f, 0.30f, 0.75f));
                Bar.OutlineSettings.Width = 3.f;
            }
            else Bar.DrawAs = ESlateBrushDrawType::NoDrawType;
            TabUnderlines[i]->SetBrush(Bar);
            TabUnderlines[i]->SetBrushColor(FLinearColor::White);
        }
        for (int32 k = 0; k < 2; ++k)
            if (TabRuyi.IsValidIndex(i * 2 + k) && TabRuyi[i * 2 + k])
                TabRuyi[i * 2 + k]->SetVisibility(bActive && k == 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);   // 所有頁面的選中頁籤統一用 A15 膠囊，A14 橘線不再顯示（使用者 2027-01-01）
        {   // 選中頁籤不畫框：只有底緣橘光線＋右端小捲（v9 A14 #4/#14、A15 #14/#15）
            FButtonStyle St = TabButtons[i]->GetStyle();
            FSlateBrush None; None.DrawAs = ESlateBrushDrawType::NoDrawType;
            if (false)
            {   // （已由 GPT r2 膠囊素材取代，原 A15 #6 淡橘圓角輪廓）
                None.DrawAs = ESlateBrushDrawType::RoundedBox;
                None.TintColor = FSlateColor(FLinearColor(1.f, 0.6f, 0.35f, 0.04f));
                None.OutlineSettings.CornerRadii = FVector4(24.f, 24.f, 24.f, 24.f);
                None.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
                None.OutlineSettings.Color = FSlateColor(FLinearColor(1.f, 0.62f, 0.38f, 0.28f));
                None.OutlineSettings.Width = 1.f;
            }
            if (bTabMat) { St.Normal = TabMatBrush; St.Hovered = TabMatBrush; St.Pressed = TabMatBrush; }
            else { St.Normal = None; St.Hovered = None; St.Pressed = None; }
            TabButtons[i]->SetStyle(St);
        }
    }
}

// ── 資料刷新（Stage 3 接上 UStatsWidget 後才有作用） ─────────────────────

void UPlayerPanelWidget::RefreshStatsTab(const FCharacterStats& Stats,
    float Hp, float MaxHp, float Mp, float MaxMp,
    int32 Level, const FString& TierName, const UEquipmentComponent* Equip)
{
    if (StatsContent)
        StatsContent->Refresh(Stats, Hp, MaxHp, Mp, MaxMp, Level, TierName, Equip);
}

// ── UFUNCTION 按鈕回呼 ───────────────────────────────────────────────────

void UPlayerPanelWidget::OnTabStats()        { SwitchPage(EPage::Stats);      }
void UPlayerPanelWidget::OnTabOccupation()   { SwitchPage(EPage::Occupation); }
void UPlayerPanelWidget::OnTabSpellEditor()  { SwitchPage(EPage::SpellEditor);}
void UPlayerPanelWidget::OnTabInnerWorld()   { SwitchPage(EPage::InnerWorld); }
void UPlayerPanelWidget::OnGuideClicked()    { SwitchPage(EPage::Guide);      }
void UPlayerPanelWidget::OnCompendiumClicked(){ SwitchPage(EPage::Compendium);}
void UPlayerPanelWidget::OnSettingsClicked() { SwitchPage(EPage::Settings);   }
void UPlayerPanelWidget::OnBackClicked()     { SwitchPage(LastTabPage);       }
