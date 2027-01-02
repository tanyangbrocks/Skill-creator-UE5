// 2026-12-28 凍結／卡頓診斷（獨立於任何遊戲系統，模組啟動時掛上）。
//  ‧[StallDiag]：遊戲執行緒超過 StallSec 秒沒有跑完一幀時，由監看執行緒抓「遊戲執行緒的呼叫堆疊」寫進 log，
//    凍結結束後再記總長度。用來找「log 完全沒有任何輸出的數秒凍結」到底卡在哪個函式（2026-12-28 log 有 9 次 3.6～10.7 秒的空白）。
//    堆疊解析需要 pdb：打包資料夾的 Binaries\Win64\SkillCreatorUE5.pdb；解析不到時會印位址與模組，事後可離線解析。
//  ‧[GcDiag]：垃圾回收耗時（超過 GcWarnMs 才記）與物件數。
//  ‧[SysDiag]：每 30 秒一筆系統負載（CPU 使用率、實體記憶體、行程記憶體、GPU 名稱），對照 iGPU 共用記憶體／降頻的推測。
// 只記 log，不改任何遊戲行為；打包版（Development）可用。

#include "StallWatchdog.h"
#include "CoreMinimal.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "HAL/PlatformStackWalk.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Containers/Ticker.h"
#include "Misc/CoreDelegates.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UObjectArray.h"
#include "RHI.h"
#include "RHIGlobals.h"
#include "DiagLog.h"

namespace
{
    constexpr double StallSec  = 1.0;    // 超過這麼久沒有一幀完成就開始記堆疊
    constexpr int32  MaxSamples = 4;     // 同一次凍結最多抓幾次堆疊（每 StallSec 一次）
    constexpr double GcWarnMs  = 50.0;   // 垃圾回收超過這麼久才記

    class FStallWatchdog : public FRunnable
    {
    public:
        TAtomic<double> LastBeat{0.0};
        TAtomic<bool>   bStop{false};
        uint64          GameThreadId = 0;
        FRunnableThread* Thread = nullptr;

        virtual uint32 Run() override
        {
            int32 Samples = 0;
            double StallStart = 0.0;
            while (!bStop)
            {
                FPlatformProcess::Sleep(0.1f);
                const double Now  = FPlatformTime::Seconds();
                const double Last = LastBeat.Load();
                if (Last <= 0.0) { SC_EXIT(RuntimeExit, "檔案", "Last_0_0"); continue; }
                const double Gap = Now - Last;
                if (Gap < StallSec)
                {
                    if (Samples > 0)
                    {
                        SC_DIAG(StallDiag, Warn, TEXT("凍結結束：遊戲執行緒約 %.2f 秒沒有完成一幀（共抓 %d 次堆疊）"), Gap + (Now - StallStart > Gap ? (Now - StallStart - Gap) : 0.0), Samples);
                        Samples = 0;
                    }
                    SC_EXIT(RuntimeExit, "檔案", "Gap_StallSec");
                    continue;
                }
                if (Samples == 0) StallStart = Last;
                // 每滿 StallSec 抓一次（第 1 次在 1 秒、第 2 次在 2 秒…）
                if (Samples < MaxSamples && Gap >= StallSec * (Samples + 1))
                {
                    ++Samples;
                    LogGameThreadStack(Gap, Samples);
                }
            }
            return 0;
        }

        void LogGameThreadStack(double Gap, int32 Sample)
        {
            uint64 Frames[48] = {};
            const uint32 Depth = FPlatformStackWalk::CaptureThreadStackBackTrace(GameThreadId, Frames, UE_ARRAY_COUNT(Frames));
            SC_DIAG(StallDiag, Warn, TEXT("遊戲執行緒已 %.2f 秒沒有完成一幀（第 %d 次取樣，堆疊深度 %u）"), Gap, Sample, Depth);
            for (uint32 i = 0; i < Depth && i < 40; ++i)
            {
                FProgramCounterSymbolInfo Info;
                FPlatformStackWalk::ProgramCounterToSymbolInfo(Frames[i], Info);
                if (Info.FunctionName[0] != 0)
                {
                    SC_DIAG(StallDiag, Warn, TEXT("  #%u %hs  (%hs:%u)  [%hs] 0x%llx"), i, Info.FunctionName, Info.Filename, Info.LineNumber, Info.ModuleName, (unsigned long long)Frames[i]);
                }
                else
                {
                    SC_DIAG(StallDiag, Warn, TEXT("  #%u (無符號) [%hs] 0x%llx"), i, Info.ModuleName, (unsigned long long)Frames[i]);
                }
            }
        }
    };

    FStallWatchdog* GWatchdog = nullptr;
    double GGcStart = 0.0;
    double GSysDiagAcc = 0.0;
}

void StartStallWatchdog()
{
    if (GWatchdog) { SC_EXIT(RuntimeExit, "StartStallWatchdog", "GWatchdog"); return; }
    GWatchdog = new FStallWatchdog();
    GWatchdog->GameThreadId = GGameThreadId;
    GWatchdog->Thread = FRunnableThread::Create(GWatchdog, TEXT("StallWatchdog"), 0, TPri_BelowNormal);

    // 遊戲執行緒心跳＋系統負載取樣
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float Dt) -> bool
    {
        if (GWatchdog) GWatchdog->LastBeat.Store(FPlatformTime::Seconds());
        GSysDiagAcc += Dt;
        if (GSysDiagAcc >= 30.0)
        {
            GSysDiagAcc = 0.0;
            const FPlatformMemoryStats Mem = FPlatformMemory::GetStats();
            const FCPUTime Cpu = FPlatformTime::GetCPUTime();
            SC_DIAG(SysDiag, Info, TEXT("CPU 本程式=%.0f%% 全機=%.0f%%｜可用實體=%.0fMB 本程式實體=%.0fMB 虛擬=%.0fMB｜GPU=%s｜RHI=%s"),
                Cpu.CPUTimePct, Cpu.CPUTimePctRelative,
                Mem.AvailablePhysical / (1024.0 * 1024.0), Mem.UsedPhysical / (1024.0 * 1024.0), Mem.UsedVirtual / (1024.0 * 1024.0),
                *GRHIAdapterName, GDynamicRHI ? GDynamicRHI->GetName() : TEXT("?"));
        }
        return true;
    }), 0.f);

    FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddLambda([]() { GGcStart = FPlatformTime::Seconds(); });
    FCoreUObjectDelegates::GetPostGarbageCollect().AddLambda([]()
    {
        const double Ms = (FPlatformTime::Seconds() - GGcStart) * 1000.0;
        if (GGcStart > 0.0 && Ms > GcWarnMs)
            SC_DIAG(GcDiag, Warn, TEXT("垃圾回收 %.0f ms｜物件總數=%d"), Ms, GUObjectArray.GetObjectArrayNumMinusAvailable());
    });
    SC_DIAG(StallDiag, Info, TEXT("凍結監看已啟動（門檻 %.1f 秒、遊戲執行緒 id=%llu）"), StallSec, (unsigned long long)GGameThreadId);
}

void StopStallWatchdog()
{
    if (!GWatchdog) { SC_EXIT(RuntimeExit, "StopStallWatchdog", "GWatchdog"); return; }
    GWatchdog->bStop = true;
    if (GWatchdog->Thread) { GWatchdog->Thread->WaitForCompletion(); delete GWatchdog->Thread; }
    delete GWatchdog; GWatchdog = nullptr;
}
