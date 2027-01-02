#include "StutterNote.h"
#include "HAL/CriticalSection.h"
#include "HAL/PlatformTime.h"
#include "Misc/ScopeLock.h"
#include "Misc/CoreMisc.h"
#include "DiagLog.h"

namespace
{
    struct FStutterEv { double T; FName Name; };
    FCriticalSection GStutterMutex;
    TArray<FStutterEv> GStutterEvents;          // 環形：最多 512 筆
    TMap<FName, int32> GStutterWindow;
    double GWorldEnter = -1.0;
    double GReleased = -1.0;
    double GLastMilestone = 0.0;
}

namespace StutterNote
{
    void Event(const TCHAR* Name)
    {
        if (!Name) { SC_EXIT(CoreExit, "檔案", "Name"); return; }
        const double Now = FPlatformTime::Seconds();
        FScopeLock Lock(&GStutterMutex);
        if (GStutterEvents.Num() >= 512) GStutterEvents.RemoveAt(0, 128, EAllowShrinking::No);
        GStutterEvents.Add({ Now, FName(Name) });
        ++GStutterWindow.FindOrAdd(FName(Name));
    }

    void Milestone(const TCHAR* Name)
    {
        if (!Name) { SC_EXIT(CoreExit, "檔案", "Name"); return; }
        const double Now = FPlatformTime::Seconds();
        double SinceEnter = -1.0, SinceLast = 0.0;
        {
            FScopeLock Lock(&GStutterMutex);
            if (FCString::Strcmp(Name, TEXT("進入世界")) == 0) { GWorldEnter = Now; GReleased = -1.0; }
            else if (FCString::Strcmp(Name, TEXT("解除玩家凍結")) == 0) { GReleased = Now; }
            SinceEnter = GWorldEnter > 0.0 ? Now - GWorldEnter : -1.0;
            SinceLast = GLastMilestone > 0.0 ? Now - GLastMilestone : 0.0;
            GLastMilestone = Now;
        }
        SC_DIAG(LoadTimeline, Info, TEXT("%s｜距進入世界=%.2fs 距上一個里程碑=%.2fs 程式已執行=%.1fs｜階段=%s"),
            Name, SinceEnter, SinceLast, Now - GStartTime, PhaseName(GetPhase()));
    }

    FString RecentSummary(double WithinSec)
    {
        const double Now = FPlatformTime::Seconds();
        TMap<FName, int32> Counts;
        TArray<FName> Order;
        {
            FScopeLock Lock(&GStutterMutex);
            for (int32 I = GStutterEvents.Num() - 1; I >= 0; --I)
            {
                if (Now - GStutterEvents[I].T > WithinSec) { SC_EXIT(CoreExit, "檔案", "Now_GStutterEvents_I_T_WithinSec"); break; }
                int32& C = Counts.FindOrAdd(GStutterEvents[I].Name);
                if (C == 0) Order.Add(GStutterEvents[I].Name);
                ++C;
            }
        }
        FString Out;
        for (const FName& N : Order)
        {
            if (!Out.IsEmpty()) Out += TEXT(" ");
            Out += FString::Printf(TEXT("%s×%d"), *N.ToString(), Counts[N]);
        }
        return Out;
    }

    void DrainWindowCounts(TMap<FName, int32>& Out)
    {
        FScopeLock Lock(&GStutterMutex);
        Out = MoveTemp(GStutterWindow);
        GStutterWindow.Reset();
    }

    int32 GetPhase()
    {
        const double Now = FPlatformTime::Seconds();
        FScopeLock Lock(&GStutterMutex);
        if (GWorldEnter < 0.0) { SC_EXIT(CoreExit, "檔案", "GWorldEnter_0_0"); return 0; }
        if (GReleased < 0.0) { SC_EXIT(CoreExit, "檔案", "GReleased_0_0"); return 1; }
        return (Now - GReleased < 20.0) ? 2 : 3;
    }

    const TCHAR* PhaseName(int32 Phase)
    {
        switch (Phase)
        {
        case 0: return TEXT("啟動或選單");
        case 1: return TEXT("載入世界");
        case 2: return TEXT("進世界初期");
        default: return TEXT("穩定運行");
        }
    }

    double SecondsSinceWorldEnter()
    {
        FScopeLock Lock(&GStutterMutex);
        return GWorldEnter > 0.0 ? FPlatformTime::Seconds() - GWorldEnter : -1.0;
    }
}
