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

void UStatsWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
    WidgetTree->RootWidget = Root;

    // 左上角面板（自動高度）
    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
    {   // A_14：圓角半透明框＋淡橘細邊
        FSlateBrush B; B.DrawAs = ESlateBrushDrawType::RoundedBox; B.TintColor = FSlateColor(FLinearColor(0.07f, 0.05f, 0.22f, 0.55f));
        B.OutlineSettings.CornerRadii = FVector4(18.f, 18.f, 18.f, 18.f);
        B.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        B.OutlineSettings.Color = FSlateColor(FLinearColor(1.f, 0.62f, 0.4f, 0.45f)); B.OutlineSettings.Width = 1.2f;
        Panel->SetBrush(B);
    }
    Panel->SetPadding(FMargin(18.f, 14.f));
    Root->AddChild(Panel);
    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Panel->Slot))
    {
        S->SetAnchors(FAnchors(0.f, 0.f, 0.f, 0.f));
        S->SetPosition(FVector2D(8.f, 8.f));
        S->SetSize(FVector2D(440.f, 470.f));
        S->SetAutoSize(false);
    }

    ContentLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ContentLabel"));
    {
        FSlateFontInfo F = ContentLabel->GetFont();
        F.Size = 13;
        ContentLabel->SetFont(F);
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
        FString::Printf(TEXT("═══ 角色數值 [C 關閉] ═══\n")) +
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
