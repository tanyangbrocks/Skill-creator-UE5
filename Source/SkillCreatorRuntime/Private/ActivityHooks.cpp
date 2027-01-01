#include "ActivityHooks.h"
#include "ASkillCreatorCharacter.h"
#include "ANPCCharacter.h"
#include "ABeastCharacter.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
    constexpr const TCHAR* GSection = TEXT("SkillCreator.Activity");
    bool GLoaded = false;

    // 第一次用到時把使用者設定讀進紀錄庫（預設關）
    void EnsureLoaded()
    {
        if (GLoaded) return;
        GLoaded = true;
        bool bOn = false;
        if (GConfig) GConfig->GetBool(GSection, TEXT("bHistoryEnabled"), bOn, GGameUserSettingsIni);
        Activity::FEntityActionLog::Get().Settings.bHistoryEnabled = bOn;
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

    double NowSeconds(const UWorld* World) { return World ? World->GetTimeSeconds() : 0.0; }

    FString LabelOf(const AActor* Actor)
    {
        if (!Actor) return FString();
        if (Cast<ASkillCreatorCharacter>(Actor)) return TEXT("你");
        if (const ANPCCharacter* N = Cast<ANPCCharacter>(Actor)) return N->GetDisplayLabel();
        if (const ABeastCharacter* B = Cast<ABeastCharacter>(Actor)) return B->GetDisplayLabel();
        return Actor->GetName();
    }

    void Emit(const AActor* Who, FName Action, const AActor* Target, FName Param)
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
        if (Activity::FEntityActionLog::Get().Settings.bHistoryEnabled)   // 名稱只有活動紀錄開啟才組，省效能
        {
            E.WhoName = LabelOf(Who);
            E.TargetName = LabelOf(Target);
        }
        Activity::FEntityActionLog::Get().Emit(MoveTemp(E), Player->GetActorLocation());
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
        UE_LOG(LogTemp, Log, TEXT("[Activity] 記錄範圍 %.0f 格、保留 %.0f 秒、短窗 %.1f 秒、上限 %d 筆、節流 %.2f 秒"),
            S.RecordRadiusCm / 100.f, S.HistorySeconds, S.ShortWindowSeconds, S.MaxEvents, S.ThrottleSeconds);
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
