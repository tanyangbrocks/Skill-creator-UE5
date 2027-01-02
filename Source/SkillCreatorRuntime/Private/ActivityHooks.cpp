#include "ActivityHooks.h"
#include "ASkillCreatorCharacter.h"
#include "ANPCCharacter.h"
#include "ABeastCharacter.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/DateTime.h"
#include "Misc/CoreDelegates.h"
#include "Containers/Ticker.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/FileManager.h"

namespace
{
    constexpr const TCHAR* GSection = TEXT("SkillCreator.Activity");
    bool GLoaded = false;
    bool GFileLog = false;
    FString GLogPath;              // 這次開機的檔案；第一次寫入時決定
    TArray<FString> GBuf;          // 等著寫出的行
    FTSTicker::FDelegateHandle GFlushHandle;
    bool GExitHooked = false;

    FString Clean(const FString& In) { return In.Replace(TEXT("\t"), TEXT(" ")).Replace(TEXT("\n"), TEXT(" ")).Replace(TEXT("\r"), TEXT(" ")); }

    void FlushLog()
    {
        if (GBuf.IsEmpty() || GLogPath.IsEmpty()) return;
        FString Text;
        for (const FString& L : GBuf) { Text += L; Text += TEXT("\n"); }
        GBuf.Reset();
        FFileHelper::SaveStringToFile(Text, *GLogPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
    }

    void AppendLine(const Activity::FEvent& E)
    {
        if (GLogPath.IsEmpty())
        {
            GLogPath = FPaths::ProjectSavedDir() / TEXT("ActivityLogs") / (FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")) + TEXT(".tsv"));
            IFileManager::Get().MakeDirectory(*FPaths::GetPath(GLogPath), true);
            GBuf.Add(TEXT("#時間(遊戲秒)\t主詞\t動作\t類別\t對象\t參數\tX\tY\tZ\t語句\t聊天文字\t頻道(0附近 1系統 2世界)"));   // 標題行；讀回時以 # 開頭略過
        }
        GBuf.Add(FString::Printf(TEXT("%.3f\t%s\t%s\t%s\t%s\t%s\t%.0f\t%.0f\t%.0f\t%s\t%s\t%d"), E.Time, *Clean(E.WhoName), *E.Action.ToString(), *E.Category.ToString(),
            *Clean(E.TargetName), *E.Param.ToString(), E.Location.X, E.Location.Y, E.Location.Z, *Clean(Activity::Describe(E)), *Clean(E.Text), static_cast<int32>(E.Channel)));
        if (!GFlushHandle.IsValid())
            GFlushHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) { FlushLog(); return true; }), 3.0f);
        if (!GExitHooked) { GExitHooked = true; FCoreDelegates::OnExit.AddLambda([]() { FlushLog(); }); }
    }

    // 第一次用到時把使用者設定讀進紀錄庫（預設關）
    void EnsureLoaded()
    {
        if (GLoaded) return;
        GLoaded = true;
        bool bOn = false;
        if (GConfig) GConfig->GetBool(GSection, TEXT("bHistoryEnabled"), bOn, GGameUserSettingsIni);
        Activity::FEntityActionLog::Get().Settings.bHistoryEnabled = bOn;
        if (GConfig) GConfig->GetBool(GSection, TEXT("bFileLog"), GFileLog, GGameUserSettingsIni);
    }
}

namespace ActivityHooks
{
    bool IsHistoryEnabled()
    {
        EnsureLoaded();
        return Activity::FEntityActionLog::Get().Settings.bHistoryEnabled;
    }

    void SetHistoryEnabled(bool bEnabled)
    {
        EnsureLoaded();
        Activity::FEntityActionLog::Get().Settings.bHistoryEnabled = bEnabled;
        if (GConfig)
        {
            GConfig->SetBool(GSection, TEXT("bHistoryEnabled"), bEnabled, GGameUserSettingsIni);
            GConfig->Flush(false, GGameUserSettingsIni);
        }
    }

    bool IsFileLogEnabled() { EnsureLoaded(); return GFileLog; }

    void SetFileLogEnabled(bool bEnabled)
    {
        EnsureLoaded();
        GFileLog = bEnabled;
        if (GConfig)
        {
            GConfig->SetBool(GSection, TEXT("bFileLog"), bEnabled, GGameUserSettingsIni);
            GConfig->Flush(false, GGameUserSettingsIni);
        }
        if (!bEnabled) FlushLog();
    }

    FString CurrentLogFile() { return GLogPath; }

    bool LoadArchive(double BeforeTime, int32 MaxCount, TArray<Activity::FEvent>& Out)
    {
        Out.Reset();
        FlushLog();
        TArray<FString> Lines;
        if (GLogPath.IsEmpty() || !FFileHelper::LoadFileToStringArray(Lines, *GLogPath)) return false;
        for (const FString& L : Lines)
        {
            if (L.IsEmpty() || L.StartsWith(TEXT("#"))) continue;
            TArray<FString> P;
            L.ParseIntoArray(P, TEXT("\t"), false);
            if (P.Num() < 10) continue;
            const double T = FCString::Atod(*P[0]);
            if (T >= BeforeTime) break;   // 檔案依時間先後寫入；到了記憶體裡最舊的那筆就停
            Activity::FEvent E;
            E.Time = T; E.WhoName = P[1]; E.Action = FName(*P[2]); E.Category = FName(*P[3]); E.TargetName = P[4]; E.Param = FName(*P[5]);
            E.Location = FVector(FCString::Atod(*P[6]), FCString::Atod(*P[7]), FCString::Atod(*P[8]));
            if (P.Num() > 10) E.Text = P[10];   // 聊天文字（2027-01-01 起多的一欄；舊檔沒有）
            if (P.Num() > 11) E.Channel = static_cast<uint8>(FCString::Atoi(*P[11]));   // 頻道（2027-01-02 起；舊檔沒有＝0 附近）
            Out.Add(MoveTemp(E));
        }
        if (Out.Num() > MaxCount) Out.RemoveAt(0, Out.Num() - MaxCount);
        return true;
    }

    double NowSeconds(const UWorld* World) { return World ? World->GetTimeSeconds() : 0.0; }

    FString LabelOf(const AActor* Actor)
    {
        if (!Actor) return FString();
        if (Cast<ASkillCreatorCharacter>(Actor)) return TEXT("你");
        if (const ANPCCharacter* N = Cast<ANPCCharacter>(Actor)) return N->GetDisplayLabel();
        if (const ABeastCharacter* B = Cast<ABeastCharacter>(Actor)) return B->GetDisplayLabel();
        return Actor->GetName();
    }

    static void EmitImpl(const AActor* Who, FName Action, const AActor* Target, FName Param, const FString& Text)
    {
        if (!Who) return;
        UWorld* W = Who->GetWorld();
        if (!W) return;
        EnsureLoaded();
        const APawn* Player = UGameplayStatics::GetPlayerPawn(W, 0);
        if (!Player) return;   // 沒有觀察者就不記（載入中、過場）
        Activity::FEvent E;
        E.EntityKey = Who->GetUniqueID();
        E.Action = Action;
        E.Time = W->GetTimeSeconds();
        E.Location = Who->GetActorLocation();
        E.TargetKey = Target ? Target->GetUniqueID() : 0;
        E.Param = Param;
        E.Text = Text;
        const bool bHist = Activity::FEntityActionLog::Get().Settings.bHistoryEnabled;
        if (bHist)   // 名稱只有活動紀錄開啟才組，省效能
        {
            E.WhoName = LabelOf(Who);
            E.TargetName = LabelOf(Target);
        }
        const bool bFile = bHist && GFileLog;
        Activity::FEvent Copy;
        if (bFile) { E.Category = Activity::CategoryOf(Action); Copy = E; }   // 要寫檔才複製一份
        if (Activity::FEntityActionLog::Get().Emit(MoveTemp(E), Player->GetActorLocation()) && bFile)
            AppendLine(Copy);
    }

    void RecordMessage(const Activity::FEvent& E)
    {
        EnsureLoaded();
        Activity::FEntityActionLog::Get().EmitMessage(E);
        if (GFileLog) AppendLine(E);
    }

    void Emit(const AActor* Who, FName Action, const AActor* Target, FName Param) { EmitImpl(Who, Action, Target, Param, FString()); }
    void EmitChat(const AActor* Who, const FString& Text)
    {
        FString T = Text.TrimStartAndEnd();
        if (T.IsEmpty()) return;
        EmitImpl(Who, FName(TEXT("chat")), nullptr, NAME_None, T.Left(300));   // 一則最多 300 字
    }
}

namespace
{
    struct FMoveState { FVector Last = FVector::ZeroVector; bool bInit = false; bool bMoving = false; float StillFor = 0.f; };
    TMap<uint32, FMoveState>& MoveStates() { static TMap<uint32, FMoveState> S; return S; }
}

void ActivityHooks::TrackMovement(const AActor* Who, float Dt)
{
    if (!Who || Dt <= 0.f) return;
    FMoveState& S = MoveStates().FindOrAdd(Who->GetUniqueID());
    const FVector Now = Who->GetActorLocation();
    if (!S.bInit) { S.Last = Now; S.bInit = true; return; }
    const float Speed = FVector2D(Now.X - S.Last.X, Now.Y - S.Last.Y).Size() / Dt;   // 水平速度（cm/s）
    S.Last = Now;
    constexpr float MoveThreshold = 20.f;   // 【我補的】低於 20 cm/s 視為沒在動
    if (Speed > MoveThreshold)
    {
        S.StillFor = 0.f;
        if (!S.bMoving) { S.bMoving = true; Emit(Who, TEXT("move_start")); }
    }
    else if (S.bMoving)
    {
        S.StillFor += Dt;
        if (S.StillFor >= 0.4f) { S.bMoving = false; S.StillFor = 0.f; Emit(Who, TEXT("move_stop")); }
    }
}

// ── console 指令（固定前綴 [Activity]） ──
static FAutoConsoleCommand GActivityLogCmd(TEXT("Activity.Log"), TEXT("活動紀錄開關：Activity.Log 1／0，不給參數＝切換"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
    {
        const bool bNew = Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !ActivityHooks::IsHistoryEnabled();
        ActivityHooks::SetHistoryEnabled(bNew);
        UE_LOG(LogTemp, Log, TEXT("[Activity] 活動紀錄 %s"), bNew ? TEXT("開") : TEXT("關"));
    }));

static FAutoConsoleCommand GActivityRadiusCmd(TEXT("Activity.Radius"), TEXT("記錄範圍（格）：Activity.Radius 40；0＝不限"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
    {
        Activity::FSettings& S = Activity::FEntityActionLog::Get().Settings;
        if (Args.Num() > 0) S.RecordRadiusCm = FMath::Max(0.f, FCString::Atof(*Args[0])) * 100.f;   // 1 格＝1 m＝100 cm（與 Grain 無關）
        UE_LOG(LogTemp, Log, TEXT("[Activity] 記錄範圍 %.0f 格、活動紀錄上限 %d 筆（不限時間）、短窗 %.1f 秒、上限 %d 筆、節流 %.2f 秒"),
            S.RecordRadiusCm / 100.f, S.MaxHistoryEvents, S.ShortWindowSeconds, S.MaxEvents, S.ThrottleSeconds);
    }));

static FAutoConsoleCommand GActivityDumpCmd(TEXT("Activity.Dump"), TEXT("列出最近的事件：Activity.Dump [筆數，預設 30]"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
    {
        const Activity::FEntityActionLog& L = Activity::FEntityActionLog::Get();
        const int32 N = Args.Num() > 0 ? FMath::Max(1, FCString::Atoi(*Args[0])) : 30;
        UE_LOG(LogTemp, Log, TEXT("[Activity] 活動紀錄=%s，目前共 %d 筆（關閉時只留最近 %.1f 秒）"),
            ActivityHooks::IsHistoryEnabled() ? TEXT("開") : TEXT("關"), L.Num(), L.Settings.ShortWindowSeconds);
        for (const Activity::FEvent& E : L.Recent(N))
            UE_LOG(LogTemp, Log, TEXT("[Activity]  t=%.2f 實體=%u 動作=%s 類別=%s 對象=%u 參數=%s 位置=(%.0f,%.0f,%.0f) 「%s」"),
                E.Time, E.EntityKey, *E.Action.ToString(), *E.Category.ToString(), E.TargetKey, *E.Param.ToString(),
                E.Location.X, E.Location.Y, E.Location.Z, *Activity::Describe(E));
    }));

static FAutoConsoleCommand GActivityFileCmd(TEXT("Activity.FileLog"), TEXT("同時寫入檔案：Activity.FileLog 1／0，不給參數＝切換（檔案在 Saved/ActivityLogs）"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
    {
        const bool bNew = Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !ActivityHooks::IsFileLogEnabled();
        ActivityHooks::SetFileLogEnabled(bNew);
        UE_LOG(LogTemp, Log, TEXT("[Activity] 寫入檔案 %s；目前檔案：%s"), bNew ? TEXT("開") : TEXT("關"), *ActivityHooks::CurrentLogFile());
    }));

static FAutoConsoleCommand GActivityMaxCmd(TEXT("Activity.MaxEvents"), TEXT("活動紀錄記憶體上限（筆）：Activity.MaxEvents 20000"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
    {
        Activity::FSettings& S = Activity::FEntityActionLog::Get().Settings;
        if (Args.Num() > 0) S.MaxHistoryEvents = FMath::Clamp(FCString::Atoi(*Args[0]), 100, 1000000);
        UE_LOG(LogTemp, Log, TEXT("[Activity] 活動紀錄上限 %d 筆（約 %.1f MB）"), S.MaxHistoryEvents, S.MaxHistoryEvents * 0.0002f);
    }));
