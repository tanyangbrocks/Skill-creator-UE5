#pragma once
#include "CoreMinimal.h"
#include "ItemId.h"
#include "RecipeRegistry.generated.h"

// 加工配方需要的合成臺（位元遮罩；附近有對應的臺才能做）。2026-12-25：加熔爐、鐵砧（docs/設定-地形材質與物品.md §八）
namespace RecipeStation
{
    constexpr uint8 None = 0, Workbench = 1, Furnace = 2, Anvil = 4;
}

// 加工配方（docs/plan-item-crafting-system.md §八）
USTRUCT(BlueprintType)
struct FRecipeInput
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) EItemId ItemId = EItemId::None;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32   Count  = 1;
};

USTRUCT(BlueprintType)
struct FRecipeEntry
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) EItemId Output      = EItemId::None;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32   OutputCount = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FRecipeInput> Inputs;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool    bRequiresWorkbench = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) uint8   Stations = 0;   // RecipeStation 位元遮罩；0＝徒手可做
};

// 對應 Godot 模式：靜態登錄表，仿 FItemRegistry::Init（function-local static，首次呼叫初始化）
struct SKILLCREATORCORE_API FRecipeRegistry
{
    static const TArray<FRecipeEntry>& GetAll();
private:
    static void Init(TArray<FRecipeEntry>& Out);
};
