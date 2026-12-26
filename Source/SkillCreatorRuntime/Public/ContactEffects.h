#pragma once
#include "CoreMinimal.h"
#include "MaterialRegistry.h"

class ICombatant;

// 材質接觸效果（EContactEffect）對「非玩家實體」的處理（2026-12-25）。
// 玩家有自己的處理（ASkillCreatorCharacter::ApplyEnvironmentalDamage）；這裡讓敵人也吃到：
//   元素類（燃燒、潮濕、中毒、感電、冰凍、輻射）→ 對實體附加對應元素的附著（走元素反應）
//   FogVision（蒸氣、霧氣）→ 視線遮蔽：霧；蒸氣另外每 2 秒 +1 層燒傷（沸騰反應的實體效果）
namespace ContactEffects
{
    SKILLCREATORRUNTIME_API void Apply(ICombatant& Target, const FMaterialData& BodyTileData, EMaterialType BodyTile, float DeltaTime);
}
