#pragma once
#include "CoreMinimal.h"
#include "ManaType.h"

// 所有 MP 類型的靜態登記表（對應 Godot ManaTypeRegistry.cs）
// 只提供「登錄表」機制；MP 類型的內容由遊戲端註冊。
// 本專案：W-6A 18 種基礎類型（三大根源各 6）由 SkillCreatorRuntime 啟動時註冊；
// W-13 複合類型（53 種）同樣呼叫 Register() 追加，不需改動此類。
class ABILITYSYSTEM_API FManaTypeRegistry
{
public:
    // 取得單例（內容為空，需先由遊戲端註冊）
    static FManaTypeRegistry& Get();

    // 依 key 查詢（找不到回傳 nullptr）
    const FManaType* Find(FName Key) const;

    // 依 SortOrder 排序，供 HUD 顯示用
    TArray<const FManaType*> GetSortedForHud() const;

    // W-13 追加複合類型時使用
    void Register(FManaType Type);

    // 同根源判斷
    bool AreSameRoot(FName KeyA, FName KeyB) const;

    const TMap<FName, FManaType>& GetAll() const { return All; }

private:
    FManaTypeRegistry();   // 空登錄表；內容由遊戲端 Register()

    TMap<FName, FManaType> All;
};
