// 天氣子系統（2027-01-01；docs/plan-天氣系統.md W1＋W3）：讀遊戲時鐘與世界種子，用 Weather::Query（純函數）算出玩家所在位置的天氣，
// 提供給畫面（UWeatherOverlayWidget、HUD 預報）、符文、情緒、移速使用；並在玩家附近執行天氣的世界效果
// （潮濕／凍傷／沙塵狀態、下雨滅火、臨時積水、薄雪、落雷）。天氣本身不存檔：有種子與時鐘就能重現。
#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WeatherModel.h"
#include "UWeatherSubsystem.generated.h"

UCLASS()
class SKILLCREATORRUNTIME_API UWeatherSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    // 氣候區大小與交界淡入距離（格；你 2027-01-01 同意 160／12）
    static constexpr float RegionUnits = 160.f;
    static constexpr float FadeUnits   = 12.f;
    static constexpr float SimRadiusUnits = 32.f;   // 效果只在玩家附近這個半徑內模擬

    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UWeatherSubsystem, STATGROUP_Tickables); }
    virtual bool IsTickableInEditor() const override { return false; }

    // 目前（玩家所在位置）的天氣樣本；沒有玩家或世界時是預設值
    const Weather::FSample& GetCurrent() const { return Current; }
    const Weather::FTable&  GetTable() const { return Table; }
    const Weather::FWeatherDef* GetDominantDef() const { return Current.DominantIdx >= 0 ? &Table.Defs[size_t(Current.DominantIdx)] : nullptr; }
    FString GetDominantName() const;
    // HUD 預報文字：「晴天　28°C　風 東北 3.2 m/s　濕度 45%　UV 7（高量）　空氣品質 30（良好）　降雨機率 10%」
    FString GetForecastText() const;          // 兩行合併（除錯用）
    FString GetForecastLine1() const;         // HUD 第一行：天氣、氣溫、風向風速、濕度
    FString GetForecastLine2() const;         // HUD 第二行：紫外線、空氣品質、降雨機率
    bool  IsPlayerExposed() const { return bPlayerExposed; }   // 玩家頭頂沒有遮蔽（畫面的雨雪在室內淡出用）
    float GetMoveSpeedMul() const { return bPlayerExposed ? Current.MoveSpeedMul : 1.f; }   // 玩家移速用（沙塵暴、暴風雪變慢）

    // 某個世界位置（tile XZ）的天氣（含氣候區交界混合與覆寫）
    Weather::FSample SampleAt(double TileX, double TileZ) const;

    // 領域圖騰「天候操控」、除錯指令用：在半徑內強制某個事件天氣（WeatherId 空＝晴）；Seconds 後結束
    void AddOverride(FVector2D CenterTile, float RadiusTiles, FName WeatherId, float Seconds, float Intensity = 1.f);
    void ClearOverrides() { Overrides.Reset(); }

    // 事件（給畫面、音效用）
    DECLARE_MULTICAST_DELEGATE_TwoParams(FOnWeatherChanged, FName /*新的主要天氣 Id*/, FName /*舊的*/);
    FOnWeatherChanged OnWeatherChanged;
    DECLARE_MULTICAST_DELEGATE_OneParam(FOnLightning, float /*與玩家的距離（格）*/);
    FOnLightning OnLightning;

    // 世界座標 → 風「吹往」的方向單位向量（水平）；畫面讓雨雪順風傾斜用
    FVector2D GetWindVector() const;

private:
    struct FOverride { FVector2D Center; float Radius = 0.f; int32 DefIdx = -1; double ExpireTime = 0.0; float Intensity = 1.f; };
    Weather::FTable Table = Weather::DefaultTable();
    Weather::FSample Current;
    FName CurrentId;
    TArray<FOverride> Overrides;
    TMap<FIntPoint, Weather::FClimate> ClimateCache;
    float RefreshTimer = 0.f;
    bool  bPlayerExposed = true;
    // 世界效果計時
    float StatusTimer = 0.f, LightningTimer = 5.f, SnowAcc = 0.f, PuddleAcc = 0.f;
    struct FPuddle { FIntVector Pos; float TimeLeft = -1.f; };
    TArray<FPuddle> Puddles;
    TMap<FString, double> StatusLast;   // （天氣:效果）上次施加狀態的世界時間

    Weather::FClimate ClimateOfCell(int32 CX, int32 CZ);
    Weather::FSample CellSample(int32 CX, int32 CZ, int64 Ticks, double WX, double WZ);
    int64 NowTicks() const;
    bool  GetPlayerTile(FIntVector& Out, class ICombatant** OutC = nullptr) const;
    void  RunEffects(float Dt, const FIntVector& PlayerTile);
    void  ApplyStatusEffect(const Weather::FEffect& E, const Weather::FWeatherDef& Def, const FIntVector& PlayerTile);
    void  TickSnow(float Dt, const Weather::FEffect& E, const FIntVector& PlayerTile);
    void  TickPuddles(float Dt, const Weather::FEffect* E, const FIntVector& PlayerTile);
    void  TickLightning(float Dt, const Weather::FEffect& E, const FIntVector& PlayerTile);
    class AVoxelWorldActor* Voxel();
    TWeakObjectPtr<class AVoxelWorldActor> VoxelCache;
};
