#pragma once
#include "CoreMinimal.h"
#include "ItemId.h"
#include "MaterialType.h"

// 採集植物資料表（2026-12-27；docs/審查-合成與來源缺口.md G1：野莓叢）
// 沿用雜草 AWeedEntity 的模式：長在指定地表材質上的可採集 Entity，採完變「空叢」，過一段時間重新結果。
// 之後蘑菇、草藥、花只要多一列資料。數值皆【我補的，待確認】；種類名稱走資料（FName Id），不寫死在邏輯。
struct FForageDef
{
    FName         Id;
    EItemId       DropItem        = EItemId::None;
    int32         MinCount        = 1;
    int32         MaxCount        = 1;
    EMaterialType GrowOn          = EMaterialType::Grass;   // 長在哪種地表材質上
    int32         DensityPer1000  = 10;      // 每次隨機取樣成功的千分率（雜草是 10%＝100；野莓是它的 1/10＝10）
    float         RespawnSeconds  = 300.f;   // 採完後重新結果的現實秒數
    float         HarvestSeconds  = 0.5f;    // 採集時間（目前固定 0.5 秒，共用 CollectFixedTime，這欄先記資料）
};

struct SKILLCREATORCORE_API FForageRegistry
{
    static const TArray<FForageDef>& All();
    static const FForageDef* Find(FName Id);
};
