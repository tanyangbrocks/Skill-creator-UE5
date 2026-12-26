#include "NPCBehavior.h"

static TArray<FNPCBehaviorDef> BuildBehaviors()
{
    TArray<FNPCBehaviorDef> Out;
    auto Add = [&Out](FName Id) -> FNPCBehaviorDef& { FNPCBehaviorDef& D = Out.AddDefaulted_GetRef(); D.SubtypeId = Id; return D; };

    // 游蕩詩人（唯一會被生成的子類；規格：可能出現在任何地方、做出任何行為，被攻擊會反擊）
    { FNPCBehaviorDef& D = Add(TEXT("WanderingBard")); D.OnHurt = ENPCHurtReaction::Fight; D.InteractKind = TEXT("Talk");
      D.StartItems.Add(TPair<EItemId,int32>(EItemId::ConsumableBerry, 3));       // 【我補的】隨身乾糧
      // 【我補的，待確認】詩人的固有身份：多半帶一把輕便武器、隨機穿一部分皮甲、會一招隨機的技能
      D.ItemPicks.Add({TEXT("bard_weapon"), 1, 0.6f});
      D.ItemPicks.Add({TEXT("leather_head"),  1, 0.5f});
      D.ItemPicks.Add({TEXT("leather_chest"), 1, 0.5f});
      D.ItemPicks.Add({TEXT("leather_legs"),  1, 0.4f});
      D.ItemPicks.Add({TEXT("leather_feet"),  1, 0.4f});
      D.SpellPicks.Add({TEXT("bard_spells"), 1, 1.f}); }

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

// ── 物品池（【我補的，待確認】；名稱與內容之後依世界觀調整）──
static TMap<FName, TArray<FNPCItemPoolEntry>> BuildPools()
{
    TMap<FName, TArray<FNPCItemPoolEntry>> P;
    auto Add = [&P](const TCHAR* Id, EItemId Item, float W, int32 N = 1) { P.FindOrAdd(FName(Id)).Add({Item, N, W}); };
    Add(TEXT("bard_weapon"), EItemId::WeaponWoodSword,  3.f);
    Add(TEXT("bard_weapon"), EItemId::WeaponStoneSword, 1.f);
    Add(TEXT("leather_head"),  EItemId::EquipLeatherHelmet, 1.f);
    Add(TEXT("leather_chest"), EItemId::EquipLeatherArmor,  1.f);
    Add(TEXT("leather_legs"),  EItemId::EquipLeatherPants,  1.f);
    Add(TEXT("leather_feet"),  EItemId::EquipLeatherBoots,  1.f);
    return P;
}

const TMap<FName, TArray<FNPCItemPoolEntry>>& FNPCItemPoolRegistry::All()
{
    static const TMap<FName, TArray<FNPCItemPoolEntry>> Pools = BuildPools();
    return Pools;
}

const TArray<FNPCItemPoolEntry>& FNPCItemPoolRegistry::Get(FName PoolId)
{
    static const TArray<FNPCItemPoolEntry> Empty;
    const TArray<FNPCItemPoolEntry>* Found = All().Find(PoolId);
    return Found ? *Found : Empty;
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
