// 連擊畫面（2027-01-01；docs/plan-連擊系統.md 第五節）：玩家自己的連擊字＋分級火焰／電弧＋計時條＋節拍提示。
// 放在 HUD 右上角、小地圖左邊（位置由 UPlayerHUDWidget::ApplyHudLayout 設定）。全部在 NativePaint 自己畫，不需要任何 .uasset。
// 參考小羊專案（orange-sheep-daily）的連擊顯示：≥2 才顯示、每次累加彈跳、逾時淡出、30／50／75／100 分級特效。
#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UComboWidget.generated.h"

UCLASS()
class SKILLCREATORRUNTIME_API UComboWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    static constexpr float WidgetW = 240.f;
    static constexpr float WidgetH = 112.f;

    // 特效分級（資料表；門檻沿用小羊專案，你 2027-01-01 決定維持預設）：0 一般、1 紅火、2 藍火、3 藍火＋金色電弧、4 彩色火焰＋金色電弧
    struct FTierDef { int32 MinCount; bool bFlame; bool bBlue; bool bRainbow; bool bArcs; };
    static const FTierDef* TierTable(int32& OutNum);

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geo, float Dt) override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out,
                              int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
    struct FParticle { FVector2D P, V; float R, Life, MaxLife, Seed, Hue; };
    struct FArc { TArray<FVector2D> Pts; float Life, MaxLife; };

    // 顯示狀態
    int32  ShownCount = 0;      // 畫面上顯示的連擊數（離開動畫期間保持最後的數字）
    bool   bLeaving = false;
    float  LeaveT = 0.f;        // 淡出計時（0.42 秒）
    float  PopT = 1.f;          // 彈跳計時（0～0.22 秒；>= 0.22 表示沒在彈）
    float  Alpha = 0.f;
    float  Fraction = 0.f;      // 計時條剩餘比例
    int32  Tier = 0;
    double Now = 0.0;

    // 火焰與電弧
    TArray<FParticle> Particles;
    TArray<FArc> Arcs;
    float SpawnAcc = 0.f;
    float NextArcIn = 0.f;

    // 節拍提示（只在目前選中的技能含準拍打擊／連續準拍數符文或節拍加成修飾時啟用）
    bool   bBeatHint = false;
    float  BeatBpm = 120.f, BeatTol = 15.f;
    float  HintRefreshT = 0.f;
    double LastHitTime = -1.0;
    float  FlashT = 0.f; bool bFlashOn = false;
    TArray<float> RecentGaps;   // 最近幾次打擊間隔（給間隔條）

    void RefreshBeatHint();
    void SpawnFlame(float Dt);
    void SpawnArcs();
    FLinearColor FlameColor(float Ratio, float Hue) const;
    FLinearColor TextColor() const;
};
