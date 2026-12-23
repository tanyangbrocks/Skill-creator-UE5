#pragma once
#include "CoreMinimal.h"
#include "SpellGroup.h"
#include "ContentSaveData.h"

// 舊技能搬進新欄位（FSpellSaveSystem::FillGraphDocs）的結果
struct FGraphDocFillReport
{
    int32 Total      = 0;   // 檢查了幾個技能
    int32 Filled     = 0;   // 成功遷移並寫進 GraphDocJson
    int32 AlreadyHad = 0;   // 本來就有 GraphDocJson，沒動
    int32 NoBlocks   = 0;   // 沒有積木樹（空技能），沒動
    int32 Skipped    = 0;   // 遷移不完整或能力點對不上，保留舊技能、欄位維持空
    TArray<FString> Lines;  // 逐技能的說明（被略過的附原因）
};

// FSpellGroup ↔ JSON 字串序列化（W-6 SpellSaveSystem）。
// 對應 Godot AbilitySystem/SaveSystem.cs：SaveGroupToString / LoadGroupFromString。
// 注意：FSpellArray.ContainerEffect（TSharedPtr，非 UPROPERTY）暫不序列化（deferred 至 M-9）。
struct SKILLCREATORRUNTIME_API FSpellSaveSystem
{
    // FSpellGroup 全組序列化為 JSON 字串，供存入 FCharacterSaveData.SpellGroupJson
    static FString SaveGroupToString(const FSpellGroup& Group);

    // JSON 字串還原 FSpellGroup；失敗時回傳 false，OutGroup 保持不變
    static bool LoadGroupFromString(const FString& Json, FSpellGroup& OutGroup);

    // 把整組裡「還是舊模型」的技能逐一遷移到新模型，結果寫進 FSpellArray::GraphDocJson。
    //  - 只加不改：舊的插槽、積木樹、全域刻印完全保留，行為不變（新欄位目前沒有人讀）。
    //  - 只有遷移完整（沒有尚未支援的內容）且能力點前後相同時才寫入；否則欄位維持空，原因寫進報告。
    //  - 已經有 GraphDocJson 的技能不重做。可重複呼叫。
    // 呼叫端要自己決定何時呼叫、要不要存檔（這裡不落檔）。
    static FGraphDocFillReport FillGraphDocs(FSpellGroup& Group);

    // 一份技能的節點圖文件（節點圖＋刻印內容，P2d）↔ JSON 字串。
    // 這一步只做字串轉換；還沒接進 FSpellArray／SpellGroupJson（接線是下一步）。
    static FString SaveGraphDocToString(const FSpellGraphDocSaveData& Doc);
    // 失敗（空字串、JSON 壞掉）時回傳 false，OutDoc 保持不變；格式版本與內容問題交給 FSpellGraphDocSaveData::ToParts 檢查
    static bool LoadGraphDocFromString(const FString& Json, FSpellGraphDocSaveData& OutDoc);
};
