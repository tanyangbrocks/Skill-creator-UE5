#pragma once
#include "CoreMinimal.h"
#include "ICombatant.h"
#include "SpecialStatusTypes.h"

// 增益（正面狀態）的統一入口（2026-12-28）：增益和異常狀態同一種東西（FAbnormalStatusEffect，極性＝正面），
// 這裡讓「任何地方」都能用名稱叫出一個增益：〔附加增益〕修飾刻印、節點圖的〔施加狀態〕動作、之後的系統。
// 增益只能給自己與非敵對實體（敵對的目標套不上）。
namespace BuffFactory
{
    // 增益的名稱（對應 AbnormalStatusId）：Deflect 偏折護盾、Stealth 隱匿、TimeHaste 加速時流、Flight 飛翔、Focus 專注、SuperArmor 霸體、Invincible 無敵
    SKILLCREATORRUNTIME_API bool IsBuff(FName Leaf);
    // Duration<=0＝各增益的預設（偏折 6、隱匿 10、加速時流 5、飛翔 10、專注 8、霸體 3、無敵 1 秒）
    SKILLCREATORRUNTIME_API TUniquePtr<FAbnormalStatusEffect> Make(FName Leaf, float Duration);
    // 套給目標（先檢查極性與敵我）；回傳是否套上。Caster 為 nullptr＝不檢查敵我
    SKILLCREATORRUNTIME_API bool ApplyTo(ICombatant& Target, const ICombatant* Caster, FName Leaf, float Duration);
    // 「施加狀態」動作的 Level 欄位轉成秒數：Level≤1 用預設，大於 1 就是秒數
    FORCEINLINE float DurationFromLevel(float Level) { return Level > 1.f ? Level : 0.f; }
}
