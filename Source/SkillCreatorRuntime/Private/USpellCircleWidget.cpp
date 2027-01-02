#include "USpellCircleWidget.h"
#include "DiagLog.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/SizeBox.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Styling/SlateTypes.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/Image.h"
#include "UiStyleAssets.h"

static constexpr float GCircleSizePx = 260.f;

// ─── 靜態工具 ──────────────────────────────────────────────────────────────────

FSlateBrush USpellCircleWidget::MakeRoundedBrush(const FLinearColor& BgColor,
                                                  const FLinearColor& BorderColor,
                                                  float               BorderWidth,
                                                  float               CornerRadius)
{
    FSlateBrush Brush;
    Brush.DrawAs   = ESlateBrushDrawType::RoundedBox;
    Brush.TintColor = FSlateColor(BgColor);
    Brush.OutlineSettings.Color        = FSlateColor(BorderColor);
    Brush.OutlineSettings.Width        = BorderWidth;
    Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
    Brush.OutlineSettings.CornerRadii  = FVector4(CornerRadius, CornerRadius, CornerRadius, CornerRadius);
    return Brush;
}

// ─── SetupSpell ───────────────────────────────────────────────────────────────
// 對應 Godot SpellListUI.cs:378-413 MakeSpellCircle

void USpellCircleWidget::SetupSpell(const FString& SpellName,
                                     const FString& TooltipText,
                                     bool           bIsPassive,
                                     bool           bIsOverLimit,
                                     TFunction<void()>               InOnClicked,
                                     TFunction<void(const FString&)> InOnHover,
                                     TFunction<void()>               InOnUnhover)
{
    CachedTooltipText  = TooltipText;
    OnClickCallback    = MoveTemp(InOnClicked);
    OnHoverCallback    = MoveTemp(InOnHover);
    OnUnhoverCallback  = MoveTemp(InOnUnhover);

    // Godot SpellListUI.cs:385-392 顏色定義
    FLinearColor BgNorm   = bIsOverLimit ? FLinearColor(0.05f,0.05f,0.05f,1.f) : FLinearColor(0.16f,0.09f,0.34f,0.55f);
    FLinearColor BgHover  = bIsOverLimit ? FLinearColor(0.10f,0.10f,0.10f,1.f) : FLinearColor(0.26f,0.14f,0.50f,0.70f);
    FLinearColor BrdNorm  = bIsOverLimit ? FLinearColor(0.25f,0.25f,0.25f,1.f)
                          : bIsPassive   ? FLinearColor(0.80f,0.55f,1.00f,1.f)
                                         : FLinearColor(1.00f,0.62f,0.45f,1.f);
    FLinearColor BrdHover = bIsOverLimit ? FLinearColor(0.35f,0.35f,0.35f,1.f)
                          : bIsPassive   ? FLinearColor(0.92f,0.72f,1.00f,1.f)
                                         : FLinearColor(1.00f,0.86f,0.66f,1.f);

    FButtonStyle Style;
    Style.Normal  = MakeRoundedBrush(BgNorm,  BrdNorm,  5.f);
    Style.Hovered = MakeRoundedBrush(BgHover, BrdHover, 7.f);
    Style.Pressed = MakeRoundedBrush(BgHover, BrdHover, 7.f);

    CircleBtn = WidgetTree->ConstructWidget<UButton>();
    CircleBtn->SetStyle(Style);
    CircleBtn->OnClicked.AddDynamic  (this, &USpellCircleWidget::HandleClicked);
    CircleBtn->OnHovered.AddDynamic  (this, &USpellCircleWidget::HandleHovered);
    CircleBtn->OnUnhovered.AddDynamic(this, &USpellCircleWidget::HandleUnhovered);

    // Godot SpellListUI.cs:399-410 圓球文字
    FString Display = SpellName.IsEmpty() ? TEXT("（未命名）") : SpellName;
    if (bIsOverLimit) Display += TEXT("\n超過上限");

    UTextBlock* Lbl = WidgetTree->ConstructWidget<UTextBlock>();
    Lbl->SetText(FText::FromString(Display));
    Lbl->SetJustification(ETextJustify::Center);
    FSlateFontInfo F = Lbl->GetFont(); F.Size = 16; Lbl->SetFont(F);
    Lbl->SetColorAndOpacity(FSlateColor(bIsOverLimit ? FLinearColor(0.42f,0.42f,0.42f) : FLinearColor::White));
    CircleBtn->AddChild(Lbl);

    // SizeBox 強制 260×260（對應 Godot btn.CustomMinimumSize = new Vector2(CircleSize, CircleSize)）
    USizeBox* SBox = WidgetTree->ConstructWidget<USizeBox>();
    SBox->SetWidthOverride (GCircleSizePx);
    SBox->SetHeightOverride(GCircleSizePx);
    SBox->SetContent(WrapOrb(CircleBtn, false));
    WidgetTree->RootWidget = SBox;
}

// ─── SetupAdd ─────────────────────────────────────────────────────────────────
// 對應 Godot SpellListUI.cs:415-436 MakeAddCircle（尺寸 = CircleSize = 260）

void USpellCircleWidget::SetupAdd(TFunction<void()> InOnClicked)
{
    OnClickCallback = MoveTemp(InOnClicked);

    FButtonStyle Style;
    Style.Normal  = MakeRoundedBrush(FLinearColor(0.16f,0.09f,0.30f,0.50f), FLinearColor(1.00f,0.62f,0.45f,1.f), 2.f);
    Style.Hovered = MakeRoundedBrush(FLinearColor(0.26f,0.14f,0.46f,0.65f), FLinearColor(1.00f,0.86f,0.66f,1.f), 3.f);
    Style.Pressed = MakeRoundedBrush(FLinearColor(0.10f,0.06f,0.20f,0.60f), FLinearColor(0.90f,0.50f,0.35f,1.f), 2.f);

    CircleBtn = WidgetTree->ConstructWidget<UButton>();
    CircleBtn->SetStyle(Style);
    CircleBtn->OnClicked.AddDynamic(this, &USpellCircleWidget::HandleClicked);

    UTextBlock* Lbl = WidgetTree->ConstructWidget<UTextBlock>();
    Lbl->SetText(UiStyle::Tex(TEXT("A_v3_orb_ring")) ? FText::GetEmpty() : FText::FromString(TEXT("+")));
    Lbl->SetJustification(ETextJustify::Center);
    FSlateFontInfo F = Lbl->GetFont(); F.Size = 28; Lbl->SetFont(F);
    Lbl->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.85f, 0.65f)));
    CircleBtn->AddChild(Lbl);

    USizeBox* SBox = WidgetTree->ConstructWidget<USizeBox>();
    SBox->SetWidthOverride (GCircleSizePx);
    SBox->SetHeightOverride(GCircleSizePx);
    SBox->SetContent(WrapOrb(CircleBtn, true));
    WidgetTree->RootWidget = SBox;
}

UWidget* USpellCircleWidget::WrapOrb(UButton* Btn, bool bPlus)
{
    UTexture2D* TI = UiStyle::Tex(TEXT("A_v3_orb_flow"));
    UTexture2D* TR = UiStyle::Tex(TEXT("A_v3_orb_ring"));
    if (!TI || !TR || !Btn) { SC_EXIT(RuntimeExit, "USpellCircleWidget::WrapOrb", "TI_TR_Btn"); return Btn; }
    // GPT 規格：亮環核心直徑 480／畫布 600，控制項 260 → 美術畫布 260×600/480＝325，置中、外暈留在畫布內
    constexpr float Art = GCircleSizePx * 600.f / 480.f;
    // 按鈕本身改成透明（只負責點擊、懸停與文字）；懸停時用淡淡的亮面提示
    FButtonStyle St = Btn->GetStyle();
    St.Normal  = MakeRoundedBrush(FLinearColor(0, 0, 0, 0), FLinearColor(0, 0, 0, 0), 0.f, 130.f);
    St.Hovered = MakeRoundedBrush(FLinearColor(1.f, 0.85f, 0.7f, 0.10f), FLinearColor(0, 0, 0, 0), 0.f, 130.f);
    St.Pressed = MakeRoundedBrush(FLinearColor(1.f, 0.85f, 0.7f, 0.18f), FLinearColor(0, 0, 0, 0), 0.f, 130.f);
    Btn->SetStyle(St);
    // 用 CanvasPanel 而非 Overlay：Overlay 會把子圖夾進外層 260×260 的 SizeBox，只夾一邊就變橢圓；Canvas 子項固定尺寸、置中，不被夾
    UCanvasPanel* O = WidgetTree->ConstructWidget<UCanvasPanel>();
    auto Add = [&](UWidget* W, float Sz)
    {
        if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(O->AddChild(W)))
        { S->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f)); S->SetAlignment(FVector2D(0.5f, 0.5f)); S->SetPosition(FVector2D::ZeroVector); S->SetSize(FVector2D(Sz, Sz)); }
    };
    UImage* In = UiStyle::TexImage(WidgetTree, TEXT("A_v3_orb_flow"), FVector2D(Art, Art));
    In->SetVisibility(ESlateVisibility::HitTestInvisible);
    In->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
    In->SetColorAndOpacity(FLinearColor(0.72f, 0.66f, 0.85f, 0.6f));   // 示意圖球內較安靜：降亮度與不透明度
    OrbInterior = In;
    Add(In, Art);
    // GPT r2 球內紫色波帶（600 畫布、可見半徑 294；外環核心半徑 240 → 同中心 240/294 倍），夾在球內流光與細網之間
    if (UImage* Waves = UiStyle::TexImage(WidgetTree, TEXT("R_orb_inner_waves_v1"), FVector2D(Art, Art) * (240.f / 294.f)))
    { Waves->SetVisibility(ESlateVisibility::HitTestInvisible); Add(Waves, Art * (240.f / 294.f)); }
    // 補充包 v1：細網（環後、固定）；找不到貼圖就略過
    if (UImage* Grid = UiStyle::TexImage(WidgetTree, TEXT("A_v3_orb_grid"), FVector2D(Art, Art)))
    { Grid->SetVisibility(ESlateVisibility::HitTestInvisible); Add(Grid, Art); }
    UImage* Ring = UiStyle::TexImage(WidgetTree, TEXT("A_v3_orb_ring"), FVector2D(Art, Art));
    Ring->SetVisibility(ESlateVisibility::HitTestInvisible);
    Add(Ring, Art);
    if (UImage* Ring2 = UiStyle::TexImage(WidgetTree, TEXT("A_v3_orb_ring"), FVector2D(Art, Art)))   // 疊第二層加亮環（檢查表 A15 #27/#28：環偏細偏暗）
    { Ring2->SetVisibility(ESlateVisibility::HitTestInvisible); Ring2->SetColorAndOpacity(FLinearColor(1.f, 0.85f, 0.95f, 0.9f)); Add(Ring2, Art); }
    if (UImage* Ring3 = UiStyle::TexImage(WidgetTree, TEXT("A_v3_orb_ring"), FVector2D(Art, Art)))   // 第三層同尺寸疊加（只加亮加粗，不另成一圈）（示意圖環粗而發光，我們偏細）
    { Ring3->SetVisibility(ESlateVisibility::HitTestInvisible); Ring3->SetColorAndOpacity(FLinearColor(1.f, 0.55f, 0.55f, 0.5f)); Add(Ring3, Art); }
    if (UImage* Stars = UiStyle::TexImage(WidgetTree, TEXT("A_v3_orb_stars"), FVector2D(Art, Art)))   // 四向星點（環前、固定）
    { Stars->SetVisibility(ESlateVisibility::HitTestInvisible); Add(Stars, Art); }
    if (UImage* Curl = UiStyle::TexImage(WidgetTree, TEXT("A_v3_tab_upper"), FVector2D(Art * 0.42f, Art * 0.24f)))   // 球右上的橘色小捲（檢查表 A15 #30）
    {
        Curl->SetVisibility(ESlateVisibility::HitTestInvisible);
        if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(O->AddChild(Curl)))
        { S->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f)); S->SetAlignment(FVector2D(0.5f, 0.5f)); S->SetPosition(FVector2D(Art * 0.28f, -Art * 0.37f)); S->SetSize(FVector2D(Art * 0.42f, Art * 0.24f)); }
    }
    if (bPlus)
    {
        const float Ps = Art * 128.f / 600.f * 1.0f;   // 加號縮小（檢查表 A15 #29：原本過大）
        if (UImage* P = UiStyle::TexImage(WidgetTree, TEXT("A_orb_plus_v2"), FVector2D(Ps, Ps)))
        { P->SetVisibility(ESlateVisibility::HitTestInvisible); P->SetColorAndOpacity(FLinearColor(1.f, 0.88f, 0.72f, 0.95f)); Add(P, Ps); }
    }
    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(O->AddChild(Btn)))
    { S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f)); S->SetOffsets(FMargin(0.f)); }
    return O;
}

void USpellCircleWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (OrbInterior) { OrbAngle = FMath::Fmod(OrbAngle + OrbSpin * InDeltaTime, 360.f); OrbInterior->SetRenderTransformAngle(OrbAngle); }
}

// ─── Event handlers ───────────────────────────────────────────────────────────

void USpellCircleWidget::HandleClicked()  { if (OnClickCallback)   OnClickCallback(); }
void USpellCircleWidget::HandleHovered()  { if (OnHoverCallback)   OnHoverCallback(CachedTooltipText); }
void USpellCircleWidget::HandleUnhovered(){ if (OnUnhoverCallback) OnUnhoverCallback(); }
