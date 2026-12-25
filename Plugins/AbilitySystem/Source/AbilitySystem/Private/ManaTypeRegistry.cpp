#include "ManaTypeRegistry.h"

FManaTypeRegistry& FManaTypeRegistry::Get()
{
    static FManaTypeRegistry Instance;
    return Instance;
}

FManaTypeRegistry::FManaTypeRegistry()
{
    // 技能核心不內建任何 MP 類型：內容（名稱、根源分類）屬於遊戲世界觀，
    // 由遊戲端在模組啟動時呼叫 Register() 註冊（本專案見 SkillCreatorRuntime 的 SkillCreatorSkillContent.cpp）。
}

void FManaTypeRegistry::Register(FManaType Type)
{
    All.Add(Type.Key, MoveTemp(Type));
}

const FManaType* FManaTypeRegistry::Find(FName Key) const
{
    return All.Find(Key);
}

bool FManaTypeRegistry::AreSameRoot(FName KeyA, FName KeyB) const
{
    const FManaType* A = All.Find(KeyA);
    const FManaType* B = All.Find(KeyB);
    return A && B && A->RootGroup == B->RootGroup;
}

TArray<const FManaType*> FManaTypeRegistry::GetSortedForHud() const
{
    TArray<const FManaType*> Result;
    for (const auto& Pair : All)
        Result.Add(&Pair.Value);
    Result.Sort([](const FManaType& A, const FManaType& B){ return A.SortOrder < B.SortOrder; });
    return Result;
}
