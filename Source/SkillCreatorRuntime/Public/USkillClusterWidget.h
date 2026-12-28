#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "USkillClusterWidget.generated.h"

// 右下角技能 HUD 的一格（2026-12-27）
struct FSkillTileData
{
    FString Label;                 // 圖示上的字（技能名稱第一個字）
    bool  bUsable = true;          // 現在能用；不能用就變暗
    bool  bActive = false;         // 目前選中的主動技能欄位（金框）
    float CooldownRemaining = 0.f; // 冷卻倒數（秒）；> 0 時圖示變暗並顯示倒數
    float GatherPct = -1.f;        // 集氣進度 0～1；< 0＝這個技能沒有集氣
    int32 Charges = 1;             // 可儲存式：目前可用次數
    int32 MaxCharges = 1;          // 可儲存式：上限（> 1 才顯示右上角計數）
    bool  bStageRing = false;      // 分段進行中、還不是最後一段：外圍旋轉光環
    bool  bToggle = false;         // 開關切換技能
    bool  bToggleOn = false;       // 開著：外圍旋轉光環（同分段光環）；關著（bToggle 但沒開）：稍微變暗
};

// 技能 HUD 叢集：所有已儲存且有效的技能（主動、被動）統一顯示在右下角，排列依數量
// 1 單個；2 豎排；3 正三角；4 正方；5 五角星；6 六芒星；7 六芒星加中心；8 兩排豎的；9 九宮格；10 兩排豎的；更多＝方格。
// NativePaint 程式化繪製（不需 WBP）。
UCLASS()
class SKILLCREATORRUNTIME_API USkillClusterWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void SetTiles(const TArray<FSkillTileData>& InTiles) { Tiles = InTiles; }

    // 排列：回傳每一格的中心位置（以叢集中心為原點、單位＝像素），順序＝輸入順序（技能頁面的順序）。
    // 各圖型的順序【我定的】：三角、五角星、六芒星從最上面的點順時針；七個＝六芒星順時針再加中心；
    // 四個從左上順時針；兩排豎的先左排由上而下再右排；九宮格由左到右、由上而下。
    static void LayoutPositions(int32 Count, float Spacing, TArray<FVector2f>& Out);

protected:
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
        const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
    TArray<FSkillTileData> Tiles;
};
