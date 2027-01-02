#include "SpellMigrator.h"
#include "DiagLog.h"
#include "SpellSlotSync.h"
#include "TotemLibrary.h"
#include "AbilityPointCalculator.h"

// P2c：舊技能 → 節點圖。輔助函式一律加 Mig 前綴（unity build 下避免與其他 .cpp 的匿名命名空間函式撞名）。

namespace
{
    template<typename T>
    const T* MigArgs(const FBlockNode& B, const TCHAR* Key = TEXT("args"))
    {
        const FInstancedStruct* IS = B.Params.Find(FName(Key));
        return IS ? IS->GetPtr<T>() : nullptr;
    }

    // 數值插槽：字面數字直接填；變數就塞一個「取變數」刻印
    void MigFillNumber(FEngraveExpr& E, int32 Inst, const TCHAR* Slot, const FNumRef& R)
    {
        if (R.Var.IsNone())
        {
            E.SetNumber(Inst, FName(Slot), R.Val);
        }
        else
        {
            const int32 V = E.Add(FName(TEXT("var")));
            E.SetText(V, FName(TEXT("name")), R.Var);
            E.SetChild(Inst, FName(Slot), V);
        }
    }

    int32 MigLeaf(FEngraveExpr& E, const FConditionArgs& C, FString& Err)
    {
        static const TArray<FName> Ops = { FName(TEXT("==")), FName(TEXT("!=")), FName(TEXT("<")),
                                           FName(TEXT("<=")), FName(TEXT(">")), FName(TEXT(">=")) };
        if (C.Type == EConditionType::Compare)
        {
            if (!Ops.Contains(C.Op)) { SC_EXIT(SpellExit, "檔案", "Ops_Contains_C_Op"); Err = FString::Printf(TEXT("比較運算子「%s」不支援"), *C.Op.ToString()); return INDEX_NONE; }
            const int32 I = E.Add(FName(TEXT("cmp")));
            MigFillNumber(E, I, TEXT("left"), C.Left);
            E.SetText(I, FName(TEXT("op")), C.Op);
            MigFillNumber(E, I, TEXT("right"), C.Right);
            SC_EXIT(SpellExit, "檔案", "C_Type_EConditionType_Compare");
            return I;
        }
        if (C.Type == EConditionType::VarBool)
        {
            if (C.BoolVar.IsNone()) { SC_EXIT(SpellExit, "檔案", "C_BoolVar_IsNone"); Err = TEXT("布林條件沒有變數名稱"); return INDEX_NONE; }
            const int32 I = E.Add(FName(TEXT("cmp")));
            FNumRef L; L.Var = C.BoolVar;
            MigFillNumber(E, I, TEXT("left"), L);
            E.SetText(I, FName(TEXT("op")), FName(TEXT("!=")));
            E.SetNumber(I, FName(TEXT("right")), 0.f);
            SC_EXIT(SpellExit, "檔案", "C_Type_EConditionType_VarBool");
            return I;
        }
        Err = TEXT("「圖騰命中／完成／落空」條件尚未支援（等呼叫刻印與事件設計）");
        return INDEX_NONE;
    }

    int32 MigCondNode(FEngraveExpr& E, const FCondExpr& X, int32 Idx, FString& Err)
    {
        if (!X.Nodes.IsValidIndex(Idx)) { SC_EXIT(SpellExit, "檔案", "X_Nodes_IsValidIndex_Idx"); Err = TEXT("條件運算式有無效的節點"); return INDEX_NONE; }
        const FCondExprNode& N = X.Nodes[Idx];
        switch (N.Kind)
        {
        case CondExprKind::Leaf:
            if (N.Pre.Num() > 0 || N.PreCode.Num() > 0) { SC_EXIT(SpellExit, "檔案", "N_Pre_Num_0_N_PreCode_Num_0"); Err = TEXT("條件葉節點帶有前置運算，尚未支援"); return INDEX_NONE; }
            return MigLeaf(E, N.Leaf, Err);
        case CondExprKind::Not:
        {
            const int32 A = MigCondNode(E, X, N.A, Err);
            if (A == INDEX_NONE) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "A_INDEX_NONE", TEXT("")); return INDEX_NONE; }
            const int32 I = E.Add(FName(TEXT("not")));
            E.SetChild(I, FName(TEXT("a")), A);
            return I;
        }
        case CondExprKind::And:
        case CondExprKind::Or:
        {
            const int32 A = MigCondNode(E, X, N.A, Err);
            if (A == INDEX_NONE) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "A_INDEX_NONE", TEXT("")); return INDEX_NONE; }
            const int32 B = MigCondNode(E, X, N.B, Err);
            if (B == INDEX_NONE) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "B_INDEX_NONE", TEXT("")); return INDEX_NONE; }
            const int32 I = E.Add(FName(N.Kind == CondExprKind::And ? TEXT("and") : TEXT("or")));
            E.SetChild(I, FName(TEXT("a")), A);
            E.SetChild(I, FName(TEXT("b")), B);
            return I;
        }
        default: break;
        }
        Err = TEXT("條件運算式種類不明");
        return INDEX_NONE;
    }

    // 與編譯器相同的取法：condExpr 有效就用它，否則用 cond
    bool MigCond(const FBlockNode& B, FEngraveExpr& Out, FString& Err)
    {
        FEngraveExpr E;
        int32 Root = INDEX_NONE;
        const FCondExpr* X = MigArgs<FCondExpr>(B, TEXT("condExpr"));
        if (X && X->IsValid())
        {
            Root = MigCondNode(E, *X, X->Root, Err);
        }
        else
        {
            const FConditionArgs* C = MigArgs<FConditionArgs>(B, TEXT("cond"));
            if (!C) { SC_EXIT(SpellExit, "檔案", "C"); Err = TEXT("積木沒有條件"); return false; }
            Root = MigLeaf(E, *C, Err);
        }
        if (Root == INDEX_NONE) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "Root_INDEX_NONE", TEXT("")); return false; }
        E.Root = Root;
        const TArray<FEngraveIssue> Issues = FEngraveValidator::Validate(E, ESlotType::Condition);
        if (Issues.Num() > 0) { SC_EXIT(SpellExit, "檔案", "Issues_Num_0"); Err = Issues[0].Message; return false; }
        Out = E;
        return true;
    }

    // 只有「取變數」的數值樹
    FEngraveExpr MigVarExpr(FName Var)
    {
        FEngraveExpr E;
        const int32 V = E.Add(FName(TEXT("var")));
        E.SetText(V, FName(TEXT("name")), Var);
        E.Root = V;
        return E;
    }

    // 舊積木 → 新動作刻印
    bool MigAction(const FBlockNode& B, FActionEntry& Out, FString& Err)
    {
        FEngraveExpr& E = Out.Expr;
        int32 I = INDEX_NONE;
        switch (B.Type)
        {
        case EBlockType::Wait:
        {
            const FWaitArgs* A = MigArgs<FWaitArgs>(B);
            if (!A) { SC_EXIT(SpellExit, "檔案", "A"); Err = TEXT("等待積木沒有參數"); return false; }
            I = E.Add(FName(TEXT("wait")));
            MigFillNumber(E, I, TEXT("seconds"), A->Duration);
            break;
        }
        case EBlockType::SetVar:
        {
            const FSetVarArgs* A = MigArgs<FSetVarArgs>(B);
            if (!A || A->VarName.IsNone()) { SC_EXIT(SpellExit, "檔案", "A_A_VarName_IsNone"); Err = TEXT("設定變數積木沒有變數名稱"); return false; }
            if (A->bGlobal) { SC_EXIT(SpellExit, "檔案", "A_bGlobal"); Err = TEXT("全域變數尚未支援"); return false; }
            I = E.Add(FName(TEXT("set_var")));
            E.SetText(I, FName(TEXT("name")), A->VarName);
            MigFillNumber(E, I, TEXT("value"), A->Value);
            break;
        }
        case EBlockType::Broadcast:
        case EBlockType::BroadcastAndWait:
        {
            const FBroadcastArgs* A = MigArgs<FBroadcastArgs>(B);
            if (!A || A->SignalName.IsNone()) { SC_EXIT(SpellExit, "檔案", "A_A_SignalName_IsNone"); Err = TEXT("廣播積木沒有訊號名稱"); return false; }
            I = E.Add(FName(TEXT("broadcast")));
            E.SetText(I, FName(TEXT("signal")), A->SignalName);
            break;
        }
        case EBlockType::Anchor:
        case EBlockType::Rollback:
        {
            const FSnapshotArgs* A = MigArgs<FSnapshotArgs>(B);
            if (!A) { SC_EXIT(SpellExit, "檔案", "A"); Err = TEXT("錨點積木沒有參數"); return false; }
            I = E.Add(FName(B.Type == EBlockType::Anchor ? TEXT("anchor") : TEXT("rollback")));
            MigFillNumber(E, I, TEXT("radius"), A->Radius);
            break;
        }
        case EBlockType::Die:
            I = E.Add(FName(TEXT("terminate")));
            break;
        case EBlockType::ApplyStatus:
        {
            const FApplyGasEffectArgs* A = MigArgs<FApplyGasEffectArgs>(B);
            if (!A || A->StatusTagLeaf.IsNone()) { SC_EXIT(SpellExit, "檔案", "A_A_StatusTagLeaf_IsNone"); Err = TEXT("施加狀態積木沒有狀態名稱"); return false; }
            I = E.Add(FName(TEXT("apply_status")));
            E.SetText(I, FName(TEXT("status")), A->StatusTagLeaf);
            E.SetNumber(I, FName(TEXT("level")), A->Level);
            E.SetText(I, FName(TEXT("target")), FName(A->bSelf ? TEXT("self") : TEXT("current")));
            break;
        }
        default:
            Err = TEXT("這種積木沒有對應的新動作刻印");
            return false;
        }
        E.Root = I;
        const TArray<FEngraveIssue> Issues = FEngraveValidator::ValidateAction(E);
        if (Issues.Num() > 0) { SC_EXIT(SpellExit, "檔案", "Issues_Num_0"); Err = Issues[0].Message; return false; }
        return true;
    }

    const TCHAR* MigRemovedName(FName Id)
    {
        if (Id == TEXT("blue_condition_trigger")) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "Id_TEXT_blue_condition_trigger", TEXT("")); return TEXT("條件觸發"); }
        if (Id == TEXT("orange_prop_change")) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "Id_TEXT_orange_prop_change", TEXT("")); return TEXT("性質改造"); }
        if (Id == TEXT("yellow_use_condition")) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "Id_TEXT_yellow_use_condition", TEXT("")); return TEXT("使用條件（現為結構圖騰，需手動重加）"); }
        if (Id == TEXT("purple_bullet_ctrl")) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "Id_TEXT_purple_bullet_ctrl", TEXT("")); return TEXT("子彈操控（現為流程刻印，需手動重加）"); }
        if (Id == TEXT("purple_fps")) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "Id_TEXT_purple_fps", TEXT("")); return TEXT("第一人稱射擊（現為流程刻印，需手動重加）"); }
        if (Id == TEXT("purple_discover")) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "Id_TEXT_purple_discover", TEXT("")); return TEXT("選擇型效果（現為結構圖騰，需手動重加）"); }
        if (Id == TEXT("white_multi_hit")) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "Id_TEXT_white_multi_hit", TEXT("")); return TEXT("連續傷害（現為選單刻印，需手動重加）"); }
        if (Id == TEXT("red_ability_seal")) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "Id_TEXT_red_ability_seal", TEXT("")); return TEXT("能力封印（已拿掉：已有「封技」「能量封印」異常狀態）"); }
        if (Id == TEXT("red_effect_steal")) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "Id_TEXT_red_effect_steal", TEXT("")); return TEXT("效果劫奪（已移除）"); }
        if (Id == TEXT("red_ability_steal")) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "Id_TEXT_red_ability_steal", TEXT("")); return TEXT("能力奪取（現為多參數刻印〔技能（奪取／複製）〕，需手動重加並選方式）"); }
        if (Id == TEXT("red_ability_copy")) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "Id_TEXT_red_ability_copy", TEXT("")); return TEXT("能力複製（現為多參數刻印〔技能（奪取／複製）〕，需手動重加並選方式）"); }
        if (Id == TEXT("orange_reflect_atk")) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "Id_TEXT_orange_reflect_atk", TEXT("")); return TEXT("反射攻擊（已搬到綠色〔反射攻擊〕並接上執行端，需手動重加並選反射對象）"); }
        if (Id == TEXT("green_evasion")) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "Id_TEXT_green_evasion", TEXT("")); return TEXT("閃避強化（已移除；要提高閃避請用〔臨時強化〕）"); }
        if (Id == TEXT("green_hot")) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "Id_TEXT_green_hot", TEXT("")); return TEXT("持續回復（已併入〔回復〕刻印的「模式」，需手動重加）"); }
        return nullptr;
    }

    // 舊刻印編號 → 合併刻印的 (編號, 選單值)；不屬於合併刻印回傳 false
    bool MigMerged(FName Id, FName& OutId, FName& OutOption)
    {
        static const TMap<FName, FName> Status = {
            { FName(TEXT("red_stun")), FName(TEXT("Stun")) },         { FName(TEXT("red_burn")), FName(TEXT("Burn")) },
            { FName(TEXT("red_bleed")), FName(TEXT("Bleed")) },       { FName(TEXT("red_petrify")), FName(TEXT("Petrify")) },
            { FName(TEXT("red_fear")), FName(TEXT("Fear")) },         { FName(TEXT("red_paralyze")), FName(TEXT("Paralysis")) },
            { FName(TEXT("orange_freeze")), FName(TEXT("Frozen")) },  { FName(TEXT("red_instakill")), FName(TEXT("InstantDeath")) },
            { FName(TEXT("orange_slow")), FName(TEXT("Slow")) } };   // 舊的〔減速〕刻印：改成〔附加狀態〕選單的減速
        if (const FName* S = Status.Find(Id)) { SC_EXIT(SpellExit, "檔案", "const_FName_S_Status_Find_Id"); OutId = FName(TEXT("attach_status")); OutOption = *S; return true; }
        if (Id == TEXT("green_super_armor")) { SC_EXIT(SpellExit, "檔案", "Id_TEXT_green_super_armor"); OutId = FName(TEXT("attach_buff")); OutOption = FName(TEXT("SuperArmor")); return true; }
        if (Id == TEXT("green_invincible")) { SC_EXIT(SpellExit, "檔案", "Id_TEXT_green_invincible"); OutId = FName(TEXT("attach_buff")); OutOption = FName(TEXT("Invincible")); return true; }
        const FString Str = Id.ToString();
        if (Str.StartsWith(TEXT("elem_")))
        {
            const FName Opt(*Str.RightChop(5));
            if (FNodeContentLowering::ElementOptions().Contains(Opt)) { SC_EXIT(SpellExit, "檔案", "FNodeContentLowering_ElementOptions_Contains_Opt"); OutId = FName(TEXT("attach_element")); OutOption = Opt; return true; }
        }
        for (const TCHAR* Prefix : { TEXT("blue_declare_window_"), TEXT("yellow_chant_") })
        {
            if (!Str.StartsWith(Prefix)) { SC_EXIT(SpellExit, "檔案", "Str_StartsWith_Prefix"); continue; }
            const FString P(Prefix);
            const FName Opt(*Str.RightChop(P.Len()));
            const FName Merged(*P.LeftChop(1));
            const TArray<FName>& Opts = FNodeContentLowering::WhiteMenuOptions(Merged);
            if (Opts.Contains(Opt)) { SC_EXIT(SpellExit, "檔案", "Opts_Contains_Opt"); OutId = Merged; OutOption = Opt; return true; }
        }
        if (Str.StartsWith(TEXT("law_")))
        {
            const FName Opt(*Str.RightChop(4));
            if (FNodeContentLowering::LawOptions().Contains(Opt)) { SC_EXIT(SpellExit, "檔案", "FNodeContentLowering_LawOptions_Contains_Opt"); OutId = FName(TEXT("attach_law")); OutOption = Opt; return true; }
        }
        return false;
    }

    struct FMigChain
    {
        int32 Parent = INDEX_NONE;
        FName Port;
        int32 Exec   = INDEX_NONE;   // 目前鏈尾若是「執行」節點就是它（相鄰的動作併進同一個）
    };

    class FMigBuilder
    {
    public:
        FMigBuilder(const FSpellArray& InOld, FMigrationResult& InR) : Old(InOld), R(InR) {}

        const FSpellArray& Old;
        FMigrationResult&  R;
        TArray<FSpellSlot> Slots;
        int32 TopTotemIndex = 0;
        int32 TempCounter   = 0;

        void Note(EMigrationNoteKind K, const FString& Msg)
        {
            FMigrationNote N; N.Kind = K; N.Message = Msg;
            R.Notes.Add(N);
            if (K == EMigrationNoteKind::Unsupported) R.bComplete = false;
        }

        // 舊刻印 → 修飾刻印；丟棄或不支援時回傳 false 並寫報告
        bool Modifier(const FEngraveData& E, FModifierEntry& Out)
        {
            if (const TCHAR* Removed = MigRemovedName(E.EngraveId))
            {
                Note(EMigrationNoteKind::Dropped, FString::Printf(TEXT("丟棄刻印「%s」（%s）"), *E.EngraveId.ToString(), Removed));
                SC_EXIT(SpellExit, "檔案", "const_TCHAR_Removed_MigRemovedName_E_EngraveId");
                return false;
            }
            if (!FTotemLibrary::FindEngraving(E.EngraveId))
            {
                Note(EMigrationNoteKind::Unsupported, FString::Printf(TEXT("找不到刻印「%s」"), *E.EngraveId.ToString()));
                SC_EXIT(SpellExit, "檔案", "FTotemLibrary_FindEngraving_E_EngraveId");
                return false;
            }
            FName NewId, Opt;
            if (MigMerged(E.EngraveId, NewId, Opt)) { Out.Id = NewId; Out.Option = Opt; }
            else { Out.Id = E.EngraveId; Out.Option = NAME_None; }
            Out.Points = (float)E.Points;
            return true;
        }

        void Attach(FMigChain& C, int32 Node)
        {
            const EGraphConnectResult Res = R.Graph.Connect(C.Parent, C.Port, Node);
            if (Res != EGraphConnectResult::Ok)
                Note(EMigrationNoteKind::Unsupported, TEXT("內部錯誤：節點連線失敗"));
            C.Parent = Node;
            C.Port   = SpellGraphPorts::After();
        }

        int32 NewExec(FMigChain& C)
        {
            if (C.Exec != INDEX_NONE) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "C_Exec_INDEX_NONE", TEXT("")); return C.Exec; }
            const int32 X = R.Graph.AddStructure(EStructureKind::Execute);
            Attach(C, X);
            C.Exec = X;
            return X;
        }

        int32 NewStructure(FMigChain& C, EStructureKind Kind)
        {
            const int32 X = R.Graph.AddStructure(Kind);
            Attach(C, X);
            C.Exec = INDEX_NONE;
            return X;
        }

        const FSpellSlot* ResolveSlot(const FTotemBlockArgs& A, bool bTop)
        {
            if (bTop)
            {
                const int32 K = TopTotemIndex++;
                if (Slots.IsValidIndex(K) && Slots[K].TotemId == A.TotemId) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "Slots_IsValidIndex_K_Slots_K_TotemId_A_TotemId", TEXT("")); return &Slots[K]; }
            }
            for (const FSpellSlot& S : Slots)
                if (S.TotemId == A.TotemId) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "S_TotemId_A_TotemId", TEXT("")); return &S; }
            return nullptr;
        }

        void HandleTotem(const FBlockNode& B, FMigChain& C, bool bTop)
        {
            const FTotemBlockArgs* A = MigArgs<FTotemBlockArgs>(B);
            if (!A || A->TotemId.IsNone()) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "A_A_TotemId_IsNone", TEXT("")); return; }
            const FSpellSlot* S = ResolveSlot(*A, bTop);
            if (!S)
            {
                Note(EMigrationNoteKind::Dropped, FString::Printf(TEXT("圖騰「%s」沒有對應插槽（舊版也不會執行），已略過"), *A->TotemId.ToString()));
                SC_EXIT(SpellExit, "檔案", "S");
                return;
            }
            FName ActId;
            for (const FEngraveData& E : S->LocalEngravings)
                if (E.Category == EEngraveCategory::Action) { SC_EXIT(SpellExit, "檔案", "E_Category_EEngraveCategory_Action"); ActId = E.EngraveId; break; }
            if (ActId.IsNone())
                if (const FName* D = FTotemLibrary::DefaultActionEngraveId().Find(S->TotemId)) ActId = *D;
            if (ActId.IsNone())
            {
                Note(EMigrationNoteKind::Unsupported, FString::Printf(TEXT("圖騰「%s」沒有對應的動作刻印（自訂圖騰尚未支援）"), *S->TotemId.ToString()));
                SC_EXIT(SpellExit, "檔案", "ActId_IsNone");
                return;
            }
            FActionEntry Act;
            // 召喚、範圍衝擊、投射物、戰技發動四個家族已併成選單刻印：act_<家族>_<選單值> → (act_<家族>, 選單值)
            {
                static const TCHAR* Families[] = { TEXT("act_summon"), TEXT("act_area"), TEXT("act_projectile"), TEXT("act_technique") };
                const FString IdStr = ActId.ToString();
                for (const TCHAR* Fam : Families)
                {
                    const FString Prefix = FString(Fam) + TEXT("_");
                    if (IdStr.StartsWith(Prefix))
                    {
                        Act.MergedId = FName(Fam);
                        Act.Option = FName(*IdStr.RightChop(Prefix.Len()));
                        SC_EXIT(SpellExit, "檔案", "IdStr_StartsWith_Prefix");
                        break;
                    }
                }
                if (Act.MergedId.IsNone()) Act.LegacyActionId = ActId;
            }
            Act.ManaTypeKey = S->ManaTypeKey;
            for (const FEngraveData& E : S->LocalEngravings)
            {
                if (E.Category == EEngraveCategory::Action) { SC_EXIT(SpellExit, "檔案", "E_Category_EEngraveCategory_Action"); continue; }
                FModifierEntry M;
                if (Modifier(E, M)) Act.Mods.Add(M);
            }
            NewExec(C);
            R.Contents.FindOrAdd(C.Exec).Actions.Add(Act);
        }

        void HandleAction(const FBlockNode& B, FMigChain& C)
        {
            FActionEntry Act;
            FString Err;
            if (!MigAction(B, Act, Err))
            {
                Note(EMigrationNoteKind::Unsupported, FString::Printf(TEXT("積木 #%d 無法遷移：%s"), (int32)B.Type, *Err));
                SC_EXIT(SpellExit, "檔案", "MigAction_B_Act_Err");
                return;
            }
            NewExec(C);
            R.Contents.FindOrAdd(C.Exec).Actions.Add(Act);
        }

        void HandleIf(const FBlockNode& B, FMigChain& C)
        {
            FEngraveExpr Cond; FString Err;
            if (!MigCond(B, Cond, Err))
            {
                Note(EMigrationNoteKind::Unsupported, FString::Printf(TEXT("「如果」的條件無法遷移：%s"), *Err));
                SC_EXIT(SpellExit, "檔案", "MigCond_B_Cond_Err");
                return;
            }
            const int32 X = NewStructure(C, EStructureKind::If);
            R.Graph.Find(X)->IfTrigger = EIfTrigger::WhileTrue;
            R.Contents.FindOrAdd(X).Cond = Cond;
            FMigChain T; T.Parent = X; T.Port = SpellGraphPorts::Then();
            ConvertList(B.ThenBranch, T, false);
            FMigChain F; F.Parent = X; F.Port = SpellGraphPorts::Else();
            ConvertList(B.ElseBranch, F, false);
        }

        void HandleRepeatN(const FBlockNode& B, FMigChain& C)
        {
            const FRepeatPushArgs* A = MigArgs<FRepeatPushArgs>(B);
            if (!A) { SC_EXIT(SpellExit, "檔案", "A"); Note(EMigrationNoteKind::Unsupported, TEXT("「重複」積木沒有次數參數")); return; }
            int32 N = 1;
            if (A->Count.Var.IsNone())
            {
                N = FMath::RoundToInt(A->Count.Val);
                if (N < 1) { SC_EXIT(SpellExit, "檔案", "N_1"); Note(EMigrationNoteKind::Unsupported, FString::Printf(TEXT("「重複」次數 %d 小於 1，無法遷移"), N)); return; }
            }
            const int32 X = NewStructure(C, EStructureKind::Repeat);
            FGraphNode* Node = R.Graph.Find(X);
            Node->RepeatMode = ERepeatMode::Count;
            Node->RepeatCount = N;
            if (!A->Count.Var.IsNone()) R.Contents.FindOrAdd(X).Count = MigVarExpr(A->Count.Var);
            FMigChain Body; Body.Parent = X; Body.Port = SpellGraphPorts::Body();
            ConvertList(B.LoopBody, Body, false);
        }

        void HandleRepeatWhile(const FBlockNode& B, FMigChain& C)
        {
            FEngraveExpr Cond; FString Err;
            if (!MigCond(B, Cond, Err))
            {
                Note(EMigrationNoteKind::Unsupported, FString::Printf(TEXT("「當…時重複」的條件無法遷移：%s"), *Err));
                SC_EXIT(SpellExit, "檔案", "MigCond_B_Cond_Err");
                return;
            }
            const int32 X = NewStructure(C, EStructureKind::Repeat);
            R.Graph.Find(X)->RepeatMode = ERepeatMode::While;
            R.Contents.FindOrAdd(X).Cond = Cond;
            FMigChain Body; Body.Parent = X; Body.Port = SpellGraphPorts::Body();
            ConvertList(B.LoopBody, Body, false);
        }

        void HandleForEach(const FBlockNode& B, FMigChain& C)
        {
            const FQueryArgs* A = MigArgs<FQueryArgs>(B);
            if (!A) { SC_EXIT(SpellExit, "檔案", "A"); Note(EMigrationNoteKind::Unsupported, TEXT("「對附近每個」積木沒有參數")); return; }
            FEngraveExpr Radius;
            bool bHasRadius = false;
            if (!A->Radius.Var.IsNone())
            {
                Radius = MigVarExpr(A->Radius.Var); bHasRadius = true;
            }
            else if (!FMath::IsNearlyEqual(A->Radius.Val, FNodeContentLowering::DefaultQueryRadius))
            {
                // 數值刻印沒有「字面數字」的根；先用一個動作把半徑存進暫存變數，再引用它
                const FName Tmp(*FString::Printf(TEXT("_mig_r%d"), TempCounter++));
                FActionEntry Set;
                const int32 I = Set.Expr.Add(FName(TEXT("set_var")));
                Set.Expr.SetText(I, FName(TEXT("name")), Tmp);
                Set.Expr.SetNumber(I, FName(TEXT("value")), A->Radius.Val);
                Set.Expr.Root = I;
                NewExec(C);
                R.Contents.FindOrAdd(C.Exec).Actions.Add(Set);
                Radius = MigVarExpr(Tmp); bHasRadius = true;
            }
            const int32 X = NewStructure(C, EStructureKind::Repeat);
            R.Graph.Find(X)->RepeatMode = ERepeatMode::ForEachNearby;
            FNodeContent& NC = R.Contents.FindOrAdd(X);
            NC.QueryVar = A->ResultVar;
            if (bHasRadius) NC.Radius = Radius;
            FMigChain Body; Body.Parent = X; Body.Port = SpellGraphPorts::Body();
            ConvertList(B.LoopBody, Body, false);
        }

        void HandleBranch(const FBlockNode& B, FMigChain& C)
        {
            TArray<const TArray<TUniquePtr<FBlockNode>>*> Arms;
            EBranchMode Mode = EBranchMode::Random;
            if (B.Type == EBlockType::RandomChoice)
            {
                if (B.Arms.Num() > 0) { for (const TArray<TUniquePtr<FBlockNode>>& A : B.Arms) Arms.Add(&A); }
                else { Arms.Add(&B.ThenBranch); Arms.Add(&B.ElseBranch); }
            }
            else if (B.Type == EBlockType::SequentialGate)
            {
                Mode = EBranchMode::Sequential;
                for (const TArray<TUniquePtr<FBlockNode>>& A : B.Arms) Arms.Add(&A);
                if (Arms.Num() == 1) Arms.Add(&B.ElseBranch);   // 只有一支的輪流：補一支空的（行為等同永遠第一支前兩次，見報告）
            }
            else   // AlternateTrigger
            {
                Mode = EBranchMode::OddEven;
                Arms.Add(&B.ThenBranch); Arms.Add(&B.ElseBranch);
            }
            if (Arms.Num() < FSpellGraph::MinBranchArms || Arms.Num() > FSpellGraph::MaxBranchArms)
            {
                Note(EMigrationNoteKind::Unsupported, FString::Printf(TEXT("分流有 %d 支，新模型只支援 %d～%d 支"), Arms.Num(), FSpellGraph::MinBranchArms, FSpellGraph::MaxBranchArms));
                SC_EXIT(SpellExit, "檔案", "Arms_Num_FSpellGraph_MinBranchArms_Arms_Num_FSpellGraph_");
                return;
            }
            const int32 X = NewStructure(C, EStructureKind::Branch);
            R.Graph.Find(X)->BranchMode = Mode;
            if (Arms.Num() != 2) R.Graph.SetBranchArms(X, Arms.Num());
            for (int32 i = 0; i < Arms.Num(); ++i)
            {
                FMigChain A; A.Parent = X; A.Port = SpellGraphPorts::Arm(i);
                ConvertList(*Arms[i], A, false);
            }
        }

        void ConvertList(const TArray<TUniquePtr<FBlockNode>>& Blocks, FMigChain& C, bool bTop)
        {
            for (const TUniquePtr<FBlockNode>& P : Blocks)
            {
                if (!P) { SC_EXIT(SpellExit, "檔案", "P"); continue; }
                const FBlockNode& B = *P;
                switch (B.Type)
                {
                case EBlockType::Totem:         HandleTotem(B, C, bTop); break;
                case EBlockType::If:
                case EBlockType::Evaluate:      HandleIf(B, C); break;
                case EBlockType::RepeatN:       HandleRepeatN(B, C); break;
                case EBlockType::RepeatWhile:   HandleRepeatWhile(B, C); break;
                case EBlockType::ForEachNearby: HandleForEach(B, C); break;
                case EBlockType::RandomChoice:
                case EBlockType::SequentialGate:
                case EBlockType::AlternateTrigger: HandleBranch(B, C); break;
                case EBlockType::Wait:
                case EBlockType::SetVar:
                case EBlockType::Broadcast:
                case EBlockType::BroadcastAndWait:
                case EBlockType::Anchor:
                case EBlockType::Rollback:
                case EBlockType::Die:
                case EBlockType::ApplyStatus:   HandleAction(B, C); break;
                case EBlockType::SetActivationInstant:
                case EBlockType::SetActivationDeclare:
                case EBlockType::SetActivationSustained:
                case EBlockType::EffectLabel:   break;   // 形態在外面處理；標籤只是畫面標記
                case EBlockType::Discard:
                    Note(EMigrationNoteKind::Dropped, TEXT("丟棄「捨棄輸出」積木（沒有實際功能）"));
                    break;
                case EBlockType::Engraving:
                    if (!bTop) Note(EMigrationNoteKind::Dropped, TEXT("丟棄巢狀的刻印積木（舊版只認頂層的全域刻印，巢狀的不會生效）"));
                    break;
                default:
                    Note(EMigrationNoteKind::Unsupported, FString::Printf(TEXT("積木型別 #%d 尚無對應的新刻印或結構圖騰"), (int32)B.Type));
                    break;
                }
            }
        }
    };

    bool MigFindActivation(const TArray<TUniquePtr<FBlockNode>>& Blocks, ESpellForm& Out)
    {
        for (const TUniquePtr<FBlockNode>& P : Blocks)
        {
            if (!P) { SC_EXIT(SpellExit, "檔案", "P"); continue; }
            switch (P->Type)
            {
            case EBlockType::SetActivationInstant:   Out = ESpellForm::Instant; return true;
            case EBlockType::SetActivationDeclare:   Out = ESpellForm::Declare; return true;
            case EBlockType::SetActivationSustained: Out = ESpellForm::Passive; return true;
            default: break;
            }
            if (MigFindActivation(P->ThenBranch, Out) || MigFindActivation(P->ElseBranch, Out) || MigFindActivation(P->LoopBody, Out)) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "MigFindActivation_P_ThenBranch_Out_MigFindActivation_P_E", TEXT("")); return true; }
            for (const TArray<TUniquePtr<FBlockNode>>& A : P->Arms)
                if (MigFindActivation(A, Out)) { SC_DECISION_CHANGE(SpellExit, "SpellMigrator", false, "MigFindActivation_A_Out", TEXT("")); return true; }
        }
        return false;
    }
}

FMigrationResult FSpellMigrator::Migrate(const FSpellArray& Old)
{
    FMigrationResult R;
    FMigBuilder M(Old, R);

    // ── 插槽與全域刻印（舊存檔若還沒同步過，就從積木樹重建一份；不改輸入）──
    TArray<FEngraveData> Globals;
    if (Old.Slots.Num() > 0 || !Old.Blocks.IsValid())
    {
        M.Slots = Old.Slots;
        Globals = Old.GlobalEngravings;
    }
    else
    {
        FSpellArray Tmp = Old;
        FSpellSlotSync::SyncSlotsFromBlocks(Tmp);
        M.Slots = Tmp.Slots;
        Globals = Tmp.GlobalEngravings;
    }

    // ── 形態 ──
    ESpellForm Form = ESpellForm::Declare;
    const bool bPassive = Old.IsPassive() || M.Slots.ContainsByPredicate([](const FSpellSlot& S){ return !S.IsEmpty() && S.TotemType == ETotemType::Passive; });
    if (bPassive) Form = ESpellForm::Passive;
    else if (!(Old.Blocks.IsValid() && MigFindActivation(*Old.Blocks, Form)))
    {
        switch (Old.ActivationType)
        {
        case EAbilityActivationType::Instant:   Form = ESpellForm::Instant; break;
        case EAbilityActivationType::Declare:   Form = ESpellForm::Declare; break;
        case EAbilityActivationType::Sustained: Form = ESpellForm::Passive; break;
        default:                                Form = ESpellForm::Declare; break;
        }
    }
    R.Graph.Form = Form;
    if (Form == ESpellForm::Passive && Old.BaseMpCost > 0.f)
        M.Note(EMigrationNoteKind::Warning, FString::Printf(
            TEXT("被動技能的基礎 MP 消耗是 %.1f（舊版倍率 ×1.0，新版被動 ×1.5），請確認數值"), Old.BaseMpCost));

    // ── 入口能量圖騰 ──
    const int32 Energy = R.Graph.AddEnergy();
    TArray<FName> Mana;
    for (const FSpellSlot& S : M.Slots)
        if (!S.IsEmpty() && !S.ManaTypeKey.IsNone()) Mana.AddUnique(S.ManaTypeKey);
    for (const FName& K : Mana)
        if (!R.Graph.AddManaType(Energy, K))
            M.Note(EMigrationNoteKind::Unsupported, FString::Printf(TEXT("MP 類型「%s」放不進能量圖騰（超過單一圖騰的上限）"), *K.ToString()));

    // ── 全域刻印 → 入口能量圖騰 ──
    for (const FEngraveData& E : Globals)
    {
        if (E.Category == EEngraveCategory::Action) { SC_EXIT(SpellExit, "FSpellMigrator::Migrate", "E_Category_EEngraveCategory_Action"); continue; }
        FModifierEntry Mod;
        if (M.Modifier(E, Mod)) R.Contents.FindOrAdd(Energy).GlobalMods.Add(Mod);
    }

    // ── 積木樹 → 節點鏈 ──
    if (Old.Blocks.IsValid())
    {
        FMigChain C; C.Parent = Energy; C.Port = SpellGraphPorts::Out();
        M.ConvertList(*Old.Blocks, C, true);
    }

    if (Old.ContainerEffect.IsValid())
        M.Note(EMigrationNoteKind::Info, TEXT("這個技能有容器效果（內層技能整構），內層不在本次遷移範圍，請另外遷移"));

    // ── 驗證：圖本身要合法，降階要成功 ──
    for (const FGraphIssue& I : R.Graph.Validate())
        if (I.Severity == EGraphIssueSeverity::Error)
            M.Note(EMigrationNoteKind::Unsupported, FString::Printf(TEXT("遷移後的節點圖不合法：%s"), *I.Message));
    {
        const FLowerResult Low = FNodeContentLowering::LowerEntry(R.Graph, R.Contents);
        for (const FGraphIssue& I : Low.Issues)
            if (I.Severity == EGraphIssueSeverity::Error)
                M.Note(EMigrationNoteKind::Unsupported, FString::Printf(TEXT("降階失敗：%s"), *I.Message));
    }

    // ── 能力點核對 ──
    FSpellArray Tally;
    Tally.Slots = M.Slots;
    Tally.GlobalEngravings = Globals;
    R.OldPoints = FAbilityPointCalculator::CalculateTotalCost(Tally);
    R.NewPoints = FNodeContentLowering::TotalPoints(R.Contents);
    if (!R.PointsMatch())
        M.Note(EMigrationNoteKind::Warning, FString::Printf(TEXT("能力點不一致：舊 %d，新 %d（差 %d）"), R.OldPoints, R.NewPoints, R.NewPoints - R.OldPoints));
    return R;
}

FString FSpellMigrator::FormatReport(const FString& SpellName, const FMigrationResult& R)
{
    FString Out = FString::Printf(TEXT("【%s】%s　能力點 舊 %d／新 %d%s\n"),
        *SpellName, R.bComplete ? TEXT("可遷移") : TEXT("無法完整遷移（保留舊版）"),
        R.OldPoints, R.NewPoints, R.PointsMatch() ? TEXT("") : TEXT("（不一致）"));
    for (const FMigrationNote& N : R.Notes)
    {
        const TCHAR* Tag = N.Kind == EMigrationNoteKind::Dropped ? TEXT("丟棄")
                         : N.Kind == EMigrationNoteKind::Unsupported ? TEXT("不支援")
                         : N.Kind == EMigrationNoteKind::Warning ? TEXT("注意") : TEXT("說明");
        Out += FString::Printf(TEXT("  - [%s] %s\n"), Tag, *N.Message);
    }
    return Out;
}
