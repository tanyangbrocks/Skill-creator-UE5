#include "ForageDef.h"

const TArray<FForageDef>& FForageRegistry::All()
{
    static const TArray<FForageDef> Table = []()
    {
        TArray<FForageDef> Out;
        FForageDef Berry;
        Berry.Id = TEXT("berry_bush");
        Berry.DropItem = EItemId::ConsumableBerry;
        Berry.MinCount = 1; Berry.MaxCount = 3;          // 【我補的】掉 1～3 個
        Berry.GrowOn = EMaterialType::Grass;
        Berry.DensityPer1000 = 10;                       // 【我補的】約雜草的 1/10
        Berry.RespawnSeconds = 300.f;                    // 【我補的】300 秒重新結果
        Out.Add(Berry);
        return Out;
    }();
    return Table;
}

const FForageDef* FForageRegistry::Find(FName Id)
{
    for (const FForageDef& D : All()) if (D.Id == Id) return &D;
    return nullptr;
}
