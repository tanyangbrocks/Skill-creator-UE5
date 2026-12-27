#pragma once
#include "CoreMinimal.h"

// 死亡規則（2026-12-27 你定：死亡先不掉錢，以後能調難度）。數值是資料，不寫死在死亡邏輯裡；
// 之後難度選項只要改這份資料。目前玩家死亡的流程還沒有讀它（因為預設 0＝不掉錢）；做難度選項時在死亡處理呼叫即可。
struct FDeathRules
{
    float MoneyDropFraction = 0.f;   // 死亡時掉落錢袋的比例（0＝不掉）
    float ItemDropFraction  = 0.f;   // 死亡時掉落物品的比例（0＝不掉；目前玩家死亡的現有行為不在這裡管）
};

struct SKILLCREATORCORE_API FDeathRulesRegistry
{
    static FDeathRules& Current() { static FDeathRules R; return R; }   // 難度選項之後改這個
};
