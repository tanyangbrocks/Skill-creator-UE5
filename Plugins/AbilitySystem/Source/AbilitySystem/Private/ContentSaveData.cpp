#include "ContentSaveData.h"
#include "DiagLog.h"

namespace
{
    bool CsFail(FString* OutError, const FString& Msg)
    {
        if (OutError) *OutError = Msg;
        return false;
    }

    FEngraveExprSave CsSaveExpr(const FEngraveExpr& E)
    {
        FEngraveExprSave S;
        S.Root = E.Root;
        for (const FEngraveInst& I : E.Nodes)
        {
            FEngraveInstSave IS;
            IS.DefId = I.DefId;
            for (const TPair<FName, FEngraveFill>& KV : I.Fills)
            {
                FEngraveFillSave F;
                F.Slot       = KV.Key;
                F.bHasNumber = KV.Value.bHasNumber;
                F.Number     = KV.Value.Number;
                F.Text       = KV.Value.Text;
                F.Child      = KV.Value.Child;
                IS.Fills.Add(F);
            }
            // TMap 走訪順序不保證穩定；排序後同一棵樹永遠存出相同內容
            IS.Fills.Sort([](const FEngraveFillSave& A, const FEngraveFillSave& B)
            { return A.Slot.ToString() < B.Slot.ToString(); });
            S.Nodes.Add(IS);
        }
        return S;
    }

    bool CsLoadExpr(const FEngraveExprSave& S, FEngraveExpr& Out, const FString& Where, FString* OutError)
    {
        FEngraveExpr E;
        E.Root = S.Root;
        for (int32 i = 0; i < S.Nodes.Num(); ++i)
        {
            FEngraveInst I;
            I.DefId = S.Nodes[i].DefId;
            for (const FEngraveFillSave& F : S.Nodes[i].Fills)
            {
                if (I.Fills.Contains(F.Slot))
                    { SC_EXIT(SpellExit, "檔案", "I_Fills_Contains_F_Slot"); return CsFail(OutError, FString::Printf(TEXT("%s：第 %d 個刻印的插槽「%s」重複"), *Where, i, *F.Slot.ToString())); }
                FEngraveFill Fill;
                Fill.bHasNumber = F.bHasNumber;
                Fill.Number     = F.Number;
                Fill.Text       = F.Text;
                Fill.Child      = F.Child;
                I.Fills.Add(F.Slot, Fill);
            }
            E.Nodes.Add(MoveTemp(I));
        }
        Out = MoveTemp(E);
        return true;
    }

    TArray<FModifierSave> CsSaveMods(const TArray<FModifierEntry>& In)
    {
        TArray<FModifierSave> Out;
        for (const FModifierEntry& M : In)
        {
            FModifierSave S; S.Id = M.Id; S.Option = M.Option; S.Points = M.Points; S.Text = M.Text; S.Params = M.Params;
            Out.Add(S);
        }
        return Out;
    }

    TArray<FModifierEntry> CsLoadMods(const TArray<FModifierSave>& In)
    {
        TArray<FModifierEntry> Out;
        for (const FModifierSave& S : In)
        {
            FModifierEntry M; M.Id = S.Id; M.Option = S.Option; M.Points = S.Points; M.Text = S.Text; M.Params = S.Params;
            Out.Add(M);
        }
        return Out;
    }
}

FNodeContentSaveData FNodeContentSaveData::FromContents(const FSpellGraphContents& Contents)
{
    FNodeContentSaveData D;
    TArray<int32> Ids;
    Contents.GetKeys(Ids);
    Ids.Sort();   // 依節點 Id 排序，輸出穩定
    for (const int32 Id : Ids)
    {
        const FNodeContent& C = Contents.FindChecked(Id);
        FNodeContentSave S;
        S.NodeId     = Id;
        S.Cond       = CsSaveExpr(C.Cond);
        S.Count      = CsSaveExpr(C.Count);
        S.Radius     = CsSaveExpr(C.Radius);
        S.QueryVar   = C.QueryVar;
        S.MpCost     = C.MpCost;
        S.GlobalMods = CsSaveMods(C.GlobalMods);
        S.ModifyMods = CsSaveMods(C.ModifyMods);
        for (const FActionEntry& A : C.Actions)
        {
            FActionSave AS;
            AS.Expr           = CsSaveExpr(A.Expr);
            AS.LegacyActionId = A.LegacyActionId;
            AS.DefineName = A.DefineName;
            AS.MergedId       = A.MergedId;
            AS.Option         = A.Option;
            AS.ManaTypeKey    = A.ManaTypeKey;
            AS.Mods           = CsSaveMods(A.Mods);
            S.Actions.Add(AS);
        }
        D.Contents.Add(S);
    }
    return D;
}

bool FNodeContentSaveData::ToContents(const FNodeContentSaveData& Data, FSpellGraphContents& OutContents, FString* OutError)
{
    if (Data.FormatVersion < 1)
        { SC_EXIT(SpellExit, "FNodeContentSaveData::ToContents", "Data_FormatVersion_1"); return CsFail(OutError, FString::Printf(TEXT("刻印內容存檔版本 %d 不合法"), Data.FormatVersion)); }
    if (Data.FormatVersion > CurrentFormatVersion)
        { SC_EXIT(SpellExit, "FNodeContentSaveData::ToContents", "Data_FormatVersion_CurrentFormatVersion"); return CsFail(OutError, FString::Printf(TEXT("刻印內容存檔版本 %d 比目前支援的 %d 新，請更新遊戲"), Data.FormatVersion, CurrentFormatVersion)); }

    FSpellGraphContents Result;
    for (const FNodeContentSave& S : Data.Contents)
    {
        if (S.NodeId <= 0)
            { SC_EXIT(SpellExit, "FNodeContentSaveData::ToContents", "S_NodeId_0"); return CsFail(OutError, FString::Printf(TEXT("內容的節點 Id %d 不合法（必須為正數）"), S.NodeId)); }
        if (Result.Contains(S.NodeId))
            { SC_EXIT(SpellExit, "FNodeContentSaveData::ToContents", "Result_Contains_S_NodeId"); return CsFail(OutError, FString::Printf(TEXT("節點 %d 的內容重複"), S.NodeId)); }

        const FString Node = FString::Printf(TEXT("節點 %d"), S.NodeId);
        FNodeContent C;
        if (!CsLoadExpr(S.Cond,   C.Cond,   Node + TEXT("條件"),     OutError)) { SC_EXIT(SpellExit, "FNodeContentSaveData::ToContents", "CsLoadExpr_S_Cond_C_Cond_Node_TEXT_OutError"); return false; }
        if (!CsLoadExpr(S.Count,  C.Count,  Node + TEXT("重複次數"), OutError)) { SC_EXIT(SpellExit, "FNodeContentSaveData::ToContents", "CsLoadExpr_S_Count_C_Count_Node_TEXT_OutError"); return false; }
        if (!CsLoadExpr(S.Radius, C.Radius, Node + TEXT("查詢半徑"), OutError)) { SC_EXIT(SpellExit, "FNodeContentSaveData::ToContents", "CsLoadExpr_S_Radius_C_Radius_Node_TEXT_OutError"); return false; }
        C.QueryVar   = S.QueryVar;
        C.MpCost     = S.MpCost;
        C.GlobalMods = CsLoadMods(S.GlobalMods);
        C.ModifyMods = CsLoadMods(S.ModifyMods);
        for (int32 a = 0; a < S.Actions.Num(); ++a)
        {
            const FActionSave& AS = S.Actions[a];
            FActionEntry A;
            if (!CsLoadExpr(AS.Expr, A.Expr, FString::Printf(TEXT("%s第 %d 個動作"), *Node, a + 1), OutError)) { SC_EXIT(SpellExit, "FNodeContentSaveData::ToContents", "CsLoadExpr_AS_Expr_A_Expr_FString_Printf_TEXT_s_d_Node_a"); return false; }
            A.LegacyActionId = AS.LegacyActionId;
            A.DefineName = AS.DefineName;
            A.MergedId       = AS.MergedId;
            A.Option         = AS.Option;
            A.ManaTypeKey    = AS.ManaTypeKey;
            A.Mods           = CsLoadMods(AS.Mods);
            C.Actions.Add(MoveTemp(A));
        }
        Result.Add(S.NodeId, MoveTemp(C));
    }
    OutContents = MoveTemp(Result);
    return true;
}

FSpellGraphDocSaveData FSpellGraphDocSaveData::FromParts(const FSpellGraph& Graph, const FSpellGraphContents& Contents)
{
    FSpellGraphDocSaveData D;
    D.Graph    = FSpellGraphSaveData::FromGraph(Graph);
    D.Contents = FNodeContentSaveData::FromContents(Contents);
    return D;
}

bool FSpellGraphDocSaveData::ToParts(const FSpellGraphDocSaveData& Doc, FSpellGraph& OutGraph, FSpellGraphContents& OutContents,
                                     FString* OutError, TArray<FString>* OutWarnings)
{
    if (Doc.FormatVersion < 1)
        { SC_EXIT(SpellExit, "FSpellGraphDocSaveData::ToParts", "Doc_FormatVersion_1"); return CsFail(OutError, FString::Printf(TEXT("技能文件版本 %d 不合法"), Doc.FormatVersion)); }
    if (Doc.FormatVersion > CurrentFormatVersion)
        { SC_EXIT(SpellExit, "FSpellGraphDocSaveData::ToParts", "Doc_FormatVersion_CurrentFormatVersion"); return CsFail(OutError, FString::Printf(TEXT("技能文件版本 %d 比目前支援的 %d 新，請更新遊戲"), Doc.FormatVersion, CurrentFormatVersion)); }

    FSpellGraph G;
    if (!FSpellGraphSaveData::ToGraph(Doc.Graph, G, OutError)) { SC_EXIT(SpellExit, "FSpellGraphDocSaveData::ToParts", "FSpellGraphSaveData_ToGraph_Doc_Graph_G_OutError"); return false; }
    FSpellGraphContents C;
    if (!FNodeContentSaveData::ToContents(Doc.Contents, C, OutError)) { SC_EXIT(SpellExit, "FSpellGraphDocSaveData::ToParts", "FNodeContentSaveData_ToContents_Doc_Contents_C_OutError"); return false; }

    // 內容指向不存在的節點：略過（無害），但要讓呼叫端知道
    TArray<int32> Ids;
    C.GetKeys(Ids);
    Ids.Sort();
    for (const int32 Id : Ids)
        if (!G.Find(Id))
        {
            if (OutWarnings) OutWarnings->Add(FString::Printf(TEXT("節點 %d 不存在，已略過它的刻印內容"), Id));
            C.Remove(Id);
        }
    OutGraph    = MoveTemp(G);
    OutContents = MoveTemp(C);
    return true;
}
