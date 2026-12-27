#include "NodeContent.h"
#include "TotemLibrary.h"

namespace
{
    FGraphIssue ContentIssue(int32 NodeId, const FString& Msg)
    {
        FGraphIssue I;
        I.Code = EGraphIssueCode::BadParameter;
        I.Severity = EGraphIssueSeverity::Error;
        I.NodeId = NodeId;
        I.Message = Msg;
        return I;
    }

    void AddEngraveIssues(TArray<FGraphIssue>& Out, int32 NodeId, const TCHAR* Where, const TArray<FEngraveIssue>& In)
    {
        for (const FEngraveIssue& E : In)
            Out.Add(ContentIssue(NodeId, FString::Printf(TEXT("%s：%s"), Where, *E.Message)));
    }

    bool IsRemovedLegacy(FName Id)
    {
        static const TSet<FName> Removed = {
            FName(TEXT("blue_condition_trigger")), FName(TEXT("orange_prop_change")),
            FName(TEXT("yellow_use_condition")),   FName(TEXT("purple_discover")),
            FName(TEXT("red_ability_seal")),
            FName(TEXT("red_ability_copy")), FName(TEXT("red_ability_steal")) };   // 舊編號：改為〔技能（奪取／複製）〕選單刻印 red_skill   // 能力封印：已有「封技」「能量封印」異常狀態，刻印拿掉（2026-12-27）
        return Removed.Contains(Id);
    }

    // 指令 → 積木型別（只列動作與求值步驟用到的）
    bool OpToBlock(EOpCode Op, EBlockType& Out)
    {
        switch (Op)
        {
        case EOpCode::ReadPlayerStat:    Out = EBlockType::ReadPlayerStat;    return true;
        case EOpCode::ReadTookDamage:    Out = EBlockType::ReadTookDamage;    return true;
        case EOpCode::MathOp:            Out = EBlockType::MathOp;            return true;
        case EOpCode::QueryNearCount:    Out = EBlockType::QueryNear;         return true;
        case EOpCode::EntityNearest:     Out = EBlockType::EntityNearest;     return true;
        case EOpCode::GetEntityPropOf:   Out = EBlockType::GetEntityPropOf;   return true;
        case EOpCode::SetVar:            Out = EBlockType::SetVar;            return true;
        case EOpCode::StoreEntityPropOf: Out = EBlockType::StoreEntityPropOf; return true;
        case EOpCode::VecFromEntityVar:  Out = EBlockType::VecFromEntityVar;  return true;
        // 座標與比較（2026-12-24 補：座標刻印、距離、座標分量、座標乘除、條件轉數值都會用到）
        case EOpCode::VecMake:           Out = EBlockType::VecMake;           return true;
        case EOpCode::VecGetComp:        Out = EBlockType::VecGetComp;        return true;
        case EOpCode::VecAdd:            Out = EBlockType::VecAdd;            return true;
        case EOpCode::VecSub:            Out = EBlockType::VecSub;            return true;
        case EOpCode::VecScale:          Out = EBlockType::VecScale;          return true;
        case EOpCode::VecLength:         Out = EBlockType::VecLength;         return true;
        case EOpCode::StoreCompare:      Out = EBlockType::Compare;           return true;
        case EOpCode::InvokeTotem:       Out = EBlockType::InvokeTotem;       return true;
        case EOpCode::InvokeSpell:       Out = EBlockType::InvokeSpell;       return true;
        case EOpCode::LoopBreak:         Out = EBlockType::LoopBreak;         return true;
        case EOpCode::LoopContinue:      Out = EBlockType::LoopContinue;      return true;
        case EOpCode::EntitySelf:             Out = EBlockType::EntitySelf;             return true;
        case EOpCode::QueryProjectileCount:   Out = EBlockType::QueryProjectileCount;   return true;
        case EOpCode::ReadStatusEvent:        Out = EBlockType::ReadStatusEvent;        return true;
        case EOpCode::VecFacingFromEntityVar: Out = EBlockType::VecFacingFromEntityVar; return true;
        case EOpCode::MoveSelfTo:        Out = EBlockType::MoveSelfTo;        return true;
        case EOpCode::ApplyStatus:       Out = EBlockType::ApplyStatus;       return true;
        case EOpCode::Broadcast:         Out = EBlockType::Broadcast;         return true;
        case EOpCode::AnchorSnapshot:    Out = EBlockType::Anchor;            return true;
        case EOpCode::RollbackSnapshot:  Out = EBlockType::Rollback;          return true;
        case EOpCode::Wait:              Out = EBlockType::Wait;              return true;
        case EOpCode::Die:               Out = EBlockType::Die;               return true;
        default: return false;
        }
    }

    template<typename T>
    FGraphBlock BlockWithArgs(EBlockType Type, const T& Args)
    {
        FGraphBlock B; B.Type = Type;
        B.Params.Add(FName(TEXT("args")), FInstancedStruct::Make<T>(Args));
        return B;
    }

    // 數值刻印樹 → FNumRef；只接受不需要求值步驟的樹（字面數字或變數）
    bool LowerSimpleNumber(const FEngraveExpr& E, const FString& Prefix, FNumRef& Out, FString& Err)
    {
        TArray<FInstruction> Steps;
        TArray<FEngraveIssue> Issues;
        if (!FEngraveLowering::LowerNumber(E, Prefix, Steps, Out, Issues))
        {
            Err = Issues.Num() > 0 ? Issues[0].Message : TEXT("數值刻印有誤");
            return false;
        }
        if (Steps.Num() > 0)
        {
            Err = TEXT("這裡暫時只能放數字或變數，不能放需要先計算的刻印");
            return false;
        }
        return true;
    }

    void LowerActions(const FNodeContent& C, int32 NodeId, FGraphPayload& P, TArray<FGraphIssue>& Issues)
    {
        for (int32 a = 0; a < C.Actions.Num(); ++a)
        {
            const FActionEntry& A = C.Actions[a];
            const FString Where = FString::Printf(TEXT("第 %d 個動作"), a + 1);
            const int32 Before = P.Blocks.Num();
            bool bOk = true;

            if (!A.MergedId.IsNone() || !A.LegacyActionId.IsNone())
            {
                FName ActId; FString ActErr;
                const bool bActOk = FNodeContentLowering::ResolveAction(A, ActId, ActErr);
                const FEngraveData* Act = bActOk ? FTotemLibrary::FindEngraving(ActId) : nullptr;
                const FTotemData* Totem = nullptr;
                if (Act && Act->Category == EEngraveCategory::Action)
                {
                    for (const TPair<FName, FName>& KV : FTotemLibrary::DefaultActionEngraveId())
                        if (KV.Value == ActId) { Totem = FTotemLibrary::FindTotem(KV.Key); break; }
                }
                if (!Act || Act->Category != EEngraveCategory::Action || !Totem)
                {
                    Issues.Add(ContentIssue(NodeId, bActOk
                        ? FString::Printf(TEXT("%s：找不到動作刻印「%s」"), *Where, *ActId.ToString())
                        : FString::Printf(TEXT("%s：%s"), *Where, *ActErr)));
                    bOk = false;
                }
                else
                {
                    FTotemBlockArgs TA;
                    TA.TotemId = Totem->TotemId;
                    TA.TotemType = Totem->Type;
                    TA.BaseAbilityPointCost = Totem->BaseAbilityPointCost;
                    TA.bActInserted = true;
                    TA.ManaTypeKey = A.ManaTypeKey;
                    P.Blocks.Add(BlockWithArgs(EBlockType::Totem, TA));
                    FEngravingBlockArgs EA; EA.EngraveId = ActId; EA.Points = 0.f;
                    P.Blocks.Add(BlockWithArgs(EBlockType::Engraving, EA));
                }
            }
            else
            {
                TArray<FInstruction> Steps;
                TArray<FEngraveIssue> EI;
                const FString Prefix = FString::Printf(TEXT("N%dA%d"), NodeId, a);
                if (!FEngraveLowering::LowerAction(A.Expr, Prefix, Steps, EI))
                {
                    AddEngraveIssues(Issues, NodeId, *Where, EI);
                    bOk = false;
                }
                else
                {
                    for (const FInstruction& I : Steps)
                    {
                        EBlockType BT = EBlockType::Die;
                        if (!OpToBlock(I.OpCode, BT))
                        {
                            Issues.Add(ContentIssue(NodeId, FString::Printf(TEXT("%s：動作降階產生了無法對應積木的指令"), *Where)));
                            bOk = false;
                            break;
                        }
                        FGraphBlock B; B.Type = BT;
                        if (I.Payload.IsValid()) B.Params.Add(FName(TEXT("args")), I.Payload);
                        P.Blocks.Add(MoveTemp(B));
                    }
                }
            }

            if (bOk)
            {
                for (const FModifierEntry& M : A.Mods)
                {
                    FName LegacyId; FString Err;
                    if (!FNodeContentLowering::ResolveModifier(M, LegacyId, Err))
                    {
                        Issues.Add(ContentIssue(NodeId, FString::Printf(TEXT("%s：%s"), *Where, *Err)));
                        bOk = false;
                        continue;
                    }
                    FEngravingBlockArgs EA; EA.EngraveId = LegacyId; EA.Points = M.Points;
                    P.Blocks.Add(BlockWithArgs(EBlockType::Engraving, EA));
                }
            }
            if (!bOk) P.Blocks.SetNum(Before);   // 有問題的動作整個不輸出
        }
    }
}

const TArray<FName>& FNodeContentLowering::StatusOptions()
{
    static const TArray<FName> V = { FName(TEXT("Stun")), FName(TEXT("Burn")), FName(TEXT("Bleed")), FName(TEXT("Petrify")),
        FName(TEXT("Fear")), FName(TEXT("Paralysis")), FName(TEXT("Frozen")), FName(TEXT("InstantDeath")),
        FName(TEXT("SuperArmor")), FName(TEXT("Invincible")) };
    return V;
}
const TArray<FName>& FNodeContentLowering::ElementOptions()
{
    static const TArray<FName> V = { FName(TEXT("metal")), FName(TEXT("wood")), FName(TEXT("water")), FName(TEXT("fire")),
        FName(TEXT("earth")), FName(TEXT("ice")), FName(TEXT("wind")), FName(TEXT("light")), FName(TEXT("dark")),
        FName(TEXT("thunder")), FName(TEXT("poison")) };
    return V;
}
const TArray<FName>& FNodeContentLowering::LawOptions()
{
    static const TArray<FName> V = { FName(TEXT("time")), FName(TEXT("space")), FName(TEXT("genesis")), FName(TEXT("causality")),
        FName(TEXT("cycle")), FName(TEXT("life_death")), FName(TEXT("soul")), FName(TEXT("yin_yang")), FName(TEXT("extreme")),
        FName(TEXT("infinite")), FName(TEXT("create")), FName(TEXT("dimension")), FName(TEXT("world")), FName(TEXT("chaos")) };
    return V;
}

const TArray<FName>& FNodeContentLowering::ChainPowerOptions()
{
    static const TArray<FName> V = []{ TArray<FName> O; for (const FOptionValue& I : FTotemLibrary::ChainPowers()) O.Add(I.Option); return O; }();
    return V;
}
const TArray<FName>& FNodeContentLowering::SkillTransferOptions() { return FTotemLibrary::SkillTransferOptions(); }
const TArray<FName>& FNodeContentLowering::RedDotRateOptions()
{
    static const TArray<FName> V = []{ TArray<FName> O; for (const FOptionValue& I : FTotemLibrary::RedDotRates()) O.Add(I.Option); return O; }();
    return V;
}
const TArray<FName>& FNodeContentLowering::NegativeCostOptions()
{
    static const TArray<FName> V = []{ TArray<FName> O; for (const FOptionValue& I : FTotemLibrary::NegativeCostStatuses()) O.Add(I.Option); return O; }();
    return V;
}
const TArray<FName>& FNodeContentLowering::RedDotDurationOptions()
{
    static const TArray<FName> V = []{ TArray<FName> O; for (const FOptionValue& I : FTotemLibrary::RedDotDurations()) O.Add(I.Option); return O; }();
    return V;
}
const TArray<FName>& FNodeContentLowering::WhiteMenuOptions(FName MergedId)
{
    static const TArray<FName> Empty;
    if (MergedId == TEXT("white_chain"))       return DotIntervalOptions();
    if (MergedId == TEXT("white_chain_power")) return ChainPowerOptions();
    if (MergedId == TEXT("red_dot"))           return RedDotDurationOptions();
    if (MergedId == TEXT("white_ignore_def"))  return IgnoreDefOptions();
    if (MergedId == TEXT("white_ignore_res"))  return IgnoreResOptions();
    if (MergedId == TEXT("red_skill"))         return SkillTransferOptions();
    if (MergedId == TEXT("red_dot_rate"))      return RedDotRateOptions();
    if (MergedId == TEXT("yellow_negative_cost")) return NegativeCostOptions();
    return Empty;
}
const TArray<FName>& FNodeContentLowering::IgnoreDefOptions() { return FTotemLibrary::IgnoreDefOptions(); }
const TArray<FName>& FNodeContentLowering::IgnoreResOptions() { return FTotemLibrary::IgnoreResOptions(); }
const TArray<FName>& FNodeContentLowering::DotIntervalOptions()
{
    static const TArray<FName> V = []{ TArray<FName> O; for (const FDotInterval& I : FTotemLibrary::DotIntervals()) O.Add(I.Option); return O; }();
    return V;
}

const TArray<FName>& FNodeContentLowering::SummonOptions()
{
    static const TArray<FName> V = { FName(TEXT("minion")), FName(TEXT("turret")), FName(TEXT("guardian")),
        FName(TEXT("weapon")), FName(TEXT("building")), FName(TEXT("vehicle")) };
    return V;
}
const TArray<FName>& FNodeContentLowering::AreaOptions()
{
    static const TArray<FName> V = { FName(TEXT("fan")), FName(TEXT("around")), FName(TEXT("distant")), FName(TEXT("beam")) };
    return V;
}
const TArray<FName>& FNodeContentLowering::ProjectileOptions()
{
    static const TArray<FName> V = { FName(TEXT("energy")), FName(TEXT("physical")) };
    return V;
}

const TArray<FName>& FNodeContentLowering::TechniqueOptions()
{
    static const TArray<FName> V = { FName(TEXT("sword")), FName(TEXT("punch")) };
    return V;
}

bool FNodeContentLowering::ResolveAction(const FActionEntry& A, FName& OutLegacyId, FString& OutError)
{
    if (!A.MergedId.IsNone())
    {
        const TArray<FName>* Opts = nullptr;
        if      (A.MergedId == TEXT("act_summon"))     Opts = &SummonOptions();
        else if (A.MergedId == TEXT("act_area"))       Opts = &AreaOptions();
        else if (A.MergedId == TEXT("act_projectile")) Opts = &ProjectileOptions();
        else if (A.MergedId == TEXT("act_technique"))  Opts = &TechniqueOptions();
        if (!Opts) { OutError = FString::Printf(TEXT("找不到合併動作刻印「%s」"), *A.MergedId.ToString()); return false; }
        if (!Opts->Contains(A.Option)) { OutError = FString::Printf(TEXT("「%s」的選單值「%s」不在選單內"), *A.MergedId.ToString(), *A.Option.ToString()); return false; }
        OutLegacyId = FName(*FString::Printf(TEXT("%s_%s"), *A.MergedId.ToString(), *A.Option.ToString()));
        return true;
    }
    if (!A.LegacyActionId.IsNone()) { OutLegacyId = A.LegacyActionId; return true; }
    OutError = TEXT("動作刻印沒有指定");
    return false;
}

namespace
{
    TMap<FName, float>& NodeContentActionMpTable()
    {
        static TMap<FName, float> T;
        return T;
    }
}

void FNodeContentLowering::RegisterActionMp(FName LegacyActionId, float Mp)
{
    NodeContentActionMpTable().Add(LegacyActionId, Mp);
}

float FNodeContentLowering::ActionMp(const FActionEntry& A)
{
    FName Id; FString Err;
    if (!ResolveAction(A, Id, Err)) return 0.f;
    const float* V = NodeContentActionMpTable().Find(Id);
    return V ? *V : 0.f;
}

float FNodeContentLowering::TotalMp(const FSpellGraphContents& Contents)
{
    float Total = 0.f;
    for (const TPair<int32, FNodeContent>& KV : Contents)
        for (const FActionEntry& A : KV.Value.Actions)
            Total += ActionMp(A);
    return Total;
}

bool FNodeContentLowering::ResolveModifier(const FModifierEntry& M, FName& OutLegacyId, FString& OutError)
{
    FName Id = M.Id;
    if (Id == TEXT("attach_status"))
    {
        if (!StatusOptions().Contains(M.Option)) { OutError = TEXT("「附加異常狀態」的狀態不在選單內"); return false; }
        static const TMap<FName, FName> Map = {
            { FName(TEXT("Stun")), FName(TEXT("red_stun")) },         { FName(TEXT("Burn")), FName(TEXT("red_burn")) },
            { FName(TEXT("Bleed")), FName(TEXT("red_bleed")) },       { FName(TEXT("Petrify")), FName(TEXT("red_petrify")) },
            { FName(TEXT("Fear")), FName(TEXT("red_fear")) },         { FName(TEXT("Paralysis")), FName(TEXT("red_paralyze")) },
            { FName(TEXT("Frozen")), FName(TEXT("orange_freeze")) },  { FName(TEXT("InstantDeath")), FName(TEXT("red_instakill")) },
            { FName(TEXT("SuperArmor")), FName(TEXT("green_super_armor")) }, { FName(TEXT("Invincible")), FName(TEXT("green_invincible")) } };
        Id = Map.FindRef(M.Option);
    }
    else if (Id == TEXT("attach_element"))
    {
        if (!ElementOptions().Contains(M.Option)) { OutError = TEXT("「附加元素」的元素不在選單內"); return false; }
        Id = FName(*(FString(TEXT("elem_")) + M.Option.ToString()));
    }
    else if (Id == TEXT("white_chain") || Id == TEXT("white_chain_power") || Id == TEXT("red_dot") || Id == TEXT("red_dot_rate")
          || Id == TEXT("red_skill") || Id == TEXT("yellow_negative_cost")
          || Id == TEXT("white_ignore_def") || Id == TEXT("white_ignore_res"))
    {
        // 2026-12-27 白色傷害刻印的選單：〔持續傷害〕選觸發間隔、〔無視防禦〕選物理／能量、〔無視抗性〕選各元素與各法則
        const TArray<FName>& Opts = FNodeContentLowering::WhiteMenuOptions(Id);
        if (!Opts.Contains(M.Option)) { OutError = FString::Printf(TEXT("「%s」的選單值不在選單內"), *Id.ToString()); return false; }
        Id = FName(*(Id.ToString() + TEXT("_") + M.Option.ToString()));
    }
    else if (Id == TEXT("attach_law"))
    {
        if (!LawOptions().Contains(M.Option)) { OutError = TEXT("「附加法則」的法則不在選單內"); return false; }
        Id = FName(*(FString(TEXT("law_")) + M.Option.ToString()));
    }

    if (IsRemovedLegacy(Id))
    {
        OutError = FString::Printf(TEXT("刻印「%s」已不再支援（改用結構圖騰或已移除）"), *Id.ToString());
        return false;
    }
    const FEngraveData* D = FTotemLibrary::FindEngraving(Id);
    if (!D || D->Category == EEngraveCategory::Action)
    {
        OutError = FString::Printf(TEXT("找不到修飾刻印「%s」"), *Id.ToString());
        return false;
    }
    OutLegacyId = Id;
    return true;
}

int32 FNodeContentLowering::ActionPoints(const FActionEntry& A)
{
    int32 Total = 0;
    FName ActId; FString ActErr;
    // 瞬移（座標或實體目的地，編輯器的「瞬移」）轉成新動作刻印 teleport_to／move_to_entity 後，沿用舊瞬移動作刻印的點數
    // （使用者 2026-12-24 先暫定如此，之後可再調；新動作刻印本身仍是 0 點）
    const bool bIsTeleportExpr = A.Expr.Nodes.IsValidIndex(A.Expr.Root)
        && (A.Expr.Nodes[A.Expr.Root].DefId == TEXT("teleport_to") || A.Expr.Nodes[A.Expr.Root].DefId == TEXT("move_to_entity"));
    bool bResolved = false;
    if (bIsTeleportExpr) { ActId = FName(TEXT("act_teleport")); bResolved = true; }
    else bResolved = FNodeContentLowering::ResolveAction(A, ActId, ActErr);
    if (bResolved)
    {
        if (const FEngraveData* Act = FTotemLibrary::FindEngraving(ActId))
        {
            FEngraveData Copy = *Act; Copy.Points = 0;
            Total += Copy.TotalAbilityPointCost();
            for (const TPair<FName, FName>& KV : FTotemLibrary::DefaultActionEngraveId())
                if (KV.Value == ActId)
                {
                    if (const FTotemData* T = FTotemLibrary::FindTotem(KV.Key)) Total += T->BaseAbilityPointCost;
                    break;
                }
        }
    }
    for (const FModifierEntry& M : A.Mods)
    {
        FName Id; FString Err;
        if (!ResolveModifier(M, Id, Err)) continue;
        FEngraveData Copy = *FTotemLibrary::FindEngraving(Id);
        Copy.Points = FMath::RoundToInt(M.Points);
        Total += Copy.TotalAbilityPointCost();
    }
    return Total;
}

int32 FNodeContentLowering::TotalPoints(const FSpellGraphContents& Contents)
{
    int32 Total = 0;
    for (const TPair<int32, FNodeContent>& KV : Contents)
    {
        for (const FActionEntry& A : KV.Value.Actions)
            Total += ActionPoints(A);
        for (const FModifierEntry& M : KV.Value.GlobalMods)
        {
            FName Id; FString Err;
            if (!ResolveModifier(M, Id, Err)) continue;
            FEngraveData Copy = *FTotemLibrary::FindEngraving(Id);
            Copy.Points = FMath::RoundToInt(M.Points);
            Total += Copy.TotalAbilityPointCost();
        }
    }
    return Total;
}

int32 FNodeContentLowering::TotalPointsActive(const FSpellGraph& Graph, const FSpellGraphContents& Contents)
{
    // 會被執行的節點：能量與定義圖騰，以及從它們接得到的整串
    TSet<int32> Active;
    for (const FGraphNode& N : Graph.Nodes)
    {
        if (N.Kind == EGraphNodeKind::Structure) continue;
        for (int32 Id : Graph.CollectChain(N.Id)) Active.Add(Id);
    }
    FSpellGraphContents ActiveContents;
    for (const TPair<int32, FNodeContent>& KV : Contents)
        if (Active.Contains(KV.Key)) ActiveContents.Add(KV.Key, KV.Value);
    return TotalPoints(ActiveContents);
}

FContentLowerResult FNodeContentLowering::ToPayloads(const FSpellGraph& Graph, const FSpellGraphContents& Contents)
{
    FContentLowerResult R;
    for (const FGraphNode& N : Graph.Nodes)
    {
        if (N.Kind != EGraphNodeKind::Structure) continue;
        const FNodeContent* C = Contents.Find(N.Id);
        const FNodeContent Empty;
        if (!C) C = &Empty;
        FGraphPayload P;
        const FString Prefix = FString::Printf(TEXT("N%d"), N.Id);

        const bool bNeedsCond =
            N.Structure == EStructureKind::If || N.Structure == EStructureKind::Require ||
            (N.Structure == EStructureKind::Repeat &&
             (N.RepeatMode == ERepeatMode::While || N.RepeatMode == ERepeatMode::Until));
        if (bNeedsCond)
        {
            if (!C->Cond.Nodes.IsValidIndex(C->Cond.Root))
                R.Issues.Add(ContentIssue(N.Id, TEXT("還沒放條件刻印")));
            else
            {
                TArray<FEngraveIssue> EI;
                if (!FEngraveLowering::LowerCondition(C->Cond, Prefix + TEXT("C"), P.CondExpr, EI))
                    AddEngraveIssues(R.Issues, N.Id, TEXT("條件"), EI);
            }
        }

        if (N.Structure == EStructureKind::Repeat)
        {
            FString Err;
            if (N.RepeatMode == ERepeatMode::Count && C->Count.Nodes.IsValidIndex(C->Count.Root))
            {
                if (LowerSimpleNumber(C->Count, Prefix + TEXT("K"), P.Count, Err)) P.bHasCount = true;
                else R.Issues.Add(ContentIssue(N.Id, FString::Printf(TEXT("重複次數：%s"), *Err)));
            }
            if (N.RepeatMode == ERepeatMode::ForEachNearby)
            {
                P.Query.Radius = FNumRef::Lit(DefaultQueryRadius);
                if (C->Radius.Nodes.IsValidIndex(C->Radius.Root) &&
                    !LowerSimpleNumber(C->Radius, Prefix + TEXT("R"), P.Query.Radius, Err))
                    R.Issues.Add(ContentIssue(N.Id, FString::Printf(TEXT("查詢半徑：%s"), *Err)));
                P.Query.ResultVar = C->QueryVar;
            }
        }

        if (N.Structure == EStructureKind::Execute)
        {
            P.MpCost = C->MpCost;
            LowerActions(*C, N.Id, P, R.Issues);
        }
        R.Payloads.Add(N.Id, MoveTemp(P));
    }
    return R;
}

static FLowerResult Merge(FContentLowerResult& CR, FLowerResult Lowered)
{
    for (const FGraphIssue& I : CR.Issues) Lowered.Issues.Insert(I, 0);
    return Lowered;
}

FLowerResult FNodeContentLowering::LowerEntry(const FSpellGraph& Graph, const FSpellGraphContents& Contents)
{
    FContentLowerResult CR = ToPayloads(Graph, Contents);
    FLowerResult Lowered = Merge(CR, FSpellGraphLowering::LowerEntry(Graph, CR.Payloads));

    // 入口能量圖騰上的全域刻印：放在積木樹最前面（SyncSlotsFromBlocks 只掃頂層，會把它們收成全域刻印）
    if (const FNodeContent* Entry = Contents.Find(Graph.EntryNodeId))
    {
        int32 At = 0;
        for (const FModifierEntry& M : Entry->GlobalMods)
        {
            FName LegacyId; FString Err;
            if (!ResolveModifier(M, LegacyId, Err))
            {
                Lowered.Issues.Add(ContentIssue(Graph.EntryNodeId, FString::Printf(TEXT("全域刻印：%s"), *Err)));
                continue;
            }
            FEngravingBlockArgs EA; EA.EngraveId = LegacyId; EA.Points = M.Points;
            TUniquePtr<FBlockNode> B = MakeUnique<FBlockNode>();
            B->Type = EBlockType::Engraving;
            B->Params.Add(FName(TEXT("args")), FInstancedStruct::Make<FEngravingBlockArgs>(EA));
            Lowered.Blocks.Insert(MoveTemp(B), At++);
        }
    }
    return Lowered;
}

FLowerResult FNodeContentLowering::LowerDefine(const FSpellGraph& Graph, const FSpellGraphContents& Contents, int32 DefineId)
{
    FContentLowerResult CR = ToPayloads(Graph, Contents);
    return Merge(CR, FSpellGraphLowering::LowerDefine(Graph, CR.Payloads, DefineId));
}
