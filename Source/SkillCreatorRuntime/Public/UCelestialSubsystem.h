// 天體子系統（2027-01-01；docs/plan-天體系統.md）：七顆太陽＋一顆有顏色的月亮＋神明星座。
// 規則在 SkillCreatorCore 的 Celestial::（純 C++、可離線測試），這裡只負責讀遊戲時鐘、每 0.5 秒取樣、發事件、提供查詢與 console 指令。
// 目前是「簡單版」：只有資料與查詢（天空繪製、天氣與玩法連動見計畫的 C 階段）。全部資料為世界觀相關，之後會調整。
#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "CelestialModel.h"
#include "UCelestialSubsystem.generated.h"

UCLASS()
class SKILLCREATORRUNTIME_API UCelestialSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UCelestialSubsystem, STATGROUP_Tickables); }
    virtual bool IsTickableInEditor() const override { return false; }

    const Celestial::FTable&  GetTable() const { return Table; }
    const Celestial::FSample& GetCurrent() const { return Current; }
    // 指定時刻的天象（預報、Dump 用）；Ticks＝遊戲 tick
    Celestial::FSample QueryAt(int64 Ticks) const { return Celestial::Query(Table, Ticks); }

    int32 GetSunCount() const { return Current.SunCount; }                 // 現在天上有幾顆太陽
    float GetDaylight() const { return Current.Daylight; }                 // 太陽總亮度 0～1
    float GetSunAffinity(FName Element) const;                             // 天上與該元素相符的太陽強度（0～約 1 顆）
    bool  IsConjunction() const { return Current.bConjunction; }              // 七曜連珠（光元素奇景）
    float GetNightEffect(FName Stat) const;                                 // 今晚星恩／詛咒對某項（skill_exp、attack、move_speed、luck…）的加成比例（玩法端讀這個）
    float GetMonsterPowerMul() const { return Celestial::MonsterPowerMul(Table, Current); }   // 魔神夜 ×1.2
    FString GetMoonName() const { return UTF8_TO_TCHAR(Table.Moon.Name.c_str()); }
    FName GetTonightGodId() const;                                         // 今晚主星座的神明 Id（白天＝上一個夜晚／下一個夜晚的主神；None＝沒有資料）
    FName GetMoonPhaseId() const { return FName(UTF8_TO_TCHAR(Celestial::PhaseId(Current.Moon.PhaseIdx))); }
    float GetMoonIllumination() const { return Current.Moon.Illum01; }
    bool  IsDemonNight() const { return Current.bDemonNight; }
    bool  IsFullMoonNight() const { return Current.bFullMoonNight; }
    FString GetSummaryText() const;                                        // 「3 顆太陽：赤曜、瀾曜、岳曜」「瑟爾芙洛娜星座・眉月」

    // 事件
    DECLARE_MULTICAST_DELEGATE_OneParam(FOnSunCountChanged, int32);
    FOnSunCountChanged OnSunCountChanged;
    DECLARE_MULTICAST_DELEGATE_TwoParams(FOnMoonPhaseChanged, FName /*新月相 Id*/, int32 /*第幾個週期*/);
    FOnMoonPhaseChanged OnMoonPhaseChanged;
    DECLARE_MULTICAST_DELEGATE_OneParam(FOnNightGodChanged, FName /*神明 Id*/);
    FOnNightGodChanged OnNightGodChanged;

    int64 NowTicks() const;

private:
    Celestial::FTable  Table = Celestial::DefaultTable();
    Celestial::FSample Current;
    float SampleTimer = 0.f;
    int32 LastSunCount = -1, LastPhaseIdx = -1, LastGod = -2;
    void Refresh();
};
