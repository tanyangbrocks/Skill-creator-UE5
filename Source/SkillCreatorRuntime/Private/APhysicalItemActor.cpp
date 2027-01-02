#include "APhysicalItemActor.h"
#include "DiagLog.h"
#include "AVoxelWorldActor.h"
#include "MaterialRegistry.h"
#include "ItemRegistry.h"
#include "WorldScale.h"
#include "TileWorld3D.h"
#include "ICombatant.h"
#include "FCombatResolver.h"
#include "UCombatantRegistrySubsystem.h"
#include "ASkillCreatorCharacter.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UGameAssetRegistry.h"
#include "UObject/Class.h"

APhysicalItemActor::APhysicalItemActor()
{
    PrimaryActorTick.bCanEverTick = true;

    // PHYS-3: Chaos Physics 碰撞 + 模擬（取代舊 NoCollision + 手動 PhysicsTick）
    MeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    MeshComp->SetCollisionObjectType(ECC_PhysicsBody);
    MeshComp->SetCollisionResponseToAllChannels(ECR_Block);
    MeshComp->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    MeshComp->SetSimulatePhysics(true);
    MeshComp->SetLinearDamping(0.5f);
    MeshComp->SetAngularDamping(1.0f);
    RootComponent = MeshComp;

    // 撿取偵測用球形碰撞（Query Only，不做物理模擬）
    PickupSphere = CreateDefaultSubobject<USphereComponent>(TEXT("PickupSphere"));
    PickupSphere->SetupAttachment(RootComponent);
    PickupSphere->SetSphereRadius(WorldScale::GeCm(1.5f));   // 1.5 格（原 3 tile＝19 cm），與掉落物撿取半徑一致
    PickupSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    PickupSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
}

void APhysicalItemActor::BeginPlay()
{
    Super::BeginPlay();
    CachedVoxelWorld = AVoxelWorldActor::FindInWorld(GetWorld());
}

UStaticMesh* APhysicalItemActor::ResolveItemDisplayMesh(EItemId InItemId, bool& bOutNeedBasicShapeScale)
{
    // ── 展示 Mesh 三層 fallback（實體物品與掉落物共用，2026-12-27）──────────
    // 1. 素材登記表 → FItemData::MeshPath（明確設定，最優先）
    // 2. 慣例路徑 /Game/Items/SM_{EnumName}（generate_placeholders.py 產生，可被真實 FBX 覆蓋）
    // 3. Engine BasicShape（Cube/Cylinder/Sphere，依物品分類，確保絕對不空）
    const FItemData& Data = FItemRegistry::Get(InItemId);
    UStaticMesh* Mesh = nullptr;
    bOutNeedBasicShapeScale = false;

    // 先查素材登記表（docs/plan-asset-registry.md AR-E）；查不到才走 MeshPath、慣例路徑、基本形狀
    if (const UGameAssetRegistry* Reg = UGameAssetRegistry::Get())
    {
        if (const UEnum* E = StaticEnum<EItemId>())
        {
            const FString Name = E->GetNameStringByValue((int64)InItemId);
            if (!Name.IsEmpty() && Name != TEXT("None"))
                Mesh = Reg->ResolveItemMesh(FName(*Name));
        }
    }

    if (!Mesh && !Data.MeshPath.IsNull())
        Mesh = Cast<UStaticMesh>(Data.MeshPath.TryLoad());

    if (!Mesh)
    {
        if (const UEnum* E = StaticEnum<EItemId>())
        {
            const FString Name = E->GetNameStringByValue((int64)InItemId);
            if (!Name.IsEmpty() && Name != TEXT("None"))   // 公式產生的工具與裝備不在列舉裡，沒有慣例路徑，直接用基本形狀
            {
                const FString Path = FString::Printf(TEXT("/Game/Items/SM_%s.SM_%s"), *Name, *Name);
                Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
            }
        }
    }

    if (!Mesh)
    {
        // BasicShape 尺寸 100cm；縮到約 1.5 tile（9.4cm @Grain=16）使視覺比例合理
        const TCHAR* FallbackPath = TEXT("/Engine/BasicShapes/Cube.Cube");
        if (Data.bIsConsumable)
            FallbackPath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
        else if (Data.bIsWeapon || Data.bIsTool)
            FallbackPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");

        Mesh = LoadObject<UStaticMesh>(nullptr, FallbackPath);
        bOutNeedBasicShapeScale = (Mesh != nullptr);
    }
    return Mesh;
}

void APhysicalItemActor::Init(EItemId InItemId, int32 InCount, FVector InitialVelocityCms)
{
    ItemId = InItemId;
    Count  = InCount;

    bool bNeedBasicShapeScale = false;
    UStaticMesh* Mesh = ResolveItemDisplayMesh(InItemId, bNeedBasicShapeScale);

    // 縮放必須在 SetStaticMesh 前決定，確保 Init() 重複呼叫時不殘留舊縮放
    MeshComp->SetRelativeScale3D(bNeedBasicShapeScale
        ? FVector(6.25f * 1.5f / 100.f)   // 物品大小固定約 9.4 cm（原本隨 tile 大小變，Grain 6 時變成 25 cm）
        : FVector(1.f));

    if (Mesh)
        MeshComp->SetStaticMesh(Mesh);

    // PHYS-3: 初始速度由 Chaos 接管
    if (!InitialVelocityCms.IsZero())
        MeshComp->SetPhysicsLinearVelocity(InitialVelocityCms);
}

float APhysicalItemActor::GetMass() const
{
    return FItemRegistry::Get(ItemId).Mass;
}

FText APhysicalItemActor::GetPickupHintText() const
{
    const FText Name = FItemRegistry::Get(ItemId).DisplayName;
    return FText::Format(NSLOCTEXT("PhysicalItem", "PickupHint", "G 拿取 {0}"), Name);
}

void APhysicalItemActor::OnCarried(ASkillCreatorCharacter* InCarrier)
{
    bBeingCarried = true;
    Carrier       = InCarrier;
    // PHYS-3: 關閉 Chaos 模擬，物品跟隨角色手持位置
    MeshComp->SetSimulatePhysics(false);
    MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetActorEnableCollision(false);
}

void APhysicalItemActor::OnReleased(FVector ThrowVelocityCms)
{
    bBeingCarried = false;
    Thrower       = Carrier.Get();
    ThrowerGrace  = 1.f;
    bHasLastSample = false;
    Carrier       = nullptr;
    // PHYS-3: 重啟 Chaos 模擬，施加投擲速度
    SetActorEnableCollision(true);
    MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    MeshComp->SetSimulatePhysics(true);
    if (!ThrowVelocityCms.IsZero())
        MeshComp->SetPhysicsLinearVelocity(ThrowVelocityCms);
}

// 投擲物撞擊：物品飛行速度夠快時，沿這一幀的位移每 0.5 格取樣一次，撞到實體就用「總動能按質量反比分配」算傷害。
// 物品沒有血量，所以只有被撞的實體吃它那一份；剛丟出的 1 秒內不會撞到丟出的人。
void APhysicalItemActor::TickItemImpact(float DeltaTime)
{
    ThrowerGrace = FMath::Max(0.f, ThrowerGrace - DeltaTime);
    HitLockout   = FMath::Max(0.f, HitLockout - DeltaTime);

    const FVector Now = GetActorLocation();
    if (!bHasLastSample) { SC_EXIT(RuntimeExit, "APhysicalItemActor::TickItemImpact", "bHasLastSample"); LastSampleLoc = Now; bHasLastSample = true; return; }
    const FVector Delta = Now - LastSampleLoc;
    LastSampleLoc = Now;
    if (HitLockout > 0.f || !CachedVoxelWorld.IsValid() || DeltaTime <= KINDA_SMALL_NUMBER) { SC_EXIT(RuntimeExit, "APhysicalItemActor::TickItemImpact", "HitLockout_0_f_CachedVoxelWorld_IsValid_DeltaTime_KINDA_"); return; }

    FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld();
    if (!TW) { SC_EXIT(RuntimeExit, "APhysicalItemActor::TickItemImpact", "TW"); return; }
    float Ratio = 1.f;
    AActor* Ignore = (ThrowerGrace > 0.f && Thrower.IsValid()) ? Thrower.Get() : nullptr;
    if (FCombatResolver::ProbeFlyingBodyImpact(GetWorld(), *TW, Now, Delta, DeltaTime,
                                               GetMass() * FMath::Max(1, Count), Ignore, Ratio))
    {
        HitLockout = 0.5f;
        // 動量傳遞：物品撞人後速度降為共同速度
        MeshComp->SetPhysicsLinearVelocity(MeshComp->GetPhysicsLinearVelocity() * Ratio);
    }
}

void APhysicalItemActor::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    if (bBeingCarried)
    {
        // 跟隨攜帶者，懸浮在角色前方
        if (Carrier.IsValid())
        {
            FVector HoldPos = Carrier->GetActorLocation()
                + Carrier->GetActorForwardVector() * WorldScale::GeCm(0.75f)   // 前方 0.75 格（原 2 tile＝12 cm，在膠囊裡面）
                + FVector(0.f, 0.f, WorldScale::GeCm(0.25f));
            SetActorLocation(HoldPos);
        }
        SC_EXIT(RuntimeExit, "APhysicalItemActor::Tick", "bBeingCarried");
        return;
    }

    // PHYS-4: 液體浮力——查詢當前 tile，若為 Liquid 調高阻尼 + 施加向上力
    if (CachedVoxelWorld.IsValid())
    {
        FGridPos CurTile = WorldScale::WorldToTile(GetActorLocation());
        FTileCell Cell   = CachedVoxelWorld->GetTileWorld()->GetCell(CurTile.X, CurTile.Y, CurTile.Z);
        bool bNowInLiquid = (FMaterialRegistry::GetPhysics(Cell.MaterialID) == EPhysicsCategory::Liquid);

        if (bNowInLiquid != bIsInLiquid)
        {
            bIsInLiquid = bNowInLiquid;
            MeshComp->SetLinearDamping(bIsInLiquid  ? 3.0f : 0.5f);
            MeshComp->SetAngularDamping(bIsInLiquid ? 3.0f : 1.0f);
        }

        if (bIsInLiquid)
        {
            // 向上加速度 = 1.2× 重力 → 淨上浮 0.2g（bAccelChange=true 不乘質量）
            float BuoyancyAccel = -GetWorld()->GetGravityZ() * 1.2f;
            MeshComp->AddForce(FVector(0.f, 0.f, BuoyancyAccel), NAME_None, /*bAccelChange=*/true);
        }
    }

    TickItemImpact(DeltaTime);
}
