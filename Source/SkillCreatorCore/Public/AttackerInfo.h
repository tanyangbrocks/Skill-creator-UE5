#pragma once
#include "CoreMinimal.h"
#include "ElementType.h"

// 攻擊者資訊（2026-12-24；傷害管線簽章新增的尾端選用參數）
// 由 FCombatResolver::MakeAttackerInfo 從攻擊者實體填入；沒有攻擊者實體的傷害（環境火、持續傷害 DoT 等）傳 nullptr，
// 此時克制只用「這次傷害帶的元素」、也沒有攻擊力懲罰。
//   AttackPenalty：攻擊者身上狀態的攻擊力懲罰（虛弱、恐懼…），0～1，傷害乘上 (1 - AttackPenalty)
//   Elements     ：攻擊者實體目前的元素集合（天生元素＋有效附著），併入元素克制的攻方元素
struct FAttackerInfo
{
    float AttackPenalty = 0.f;
    float HitRatePenalty = 0.f;      // 命中率懲罰（沙塵）；只影響物理傷害的命中判定
    TArray<ESkillElementType> Elements;
};
