#include "APlacedFixtureActor.h"
#include "DiagLog.h"
#include "RecipeRegistry.h"
#include "UInventoryComponent.h"
#include "ItemId.h"
#include "ItemRegistry.h"
#include "ASkillCreatorCharacter.h"
#include "ASkillCreatorHUD.h"
#include "UCraftingStationSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
#include "WorldScale.h"

APlacedFixtureActor::APlacedFixtureActor()
{
    // MeshComp 由 AWorldUnit 基底建立；此處只設定 Fixture 特有的碰撞與外觀
    MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    MeshComp->SetCollisionObjectType(ECC_WorldStatic);
    MeshComp->SetCastShadow(true);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (CubeFinder.Succeeded())
    {
        MeshComp->SetStaticMesh(CubeFinder.Object);
        // 1 遊戲單位見方（GrainCurrent × TileSizeCm = 100cm）
        const float S = static_cast<float>(WorldScale::GrainCurrent) * WorldScale::TileSizeCm / 100.f;
        MeshComp->SetWorldScale3D(FVector(S));
    }

    InventoryComp = CreateDefaultSubobject<UInventoryComponent>(TEXT("InventoryComp"));
}

// ── 各造型（generate_scenery.py → import_scenery.py 匯入到 /Game/Placed）；
//    載入失敗時保持基底的 Cube 備援。網格以 1 格見方製作、中心為樞紐，縮放沿用基底設定。
#define FIXTURE_CTOR(Cls, Path) \
Cls::Cls() \
{ \
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Finder(TEXT(Path)); \
    if (Finder.Succeeded()) MeshComp->SetStaticMesh(Finder.Object); \
}
FIXTURE_CTOR(AChestActor,     "/Game/Placed/SM_Chest.SM_Chest")
FIXTURE_CTOR(AWorkbenchActor, "/Game/Placed/SM_Workbench.SM_Workbench")
FIXTURE_CTOR(AFurnaceActor,   "/Game/Placed/SM_Furnace.SM_Furnace")
FIXTURE_CTOR(AAnvilActor,     "/Game/Placed/SM_Anvil.SM_Anvil")
#undef FIXTURE_CTOR

void APlacedFixtureActor::Interact_Implementation(ASkillCreatorCharacter* /*Player*/)
{
    // base 預設無動作，子類覆寫
}

FText APlacedFixtureActor::GetInteractPrompt_Implementation() const
{
    return FText::GetEmpty();
}

void AChestActor::BeginPlay()
{
    Super::BeginPlay();
    if (UCraftingStationSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<UCraftingStationSubsystem>() : nullptr)
        Sub->RegisterChest(this);
}

void AChestActor::EndPlay(EEndPlayReason::Type Reason)
{
    if (UCraftingStationSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<UCraftingStationSubsystem>() : nullptr)
        Sub->UnregisterChest(this);
    Super::EndPlay(Reason);
}

void AChestActor::Interact_Implementation(ASkillCreatorCharacter* Player)
{
    // 開啟雙欄 UI（玩家背包+寶箱背包並排）——物品系統 5（UChestWidget）實際接上
    OpenChestUI(Player);
}

FText AChestActor::GetInteractPrompt_Implementation() const
{
    return INVTEXT("按右鍵開啟寶箱");
}

void AChestActor::OpenChestUI(ASkillCreatorCharacter* Player)
{
    if (!Player) { SC_EXIT(RuntimeExit, "AChestActor::OpenChestUI", "Player"); return; }
    APlayerController* PC = Cast<APlayerController>(Player->GetController());
    if (ASkillCreatorHUD* HUD = PC ? Cast<ASkillCreatorHUD>(PC->GetHUD()) : nullptr)
        HUD->OpenChest(this);
}

void AWorkbenchActor::BeginPlay()
{
    Super::BeginPlay();
    RegisterWorkbench();
}

void AWorkbenchActor::EndPlay(EEndPlayReason::Type Reason)
{
    UnregisterWorkbench();
    Super::EndPlay(Reason);
}

void AWorkbenchActor::RegisterWorkbench()
{
    if (UCraftingStationSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<UCraftingStationSubsystem>() : nullptr)
        Sub->RegisterWorkbench(this);
}

void AWorkbenchActor::UnregisterWorkbench()
{
    if (UCraftingStationSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<UCraftingStationSubsystem>() : nullptr)
        Sub->UnregisterWorkbench(this);
}

uint8 AWorkbenchActor::GetStationBit() const { return RecipeStation::Workbench; }
uint8 AFurnaceActor::GetStationBit() const    { return RecipeStation::Furnace; }
uint8 AAnvilActor::GetStationBit() const      { return RecipeStation::Anvil; }

void AWorkbenchActor::Interact_Implementation(ASkillCreatorCharacter* /*Player*/)
{
    // 規格沒說「對工作臺按右鍵」要做什麼特別的事——工作臺的作用是「附近有工作臺」
    // 的被動判定（UCraftingStationSubsystem），不是互動開菜單，故留空。
}

FText AWorkbenchActor::GetInteractPrompt_Implementation() const
{
    return FText::GetEmpty();
}

ABedActor::ABedActor()
{
    // 專屬造型尚未製作（素材記錄表標「佔位」）：沿用基底的 Cube，壓扁成床的形狀（約 2 格長、1 格寬、0.5 格高）
    const float U = WorldScale::Units(1.f) * WorldScale::TileSizeCm / 100.f;
    MeshComp->SetWorldScale3D(FVector(U * 2.f, U, U * 0.5f));
}

void ABedActor::Interact_Implementation(ASkillCreatorCharacter* Player)
{
    if (!Player) { SC_EXIT(RuntimeExit, "ABedActor::Interact_Implementation", "Player"); return; }
    Player->SetBedSpawn(AnchorTile);       // 對床按一下右鍵就設定重生點，不用等晚上
    Player->TryStartSleep(this, /*bSilentIfDay=*/true);   // 夜晚且附近沒有敵人才會真的睡；白天只設重生點
}

FText ABedActor::GetInteractPrompt_Implementation() const
{
    return FText::FromString(TEXT("右鍵：設為重生點（夜晚會睡覺）"));
}

void FItemRegistryPlaceableActors::RegisterAll()
{
    FItemRegistry::SetPlaceAsActor(EItemId::PlaceableWoodChest,     AChestActor::StaticClass());
    FItemRegistry::SetPlaceAsActor(EItemId::PlaceableWoodWorkbench, AWorkbenchActor::StaticClass());
    FItemRegistry::SetPlaceAsActor(EItemId::PlaceableFurnace,       AFurnaceActor::StaticClass());
    FItemRegistry::SetPlaceAsActor(EItemId::PlaceableAnvil,         AAnvilActor::StaticClass());
    FItemRegistry::SetPlaceAsActor(EItemId::PlaceableBed,           ABedActor::StaticClass());
}
