#include "SpellGraphSaveData.h"
#include "DiagLog.h"

namespace
{
    bool Fail(FString* OutError, const FString& Msg)
    {
        if (OutError) *OutError = Msg;
        return false;
    }
}

FSpellGraphSaveData FSpellGraphSaveData::FromGraph(const FSpellGraph& Graph)
{
    FSpellGraphSaveData D;
    D.FormOrdinal     = (uint8)Graph.Form;
    D.EntryNodeId     = Graph.EntryNodeId;
    D.NextNodeId      = Graph.NextNodeId;
    D.MaxEnergyTotems = Graph.MaxEnergyTotems;

    for (const FGraphNode& N : Graph.Nodes)
    {
        FGraphNodeSave S;
        S.Id                = N.Id;
        S.KindOrdinal       = (uint8)N.Kind;
        S.ManaTypes         = N.ManaTypes;
        S.Name              = N.Name;
        S.Stage             = N.Stage;
        S.StructureOrdinal  = (uint8)N.Structure;
        S.IfTriggerOrdinal  = (uint8)N.IfTrigger;
        S.RepeatModeOrdinal = (uint8)N.RepeatMode;
        S.RepeatCount       = N.RepeatCount;
        S.BranchModeOrdinal = (uint8)N.BranchMode;
        S.BranchArms        = N.BranchArms;
        for (const TPair<FName, int32>& P : N.Ports)
        {
            FGraphLinkSave L;
            L.Port  = P.Key;
            L.Child = P.Value;
            S.Links.Add(L);
        }
        // 依埠名排序：TMap 的走訪順序不保證穩定，排序後同一張圖永遠存出相同內容
        S.Links.Sort([](const FGraphLinkSave& A, const FGraphLinkSave& B)
        { return A.Port.ToString() < B.Port.ToString(); });
        D.Nodes.Add(S);
    }
    return D;
}

bool FSpellGraphSaveData::ToGraph(const FSpellGraphSaveData& Data, FSpellGraph& OutGraph, FString* OutError)
{
    if (Data.FormatVersion < 1)
        { SC_EXIT(SpellExit, "FSpellGraphSaveData::ToGraph", "Data_FormatVersion_1"); return Fail(OutError, FString::Printf(TEXT("節點圖存檔版本 %d 不合法"), Data.FormatVersion)); }
    if (Data.FormatVersion > CurrentFormatVersion)
        return Fail(OutError, FString::Printf(TEXT("節點圖存檔版本 %d 比目前支援的 %d 新，請更新遊戲"),
                                              Data.FormatVersion, CurrentFormatVersion));
    if (Data.FormOrdinal > (uint8)ESpellForm::Passive)
        { SC_EXIT(SpellExit, "FSpellGraphSaveData::ToGraph", "Data_FormOrdinal_uint8_ESpellForm_Passive"); return Fail(OutError, FString::Printf(TEXT("未知的技能形態序號 %d"), (int32)Data.FormOrdinal)); }

    FSpellGraph G;
    G.Form            = (ESpellForm)Data.FormOrdinal;
    G.EntryNodeId     = Data.EntryNodeId;
    G.MaxEnergyTotems = Data.MaxEnergyTotems;

    TSet<int32> SeenIds;
    int32 MaxId = 0;
    for (const FGraphNodeSave& S : Data.Nodes)
    {
        if (S.Id <= 0)
            { SC_EXIT(SpellExit, "FSpellGraphSaveData::ToGraph", "S_Id_0"); return Fail(OutError, FString::Printf(TEXT("節點 Id %d 不合法（必須為正數）"), S.Id)); }
        if (SeenIds.Contains(S.Id))
            { SC_EXIT(SpellExit, "FSpellGraphSaveData::ToGraph", "SeenIds_Contains_S_Id"); return Fail(OutError, FString::Printf(TEXT("節點 Id %d 重複"), S.Id)); }
        SeenIds.Add(S.Id);
        if (S.KindOrdinal       > (uint8)EGraphNodeKind::Structure) { SC_EXIT(SpellExit, "FSpellGraphSaveData::ToGraph", "S_KindOrdinal_uint8_EGraphNodeKind_Structure"); return Fail(OutError, FString::Printf(TEXT("節點 %d：未知的圖騰種類序號 %d"), S.Id, (int32)S.KindOrdinal)); }
        if (S.StructureOrdinal  > (uint8)EStructureKind::Modify) { SC_EXIT(SpellExit, "FSpellGraphSaveData::ToGraph", "S_StructureOrdinal_uint8_EStructureKind_Modify"); return Fail(OutError, FString::Printf(TEXT("節點 %d：未知的結構種類序號 %d"), S.Id, (int32)S.StructureOrdinal)); }
        if (S.IfTriggerOrdinal  > (uint8)EIfTrigger::FirstTrue) { SC_EXIT(SpellExit, "FSpellGraphSaveData::ToGraph", "S_IfTriggerOrdinal_uint8_EIfTrigger_FirstTrue"); return Fail(OutError, FString::Printf(TEXT("節點 %d：未知的觸發方式序號 %d"), S.Id, (int32)S.IfTriggerOrdinal)); }
        if (S.RepeatModeOrdinal > (uint8)ERepeatMode::ForEachNearby) { SC_EXIT(SpellExit, "FSpellGraphSaveData::ToGraph", "S_RepeatModeOrdinal_uint8_ERepeatMode_ForEachNearby"); return Fail(OutError, FString::Printf(TEXT("節點 %d：未知的重複模式序號 %d"), S.Id, (int32)S.RepeatModeOrdinal)); }
        if (S.BranchModeOrdinal > (uint8)EBranchMode::OddEven) { SC_EXIT(SpellExit, "FSpellGraphSaveData::ToGraph", "S_BranchModeOrdinal_uint8_EBranchMode_OddEven"); return Fail(OutError, FString::Printf(TEXT("節點 %d：未知的分流模式序號 %d"), S.Id, (int32)S.BranchModeOrdinal)); }

        FGraphNode N;
        N.Id          = S.Id;
        N.Kind        = (EGraphNodeKind)S.KindOrdinal;
        N.ManaTypes   = S.ManaTypes;
        N.Name        = S.Name;
        N.Stage       = S.Stage;
        N.Structure   = (EStructureKind)S.StructureOrdinal;
        N.IfTrigger   = (EIfTrigger)S.IfTriggerOrdinal;
        N.RepeatMode  = (ERepeatMode)S.RepeatModeOrdinal;
        N.RepeatCount = S.RepeatCount;
        N.BranchMode  = (EBranchMode)S.BranchModeOrdinal;
        N.BranchArms  = S.BranchArms;
        for (const FGraphLinkSave& L : S.Links) N.Ports.Add(L.Port, L.Child);
        G.Nodes.Add(N);
        MaxId = FMath::Max(MaxId, S.Id);
    }
    // 下一個 Id 不可與既有節點重複；存檔值偏小（壞檔或手改）時往上修正
    G.NextNodeId = FMath::Max(Data.NextNodeId, MaxId + 1);
    OutGraph = MoveTemp(G);
    return true;
}
