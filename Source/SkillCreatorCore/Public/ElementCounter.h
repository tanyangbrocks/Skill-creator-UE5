#pragma once
#include "CoreMinimal.h"
#include "ElementType.h"

// 元素克制（設定：docs/設定-元素作用與克制.md §三、§四）
// 規則：對方的一個元素剋制自己的一個元素＝1 次克制。
//   攻方對守方有 N 次克制（N>=1）：攻方打守方 ×2N；
//   否則守方對攻方有 N 次克制（N>=1）：攻方打守方 ×1/(2N)；
//   上限 4 次（×8／×1/8）；同時互有克制時用「攻剋守次數」。
// 純邏輯、無 UObject；元素集合 = 天生元素 + 有效附著。
namespace ElementCounter
{
    constexpr int32 MaxCounterCount = 4;

    // A 是否克 B（單向關係與互剋都算；互剋＝雙向皆 true）
    inline bool Counters(ESkillElementType A, ESkillElementType B)
    {
        using E = ESkillElementType;
        switch (A)
        {
        case E::Metal:   return B == E::Ice;
        case E::Wood:    return B == E::Earth || B == E::Water || B == E::Poison;
        case E::Water:   return B == E::Fire;
        case E::Fire:    return B == E::Metal || B == E::Wood || B == E::Ice;
        case E::Earth:   return B == E::Thunder || B == E::Wind;
        case E::Ice:     return B == E::Water || B == E::Wind || B == E::Fire;
        case E::Wind:    return B == E::Earth || B == E::Poison;
        case E::Light:   return B == E::Dark;
        case E::Dark:    return B == E::Light;
        case E::Thunder: return B == E::Poison;
        case E::Poison:  return B == E::Earth || B == E::Wood;
        default:         return false;
        }
    }

    // 攻方元素集合對守方元素集合的克制次數（集合內重複元素只算一次；None 忽略）
    inline int32 CountCounters(const TArray<ESkillElementType>& Atk, const TArray<ESkillElementType>& Def)
    {
        TSet<ESkillElementType> A, D;
        for (ESkillElementType E : Atk) if (E != ESkillElementType::None) A.Add(E);
        for (ESkillElementType E : Def) if (E != ESkillElementType::None) D.Add(E);
        int32 N = 0;
        for (ESkillElementType a : A)
            for (ESkillElementType d : D)
                if (Counters(a, d)) ++N;
        return N;
    }

    // 攻方打守方的傷害倍率
    inline float DamageMultiplier(const TArray<ESkillElementType>& Atk, const TArray<ESkillElementType>& Def)
    {
        const int32 Forward = FMath::Min(CountCounters(Atk, Def), MaxCounterCount);
        if (Forward > 0) return 2.f * Forward;
        const int32 Back = FMath::Min(CountCounters(Def, Atk), MaxCounterCount);
        if (Back > 0) return 1.f / (2.f * Back);
        return 1.f;
    }
}
