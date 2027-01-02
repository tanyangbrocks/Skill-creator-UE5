#include "UStutterDiagSubsystem.h"
#include "StutterNote.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/UserInterfaceSettings.h"
#include "GameFramework/GameUserSettings.h"
#include "EngineUtils.h"
#include "Components/CapsuleComponent.h"
#include "Components/LineBatchComponent.h"
#include "AudioDevice.h"
#include "Blueprint/UserWidget.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/EngineVersion.h"
#include "Misc/Parse.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UObjectArray.h"
#include "ProfilingDebugging/MiscTrace.h"
#include "RenderCore.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "RHIStats.h"
#include "RHICommandList.h"
#include "DynamicRHI.h"
#include "ANPCCharacter.h"
#include "AEnemy.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ASkillCreatorCharacter.h"
#include "DiagLog.h"

static TAutoConsoleVariable<int32> CVarStutterDiag(TEXT("diag.Stutter"), 1, TEXT("卡頓診斷總開關：1＝開（預設），0＝關"), ECVF_Default);
static TAutoConsoleVariable<float> CVarStutterHitchMs(TEXT("diag.Stutter.HitchMs"), 100.f, TEXT("單幀超過這個毫秒數就記一行 [StutterFrame]"), ECVF_Default);
static TAutoConsoleVariable<int32> CVarStutterGpuProfile(TEXT("diag.Stutter.GpuProfile"), 1, TEXT("單幀 >=150ms 時自動 ProfileGPU（每 20 秒最多一次、整場最多 8 次）：1＝開，0＝關"), ECVF_Default);
static TAutoConsoleVariable<int32> CVarStutterTrace(TEXT("diag.Stutter.Trace"), 0, TEXT("1＝啟動時開 Unreal Insights 追蹤（cpu,gpu,frame,bookmark,loadtime），檔案在 Saved/TraceSessions；也可用 -StutterTrace"), ECVF_Default);

namespace
{
    constexpr double WindowSec = 3.0;
    constexpr double MemWorldSec = 10.0;

    FORCEINLINE float CyclesMs(uint32 Cycles) { return static_cast<float>(FPlatformTime::ToMilliseconds(Cycles)); }

    FString CVarStr(const TCHAR* Name)
    {
        if (IConsoleVariable* C = IConsoleManager::Get().FindConsoleVariable(Name)) { SC_EXIT(RuntimeExit, "檔案", "IConsoleVariable_C_IConsoleManager_Get_FindConsoleVariab"); return C->GetString(); }
        return TEXT("-");
    }

    float Percentile(const TArray<float>& Sorted, float P)
    {
        if (Sorted.Num() == 0) { SC_EXIT(RuntimeExit, "檔案", "Sorted_Num_0"); return 0.f; }
        const int32 I = FMath::Clamp(FMath::FloorToInt(P * (Sorted.Num() - 1)), 0, Sorted.Num() - 1);
        return Sorted[I];
    }
}

void UStutterDiagSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    InitTime = FPlatformTime::Seconds();
    WinStart = InitTime;
    LastMemWorld = InitTime;
    PreGcHandle = FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddUObject(this, &UStutterDiagSubsystem::OnPreGC);
    PostGcHandle = FCoreUObjectDelegates::GetPostGarbageCollect().AddUObject(this, &UStutterDiagSubsystem::OnPostGC);
    LogRunInfo();
    if (CVarStutterTrace.GetValueOnGameThread() != 0 || FParse::Param(FCommandLine::Get(), TEXT("StutterTrace")))
    {
        if (GEngine) { GEngine->Exec(nullptr, TEXT("Trace.Start cpu,gpu,frame,bookmark,loadtime")); bTraceStarted = true; }
        SC_DIAG(StutterDiag, Warn, TEXT("已啟動 Unreal Insights 追蹤（cpu,gpu,frame,bookmark,loadtime）；卡頓幀會加書籤"));
    }
    StutterNote::Milestone(TEXT("遊戲實例就緒（診斷啟動）"));
}

void UStutterDiagSubsystem::Deinitialize()
{
    LogSummary();
    FCoreUObjectDelegates::GetPreGarbageCollectDelegate().Remove(PreGcHandle);
    FCoreUObjectDelegates::GetPostGarbageCollect().Remove(PostGcHandle);
    Super::Deinitialize();
}

void UStutterDiagSubsystem::OnPreGC() { GcStart = FPlatformTime::Seconds(); }

void UStutterDiagSubsystem::OnPostGC()
{
    const double Now = FPlatformTime::Seconds();
    const double Ms = GcStart > 0.0 ? (Now - GcStart) * 1000.0 : 0.0;
    LastGcEnd = Now; LastGcMs = Ms;
    ++WinGcCount; WinGcMs += Ms; WinGcMaxMs = FMath::Max(WinGcMaxMs, Ms);
    if (Ms >= 30.0)
    {
        SC_DIAG(StutterGC, Warn, TEXT("垃圾回收耗時 %.1fms｜UObject 總數=%d｜階段=%s"), Ms, GUObjectArray.GetObjectArrayNum(), StutterNote::PhaseName(StutterNote::GetPhase()));
    }
}

void UStutterDiagSubsystem::LogRunInfo()
{
    FTextureMemoryStats TM;
    RHIGetTextureMemoryStats(TM);
    FVector2D VS = FVector2D::ZeroVector;
    if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(VS);
    const FDateTime ExeTime = IFileManager::Get().GetTimeStamp(FPlatformProcess::ExecutablePath());
    const FPlatformMemoryConstants& MC = FPlatformMemory::GetConstants();
    FString WinMode = TEXT("?");
    FIntPoint Res(0, 0);
    if (GEngine && GEngine->GetGameUserSettings())
    {
        const UGameUserSettings* GS = GEngine->GetGameUserSettings();
        WinMode = FString::FromInt(static_cast<int32>(GS->GetFullscreenMode()));   // 0＝全螢幕 1＝視窗化全螢幕 2＝視窗
        Res = GS->GetScreenResolution();
    }
    float Dpi = 0.f;
    if (const UUserInterfaceSettings* UIS = GetDefault<UUserInterfaceSettings>())
        Dpi = UIS->GetDPIScaleBasedOnSize(FIntPoint(FMath::RoundToInt(VS.X), FMath::RoundToInt(VS.Y)));
    SC_DIAG(RunInfo, Warn, TEXT("引擎=%s 組態=%s｜執行檔時間=%s｜命令列=%s"),
        *FEngineVersion::Current().ToString(), LexToString(FApp::GetBuildConfiguration()), *ExeTime.ToString(), FCommandLine::Get());
    SC_DIAG(RunInfo, Warn, TEXT("顯示卡=%s 驅動=%s RHI=%s｜專用顯存=%lldMB 總圖形記憶體=%lldMB 貼圖池=%lldMB"),
        *GRHIAdapterName, *GRHIAdapterUserDriverVersion, GDynamicRHI ? GDynamicRHI->GetName() : TEXT("-"),
        TM.DedicatedVideoMemory / 1048576, TM.TotalGraphicsMemory / 1048576, TM.TexturePoolSize / 1048576);
    SC_DIAG(RunInfo, Warn, TEXT("CPU=%s 核心(實體/邏輯)=%d/%d 實體記憶體=%lluMB｜OS=%s"),
        *FPlatformMisc::GetCPUBrand(), FPlatformMisc::NumberOfCores(), FPlatformMisc::NumberOfCoresIncludingHyperthreads(), MC.TotalPhysical / 1048576, *FPlatformMisc::GetOSVersion());
    SC_DIAG(RunInfo, Warn, TEXT("視埠=(%.0f,%.0f) 設定解析度=(%d,%d) 視窗模式=%s DPI縮放=%.2f｜r.VSync=%s t.MaxFPS=%s r.ScreenPercentage=%s"),
        VS.X, VS.Y, Res.X, Res.Y, *WinMode, Dpi, *CVarStr(TEXT("r.VSync")), *CVarStr(TEXT("t.MaxFPS")), *CVarStr(TEXT("r.ScreenPercentage")));
    SC_DIAG(RunInfo, Warn, TEXT("畫面相關 CVar｜陰影 r.Shadow.CSM.MaxCascades=%s r.Shadow.DistanceScale=%s r.Shadow.Virtual.Enable=%s｜r.VolumetricFog=%s r.TranslucencyLightingVolume=%s r.AmbientOcclusionLevels=%s r.DynamicGlobalIlluminationMethod=%s r.ReflectionMethod=%s r.Nanite=%s r.MotionBlurQuality=%s r.AntiAliasingMethod=%s r.Streaming.PoolSize=%s r.PSOPrecaching=%s"),
        *CVarStr(TEXT("r.Shadow.CSM.MaxCascades")), *CVarStr(TEXT("r.Shadow.DistanceScale")), *CVarStr(TEXT("r.Shadow.Virtual.Enable")),
        *CVarStr(TEXT("r.VolumetricFog")), *CVarStr(TEXT("r.TranslucencyLightingVolume")), *CVarStr(TEXT("r.AmbientOcclusionLevels")),
        *CVarStr(TEXT("r.DynamicGlobalIlluminationMethod")), *CVarStr(TEXT("r.ReflectionMethod")), *CVarStr(TEXT("r.Nanite")),
        *CVarStr(TEXT("r.MotionBlurQuality")), *CVarStr(TEXT("r.AntiAliasingMethod")), *CVarStr(TEXT("r.Streaming.PoolSize")), *CVarStr(TEXT("r.PSOPrecaching")));
}

void UStutterDiagSubsystem::Tick(float DeltaTime)
{
    if (CVarStutterDiag.GetValueOnGameThread() == 0) { SC_EXIT(RuntimeExit, "UStutterDiagSubsystem::Tick", "CVarStutterDiag_GetValueOnGameThread_0"); return; }
    const double T0 = FPlatformTime::Seconds();
    const float DMs = DeltaTime * 1000.f;

    // ── 各執行緒上一幀耗時（引擎每幀在 FViewport::Draw 設定）──
    const float GT = CyclesMs(GGameThreadTime), RT = CyclesMs(GRenderThreadTime), RHIT = CyclesMs(GRHIThreadTime);
    const float Gpu = CyclesMs(RHIGetGPUFrameCycles());
    const float GTWait = CyclesMs(GGameThreadWaitTime), RTWait = CyclesMs(GRenderThreadWaitTime), Swap = CyclesMs(GSwapBufferTime);
    float IdleMs[3] = { 0, 0, 0 };
    for (int32 I = 0; I < 3; ++I)
    {
        const uint32 Cur = GRenderThreadIdle[I];
        IdleMs[I] = bHaveIdle ? CyclesMs(Cur - LastIdle[I]) : 0.f;
        LastIdle[I] = Cur;
    }
    bHaveIdle = true;

    // ── 累計 ──
    WinFrames.Add(DMs);
    if (DMs > 50.f) ++WinN50;
    if (DMs > 100.f) ++WinN100;
    if (DMs > 200.f) ++WinN200;
    SumGT += GT; SumRT += RT; SumRHI += RHIT; SumGPU += Gpu; SumRTWait += RTWait; SumGTWait += GTWait; SumSwap += Swap;
    MaxGT = FMath::Max(MaxGT, GT); MaxRT = FMath::Max(MaxRT, RT); MaxRHI = FMath::Max(MaxRHI, RHIT); MaxGPU = FMath::Max(MaxGPU, Gpu); MaxRTWait = FMath::Max(MaxRTWait, RTWait);
    for (int32 I = 0; I < 3; ++I) SumIdle[I] += IdleMs[I];

    const int32 Phase = StutterNote::GetPhase();
    ++TotalFrames; ++PhaseFrames[Phase]; PhaseTime[Phase] += DeltaTime;
    HistAll[FMath::Clamp(FMath::RoundToInt(DMs), 0, 500)]++;
    WorstFrameMs = FMath::Max(WorstFrameMs, DMs);
    if (DMs >= 100.f) { ++TotalHitch100; ++PhaseHitch100[Phase]; }
    if (DMs >= 200.f) ++TotalHitch200;
    if (DMs >= 500.f) ++TotalHitch500;

    // ── 卡頓幀 ──
    if (DMs >= CVarStutterHitchMs.GetValueOnGameThread() && T0 - LastHitchLog > 0.25)
    {
        LastHitchLog = T0;
        LogHitch(T0, DMs, GT, RT, RHIT, Gpu, GTWait, RTWait, Swap, IdleMs);
    }

    // ── 統計窗、記憶體與世界 ──
    if (T0 - WinStart >= WindowSec) FlushWindow(T0);
    if (T0 - LastMemWorld >= MemWorldSec) { LastMemWorld = T0; LogMemAndWorld(); }

    const double Self = (FPlatformTime::Seconds() - T0) * 1000.0;
    SelfSum += Self; SelfMax = FMath::Max(SelfMax, Self);
}

void UStutterDiagSubsystem::LogHitch(double Now, float DMs, float GT, float RT, float RHIT, float Gpu, float GTWait, float RTWait, float Swap, const float IdleMs[3])
{
    const int32 Phase = StutterNote::GetPhase();
    // 推測瓶頸：只是依數字大小的提示，不是定論
    const TCHAR* Guess = TEXT("不明");
    if (GT >= RT && GT >= Gpu) Guess = TEXT("遊戲執行緒");
    else if (Gpu >= RT * 0.8f) Guess = TEXT("GPU（算繪執行緒多半在等它）");
    else Guess = TEXT("算繪執行緒（提交繪製）");
    const FPlatformMemoryStats MS = FPlatformMemory::GetStats();
    const FCPUTime CT = FPlatformTime::GetCPUTime();
    const bool bGcRecent = (Now - LastGcEnd) < 1.5 && LastGcEnd > 0.0;
    SC_DIAG(StutterFrame, Warn, TEXT("單幀=%.0fms｜階段=%s 距進入世界=%.1fs｜遊戲=%.1f 算繪=%.1f RHI=%.1f GPU=%.1f ms｜遊戲等待=%.1f 算繪等待=%.1f 交換緩衝=%.1f｜算繪閒置(等其他/等GPU查詢/等呈現)=%.1f/%.1f/%.1f ms｜推測瓶頸=%s"),
        DMs, StutterNote::PhaseName(Phase), StutterNote::SecondsSinceWorldEnter(), GT, RT, RHIT, Gpu, GTWait, RTWait, Swap, IdleMs[0], IdleMs[1], IdleMs[2], Guess);
    SC_DIAG(StutterFrame, Warn, TEXT("繪製呼叫=%d 圖元=%d｜GC：%s｜非同步載入=%d（封包%d）｜UObject=%d｜進程CPU=%.0f%%（相對單核%.0f%%）｜可用實體=%.2fGB 提交餘量=%.2fGB 本程式實體=%.0fMB｜前1.5秒事件=%s"),
        static_cast<int32>(GNumDrawCallsRHI[0]), static_cast<int32>(GNumPrimitivesDrawnRHI[0]),
        bGcRecent ? *FString::Printf(TEXT("剛發生 %.1fms"), LastGcMs) : TEXT("無"),
        IsAsyncLoading() ? 1 : 0, GetNumAsyncPackages(), GUObjectArray.GetObjectArrayNum(), CT.CPUTimePct, CT.CPUTimePctRelative,
        MS.AvailablePhysical / 1073741824.0, MS.AvailableVirtual / 1073741824.0, MS.UsedPhysical / 1048576.0,
        *StutterNote::RecentSummary(1.5));
    TRACE_BOOKMARK(TEXT("Hitch %.0fms (%s)"), DMs, Guess);

    // 嚴重卡頓：自動 ProfileGPU（每 20 秒最多一次、整場最多 8 次）；輸出在下一幀的 LogRHI，之後用 scripts/analyze_stutter.py 摘要
    if (CVarStutterGpuProfile.GetValueOnGameThread() != 0 && DMs >= 150.f && Now - LastGpuProf > 12.0 && GpuProfPerPhase[FMath::Clamp(Phase,0,3)] < (Phase == 3 ? 10 : 2) && GEngine)   // 每個階段各自計數，避免選單階段用光額度、穩定運行一次都拍不到（2027-01-01 教訓）
    {
        LastGpuProf = Now; ++GpuProfCount; ++GpuProfPerPhase[FMath::Clamp(Phase,0,3)];
        SC_DIAG(StutterGpuProfile, Warn, TEXT("第 %d 次 ProfileGPU｜單幀=%.0fms GPU=%.1f 算繪=%.1f｜階段=%s｜以下為引擎輸出"), GpuProfCount, DMs, Gpu, RT, StutterNote::PhaseName(Phase));
        GEngine->Exec(GetWorld(), TEXT("ProfileGPU"));
    }
}

void UStutterDiagSubsystem::FlushWindow(double Now)
{
    const double Dur = Now - WinStart;
    TArray<float> Sorted = WinFrames;
    Sorted.Sort();
    const int32 N = Sorted.Num();
    if (N > 0 && Dur > 0.1)
    {
        TMap<FName, int32> Counts;
        StutterNote::DrainWindowCounts(Counts);
        FString Ev;
        for (const TPair<FName, int32>& P : Counts) Ev += FString::Printf(TEXT("%s×%d "), *P.Key.ToString(), P.Value);
        const FCPUTime CT = FPlatformTime::GetCPUTime();
        const FPlatformMemoryStats MS = FPlatformMemory::GetStats();
        const double Inv = 1.0 / N;
        SC_DIAG(StutterWin, Info, TEXT("階段=%s｜%d 幀/%.1fs＝%.1f FPS｜幀時間 p50=%.1f p95=%.1f p99=%.1f 最大=%.1f ms｜>50ms:%d >100ms:%d >200ms:%d"),
            StutterNote::PhaseName(StutterNote::GetPhase()), N, Dur, N / Dur, Percentile(Sorted, 0.5f), Percentile(Sorted, 0.95f), Percentile(Sorted, 0.99f), Sorted.Last(), WinN50, WinN100, WinN200);
        SC_DIAG(StutterWin, Info, TEXT("平均(最大) 遊戲=%.1f(%.1f) 算繪=%.1f(%.1f) RHI=%.1f(%.1f) GPU=%.1f(%.1f)｜算繪等待 平均=%.1f 最大=%.1f｜算繪閒置/幀(等其他/等GPU查詢/等呈現)=%.1f/%.1f/%.1f｜遊戲等待=%.1f 交換緩衝=%.1f ms"),
            SumGT * Inv, MaxGT, SumRT * Inv, MaxRT, SumRHI * Inv, MaxRHI, SumGPU * Inv, MaxGPU, SumRTWait * Inv, MaxRTWait,
            SumIdle[0] * Inv, SumIdle[1] * Inv, SumIdle[2] * Inv, SumGTWait * Inv, SumSwap * Inv);
        SC_DIAG(StutterWin, Info, TEXT("繪製呼叫=%d 圖元=%d｜GC %d 次共%.1fms 最長%.1fms｜UObject=%d 非同步載入=%d（封包%d）｜進程CPU=%.0f%%｜可用實體=%.2fGB 提交餘量=%.2fGB｜事件：%s｜診斷自耗 平均%.3f 最大%.2f ms"),
            static_cast<int32>(GNumDrawCallsRHI[0]), static_cast<int32>(GNumPrimitivesDrawnRHI[0]), WinGcCount, WinGcMs, WinGcMaxMs,
            GUObjectArray.GetObjectArrayNum(), IsAsyncLoading() ? 1 : 0, GetNumAsyncPackages(), CT.CPUTimePct,
            MS.AvailablePhysical / 1073741824.0, MS.AvailableVirtual / 1073741824.0, Ev.IsEmpty() ? TEXT("無") : *Ev, SelfSum * Inv, SelfMax);
    }
    // 玩家附近的東西（查「莫名跟著玩家的方塊」）：20 公尺內、帶可見網格的 Actor，每 3 秒一次，最多 10 個
    if (UWorld* W = GetWorld())
        if (APlayerController* PC = W->GetFirstPlayerController())
            if (APawn* P = PC->GetPawn())
            {
                struct FNear { float D; FString Line; };
                TArray<FNear> List;
                for (TActorIterator<AActor> It(W); It; ++It)
                {
                    AActor* A = *It;
                    if (!A || A == P || A->IsHidden()) { SC_EXIT(RuntimeExit, "UStutterDiagSubsystem::FlushWindow", "A_A_P_A_IsHidden"); continue; }
                    const float D = FVector::Dist(A->GetActorLocation(), P->GetActorLocation());
                    if (D > 2000.f) { SC_EXIT(RuntimeExit, "UStutterDiagSubsystem::FlushWindow", "D_2000_f"); continue; }
                    FString Meshes;
                    TArray<UPrimitiveComponent*> Prims; A->GetComponents(Prims);
                    for (UPrimitiveComponent* C : Prims)
                    {
                        if (!C || !C->IsVisible()) { SC_EXIT(RuntimeExit, "UStutterDiagSubsystem::FlushWindow", "C_C_IsVisible"); continue; }
                        if (const UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(C))
                        {
                            if (SM->GetStaticMesh()) Meshes += FString::Printf(TEXT("[靜態 %s 縮放%.2f 材質%d]"), *SM->GetStaticMesh()->GetName(), SM->GetComponentScale().X, SM->GetNumMaterials());
                        }
                        else if (const USkeletalMeshComponent* SK = Cast<USkeletalMeshComponent>(C))
                        {
                            Meshes += FString::Printf(TEXT("[骨架 %s]"), SK->GetSkeletalMeshAsset() ? *SK->GetSkeletalMeshAsset()->GetName() : TEXT("無網格"));
                        }
                        else if (!C->IsA<UCapsuleComponent>() && !C->IsA<ULineBatchComponent>())
                        {
                            const FVector Sz = C->Bounds.BoxExtent * 2.f;   // 2027-01-02 方塊來源追查：其他類型的可見元件（RealtimeMesh、ProceduralMesh…）也列出類別與大小
                            Meshes += FString::Printf(TEXT("[其他 %s 類別=%s 尺寸(%.0f,%.0f,%.0f)cm]"), *C->GetName(), *C->GetClass()->GetName(), Sz.X, Sz.Y, Sz.Z);
                        }
                    }
                    if (Meshes.IsEmpty()) { SC_EXIT(RuntimeExit, "UStutterDiagSubsystem::FlushWindow", "Meshes_IsEmpty"); continue; }
                    const FVector L = A->GetActorLocation();
                    List.Add({ D, FString::Printf(TEXT("%s（%s）距離=%.0fcm 位置=(%.0f,%.0f,%.0f) %s"),
                        *A->GetName(), *A->GetClass()->GetName(), D, L.X, L.Y, L.Z, *Meshes) });
                }
                // 玩家自己身上的元件（手持物、附掛的方塊都是玩家 Actor 的元件，上面的 Actor 迴圈會略過 P 本身，所以另外列）
                {
                    FString Own; int32 NOwn = 0;
                    TArray<UPrimitiveComponent*> PawnPrims; P->GetComponents(PawnPrims);
                    for (UPrimitiveComponent* C : PawnPrims)
                    {
                        if (!C || !C->IsVisible()) { SC_EXIT(RuntimeExit, "UStutterDiagSubsystem::FlushWindow", "C_C_IsVisible"); continue; }
                        const UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(C);
                        const USkeletalMeshComponent* SK = Cast<USkeletalMeshComponent>(C);
                        if (!SM && !SK && (C->IsA<UCapsuleComponent>() || C->IsA<ULineBatchComponent>())) { SC_EXIT(RuntimeExit, "UStutterDiagSubsystem::FlushWindow", "SM_SK_C_IsA_UCapsuleComponent_C_IsA_ULineBatchComponent"); continue; }
                        ++NOwn;
                        const FVector RL = C->GetComponentLocation() - P->GetActorLocation();
                        Own += FString::Printf(TEXT("[%s 類別=%s 網格=%s 縮放%.2f 相對位置(%.0f,%.0f,%.0f) 材質%d 碰撞=%d]"), *C->GetName(), *C->GetClass()->GetName(),
                            SM ? (SM->GetStaticMesh() ? *SM->GetStaticMesh()->GetName() : TEXT("無")) : (SK ? (SK->GetSkeletalMeshAsset() ? *SK->GetSkeletalMeshAsset()->GetName() : TEXT("無")) : *C->GetClass()->GetName()),
                            C->GetComponentScale().X, RL.X, RL.Y, RL.Z, C->GetNumMaterials(), static_cast<int32>(C->GetCollisionEnabled()));
                    }
                    SC_DIAG(PawnCompDiag, Info, TEXT("玩家身上可見網格元件 %d 個：%s"), NOwn, *Own);
                    if (const ASkillCreatorCharacter* Ch = Cast<ASkillCreatorCharacter>(P))
                        SC_DIAG(PlayerDiag, Info, TEXT("HP原始值=%.4f／%.1f 存活=%d 位置Z=%.0fcm 垂直速度=%.0fcm/s 移動模式=%d"), Ch->GetHp(), Ch->GetMaxHp(), Ch->IsAlive() ? 1 : 0, P->GetActorLocation().Z, P->GetVelocity().Z, P->GetMovementComponent() ? static_cast<int32>(Cast<UCharacterMovementComponent>(P->GetMovementComponent()) ? Cast<UCharacterMovementComponent>(P->GetMovementComponent())->MovementMode.GetValue() : 0) : -1);
                }
                List.Sort([](const FNear& X, const FNear& Y) { return X.D < Y.D; });
                for (int32 I = 0; I < FMath::Min(10, List.Num()); ++I)
                    SC_DIAG(NearActorDiag, Info, TEXT("%s"), *List[I].Line);
            }
    // 歸零
    WinFrames.Reset(); WinStart = Now; WinN50 = WinN100 = WinN200 = 0;
    SumGT = SumRT = SumRHI = SumGPU = SumRTWait = SumGTWait = SumSwap = 0; MaxGT = MaxRT = MaxRHI = MaxGPU = MaxRTWait = 0;
    SumIdle[0] = SumIdle[1] = SumIdle[2] = 0; SelfSum = SelfMax = 0;
    WinGcCount = 0; WinGcMs = WinGcMaxMs = 0;
}

void UStutterDiagSubsystem::LogMemAndWorld()
{
    FTextureMemoryStats TM;
    RHIGetTextureMemoryStats(TM);
    const FPlatformMemoryStats MS = FPlatformMemory::GetStats();
    SC_DIAG(StutterMem, Info, TEXT("顯存：串流貼圖=%lluMB 非串流貼圖=%lluMB 貼圖池上限=%lldMB 專用顯存=%lldMB 最大連續可配置=%lldMB｜實體：本程式=%.0fMB（峰值%.0fMB）可用=%.2fGB｜提交餘量=%.2fGB 本程式虛擬=%.0fMB｜UObject=%d"),
        TM.StreamingMemorySize / 1048576, TM.NonStreamingMemorySize / 1048576, TM.TexturePoolSize / 1048576, TM.DedicatedVideoMemory / 1048576, TM.LargestContiguousAllocation / 1048576,
        MS.UsedPhysical / 1048576.0, MS.PeakUsedPhysical / 1048576.0, MS.AvailablePhysical / 1073741824.0, MS.AvailableVirtual / 1073741824.0, MS.UsedVirtual / 1048576.0,
        GUObjectArray.GetObjectArrayNum());

    UWorld* W = GetWorld();
    int32 Npc = 0, Enemy = 0, Widgets = 0;
    if (W)
    {
        for (TActorIterator<ANPCCharacter> It(W); It; ++It) ++Npc;
        for (TActorIterator<AEnemy> It(W); It; ++It) ++Enemy;
        for (TObjectIterator<UUserWidget> It; It; ++It) { if (It->GetWorld() == W && It->IsInViewport()) ++Widgets; }
    }
    int32 Voices = -1;
    if (GEngine) { if (FAudioDeviceHandle AD = GEngine->GetMainAudioDevice()) Voices = AD->GetNumActiveSources(); }
    SC_DIAG(StutterWorld, Info, TEXT("階段=%s｜實體總數=%d NPC=%d 敵人=%d｜視埠中的 Widget=%d｜音效聲部=%d｜遊戲暫停=%d 時間膨脹=%.2f"),
        StutterNote::PhaseName(StutterNote::GetPhase()), W ? W->GetActorCount() : -1, Npc, Enemy, Widgets, Voices,
        W && W->GetWorldSettings() && W->GetWorldSettings()->GetPauserPlayerState() != nullptr ? 1 : 0, W && W->GetWorldSettings() ? W->GetWorldSettings()->GetEffectiveTimeDilation() : 1.f);
}

void UStutterDiagSubsystem::LogSummary()
{
    if (TotalFrames < 10) { SC_EXIT(RuntimeExit, "UStutterDiagSubsystem::LogSummary", "TotalFrames_10"); return; }
    // 由全程直方圖算百分位
    auto PctFromHist = [this](double P) -> int32
    {
        const int64 Target = static_cast<int64>(P * TotalFrames);
        int64 Acc = 0;
        for (int32 I = 0; I <= 500; ++I) { Acc += HistAll[I]; if (Acc >= Target) return I; }
        return 500;
    };
    const double Total = FPlatformTime::Seconds() - InitTime;
    SC_DIAG(StutterSummary, Warn, TEXT("執行 %.0fs 共 %lld 幀｜幀時間 p50=%dms p95=%dms p99=%dms 最長=%.0fms｜>=100ms:%lld >=200ms:%lld >=500ms:%lld"),
        Total, TotalFrames, PctFromHist(0.5), PctFromHist(0.95), PctFromHist(0.99), WorstFrameMs, TotalHitch100, TotalHitch200, TotalHitch500);
    for (int32 P = 0; P < 4; ++P)
    {
        if (PhaseFrames[P] == 0) { SC_EXIT(RuntimeExit, "UStutterDiagSubsystem::LogSummary", "PhaseFrames_P_0"); continue; }
        SC_DIAG(StutterSummary, Warn, TEXT("階段「%s」：%.0fs %lld 幀＝%.1f FPS｜>=100ms 卡頓幀 %lld（%.1f%%）"),
            StutterNote::PhaseName(P), PhaseTime[P], PhaseFrames[P], PhaseTime[P] > 0 ? PhaseFrames[P] / PhaseTime[P] : 0.0, PhaseHitch100[P], 100.0 * PhaseHitch100[P] / PhaseFrames[P]);
    }
}
