#pragma once
// 容器資料表（2026-12-31；docs/設定-定義圖騰與呼叫.md §五）：容器的名稱、顏色、字樣，以及它的「專屬動作」。
// 面板的「特殊修飾」與「動作」兩個分頁都從這份表產生分組（順序、顏色、名稱一致）；新增容器＝加一列，不用改面板。
// 專屬動作＝只在回應該容器的定義圖騰裡有意義的動作（引擎流程刻印 DefId）。
#include "CoreMinimal.h"

struct FContainerDef
{
    FName          Id;          // technique／projectile／zone／summon／mark／form（與 SpecialModKind 回傳值相同）
    FString        Name;        // 戰技／投射物／領域／召喚物／標記／型態
    uint32         Rgb = 0;
    FString        Glyph;
    TArray<FName>  ExclusiveActions;   // 專屬動作的引擎刻印 DefId
};

struct ABILITYSYSTEM_API FContainerRegistry
{
    static const TArray<FContainerDef>& All();
    static const FContainerDef* Find(FName Id);
    // 某個動作是哪個容器的專屬動作；通用動作回傳 NAME_None
    static FName ContainerOfAction(FName EngineActionId);
};
