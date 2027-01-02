#include "EntityActionLog.h"
#include "DiagLog.h"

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
                { FName(TEXT("notice")),   TEXT("系統") },   // 事件播報頻道（2027-01-02）
                { FName(TEXT("world")),    TEXT("世界") },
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
                A(TEXT("chat"),          TEXT("speak"),  TEXT("說"), TEXT("{who}：{text}")),   // 玩家在聊天室輸入框打的字（2027-01-01）
                A(TEXT("interact"),      TEXT("interact"), TEXT("互動")),
                A(TEXT("pickup"),        TEXT("interact"), TEXT("撿起")),
                A(TEXT("mine"),          TEXT("interact"), TEXT("挖掘"), TEXT("{who}{verb}")),
                A(TEXT("place_block"),   TEXT("interact"), TEXT("放置方塊"), TEXT("{who}{verb}")),
                A(TEXT("move_start"),    TEXT("move"),     TEXT("開始移動"), TEXT("{who}{verb}")),
                A(TEXT("move_stop"),     TEXT("move"),     TEXT("停下來"), TEXT("{who}{verb}")),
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
        if (const FActionInfo* A = FindAction(Action)) { SC_EXIT(CoreExit, "檔案", "const_FActionInfo_A_FindAction_Action"); return A->Category; }
        const FString S = Action.ToString();
        if (S.StartsWith(TEXT("attack"))) { SC_EXIT(CoreExit, "檔案", "S_StartsWith_TEXT_attack"); return FName(TEXT("attack")); }
        return FName(TEXT("other"));
    }

    FString Describe(const FEvent& E)
    {
        if (E.Channel != 0) { SC_EXIT(CoreExit, "檔案", "E_Channel_0"); return E.Text; }
        if (E.Text.Len() > 0 && !FindAction(E.Action)) { SC_EXIT(CoreExit, "檔案", "E_Text_Len_0_FindAction_E_Action"); return E.Text; }
        const FActionInfo* A = FindAction(E.Action);
        FString Tpl = A ? A->Template : FString(TEXT("{who}{verb}{target}"));
        const FString Verb = A ? A->Verb : E.Action.ToString();
        const FString Who = E.WhoName.IsEmpty() ? FString(TEXT("有人")) : E.WhoName;
        const FString Target = E.TargetName.IsEmpty() ? FString() : (FString(TEXT(" → ")) + E.TargetName);
        return Tpl.Replace(TEXT("{who}"), *Who).Replace(TEXT("{verb}"), *Verb).Replace(TEXT("{target}"), *Target).Replace(TEXT("{text}"), *E.Text).Replace(TEXT("{param}"), *(E.Param.IsNone() ? FString() : FString(TEXT(" ")) + E.Param.ToString()));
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
        if (Settings.bHistoryEnabled)
        {
            // 活動紀錄開啟：不限時間，只依筆數上限丟最舊的（世界時間倒退、讀檔後也保留，玩家要翻回去看）
            while (Events.Num() > FMath::Max(1, Settings.MaxHistoryEvents)) Events.PopFirst();
            SC_EXIT(CoreExit, "檔案", "Settings_bHistoryEnabled");
            return;
        }
        // 關閉：只留短窗，時間比現在還晚的（換關、讀檔後時鐘倒退）也丟掉；播報訊息（頻道不是 0）多留 MessageKeepSeconds 秒
        {
            bool bStale = false;
            for (int32 i = 0; i < Events.Num(); ++i)
            {
                const FEvent& E = Events[i];
                const double Keep = E.Channel != 0 ? MessageKeepSeconds : static_cast<double>(Settings.ShortWindowSeconds);
                if (Now - E.Time > Keep || E.Time > Now + 1.0) { SC_EXIT(CoreExit, "檔案", "Now_E_Time_Keep_E_Time_Now_1_0"); bStale = true; break; }
            }
            if (bStale)
            {
                TArray<FEvent> Kept;
                while (Events.Num() > 0)
                {
                    FEvent E = Events.First(); Events.PopFirst();
                    const double Keep = E.Channel != 0 ? MessageKeepSeconds : static_cast<double>(Settings.ShortWindowSeconds);
                    if (!(Now - E.Time > Keep || E.Time > Now + 1.0)) Kept.Add(MoveTemp(E));
                }
                for (FEvent& E : Kept) Events.PushLast(MoveTemp(E));
            }
        }
        while (Events.Num() > FMath::Max(1, Settings.MaxEvents)) Events.PopFirst();
    }

    bool FEntityActionLog::Emit(FEvent E, const FVector& ObserverLocation)
    {
        if (Settings.RecordRadiusCm > 0.f && FVector::DistSquared(E.Location, ObserverLocation) > FMath::Square(Settings.RecordRadiusCm))
            { SC_EXIT(CoreExit, "檔案", "Settings_RecordRadiusCm_0_f_FVector_DistSquared_E_Locati"); return false; }
        if (E.Category.IsNone()) E.Category = CategoryOf(E.Action);
        // 節流：由新往舊找同一實體同一動作，在 ThrottleSeconds 內就略過
        for (int32 i = Events.Num() - 1; i >= 0; --i)
        {
            if (E.Time - Events[i].Time > Settings.ThrottleSeconds) { SC_EXIT(CoreExit, "檔案", "E_Time_Events_i_Time_Settings_ThrottleSeconds"); break; }
            if (Events[i].EntityKey == E.EntityKey && Events[i].Action == E.Action) { SC_EXIT(CoreExit, "檔案", "Events_i_EntityKey_E_EntityKey_Events_i_Action_E_Action"); return false; }
        }
        const double T = E.Time;
        Events.PushLast(MoveTemp(E));
        ++VersionCounter;
        ++TotalCounter;
        Prune(T);
        return true;
    }

    void FEntityActionLog::EmitMessage(FEvent E)
    {
        if (E.Channel == 0) E.Channel = 1;
        if (E.Category.IsNone()) E.Category = FName(E.Channel == 2 ? TEXT("world") : TEXT("notice"));
        const double T = E.Time;
        Events.PushLast(MoveTemp(E));
        ++VersionCounter;
        ++TotalCounter;
        Prune(T);
    }

    bool FEntityActionLog::Did(uint32 EntityKey, FName ActionOrCategory, double Now, float Window) const
    {
        for (int32 i = Events.Num() - 1; i >= 0; --i)
        {
            const FEvent& E = Events[i];
            if (Now - E.Time > Window) { SC_EXIT(CoreExit, "檔案", "Now_E_Time_Window"); break; }
            if (E.Time > Now) { SC_EXIT(CoreExit, "檔案", "E_Time_Now"); continue; }
            if (E.Channel != 0) { SC_EXIT(CoreExit, "檔案", "E_Channel_0"); continue; }
            if (E.EntityKey == EntityKey && Matches(E, ActionOrCategory)) { SC_EXIT(CoreExit, "檔案", "E_EntityKey_EntityKey_Matches_E_ActionOrCategory"); return true; }
        }
        return false;
    }

    bool FEntityActionLog::AnyMatching(FName ActionOrCategory, double Now, float Window, TFunctionRef<bool(const FEvent&)> Pred) const
    {
        for (int32 i = Events.Num() - 1; i >= 0; --i)
        {
            const FEvent& E = Events[i];
            if (Now - E.Time > Window) { SC_EXIT(CoreExit, "檔案", "Now_E_Time_Window"); break; }
            if (E.Time > Now) { SC_EXIT(CoreExit, "檔案", "E_Time_Now"); continue; }
            if (E.Channel != 0) { SC_EXIT(CoreExit, "檔案", "E_Channel_0"); continue; }
            if (Matches(E, ActionOrCategory) && Pred(E)) { SC_EXIT(CoreExit, "檔案", "Matches_E_ActionOrCategory_Pred_E"); return true; }
        }
        return false;
    }

    TArray<FEvent> FEntityActionLog::Recent(int32 MaxCount) const
    {
        const int32 N = FMath::Clamp(MaxCount, 0, Events.Num());
        TArray<FEvent> Out;
        Out.Reserve(N);
        for (int32 i = Events.Num() - N; i < Events.Num(); ++i) Out.Add(Events[i]);
        return Out;
    }

    void FEntityActionLog::Clear() { Events.Reset(); ++VersionCounter; }
}
