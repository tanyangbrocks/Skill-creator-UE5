#pragma once
#include "CoreMinimal.h"

// 動作刻印編號 → 執行器的對照（2027-01-02，docs/plan-技能施放系統性修復.md）。
// 過去 DispatchAction 比對的編號（act_fire_projectile、act_morph_apply、act_summon_entity、act_domain_activate）
// 資料庫裡根本沒有，對應的執行器整段走不到。改成依資料庫真實編號分派，並由自動測試
// （SkillCreatorRuntime.Spell.ActionRoutes）檢查「資料庫裡每個 act_* 都有去處或明列為尚未支援」。
namespace SpellActionRoute
{
    enum class ERoute : uint8
    {
        None,          // 沒有執行器（DispatchAction 會在 log 記 Warn）
        Area,          // act_area_*
        Technique,     // act_technique_*
        Projectile,    // act_projectile_*／舊 act_fire_projectile
        Morph,         // act_morph_*／舊 act_morph_apply
        Displacement,  // act_dash／teleport／dodge／portal
        Summon,        // act_summon_*／舊 act_summon_entity
        Zone,          // act_zone
        ZoneDispel,    // act_zone_dispel
        Domain,        // act_domain_barrier／terrain／weather／舊 act_domain_activate
        Passive,       // act_passive_*：施放時不做事（被動由別處偵測）
    };

    inline ERoute Of(const FString& Id)
    {
        if (Id == TEXT("act_area_fan") || Id == TEXT("act_area_around") || Id == TEXT("act_area_distant") || Id == TEXT("act_area_beam")) return ERoute::Area;
        if (Id == TEXT("act_technique_sword") || Id == TEXT("act_technique_punch") || Id == TEXT("act_technique_shield")) return ERoute::Technique;
        if (Id == TEXT("act_fire_projectile") || Id.StartsWith(TEXT("act_projectile_"))) return ERoute::Projectile;
        if (Id == TEXT("act_morph_apply") || Id.StartsWith(TEXT("act_morph_"))) return ERoute::Morph;
        if (Id == TEXT("act_dash") || Id == TEXT("act_teleport") || Id == TEXT("act_dodge") || Id == TEXT("act_portal")) return ERoute::Displacement;
        if (Id == TEXT("act_summon_entity") || Id.StartsWith(TEXT("act_summon_"))) return ERoute::Summon;
        if (Id == TEXT("act_zone")) return ERoute::Zone;
        if (Id == TEXT("act_zone_dispel")) return ERoute::ZoneDispel;
        if (Id == TEXT("act_domain_activate") || Id == TEXT("act_domain_barrier") || Id == TEXT("act_domain_terrain") || Id == TEXT("act_domain_weather")) return ERoute::Domain;
        if (Id.StartsWith(TEXT("act_passive_"))) return ERoute::Passive;
        return ERoute::None;
    }
}
