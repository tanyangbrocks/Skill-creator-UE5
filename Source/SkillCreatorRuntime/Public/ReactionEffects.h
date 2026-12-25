#pragma once
#include "CoreMinimal.h"

class AActor;
class ICombatant;

// 元素反應的「世界效果＋實體效果」執行器（2026-12-25）
// 對象：docs/設定-元素作用與克制.md §九 的 33 條（我填的）＋ 雷爆、濃霧、超導、閃耀、調和、腐化、凋零。
// 入口：UElementalAuraComponent::ApplyReactionEntityEffects 在反應成立時呼叫 Trigger。
// 反應點＝目標實體所在格（腳下）；方向（鋒嘯、寒潮…）＝施放者→目標，沒有施放者就用「目標面向的反方向」。
// 世界效果走材質轉換、材質臨時屬性覆蓋（FTileOverride）與現象系統（UPhenomenonSubsystem）。
// 已有自己實作的反應（燃燒、融化、超載）不在這裡。
class SKILLCREATORRUNTIME_API FReactionEffects
{
public:
    // 這個反應名稱是否由本執行器處理
    static bool Handles(const FString& ReactionName);
    // 執行；Owner＝承受反應的實體（用登記表找 ICombatant）；Caster 可為 nullptr。回傳是否有處理。
    static bool Trigger(const FString& ReactionName, AActor* Owner, ICombatant* Caster = nullptr);
};
