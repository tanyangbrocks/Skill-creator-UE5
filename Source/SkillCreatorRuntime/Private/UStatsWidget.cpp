#include "UStatsWidget.h"
#include "UEquipmentComponent.h"
#include "ItemRegistry.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/Border.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "SlateBrushHelpers.h"
#include "UiStyleAssets.h"
#include "Components/Image.h"

void UStatsWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
    WidgetTree->RootWidget = Root;

    // 外框柔光（檢查表 A14 #18）：面板後方疊三圈逐漸變淡的圓角紫粉細框，由內向外擴 3／6／9 px
    for (int32 k = 3; k >= 1; --k)
    {
        UBorder* Glow = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
        FSlateBrush G; G.DrawAs = ESlateBrushDrawType::RoundedBox; G.TintColor = FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.f));
        const float R = 22.f + 3.f * k;
        G.OutlineSettings.CornerRadii = FVector4(R, R, R, R);
        G.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        G.OutlineSettings.Color = FSlateColor(FLinearColor(0.78f, 0.42f, 0.95f, 0.26f / k));
        G.OutlineSettings.Width = 3.f;
        Glow->SetBrush(G);
        Glow->SetVisibility(ESlateVisibility::HitTestInvisible);
        Root->AddChild(Glow);
        if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Glow->Slot))
        {
            S->SetAnchors(FAnchors(0.f, 0.f, 0.245f, 0.51f));
            S->SetOffsets(FMargin(6.f - 3.f * k, 12.f - 3.f * k, -3.f * k, -3.f * k));
            S->SetAutoSize(false);
        }
    }
    // 左上角面板（自動高度）
    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
    {   // A_14：圓角半透明框＋淡橘細邊
        FSlateBrush B; B.DrawAs = ESlateBrushDrawType::RoundedBox; B.TintColor = FSlateColor(FLinearColor::FromSRGBColor(FColor(26, 18, 74, 200)));
        B.OutlineSettings.CornerRadii = FVector4(22.f, 22.f, 22.f, 22.f);
        B.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        B.OutlineSettings.Color = FSlateColor(FLinearColor(0.78f, 0.45f, 0.95f, 0.9f)); B.OutlineSettings.Width = 2.0f;   // 示意圖：圓角紫粉柔光邊（檢查表 A14 #18）
        Panel->SetBrush(B);
    }
    Panel->SetPadding(FMargin(18.f, 14.f));
    Root->AddChild(Panel);
    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Panel->Slot))
    {
        // A_14 #18：約五分之一寬（293×376／1586×992）；留在頁面左上
        S->SetAnchors(FAnchors(0.f, 0.f, 0.245f, 0.51f));
        S->SetOffsets(FMargin(6.f, 12.f, 0.f, 0.f));
        S->SetAutoSize(false);
    }
    Panel->SetClipping(EWidgetClipping::ClipToBounds);
    // #19 右上小雲、#20 右下橘筆（A05 小如意；右下用垂直翻轉）
    if (UImage* Cl = UiStyle::TexImage(WidgetTree, TEXT("A_rep_ruyi_corner_v1"), FVector2D(96.f, 40.f)))
    {
        Cl->SetVisibility(ESlateVisibility::HitTestInvisible);
        Root->AddChild(Cl);
        if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Cl->Slot))
        { S->SetAnchors(FAnchors(0.245f, 0.f, 0.245f, 0.f)); S->SetPosition(FVector2D(-72.f, 0.f)); S->SetSize(FVector2D(96.f, 40.f)); S->SetZOrder(3); }
    }
    if (UImage* Br = UiStyle::TexImage(WidgetTree, TEXT("A_rep_ruyi_corner_v1"), FVector2D(70.f, 30.f)))
    {
        Br->SetVisibility(ESlateVisibility::HitTestInvisible);
        Br->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
        Br->SetRenderTransform(FWidgetTransform(FVector2D::ZeroVector, FVector2D(1.f, -1.f), FVector2D::ZeroVector, 0.f));
        Root->AddChild(Br);
        if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Br->Slot))
        { S->SetAnchors(FAnchors(0.245f, 0.51f, 0.245f, 0.51f)); S->SetPosition(FVector2D(-52.f, 2.f)); S->SetSize(FVector2D(70.f, 30.f)); S->SetZOrder(3); }
    }

    ContentLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ContentLabel"));
    {
        FSlateFontInfo F = ContentLabel->GetFont();
        F = UiStyle::SerifFont(12, F);
        ContentLabel->SetFont(F);
        ContentLabel->SetAutoWrapText(false);   // 示意圖裝備行不折行（檢查表 A14 #26）
        ContentLabel->SetLineHeightPercentage(0.78f);   // 示意圖行距較緊（約 12px／15px）
    }
    ContentLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.85f, 0.90f)));
    Panel->AddChild(ContentLabel);
}

void UStatsWidget::Refresh(const FCharacterStats& Stats, float Hp, float MaxHp,
                            float Mp, float MaxMp, int32 Level, FString TierName,
                            const UEquipmentComponent* Equip)
{
    if (!ContentLabel) return;

    // 2026-06-23：裝備欄改成動態跑 FEquipmentSlotRegistry 全部欄位，不寫死武器/防具/飾品
    FString EquipLine;
    for (const FEquipmentSlotDef& Def : FEquipmentSlotRegistry::GetAll())
    {
        const EItemId Eq = Equip ? Equip->GetEquipped(Def.Id) : EItemId::None;
        const FString Name = Eq != EItemId::None ? FItemRegistry::Get(Eq).DisplayName.ToString() : TEXT("─");
        EquipLine += FString::Printf(TEXT("  %s：%s"), *Def.DisplayName.ToString(), *Name);
    }

    float TotalMp = MaxMp;   // 呼叫端傳進來的 MaxMp 已含裝備 MP 加成（ASkillCreatorCharacter::GetMaxMp，2026-12-25）

    FString Text =
        FString::Printf(TEXT("=== 角色數值 [C 開關] ===\n")) +
        FString::Printf(TEXT("【LV %d  %s】\n"), Level, *TierName) +
        FString::Printf(TEXT("[生命/法力]\n")) +
        FString::Printf(TEXT("  HP %.0f  MP %.0f（裝備+%.0f）\n"), MaxHp, TotalMp, Equip ? Equip->GetTotalMpBonus() : 0.f) +
        FString::Printf(TEXT("  HP回復 %.1f/s  MP回復 %.1f/s\n"), Stats.HpRegenRate, Stats.MpRegenRate) +
        FString::Printf(TEXT("[戰鬥]\n")) +
        FString::Printf(TEXT("  力量 %.0f  物傷加成 %.0f%%\n"), Stats.Power, Stats.PhysicalDmgPct * 100.f) +
        FString::Printf(TEXT("  爆率 %.0f%%  爆傷倍率 ×%.1f\n"), Stats.CritRate * 100.f, Stats.CritDmgMult) +
        FString::Printf(TEXT("  吸血 %.0f%%  反傷 %.0f\n"), Stats.Lifesteal * 100.f, Stats.Thorns) +
        FString::Printf(TEXT("[防禦]\n")) +
        FString::Printf(TEXT("  物防 %.0f  能防 %.0f  裝備防禦 +%.0f\n"), Stats.PhysicalDefense, Stats.EnergyDefense, Equip ? Equip->GetTotalDefFlat() : 0.f) +
        FString::Printf(TEXT("  物減 %.0f  能減 %.0f  抗暴 %.0f%%\n"), Stats.PhysicalDamageReduction, Stats.EnergyDamageReduction, Stats.AntiCrit * 100.f) +
        FString::Printf(TEXT("[機動]\n")) +
        FString::Printf(TEXT("  移速 ×%.2f  攻速 ×%.2f\n"), Stats.MoveSpeedMult, Stats.AtkSpeedMult) +
        FString::Printf(TEXT("  命中 %.0f%%  閃避 %.0f%%\n"), Stats.HitRate * 100.f, Stats.DodgeRate * 100.f) +
        FString::Printf(TEXT("[裝備]\n")) +
        EquipLine + TEXT("\n") +
        FString::Printf(TEXT("[天賦]\n")) +
        FString::Printf(TEXT("  體魄 %d  肌力 %d  耐力 %d\n"), Stats.TalentConstitution, Stats.TalentStrength, Stats.TalentEndurance) +
        FString::Printf(TEXT("  敏捷 %d  智慧 %d  魅力 %d  幸運 %d"), Stats.TalentAgility, Stats.TalentWisdom, Stats.TalentCharisma, Stats.TalentLuck);

    ContentLabel->SetText(FText::FromString(Text));
}
