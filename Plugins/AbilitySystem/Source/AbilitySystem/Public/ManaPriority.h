#pragma once
#include "CoreMinimal.h"

// ══════════════════════════════════════════════════════════════════
//  MP 類型的優先級表（設計稿 §11.1：不同 MP 類型有優先級；世界觀「待角色設計時定義」）
//  現在沒有任何資料：每種 MP 類型都是 0，所以所有 MP 類型優先級相同、「至少等於」永遠成立（2026-12-28）。
//  之後有設定，只要呼叫 Set 填表（或從資料檔載入），解除領域、抵擋領域的判斷就會自動生效，不用改邏輯。
//  MP 類型 key 沒登記（或 None）＝0。
// ══════════════════════════════════════════════════════════════════
class ABILITYSYSTEM_API FManaPriority
{
public:
    static int32 Of(FName ManaKey);
    static void  Set(FName ManaKey, int32 Priority);
    static void  Reset();   // 清空（測試用）
    // 我方的 MP 類型優先級至少等於對方，才能解除／抵擋對方的領域
    static bool  AtLeast(int32 Mine, int32 Theirs) { return Mine >= Theirs; }
};
