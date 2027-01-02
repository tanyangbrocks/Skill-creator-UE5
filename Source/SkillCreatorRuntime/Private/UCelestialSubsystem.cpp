#include "UCelestialSubsystem.h"
#include "DiagLog.h"
#include "UGameClockSubsystem.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"

DEFINE_LOG_CATEGORY_STATIC(LogCelestial, Log, All);

bool UCelestialSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    const UWorld* W = Cast<UWorld>(Outer);
    return W && W->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

int64 UCelestialSubsystem::NowTicks() const
{
    const UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
    const UGameClockSubsystem* Clock = GI ? GI->GetSubsystem<UGameClockSubsystem>() : nullptr;
    return Clock ? Clock->TotalTicks : 0;
}

void UCelestialSubsystem::Tick(float DeltaTime)
{
    SampleTimer -= DeltaTime;
    if (SampleTimer > 0.f && LastSunCount >= 0) { SC_EXIT(RuntimeExit, "UCelestialSubsystem::Tick", "SampleTimer_0_f_LastSunCount_0"); return; }
    SampleTimer = 0.5f;
    Refresh();
}

void UCelestialSubsystem::Refresh()
{
    Current = Celestial::Query(Table, NowTicks());
    const bool bFirst = LastSunCount < 0;
    if (Current.SunCount != LastSunCount) { LastSunCount = Current.SunCount; if (!bFirst) OnSunCountChanged.Broadcast(Current.SunCount); }
    if (Current.Moon.PhaseIdx != LastPhaseIdx) { LastPhaseIdx = Current.Moon.PhaseIdx; if (!bFirst) OnMoonPhaseChanged.Broadcast(GetMoonPhaseId(), Current.Moon.Cycle); }
    if (Current.MainGod != LastGod) { LastGod = Current.MainGod; if (!bFirst) OnNightGodChanged.Broadcast(GetTonightGodId()); }
}

float UCelestialSubsystem::GetSunAffinity(FName Element) const
{
    return Celestial::SunAffinity(Table, Current, std::string(TCHAR_TO_UTF8(*Element.ToString())));
}

float UCelestialSubsystem::GetNightEffect(FName Stat) const
{
    return Celestial::NightEffectValue(Table, Current, std::string(TCHAR_TO_UTF8(*Stat.ToString())));
}

FName UCelestialSubsystem::GetTonightGodId() const
{
    if (Current.MainGod < 0) { SC_EXIT(RuntimeExit, "UCelestialSubsystem::GetTonightGodId", "Current_MainGod_0"); return NAME_None; }
    return FName(UTF8_TO_TCHAR(Table.Gods[size_t(Current.MainGod)].Id.c_str()));
}

FString UCelestialSubsystem::GetSummaryText() const
{
    FString Suns;
    for (const Celestial::FSunState& S : Current.Suns)
        if (S.bUp) { if (!Suns.IsEmpty()) Suns += TEXT("、"); Suns += UTF8_TO_TCHAR(Table.Suns[size_t(S.DefIdx)].Name.c_str()); }
    FString Night;
    if (Current.MainGod >= 0) Night = FString(UTF8_TO_TCHAR(Table.Gods[size_t(Current.MainGod)].Name.c_str())) + TEXT("星座");
    const FString Moon = UTF8_TO_TCHAR(Celestial::PhaseName(Current.Moon.PhaseIdx));
    if (Current.bConjunction && !Current.bNight) { SC_EXIT(RuntimeExit, "UCelestialSubsystem::GetSummaryText", "Current_bConjunction_Current_bNight"); return FString::Printf(TEXT("七曜連珠：%d 顆太陽同在天上"), Current.SunCount); }
    if (Current.bNight) { SC_EXIT(RuntimeExit, "UCelestialSubsystem::GetSummaryText", "Current_bNight"); return FString::Printf(TEXT("%s・%s%s"), *Night, *Moon, Current.bDemonNight ? TEXT("（魔神夜）") : (Current.bFullMoonNight ? TEXT("（垂象夜）") : TEXT(""))); }
    return FString::Printf(TEXT("%d 顆太陽：%s"), Current.SunCount, Suns.IsEmpty() ? TEXT("（無）") : *Suns);
}

// ── console 指令（固定前綴 [Celestial]）──
static FAutoConsoleCommandWithWorldAndArgs GCelestialDumpCmd(TEXT("Celestial.Dump"), TEXT("列出目前天象；Celestial.Dump <天數> 另外列出接下來幾天的預報"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
    {
        const UCelestialSubsystem* CS = W ? W->GetSubsystem<UCelestialSubsystem>() : nullptr;
        if (!CS) { SC_EXIT(RuntimeExit, "UCelestialSubsystem::GetSummaryText", "CS"); UE_LOG(LogCelestial, Log, TEXT("[Celestial] 沒有天體子系統")); return; }
        const Celestial::FSample& S = CS->GetCurrent();
        UE_LOG(LogCelestial, Log, TEXT("[Celestial] 第 %lld 天 %.1f 時　%s　亮度 %.2f　月相 %s 亮面 %.2f 週期 %d　今晚神明 %s"),
            S.DayIndex, S.HourOfDay, *CS->GetSummaryText(), S.Daylight, *CS->GetMoonPhaseId().ToString(), S.Moon.Illum01, S.Moon.Cycle, *CS->GetTonightGodId().ToString());
        const int32 Days = Args.Num() > 0 ? FMath::Clamp(FCString::Atoi(*Args[0]), 0, 60) : 0;
        for (int32 i = 1; i <= Days; ++i)
        {
            const int64 Base = (S.DayIndex + i) * Celestial::TicksPerDay;
            const Celestial::FSample Noon = CS->QueryAt(Base + Celestial::TicksPerDay / 2), Night = CS->QueryAt(Base + Celestial::TicksPerDay * 21 / 24);
            FString Names;
            for (const Celestial::FSunState& St : Noon.Suns) if (St.bToday) { if (!Names.IsEmpty()) Names += TEXT("、"); Names += UTF8_TO_TCHAR(CS->GetTable().Suns[size_t(St.DefIdx)].Name.c_str()); }
            UE_LOG(LogCelestial, Log, TEXT("[Celestial] +%d 天　太陽 %s　月相 %s（%.2f）　夜晚 %s"), i, *Names, UTF8_TO_TCHAR(Celestial::PhaseName(Night.Moon.PhaseIdx)), Night.Moon.Illum01,
                Night.MainGod >= 0 ? UTF8_TO_TCHAR(CS->GetTable().Gods[size_t(Night.MainGod)].Name.c_str()) : TEXT("—"));
        }
    }));
