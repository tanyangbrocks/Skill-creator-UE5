#pragma once
#include "CoreMinimal.h"
#include "ElementType.generated.h"

// 蒼究元素體系（對應 Godot ElementType.cs）
// 注意：EElementType 已被 SlateCore 佔用，改用 ESkillElementType
UENUM(BlueprintType)
enum class ESkillElementType : uint8
{
    None    = 0,
    Metal   = 1,
    Wood    = 2,
    Water   = 3,
    Fire    = 4,
    Earth   = 5,
    Ice     = 6,
    Wind    = 7,
    Light   = 8,
    Dark    = 9,
    Thunder = 10,
    Poison  = 11,
};

// 技能核心（AbilitySystem）以 FName 傳遞元素，不認識 ESkillElementType。
// 遊戲端用這組函式在 FName ↔ 列舉之間轉換。名稱與列舉項目同名（維持舊技能存檔相容）。
// 對應表見 docs/split-record-skill-system.md。
namespace SkillElement
{
    inline FName ToId(ESkillElementType E)
    {
        switch (E)
        {
        case ESkillElementType::Metal:   return FName(TEXT("Metal"));
        case ESkillElementType::Wood:    return FName(TEXT("Wood"));
        case ESkillElementType::Water:   return FName(TEXT("Water"));
        case ESkillElementType::Fire:    return FName(TEXT("Fire"));
        case ESkillElementType::Earth:   return FName(TEXT("Earth"));
        case ESkillElementType::Ice:     return FName(TEXT("Ice"));
        case ESkillElementType::Wind:    return FName(TEXT("Wind"));
        case ESkillElementType::Light:   return FName(TEXT("Light"));
        case ESkillElementType::Dark:    return FName(TEXT("Dark"));
        case ESkillElementType::Thunder: return FName(TEXT("Thunder"));
        case ESkillElementType::Poison:  return FName(TEXT("Poison"));
        default:                         return NAME_None;
        }
    }

    inline ESkillElementType FromId(FName Id)
    {
        if (Id == FName(TEXT("Metal")))   return ESkillElementType::Metal;
        if (Id == FName(TEXT("Wood")))    return ESkillElementType::Wood;
        if (Id == FName(TEXT("Water")))   return ESkillElementType::Water;
        if (Id == FName(TEXT("Fire")))    return ESkillElementType::Fire;
        if (Id == FName(TEXT("Earth")))   return ESkillElementType::Earth;
        if (Id == FName(TEXT("Ice")))     return ESkillElementType::Ice;
        if (Id == FName(TEXT("Wind")))    return ESkillElementType::Wind;
        if (Id == FName(TEXT("Light")))   return ESkillElementType::Light;
        if (Id == FName(TEXT("Dark")))    return ESkillElementType::Dark;
        if (Id == FName(TEXT("Thunder"))) return ESkillElementType::Thunder;
        if (Id == FName(TEXT("Poison")))  return ESkillElementType::Poison;
        return ESkillElementType::None;
    }
}
