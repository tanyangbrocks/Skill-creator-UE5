#include "NPCBehavior.h"

static TArray<FNPCBehaviorDef> BuildBehaviors()
{
    TArray<FNPCBehaviorDef> Out;
    auto Add = [&Out](FName Id) -> FNPCBehaviorDef& { FNPCBehaviorDef& D = Out.AddDefaulted_GetRef(); D.SubtypeId = Id; return D; };

    // 游蕩詩人（唯一會被生成的子類；規格：可能出現在任何地方、做出任何行為，被攻擊會反擊）
    { FNPCBehaviorDef& D = Add(TEXT("WanderingBard")); D.OnHurt = ENPCHurtReaction::Fight; D.InteractKind = TEXT("Talk");
      D.StartItems.Add(TPair<EItemId,int32>(EItemId::ConsumableBerry, 3));       // 【我補的】隨身乾糧
      D.StartItems.Add(TPair<EItemId,int32>(EItemId::EquipLeatherHelmet, 1));    // 【我補的】輕裝（可裝備的出生時自動穿上）
      D.StartItems.Add(TPair<EItemId,int32>(EItemId::EquipLeatherArmor, 1)); }

    // ── 以下是示範資料列（子類「暫不實作」，不會被生成；數值我補的、之後依設計調整）──
    { FNPCBehaviorDef& D = Add(TEXT("CartMerchant"));    D.OnHurt = ENPCHurtReaction::Flee; D.InteractKind = TEXT("Trade"); D.GoodsSlots = 12; D.WanderRadiusUnits = 24.f; }
    { FNPCBehaviorDef& D = Add(TEXT("WalkingMerchant")); D.OnHurt = ENPCHurtReaction::Flee; D.InteractKind = TEXT("Trade"); D.GoodsSlots = 8;  D.WanderRadiusUnits = 24.f; }
    { FNPCBehaviorDef& D = Add(TEXT("TreasureHunterTraveler")); D.InteractKind = TEXT("Quest"); D.WanderRadiusUnits = 32.f; }
    { FNPCBehaviorDef& D = Add(TEXT("PersonSeekerTraveler"));   D.InteractKind = TEXT("Quest"); D.WanderRadiusUnits = 32.f; }
    { FNPCBehaviorDef& D = Add(TEXT("Thief"));          D.bAggressive = true; D.AggroRangeUnits = 6.f; D.MaxHp = 60.f; D.InteractKind = TEXT("Talk"); }
    { FNPCBehaviorDef& D = Add(TEXT("WantedKiller"));   D.bAggressive = true; D.AggroRangeUnits = 12.f; D.MaxHp = 120.f; D.bInteractable = false; }
    { FNPCBehaviorDef& D = Add(TEXT("Trafficker"));     D.bAggressive = true; D.AggroRangeUnits = 8.f; D.MaxHp = 80.f; }
    { FNPCBehaviorDef& D = Add(TEXT("GatheringVillager")); D.OnHurt = ENPCHurtReaction::Flee; D.WanderRadiusUnits = 12.f; }
    { FNPCBehaviorDef& D = Add(TEXT("HuntingVillager"));   D.OnHurt = ENPCHurtReaction::Fight; D.WanderRadiusUnits = 20.f; }
    { FNPCBehaviorDef& D = Add(TEXT("RefugeeChild"));      D.OnHurt = ENPCHurtReaction::Flee; D.MaxHp = 25.f; D.WanderRadiusUnits = 6.f; }
    { FNPCBehaviorDef& D = Add(TEXT("Unconscious"));       D.OnHurt = ENPCHurtReaction::None; D.bStartsUnconscious = true; D.WanderRadiusUnits = 0.f; D.MaxHp = 30.f; }
    return Out;
}

const TArray<FNPCBehaviorDef>& FNPCBehaviorRegistry::All()
{
    static const TArray<FNPCBehaviorDef> Table = BuildBehaviors();
    return Table;
}

const FNPCBehaviorDef& FNPCBehaviorRegistry::Get(FName SubtypeId)
{
    for (const FNPCBehaviorDef& D : All())
        if (D.SubtypeId == SubtypeId) return D;
    // 查不到：預設值（中立遊蕩者）；用 thread-safe 的函式內 static，SubtypeId 欄位留空
    static const FNPCBehaviorDef Default;
    return Default;
}
