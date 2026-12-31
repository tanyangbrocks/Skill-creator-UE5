#pragma once
// 握法資料表（docs/plan-角色動作與手持.md 4.3 節；2026-12-31，P1）：每種武器／工具類別怎麼拿在手上。
// 全部用 FName Id（武器類別 Id 與 CombatForms 用的同一套：none、sword、dagger、blade、halberd、spear、staff、shield、dart、bow、hammer、whip、throw、fan、
// axe、hoe、shovel、pickaxe、drill、shears、saw、brush、gun、other；另有 tool_hammer、consumable、default），不用新列舉。
// 數值是「我補的預設」，真實位置要在遊戲裡用 Grip.* 主控台指令調（見 UHeldItemComponent），調好再回填這張表。
// 物品模型約定（generate_models.py）：長軸＝物品本地 +Z，握把在 −Z 端。GripPoint＝握把中心在物品本地座標的位置（公分），會被放到手掌中心。
#include "CoreMinimal.h"
#include "ItemData.h"

namespace Grip
{
    struct FGripDef
    {
        FName Id;                              // 類別 Id
        bool  bLeftHand = false;               // 主握手（盾、弓用左手）
        FVector GripPoint = FVector::ZeroVector;   // 握點（物品本地，公分）
        FRotator Rot = FRotator::ZeroRotator;  // 物品相對於手骨頭的旋轉
        float Scale = 1.f;
        bool  bTwoHanded = false;              // 雙手：另一隻手用 IK 抓第二握點
        FVector SecondGripPoint = FVector::ZeroVector;   // 第二握點（物品本地，公分）
        FRotator SecondGripRot = FRotator::ZeroRotator;  // 另一隻手掌相對於物品的旋轉（IK 目標）
        FName FingerPose;                      // 手指姿勢 Id（grip_handle、grip_pole、grip_strap、pinch…）；姿勢動畫由 P3 之後產生，沒有就不套
        FName HoldPose;                        // 待機持握姿勢 Id（動畫藍圖用：hold_1h_blade、hold_2h_pole、hold_shield、hold_bow、hold_tool、hold_light、none）
    };

    // 武器類別列舉 → Id（與 CombatForms 用的同一套；None＝none、盾／弓／鞭／鏢／投／槍械各有自己的 Id）
    SKILLCREATORCORE_API FName ClassIdOf(EWeaponCategory C);
    SKILLCREATORCORE_API FName ClassIdOf(EToolCategory C);
    // 一件物品的握法：武器類別優先（取第一個），其次工具類別，其次消耗品（吃喝、藥水）；都不是就 default
    SKILLCREATORCORE_API const FGripDef& ForItem(const FItemData& Item);
    SKILLCREATORCORE_API const FGripDef& ForClass(FName ClassId);   // 查不到回 default
    SKILLCREATORCORE_API const TArray<FGripDef>& All();
    // 空手（沒拿東西）用的待機姿勢 Id
    inline FName BareHandPose() { return FName(TEXT("none")); }
}
