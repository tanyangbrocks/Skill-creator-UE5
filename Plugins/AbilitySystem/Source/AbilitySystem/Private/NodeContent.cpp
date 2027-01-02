#include "NodeContent.h"
#include "DiagLog.h"
#include "ProjectileSplit.h"
#include "TotemLibrary.h"
#include "SkillChant.h"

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

    // 修飾刻印 → 刻印積木參數。詠唱刻印（yellow_chant_*）的點數由咒語文字當場算出（忽略畫面上存的點數），並檢查內容
    bool MakeEngravingArgs(const FModifierEntry& M, FName LegacyId, FEngravingBlockArgs& Out, FString& OutErr)
    {
        Out.EngraveId = LegacyId;
        Out.Points = M.Points;
        Out.Params = M.Params;   // 多參數刻印（2026-12-28）
        SkillChant::EMode Mode;
        if (SkillChant::ModeFromEngraveId(LegacyId, Mode))
        {
            if (!SkillChant::Validate(Mode, M.Text, OutErr)) { SC_EXIT(SpellExit, "檔案", "SkillChant_Validate_Mode_M_Text_OutErr"); return false; }
            Out.Text = M.Text.TrimStartAndEnd();
            Out.Points = (float)SkillChant::PointsFor(Mode, Out.Text);
        }
        else if (LegacyId == TEXT("tech_custom_path"))
        {
            Out.Text = M.Text.TrimStartAndEnd();   // 自訂路徑：Text＝畫好的路徑「前,側;…」（沿用咒語文字欄位傳到執行端）
        }
        else if (LegacyId == TEXT("green_mark"))
        {
            Out.Text = M.Text.TrimStartAndEnd();   // 附加標記：Text＝定義圖騰的名稱（沿用咒語文字的欄位傳到執行端）
            if (Out.Text.IsEmpty()) { SC_EXIT(SpellExit, "檔案", "Out_Text_IsEmpty"); OutErr = TEXT("「附加標記」還沒命名（掛〔呼叫此容器〕輸入名字）"); return false; }
        }
        return true;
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
            FName(TEXT("yellow_use_condition")),   FName(TEXT("purple_discover")), FName(TEXT("purple_bullet_ctrl")), FName(TEXT("purple_fps")),
            FName(TEXT("red_ability_seal")), FName(TEXT("red_effect_steal")), FName(TEXT("orange_slow")),
            FName(TEXT("green_hot")), FName(TEXT("green_hot_duration")),   // 持續回復已併入〔回復〕green_heal 的「模式」參數（2026-12-28）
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
        case EOpCode::ReadRune:               Out = EBlockType::ReadRune;               return true;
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
            SC_EXIT(SpellExit, "檔案", "FEngraveLowering_LowerNumber_E_Prefix_Steps_Out_Issues");
            return false;
        }
        if (Steps.Num() > 0)
        {
            Err = TEXT("這裡暫時只能放數字或變數，不能放需要先計算的刻印");
            SC_EXIT(SpellExit, "檔案", "Steps_Num_0");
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
            int32 ChantInserted = 0;   // 詠唱刻印要排在動作之前，記下插入了幾個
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
                        if (KV.Value == ActId) { SC_EXIT(SpellExit, "檔案", "KV_Value_ActId"); Totem = FTotemLibrary::FindTotem(KV.Key); break; }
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
                    // 2026-12-31：領域發動只是一個動作（預設對進入的物體產生效果）；沒有掛〔呼叫此容器〕或沒有對應的定義圖騰都合法，只是沒有定義圖騰的效果
                    FEngravingBlockArgs EA; EA.EngraveId = ActId; EA.Points = 0.f;
                    if (!A.DefineName.IsNone()) EA.Text = A.DefineName.ToString();   // 容器動作（領域）：定義圖騰名稱走 Text → ChantText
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
                            SC_EXIT(SpellExit, "檔案", "OpToBlock_I_OpCode_BT");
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
                        SC_EXIT(SpellExit, "檔案", "FNodeContentLowering_ResolveModifier_M_LegacyId_Err");
                        continue;
                    }
                    if (SkillModify::IsModifyEngraveId(LegacyId))
                    {
                        Issues.Add(ContentIssue(NodeId, FString::Printf(TEXT("%s：「%s」是改造刻印，只能放在「改造」圖騰裡"), *Where, *LegacyId.ToString())));
                        bOk = false;
                        SC_EXIT(SpellExit, "檔案", "SkillModify_IsModifyEngraveId_LegacyId");
                        continue;
                    }
                    FEngravingBlockArgs EA;
                    if (!MakeEngravingArgs(M, LegacyId, EA, Err))
                    {
                        Issues.Add(ContentIssue(NodeId, FString::Printf(TEXT("%s：%s"), *Where, *Err)));
                        bOk = false;
                        SC_EXIT(SpellExit, "檔案", "MakeEngravingArgs_M_LegacyId_EA_Err");
                        continue;
                    }
                    if (SkillChant::IsChantEngraveId(LegacyId))
                        P.Blocks.Insert(BlockWithArgs(EBlockType::Engraving, EA), Before + ChantInserted++);   // 詠唱在動作之前：執行到這個動作前先問
                    else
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
        FName(TEXT("Slow")) };   // 2026-12-28：霸體、無敵這類正面狀態移到〔附加增益〕（BuffOptions）
    return V;
}
const TArray<FName>& FNodeContentLowering::BuffOptions()
{
    static const TArray<FName> V = { FName(TEXT("SuperArmor")), FName(TEXT("Invincible")), FName(TEXT("Deflect")), FName(TEXT("Stealth")), FName(TEXT("TimeHaste")), FName(TEXT("Flight")), FName(TEXT("Focus")) };
    return V;
}
const TArray<FName>& FNodeContentLowering::ExplosionOptions()
{
    static const TArray<FName> V = { FName(TEXT("Small")), FName(TEXT("Large")), FName(TEXT("Huge")) };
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

const TArray<FName>& FNodeContentLowering::DeclareWindowOptions()
{
    static const TArray<FName> V = { FName(TEXT("short")), FName(TEXT("long")) };
    return V;
}
// 還在用「選單換回舊編號」的合併刻印（多參數化之後只剩這兩個：詠唱要靠舊編號分輸入／發聲，宣告窗口縮短／拉長是限制型與否不同）
const TArray<FName>& FNodeContentLowering::WhiteMenuOptions(FName MergedId)
{
    static const TArray<FName> Empty;
    if (MergedId == TEXT("yellow_chant")) { SC_EXIT(SpellExit, "FNodeContentLowering::WhiteMenuOptions", "MergedId_TEXT_yellow_chant"); return FTotemLibrary::ChantModeOptions(); }
    if (MergedId == TEXT("blue_declare_window")) { SC_EXIT(SpellExit, "FNodeContentLowering::WhiteMenuOptions", "MergedId_TEXT_blue_declare_window"); return DeclareWindowOptions(); }
    return Empty;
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
        if (!Opts) { SC_EXIT(SpellExit, "FNodeContentLowering::ResolveAction", "Opts"); OutError = FString::Printf(TEXT("找不到合併動作刻印「%s」"), *A.MergedId.ToString()); return false; }
        if (!Opts->Contains(A.Option)) { SC_EXIT(SpellExit, "FNodeContentLowering::ResolveAction", "Opts_Contains_A_Option"); OutError = FString::Printf(TEXT("「%s」的選單值「%s」不在選單內"), *A.MergedId.ToString(), *A.Option.ToString()); return false; }
        OutLegacyId = FName(*FString::Printf(TEXT("%s_%s"), *A.MergedId.ToString(), *A.Option.ToString()));
        SC_EXIT(SpellExit, "FNodeContentLowering::ResolveAction", "A_MergedId_IsNone");
        return true;
    }
    if (!A.LegacyActionId.IsNone()) { SC_EXIT(SpellExit, "FNodeContentLowering::ResolveAction", "A_LegacyActionId_IsNone"); OutLegacyId = A.LegacyActionId; return true; }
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

bool FNodeContentLowering::IsRemovedModifier(FName Id) { return IsRemovedLegacy(Id); }

bool FNodeContentLowering::IsUnimplementedModifier(FName LegacyId)
{
    static const TSet<FName> Unimpl = {
        // 法則（14）
        FName(TEXT("law_causality")), FName(TEXT("law_chaos")), FName(TEXT("law_create")), FName(TEXT("law_cycle")), FName(TEXT("law_dimension")),
        FName(TEXT("law_extreme")), FName(TEXT("law_genesis")), FName(TEXT("law_infinite")), FName(TEXT("law_life_death")), FName(TEXT("law_soul")),
        FName(TEXT("law_space")), FName(TEXT("law_time")), FName(TEXT("law_world")), FName(TEXT("law_yin_yang")),
        FName(TEXT("blue_track_trail")), FName(TEXT("blue_track_replay")),
        FName(TEXT("green_shield")), FName(TEXT("green_observe")), FName(TEXT("green_dmg_to_heal")),
        FName(TEXT("orange_charm")), FName(TEXT("orange_levitate")), FName(TEXT("orange_pos_swap")), FName(TEXT("orange_rand_tp")),
        FName(TEXT("purple_puzzle")), FName(TEXT("purple_rhythm")),
        FName(TEXT("red_sense_deprive")), FName(TEXT("red_stack_amplify")), FName(TEXT("red_target_replace")) };
    return Unimpl.Contains(LegacyId);
}

void FNodeContentLowering::RegisterActionMp(FName LegacyActionId, float Mp)
{
    NodeContentActionMpTable().Add(LegacyActionId, Mp);
}

float FNodeContentLowering::ActionMp(const FActionEntry& A)
{
    // 流程動作〔投射物分裂〕的成本＝3＋數量（2026-12-31；其他流程動作沒有 MP 成本）
    if (A.Expr.Root != INDEX_NONE && A.Expr.Nodes.IsValidIndex(A.Expr.Root) && A.Expr.Nodes[A.Expr.Root].DefId == FName(TEXT("proj_split")))
    {
        const FEngraveFill* F = A.Expr.Nodes[A.Expr.Root].Fills.Find(FName(TEXT("count")));
        SC_EXIT(SpellExit, "FNodeContentLowering::ActionMp", "A_Expr_Root_INDEX_NONE_A_Expr_Nodes_IsValidIndex_A_Expr_");
        return float(ProjectileSplit::MpCost(ProjectileSplit::ClampPieces((F && F->bHasNumber) ? F->Number : float(ProjectileSplit::DefaultPieces))));
    }
    if (A.Expr.Root != INDEX_NONE && A.Expr.Nodes.IsValidIndex(A.Expr.Root))
    {
        const FName D = A.Expr.Nodes[A.Expr.Root].DefId;   // 投射物專屬動作的固定成本（2026-12-31）：路徑變換 1、相位躍遷 2、加速 1
        if (D == FName(TEXT("proj_rotate")) || D == FName(TEXT("proj_accel"))) { SC_EXIT(SpellExit, "FNodeContentLowering::ActionMp", "D_FName_TEXT_proj_rotate_D_FName_TEXT_proj_accel"); return 1.f; }
        if (D == FName(TEXT("proj_phase"))) { SC_EXIT(SpellExit, "FNodeContentLowering::ActionMp", "D_FName_TEXT_proj_phase"); return 2.f; }
    }
    FName Id; FString Err;
    if (!ResolveAction(A, Id, Err)) { SC_EXIT(SpellExit, "FNodeContentLowering::ActionMp", "ResolveAction_A_Id_Err"); return 0.f; }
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
    // 多參數刻印（含合併選單刻印多出來的參數，例如附加狀態的持續秒數）：先檢查參數值
    if (FEngraveParams::Find(M.Id) && !FEngraveParams::Validate(M.Id, M.Params, M.Points, OutError)) { SC_EXIT(SpellExit, "FNodeContentLowering::ResolveModifier", "FEngraveParams_Find_M_Id_FEngraveParams_Validate_M_Id_M_"); return false; }
    if (Id == TEXT("attach_status"))
    {
        // 舊存檔的 attach_status＋霸體／無敵仍可解析（現在歸〔附加增益〕）
        if (!StatusOptions().Contains(M.Option) && !BuffOptions().Contains(M.Option)) { SC_EXIT(SpellExit, "FNodeContentLowering::ResolveModifier", "StatusOptions_Contains_M_Option_BuffOptions_Contains_M_O"); OutError = TEXT("「附加異常狀態」的狀態不在選單內"); return false; }
        static const TMap<FName, FName> Map = {
            { FName(TEXT("Stun")), FName(TEXT("red_stun")) },         { FName(TEXT("Burn")), FName(TEXT("red_burn")) },
            { FName(TEXT("Bleed")), FName(TEXT("red_bleed")) },       { FName(TEXT("Petrify")), FName(TEXT("red_petrify")) },
            { FName(TEXT("Fear")), FName(TEXT("red_fear")) },         { FName(TEXT("Paralysis")), FName(TEXT("red_paralyze")) },
            { FName(TEXT("Frozen")), FName(TEXT("orange_freeze")) },  { FName(TEXT("InstantDeath")), FName(TEXT("red_instakill")) },
            { FName(TEXT("SuperArmor")), FName(TEXT("green_super_armor")) }, { FName(TEXT("Invincible")), FName(TEXT("green_invincible")) },
            { FName(TEXT("Slow")), FName(TEXT("red_slow")) } };
        Id = Map.FindRef(M.Option);
    }
    else if (Id == TEXT("attach_buff"))
    {
        if (!BuffOptions().Contains(M.Option)) { SC_EXIT(SpellExit, "FNodeContentLowering::ResolveModifier", "BuffOptions_Contains_M_Option"); OutError = TEXT("「附加增益」的增益不在選單內"); return false; }
        static const TMap<FName, FName> BuffMap = {
            { FName(TEXT("SuperArmor")), FName(TEXT("green_super_armor")) }, { FName(TEXT("Invincible")), FName(TEXT("green_invincible")) },
            { FName(TEXT("Deflect")), FName(TEXT("green_deflect")) },        { FName(TEXT("Stealth")), FName(TEXT("green_stealth")) },
            { FName(TEXT("TimeHaste")), FName(TEXT("green_time_haste")) },   { FName(TEXT("Flight")), FName(TEXT("green_flight")) },
            { FName(TEXT("Focus")), FName(TEXT("green_focus")) } };
        Id = BuffMap.FindRef(M.Option);
    }
    else if (Id == TEXT("attach_explosion"))
    {
        if (!ExplosionOptions().Contains(M.Option)) { SC_EXIT(SpellExit, "FNodeContentLowering::ResolveModifier", "ExplosionOptions_Contains_M_Option"); OutError = TEXT("「附加爆炸」的爆炸類型不在選單內"); return false; }
        static const TMap<FName, FName> BlastMap = {
            { FName(TEXT("Small")), FName(TEXT("blast_small")) }, { FName(TEXT("Large")), FName(TEXT("blast_large")) },
            { FName(TEXT("Huge")), FName(TEXT("blast_huge")) } };
        Id = BlastMap.FindRef(M.Option);
    }
    else if (Id == TEXT("attach_element"))
    {
        if (!ElementOptions().Contains(M.Option)) { SC_EXIT(SpellExit, "FNodeContentLowering::ResolveModifier", "ElementOptions_Contains_M_Option"); OutError = TEXT("「附加元素」的元素不在選單內"); return false; }
        Id = FName(*(FString(TEXT("elem_")) + M.Option.ToString()));
    }
    else if (Id == TEXT("yellow_chant") || Id == TEXT("blue_declare_window"))
    {
        // 2026-12-27 白色傷害刻印的選單：〔持續傷害〕選觸發間隔、〔無視防禦〕選物理／能量、〔無視抗性〕選各元素與各法則
        const TArray<FName>& Opts = FNodeContentLowering::WhiteMenuOptions(Id);
        if (!Opts.Contains(M.Option)) { SC_EXIT(SpellExit, "FNodeContentLowering::ResolveModifier", "Opts_Contains_M_Option"); OutError = FString::Printf(TEXT("「%s」的選單值不在選單內"), *Id.ToString()); return false; }
        Id = FName(*(Id.ToString() + TEXT("_") + M.Option.ToString()));
    }
    else if (Id == TEXT("attach_law"))
    {
        if (!LawOptions().Contains(M.Option)) { SC_EXIT(SpellExit, "FNodeContentLowering::ResolveModifier", "LawOptions_Contains_M_Option"); OutError = TEXT("「附加法則」的法則不在選單內"); return false; }
        Id = FName(*(FString(TEXT("law_")) + M.Option.ToString()));
    }

    if (IsRemovedLegacy(Id))
    {
        OutError = FString::Printf(TEXT("刻印「%s」已不再支援（改用結構圖騰或已移除）"), *Id.ToString());
        SC_EXIT(SpellExit, "FNodeContentLowering::ResolveModifier", "IsRemovedLegacy_Id");
        return false;
    }
    const FEngraveData* D = FTotemLibrary::FindEngraving(Id);
    if (!D || D->Category == EEngraveCategory::Action)
    {
        OutError = FString::Printf(TEXT("找不到修飾刻印「%s」"), *Id.ToString());
        SC_EXIT(SpellExit, "FNodeContentLowering::ResolveModifier", "D_D_Category_EEngraveCategory_Action");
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
                    SC_EXIT(SpellExit, "FNodeContentLowering::ActionPoints", "KV_Value_ActId");
                    break;
                }
        }
    }
    for (const FModifierEntry& M : A.Mods)
    {
        FName Id; FString Err;
        if (!ResolveModifier(M, Id, Err)) { SC_EXIT(SpellExit, "FNodeContentLowering::ActionPoints", "ResolveModifier_M_Id_Err"); continue; }
        FEngraveData Copy = *FTotemLibrary::FindEngraving(Id);
        Copy.Points = FMath::RoundToInt(M.Points);
        Copy.Params = M.Params;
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
            if (!ResolveModifier(M, Id, Err)) { SC_EXIT(SpellExit, "FNodeContentLowering::TotalPoints", "ResolveModifier_M_Id_Err"); continue; }
            FEngraveData Copy = *FTotemLibrary::FindEngraving(Id);
            Copy.Points = FMath::RoundToInt(M.Points);
        Copy.Params = M.Params;
            Total += Copy.TotalAbilityPointCost();
        }
        for (const FModifierEntry& M : KV.Value.ModifyMods)   // 改造圖騰裡的改造刻印
        {
            FName Id; FString Err;
            if (!ResolveModifier(M, Id, Err)) { SC_EXIT(SpellExit, "FNodeContentLowering::TotalPoints", "ResolveModifier_M_Id_Err"); continue; }
            FEngraveData Copy = *FTotemLibrary::FindEngraving(Id);
            Copy.Points = FMath::RoundToInt(M.Points);
        Copy.Params = M.Params;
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
        if (N.Kind == EGraphNodeKind::Structure) { SC_EXIT(SpellExit, "FNodeContentLowering::TotalPointsActive", "N_Kind_EGraphNodeKind_Structure"); continue; }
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
        if (N.Kind != EGraphNodeKind::Structure) { SC_EXIT(SpellExit, "FNodeContentLowering::ToPayloads", "N_Kind_EGraphNodeKind_Structure"); continue; }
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
        else if (N.Structure == EStructureKind::Repeat || N.Structure == EStructureKind::Branch || N.Structure == EStructureKind::Choice)
        {
            // 2026-12-28：重複、分流、選擇＝包了一層語句的執行，圖騰內可以直接放動作（docs/plan-statement-execute.md）
            LowerActions(*C, N.Id, P, R.Issues);
        }
        R.Payloads.Add(N.Id, MoveTemp(P));
    }

    // ── 「改造」圖騰與「段」的檢查（2026-12-27）──
    const FSkillModifyConfig Cfg = ReadModifyConfig(Graph, Contents);
    for (const FGraphNode& N : Graph.Nodes)
    {
        if (N.Kind == EGraphNodeKind::Structure && N.Structure == EStructureKind::Modify)
        {
            if (const FNodeContent* C = Contents.Find(N.Id))
                for (const FModifierEntry& M : C->ModifyMods)
                {
                    FName LegacyId; FString Err;
                    if (!ResolveModifier(M, LegacyId, Err))
                        R.Issues.Add(ContentIssue(N.Id, FString::Printf(TEXT("改造：%s"), *Err)));
                    else if (!SkillModify::IsModifyEngraveId(LegacyId))
                        R.Issues.Add(ContentIssue(N.Id, FString::Printf(TEXT("改造圖騰只能放改造刻印（多段發動、可儲存式、不可打斷、快速取消、宣告窗口、開關切換），不能放「%s」"), *LegacyId.ToString())));
                    else if (LegacyId.ToString().StartsWith(TEXT("blue_toggle")) && Graph.Form != ESpellForm::Passive)
                        R.Issues.Add(ContentIssue(N.Id, TEXT("「開關切換」只能用在被動技能（先把技能的形態設成被動）")));
                    else if (LegacyId.ToString().StartsWith(TEXT("blue_declare_window")) && Graph.Form != ESpellForm::Declare)
                    {
                        FGraphIssue W = ContentIssue(N.Id, TEXT("「宣告窗口」只對宣告型技能有作用（目前技能不是宣告型）"));
                        W.Severity = EGraphIssueSeverity::Warning;
                        R.Issues.Add(W);
                    }
                }
            // 改造圖騰只對能量圖騰有作用；掛在定義圖騰上目前不支援（警告）
            int32 OwnerId = Graph.FindParent(N.Id);
            const FGraphNode* Owner = Graph.Find(OwnerId);
            if (Owner && Owner->Kind == EGraphNodeKind::Define)
            {
                FGraphIssue W = ContentIssue(N.Id, TEXT("定義圖騰上的改造目前不支援，只有能量圖騰的改造會生效"));
                W.Severity = EGraphIssueSeverity::Warning;
                R.Issues.Add(W);
            }
        }
        if (N.Kind == EGraphNodeKind::Define && N.Stage >= 2)
        {
            FGraphIssue W = ContentIssue(N.Id, FString::Printf(TEXT("定義圖騰標了第 %d 段，但技能沒有那麼多段（多段發動的段數是 %d），這一段只能被「呼叫」進入"), N.Stage, Cfg.Stages));
            W.Severity = EGraphIssueSeverity::Warning;
            if (N.Stage > Cfg.Stages) R.Issues.Add(W);
        }
    }
    return R;
}

FSkillModifyConfig FNodeContentLowering::ReadModifyConfig(const FSpellGraph& Graph, const FSpellGraphContents& Contents)
{
    FSkillModifyConfig Cfg;
    const int32 ModId = Graph.FindModify(Graph.EntryNodeId);
    const FNodeContent* C = ModId != INDEX_NONE ? Contents.Find(ModId) : nullptr;
    if (!C) { SC_EXIT(SpellExit, "FNodeContentLowering::ReadModifyConfig", "C"); return Cfg; }
    for (const FModifierEntry& M : C->ModifyMods)
    {
        FName LegacyId; FString Err;
        if (!ResolveModifier(M, LegacyId, Err)) { SC_EXIT(SpellExit, "FNodeContentLowering::ReadModifyConfig", "ResolveModifier_M_LegacyId_Err"); continue; }
        const FEngraveData* Tpl = FTotemLibrary::FindEngraving(LegacyId);
        if (!Tpl) { SC_EXIT(SpellExit, "FNodeContentLowering::ReadModifyConfig", "Tpl"); continue; }
        FEngraveData Copy = *Tpl;
        Copy.Points = FMath::RoundToInt(M.Points);
        Copy.Params = M.Params;
        const int32 Value = FMath::FloorToInt(Copy.CalculateEffect() + 0.0001f);
        const FString S = LegacyId.ToString();
        if (S == TEXT("blue_multi"))
        {
            Cfg.Stages = FMath::Max(1, Value);   // 點數＝段數
            if (const FEngraveParamSet* PS = FEngraveParams::Find(LegacyId))
                Cfg.StageWindowSec = FTotemLibrary::OptionValueOf(FTotemLibrary::StageWindows(), FEngraveParams::GetMenu(*PS, M.Params, TEXT("window")), 0.f);
        }
        else if (S == TEXT("blue_chargeable"))    Cfg.MaxCharges   = FMath::Max(1, Value);   // 點數＝次數上限
        else if (S == TEXT("blue_no_interrupt"))  Cfg.bNoInterrupt = true;
        else if (S == TEXT("blue_quick_cancel"))  Cfg.bQuickCancel = true;
        else if (S.StartsWith(TEXT("blue_declare_window")))
            Cfg.DeclareWindowSec = FMath::Clamp(Copy.CalculateEffect(), 0.05f, 3.f);   // 縮短：0.5−0.05×點；拉長：0.5＋0.1×點
        else if (S == TEXT("blue_toggle"))
        {
            Cfg.bToggle = true;
            if (const FEngraveParamSet* PS = FEngraveParams::Find(LegacyId)) Cfg.bToggleDefaultOn = (FEngraveParams::GetMenu(*PS, M.Params, TEXT("default")) == TEXT("on"));
        }
    }
    return Cfg;
}

static FLowerResult Merge(FContentLowerResult& CR, FLowerResult Lowered)
{
    for (const FGraphIssue& I : CR.Issues) Lowered.Issues.Insert(I, 0);
    return Lowered;
}

bool FNodeContentLowering::LowerEntryGuard(const FSpellGraph& Graph, const FSpellGraphContents& Contents, FCondExpr& OutExpr)
{
    const FContentLowerResult CR = ToPayloads(Graph, Contents);
    if (!CR.Ok()) { SC_EXIT(SpellExit, "FNodeContentLowering::LowerEntryGuard", "CR_Ok"); return false; }
    return FSpellGraphLowering::LowerGuard(Graph, CR.Payloads, Graph.EntryNodeId, OutExpr);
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
                SC_EXIT(SpellExit, "FNodeContentLowering::LowerEntry", "ResolveModifier_M_LegacyId_Err");
                continue;
            }
            FEngravingBlockArgs EA;
            if (!MakeEngravingArgs(M, LegacyId, EA, Err))
            {
                Lowered.Issues.Add(ContentIssue(Graph.EntryNodeId, FString::Printf(TEXT("全域刻印：%s"), *Err)));
                SC_EXIT(SpellExit, "FNodeContentLowering::LowerEntry", "MakeEngravingArgs_M_LegacyId_EA_Err");
                continue;
            }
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
