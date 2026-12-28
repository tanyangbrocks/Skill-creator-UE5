#pragma once
#include "CoreMinimal.h"

// ══════════════════════════════════════════════════════════════════
//  MP 類型的優先級表（設計稿 §11.1：不同 MP 類型有優先級；世界觀「待角色設計時定義」）
//  「能量層次」七層（2026-12-28 你定案，docs/設定-能量層次.md）：1 最弱（武道、法道、詭道、技能、職業、超能）、2（仙道、意道、魂道、魔法、妖力、神聖力、源能）、
//  3（奧術）、4（星能）、5（概念）、6（神力）、7（尋能）；5～7 是照設定的「法則控制優先權」排的（尋能＞神力＞概念＞星能）。
//  預設表放在 ManaPriority.cpp（牽扯世界觀，之後會調整；演算法只認數字）。多個 MP 類型混用的技能，判定時取最高層（FManaPriority::MaxOf）。
//  MP 類型 key 沒登記（或 None）＝0。
// ══════════════════════════════════════════════════════════════════
class ABILITYSYSTEM_API FManaPriority
{
public:
    static int32 Of(FName ManaKey);
    static void  Set(FName ManaKey, int32 Priority);
    static void  Reset();           // 清空（測試用）
    static void  LoadDefaults();    // 載入預設表（第一次使用時自動載入）
    // 多個 MP 類型混用：取最高層（沒有任何類型＝0）
    static int32 MaxOf(const TArray<FName>& ManaKeys);
    // 我方的 MP 類型優先級至少等於對方，才能解除／抵擋對方的領域
    static bool  AtLeast(int32 Mine, int32 Theirs) { return Mine >= Theirs; }
};
