// 卡頓診斷（2027-01-01）：只記錄、不改遊戲行為。所有 log 前綴 [Stutter…]／[RunInfo]／[LoadTimeline]。
// 每幀：遊戲／算繪／RHI／GPU 執行緒耗時、算繪執行緒等待與閒置、繪製呼叫、GC、非同步載入；
// 卡頓幀（預設 >=100ms）：一行 [StutterFrame]，含推測瓶頸、前 1.5 秒事件、記憶體、CPU；嚴重時自動觸發 ProfileGPU（限次數）；
// 每 3 秒：[StutterWin] 幀時間 p50／p95／p99／最大、各執行緒平均與最大、GC、事件次數；
// 每 10 秒：[StutterMem]（顯存、貼圖池、UObject、實體記憶體）、[StutterWorld]（實體數、NPC、敵人、視埠 Widget、音效聲部）；
// 開頭一次 [RunInfo]（硬體、驅動、RHI、解析度、關鍵 CVar）；結束 [StutterSummary]。
// 診斷自身耗時會記在 [StutterWin] 的「診斷自耗」。控制：diag.Stutter（0 關）、diag.Stutter.HitchMs、diag.Stutter.GpuProfile、diag.Stutter.Trace。
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "UStutterDiagSubsystem.generated.h"

UCLASS()
class SKILLCREATORRUNTIME_API UStutterDiagSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    // FTickableGameObject
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UStutterDiagSubsystem, STATGROUP_Tickables); }
    virtual bool IsTickable() const override { return !IsTemplate(); }
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual ETickableTickType GetTickableTickType() const override { return IsTemplate() ? ETickableTickType::Never : ETickableTickType::Always; }

private:
    void LogRunInfo();
    void FlushWindow(double Now);
    void LogMemAndWorld();
    void LogHitch(double Now, float DMs, float GT, float RT, float RHIT, float Gpu, float GTWait, float RTWait, float Swap, const float IdleMs[3]);
    void LogSummary();
    void OnPreGC();
    void OnPostGC();

    // 統計窗
    TArray<float> WinFrames;
    double WinStart = 0.0;
    int32 WinN50 = 0, WinN100 = 0, WinN200 = 0;
    double SumGT = 0, SumRT = 0, SumRHI = 0, SumGPU = 0, SumRTWait = 0, SumGTWait = 0, SumSwap = 0;
    float MaxGT = 0, MaxRT = 0, MaxRHI = 0, MaxGPU = 0, MaxRTWait = 0;
    double SumIdle[3] = { 0, 0, 0 };
    double SelfSum = 0, SelfMax = 0;
    int32 WinGcCount = 0;
    double WinGcMs = 0, WinGcMaxMs = 0;

    // 全程
    int32 HistAll[501] = {};
    int64 TotalFrames = 0, TotalHitch100 = 0, TotalHitch200 = 0, TotalHitch500 = 0;
    int64 PhaseFrames[4] = {}, PhaseHitch100[4] = {};
    double PhaseTime[4] = {};
    float WorstFrameMs = 0.f;
    double InitTime = 0.0;

    // 排程
    double LastMemWorld = 0.0;
    double LastHitchLog = 0.0;
    double LastGpuProf = 0.0;
    int32 GpuProfCount = 0;
    int32 GpuProfPerPhase[4] = {0,0,0,0};
    uint32 LastIdle[3] = { 0, 0, 0 };
    bool bHaveIdle = false;
    bool bTraceStarted = false;

    // GC
    double GcStart = 0.0;
    double LastGcEnd = 0.0, LastGcMs = 0.0;
    FDelegateHandle PreGcHandle, PostGcHandle;
};
