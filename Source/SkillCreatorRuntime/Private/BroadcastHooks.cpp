#include "BroadcastHooks.h"
#include "EntityActionLog.h"
#include "ActivityHooks.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "DiagLog.h"

namespace
{
    Broadcast::FCooldown GCooldown;

    std::string ToUtf8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
    FString FromUtf8(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
}

bool BroadcastHooks::Send(const UObject* WorldContext, FName Id, const TMap<FString, FString>& Args)
{
    UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
    if (!W) { SC_EXIT(RuntimeExit, "BroadcastHooks::Send", "W"); return false; }
    const Broadcast::FMessageDef* Def = Broadcast::Find(ToUtf8(Id.ToString()));
    if (!Def) { SC_DIAG(Broadcast, Warn, TEXT("找不到訊息 Id：%s"), *Id.ToString()); return false; }
    const double Now = W->GetTimeSeconds();
    if (!GCooldown.Allow(Def->Id, Now, Def->Cooldown)) { SC_EXIT(RuntimeExit, "BroadcastHooks::Send", "GCooldown_Allow_Def_Id_Now_Def_Cooldown"); return false; }

    Broadcast::Args A;
    for (const TPair<FString, FString>& P : Args) A.emplace_back(ToUtf8(P.Key), ToUtf8(P.Value));
    const FString Text = FromUtf8(Broadcast::Format(Def->Template, A));

    Activity::FEvent E;
    E.Time = Now;
    E.Action = Id;
    E.Text = Text.Left(300);
    if (const APawn* P = UGameplayStatics::GetPlayerPawn(W, 0)) E.Location = P->GetActorLocation();
    E.Seconds = Def->Seconds;
    if (Def->Ch == Broadcast::Channel::Nearby)
    {
        // 附近發生的事：走原本的活動紀錄路徑（受範圍、節流與「活動紀錄」開關影響）；動作表沒有這個 Id，Describe 直接用 Text
        E.Channel = 0;
        E.Category = FName(TEXT("speak"));
        const FVector Loc = E.Location;
        Activity::FEntityActionLog::Get().Emit(MoveTemp(E), Loc);
        SC_EXIT(RuntimeExit, "BroadcastHooks::Send", "Def_Ch_Broadcast_Channel_Nearby");
        return true;
    }
    E.Channel = Def->Ch == Broadcast::Channel::World ? 2 : 1;
    E.Category = FName(E.Channel == 2 ? TEXT("world") : TEXT("notice"));
    ActivityHooks::RecordMessage(E);
    return true;
}

bool BroadcastHooks::Send1(const UObject* WorldContext, FName Id, const TCHAR* Key, const FString& Value)
{
    TMap<FString, FString> A; A.Add(Key, Value);
    return Send(WorldContext, Id, A);
}
