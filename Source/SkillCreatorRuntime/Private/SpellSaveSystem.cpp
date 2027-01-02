#include "SpellSaveSystem.h"
#include "FBlockNodeSaveData.h"
#include "JsonObjectConverter.h"
#include "ManaTypeRegistry.h"
#include "SpellMigrator.h"
#include "DiagLog.h"

// 將一個 FSpellArray 的 Blocks（執行期 AST）寫入 BlocksJson（UPROPERTY，FJsonObjectConverter 可序列化）
static void PopulateBlocksJson(FSpellArray& S)
{
    if (!S.Blocks || S.Blocks->IsEmpty())
    {
        S.BlocksJson.Empty();
        SC_EXIT(SpellExit, "PopulateBlocksJson", "S_Blocks_S_Blocks_IsEmpty");
        return;
    }

    const FBlockTreeSaveData Tree = FBlockTreeSaveData::FromBlocks(*S.Blocks);
    FJsonObjectConverter::UStructToJsonObjectString(Tree, S.BlocksJson, 0, 0, 0, nullptr, true);
}

// 將 BlocksJson 還原為 Blocks（執行期 AST），供 SpellCompiler 編譯
static void RestoreBlocksFromJson(FSpellArray& S)
{
    if (S.BlocksJson.IsEmpty()) { SC_DECISION_CHANGE(SpellExit, "RestoreBlocksFromJson", false, "S_BlocksJson_IsEmpty", TEXT("")); return; }

    FBlockTreeSaveData Tree;
    if (!FJsonObjectConverter::JsonObjectStringToUStruct(S.BlocksJson, &Tree, 0, 0)) { SC_DECISION_CHANGE(SpellExit, "RestoreBlocksFromJson", false, "FJsonObjectConverter_JsonObjectStringToUStruct_S_BlocksJ", TEXT("")); return; }

    TArray<TUniquePtr<FBlockNode>> Blocks = FBlockTreeSaveData::ToBlocks(Tree);
    if (!Blocks.IsEmpty())
        S.SetBlocks(MoveTemp(Blocks));
}

// 清除未知 ManaTypeKey（對應 Godot SaveSystem.cs:282-287：還原時若 ManaTypeRegistry.Get()
// 找不到對應 key，清空並警告，避免已移除/拼錯的 MP 類型 key 無聲流入遊戲邏輯）
// 2026-06-20 Round3 D-11 修正：原本完全沒有此防禦邏輯。
static void ValidateManaTypeKeys(FSpellArray& S)
{
    for (FSpellSlot& Slot : S.Slots)
    {
        if (Slot.ManaTypeKey.IsNone()) { SC_EXIT(SpellExit, "ValidateManaTypeKeys", "Slot_ManaTypeKey_IsNone"); continue; }
        if (!FManaTypeRegistry::Get().Find(Slot.ManaTypeKey))
        {
            SC_DIAG(SpellSaveSystem, Warn, TEXT("未知 ManaTypeKey '%s'，已清除"),
                   *Slot.ManaTypeKey.ToString());
            Slot.ManaTypeKey = NAME_None;
        }
    }
}

static void ForEachSpellArray(FSpellGroup& Group, TFunctionRef<void(FSpellArray&)> Fn)
{
    for (FSpellLoadout& L : Group.Groups)
    {
        for (FSpellArray& S : L.Slots)        Fn(S);
        for (FSpellArray& S : L.PassiveSpells) Fn(S);
    }
}

FString FSpellSaveSystem::SaveGroupToString(const FSpellGroup& Group)
{
    FSpellGroup Mutable = Group; // 複製後填入 BlocksJson，不動原資料
    ForEachSpellArray(Mutable, &PopulateBlocksJson);

    FString Out;
    FJsonObjectConverter::UStructToJsonObjectString(Mutable, Out, 0, 0, 0, nullptr, true);
    return Out;
}

FGraphDocFillReport FSpellSaveSystem::FillGraphDocs(FSpellGroup& Group)
{
    FGraphDocFillReport Rep;
    ForEachSpellArray(Group, [&Rep](FSpellArray& S)
    {
        ++Rep.Total;
        const FString Name = S.Name.IsEmpty() ? TEXT("（未命名）") : S.Name;
        if (S.HasGraphDoc()) { SC_EXIT(SpellExit, "FSpellSaveSystem::FillGraphDocs", "S_HasGraphDoc"); ++Rep.AlreadyHad; return; }
        if (!S.Blocks || S.Blocks->IsEmpty()) { SC_EXIT(SpellExit, "FSpellSaveSystem::FillGraphDocs", "S_Blocks_S_Blocks_IsEmpty"); ++Rep.NoBlocks; return; }

        const FMigrationResult R = FSpellMigrator::Migrate(S);
        if (!R.bComplete || !R.PointsMatch())
        {
            ++Rep.Skipped;
            Rep.Lines.Add(FString::Printf(TEXT("略過「%s」：%s"), *Name,
                !R.bComplete ? TEXT("有內容尚無法遷移，保留舊技能") : TEXT("遷移前後能力點對不上，保留舊技能")));
            Rep.Lines.Add(FSpellMigrator::FormatReport(Name, R));
            SC_EXIT(SpellExit, "FSpellSaveSystem::FillGraphDocs", "R_bComplete_R_PointsMatch");
            return;
        }
        S.GraphDocJson = SaveGraphDocToString(FSpellGraphDocSaveData::FromParts(R.Graph, R.Contents));
        ++Rep.Filled;
        if (R.CountNotes(EMigrationNoteKind::Dropped) > 0 || R.CountNotes(EMigrationNoteKind::Warning) > 0)
            Rep.Lines.Add(FSpellMigrator::FormatReport(Name, R));   // 有依計畫丟棄的內容或警告：附報告
    });
    return Rep;
}

FString FSpellSaveSystem::SaveGraphDocToString(const FSpellGraphDocSaveData& Doc)
{
    FString Out;
    FJsonObjectConverter::UStructToJsonObjectString(Doc, Out, 0, 0, 0, nullptr, true);
    return Out;
}

bool FSpellSaveSystem::LoadGraphDocFromString(const FString& Json, FSpellGraphDocSaveData& OutDoc)
{
    if (Json.IsEmpty()) { SC_DECISION_CHANGE(SpellExit, "FSpellSaveSystem::LoadGraphDocFromString", false, "Json_IsEmpty", TEXT("")); return false; }
    FSpellGraphDocSaveData Parsed;
    if (!FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Parsed, 0, 0)) { SC_DECISION_CHANGE(SpellExit, "FSpellSaveSystem::LoadGraphDocFromString", false, "FJsonObjectConverter_JsonObjectStringToUStruct_Json_Pars", TEXT("")); return false; }
    OutDoc = MoveTemp(Parsed);
    return true;
}

bool FSpellSaveSystem::LoadGroupFromString(const FString& Json, FSpellGroup& OutGroup)
{
    if (Json.IsEmpty()) { SC_DECISION_CHANGE(SpellExit, "FSpellSaveSystem::LoadGroupFromString", false, "Json_IsEmpty", TEXT("")); return false; }

    FSpellGroup Parsed;
    if (!FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Parsed, 0, 0))
        { SC_EXIT(SpellExit, "FSpellSaveSystem::LoadGroupFromString", "FJsonObjectConverter_JsonObjectStringToUStruct_Json_Pars"); return false; }

    ForEachSpellArray(Parsed, &RestoreBlocksFromJson);
    ForEachSpellArray(Parsed, &ValidateManaTypeKeys);

    OutGroup = MoveTemp(Parsed);
    return true;
}
