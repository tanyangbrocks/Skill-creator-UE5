#pragma once
// 動作表（docs/plan-角色動作與手持.md 4.2、4.5 節；2026-12-31，P2）：「播哪個動作」的資料。
// 戰鬥、技能、互動系統只說動作 Id（例如 roll、attack_light、wave），不管動畫細節；這張表決定用哪個動畫序列（透過素材登記表的動畫代號）、播在哪個插槽、淡入淡出多久。
// AnimKey＝素材登記表（UGameAssetRegistry::PlayerAnims）的代號；目前只有 Punch 有真的動畫，其餘代號是「預留」：登記表裡沒有就不播（呼叫端退回舊做法或略過），
// P3 以後新增動畫序列時，只要把序列登記進表就會自動生效，不用改程式。
// 依武器類別變化：先找「<動作 Id>.<武器類別 Id>」（例 attack_light.sword），找不到再用「<動作 Id>」。
#include "CoreMinimal.h"

namespace Action
{
    enum class ESlot : uint8 { UpperBody, FullBody };   // 上半身（可邊走邊做）、全身（蓋掉移動動畫）

    struct FActionDef
    {
        FName Id;
        FName AnimKey;              // 素材登記表代號；NAME_None＝沒有對應動畫
        ESlot Slot = ESlot::UpperBody;
        float BlendIn = 0.15f, BlendOut = 0.2f;
        float PlayRate = 1.f;
        bool  bLocksMovement = false;   // 播放期間是否鎖移動（翻滾、滑鏟自己有衝量，不鎖；睡覺、死亡鎖）
        FString Note;
    };

    SKILLCREATORCORE_API const FActionDef* Find(FName Id);
    // 依武器類別找變體：<Id>.<武器類別> 優先，其次 <Id>；動作表裡兩者都沒有回 nullptr
    SKILLCREATORCORE_API const FActionDef* FindForWeapon(FName Id, FName WeaponClass);
    SKILLCREATORCORE_API const TArray<FActionDef>& All();
    SKILLCREATORCORE_API FName SlotName(ESlot S);   // 動畫藍圖裡的插槽名稱：UpperBody、FullBody
}
