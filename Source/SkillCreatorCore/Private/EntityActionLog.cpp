#include "EntityActionLog.h"

namespace Activity
{
    namespace
    {
        // 類別表：名稱走資料，之後可改；「移動」「互動」先留著，還沒有來源送事件
        TArray<FCategoryInfo> BuildCategories()
        {
            return {
                { FName(TEXT("attack")),   TEXT("攻擊") },
                { FName(TEXT("dodge")),    TEXT("閃避") },
                { FName(TEXT("jump")),     TEXT("跳躍") },
                { FName(TEXT("cast")),     TEXT("放技能") },
                { FName(TEXT("speak")),    TEXT("說話") },
                { FName(TEXT("move")),     TEXT("移動") },
                { FName(TEXT("interact")), TEXT("互動") },
                { FName(TEXT("other")),    TEXT("其他") },
            };
        }
        // 動作表：Id 沿用 ActionDef；attack_melee／attack_ranged 是敵人與 NPC 出招用，cast_skill／speak／jump 是動作表沒有的事件
        TArray<FActionInfo> BuildActions()
        {
            auto A = [](const TCHAR* Id, const TCHAR* Cat, const TCHAR* Verb, const TCHAR* Tpl = TEXT("{who}{verb}{target}")) { return FActionInfo{ FName(Id), FName(Cat), Verb, Tpl }; };
            return {
                A(TEXT("attack_basic"),  TEXT("attack"), TEXT("攻擊")),
                A(TEXT("attack_melee"),  TEXT("attack"), TEXT("近戰攻擊")),
                A(TEXT("attack_ranged"), TEXT("attack"), TEXT("遠程攻擊")),
                A(TEXT("roll"),          TEXT("dodge"),  TEXT("翻滾")),
                A(TEXT("slide"),         TEXT("dodge"),  TEXT("滑鏟")),
                A(TEXT("backdash"),      TEXT("dodge"),  TEXT("向後閃避")),
                A(TEXT("jump"),          TEXT("jump"),   TEXT("跳躍")),
                A(TEXT("cast_skill"),    TEXT("cast"),   TEXT("施放"), TEXT("{who}{verb}{param}")),
                A(TEXT("speak"),         TEXT("speak"),  TEXT("說話"), TEXT("{who}{verb}{target}")),
            };
        }
    }

    const TArray<FActionInfo>&   ActionTable()   { static const TArray<FActionInfo> T = BuildActions();    return T; }
    const TArray<FCategoryInfo>& CategoryTable() { static const TArray<FCategoryInfo> T = BuildCategories(); return T; }

    const FActionInfo* FindAction(FName Action)
    {
        for (const FActionInfo& A : ActionTable()) if (A.Action == Action) return &A;
        return nullptr;
    }

    FName CategoryOf(FName Action)
    {
        if (const FActionInfo* A = FindAction(Action)) return A->Category;
        const FString S = Action.ToString();
        if (S.StartsWith(TEXT("attack"))) return FName(TEXT("attack"));
        return FName(TEXT("other"));
    }

    FString Describe(const FEvent& E)
    {
        const FActionInfo* A = FindAction(E.Action);
        FString Tpl = A ? A->Template : FString(TEXT("{who}{verb}{target}"));
        const FString Verb = A ? A->Verb : E.Action.ToString();
        const FString Who = E.WhoName.IsEmpty() ? FString(TEXT("有人")) : E.WhoName;
        const FString Target = E.TargetName.IsEmpty() ? FString() : (FString(TEXT(" → ")) + E.TargetName);
        return Tpl.Replace(TEXT("{who}"), *Who).Replace(TEXT("{verb}"), *Verb).Replace(TEXT("{target}"), *Target).Replace(TEXT("{param}"), *(E.Param.IsNone() ? FString() : FString(TEXT(" ")) + E.Param.ToString()));
    }

    FEntityActionLog& FEntityActionLog::Get()
    {
        static FEntityActionLog Instance;
        return Instance;
    }

    namespace
    {
        bool Matches(const FEvent& E, FName ActionOrCategory)
        {
            return ActionOrCategory.IsNone() || E.Action == ActionOrCategory || E.Category == ActionOrCategory;
        }
    }

    void FEntityActionLog::Prune(double Now)
    {
        const double Keep = Settings.bHistoryEnabled ? FMath::Max(Settings.HistorySeconds, Settings.ShortWindowSeconds) : Settings.ShortWindowSeconds;
        int32 Drop = 0;
        while (Drop < Events.Num() && (Now - Events[Drop].Time > Keep || Events[Drop].Time > Now + 1.0)) ++Drop;   // 過期，或時間比現在還晚（換關、讀檔後時鐘倒退）
        if (Drop > 0) Events.RemoveAt(0, Drop);
        const int32 Over = Events.Num() - FMath::Max(1, Settings.MaxEvents);
        if (Over > 0) Events.RemoveAt(0, Over);
    }

    bool FEntityActionLog::Emit(FEvent E, const FVector& ObserverLocation)
    {
        if (Settings.RecordRadiusCm > 0.f && FVector::DistSquared(E.Location, ObserverLocation) > FMath::Square(Settings.RecordRadiusCm))
            return false;
        if (E.Category.IsNone()) E.Category = CategoryOf(E.Action);
        // 節流：由新往舊找同一實體同一動作，在 ThrottleSeconds 內就略過
        for (int32 i = Events.Num() - 1; i >= 0; --i)
        {
            if (E.Time - Events[i].Time > Settings.ThrottleSeconds) break;
            if (Events[i].EntityKey == E.EntityKey && Events[i].Action == E.Action) return false;
        }
        Events.Add(MoveTemp(E));
        ++VersionCounter;
        Prune(Events.Last().Time);
        return true;
    }

    bool FEntityActionLog::Did(uint32 EntityKey, FName ActionOrCategory, double Now, float Window) const
    {
        for (int32 i = Events.Num() - 1; i >= 0; --i)
        {
            const FEvent& E = Events[i];
            if (Now - E.Time > Window) break;     // 由新往舊，過了視窗就不用再看
            if (E.Time > Now) continue;           // 還沒發生（時間倒退時的殘留）
            if (E.EntityKey == EntityKey && Matches(E, ActionOrCategory)) return true;
        }
        return false;
    }

    bool FEntityActionLog::AnyMatching(FName ActionOrCategory, double Now, float Window, TFunctionRef<bool(const FEvent&)> Pred) const
    {
        for (int32 i = Events.Num() - 1; i >= 0; --i)
        {
            const FEvent& E = Events[i];
            if (Now - E.Time > Window) break;
            if (E.Time > Now) continue;
            if (Matches(E, ActionOrCategory) && Pred(E)) return true;
        }
        return false;
    }

    TArray<FEvent> FEntityActionLog::Recent(int32 MaxCount) const
    {
        const int32 N = FMath::Clamp(MaxCount, 0, Events.Num());
        TArray<FEvent> Out;
        Out.Append(Events.GetData() + (Events.Num() - N), N);
        return Out;
    }

    void FEntityActionLog::Clear() { Events.Reset(); ++VersionCounter; }
}
