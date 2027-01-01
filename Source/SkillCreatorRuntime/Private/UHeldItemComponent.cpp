#include "UHeldItemComponent.h"
#include "ItemRegistry.h"
#include "UInventoryComponent.h"
#include "APhysicalItemActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "ASkillCreatorCharacter.h"

FRotator UHeldItemComponent::GAxisFix = FRotator::ZeroRotator;
FTransform UHeldItemComponent::GNudge = FTransform::Identity;
int32 UHeldItemComponent::GVersion = 0;

// ── 主控台指令（調握法；2026-12-31）──
static FAutoConsoleCommand GCmdAxisFix(TEXT("Grip.AxisFix"), TEXT("Grip.AxisFix P Y R：全域手骨頭軸向修正（度）"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A)
    {
        if (A.Num() < 3) { UE_LOG(LogTemp, Warning, TEXT("用法：Grip.AxisFix P Y R")); return; }
        UHeldItemComponent::GAxisFix = FRotator(FCString::Atof(*A[0]), FCString::Atof(*A[1]), FCString::Atof(*A[2]));
        ++UHeldItemComponent::GVersion;
    }));
static FAutoConsoleCommand GCmdNudge(TEXT("Grip.Nudge"), TEXT("Grip.Nudge x y z pitch yaw roll：微調目前手持物（公分、度；疊加）"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A)
    {
        if (A.Num() < 6) { UE_LOG(LogTemp, Warning, TEXT("用法：Grip.Nudge x y z pitch yaw roll")); return; }
        FTransform& N = UHeldItemComponent::GNudge;
        N.AddToTranslation(FVector(FCString::Atof(*A[0]), FCString::Atof(*A[1]), FCString::Atof(*A[2])));
        N.SetRotation((N.GetRotation() * FRotator(FCString::Atof(*A[3]), FCString::Atof(*A[4]), FCString::Atof(*A[5])).Quaternion()).GetNormalized());
        ++UHeldItemComponent::GVersion;
    }));
static FAutoConsoleCommand GCmdReset(TEXT("Grip.Reset"), TEXT("清掉 Grip.AxisFix 與 Grip.Nudge"),
    FConsoleCommandDelegate::CreateLambda([]()
    {
        UHeldItemComponent::GAxisFix = FRotator::ZeroRotator; UHeldItemComponent::GNudge = FTransform::Identity; ++UHeldItemComponent::GVersion;
    }));
static FAutoConsoleCommandWithWorld GCmdDump(TEXT("Grip.Dump"), TEXT("印出玩家目前手持物的握法"),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W)
    {
        if (!W) return;
        if (APlayerController* PC = W->GetFirstPlayerController())
            if (APawn* P = PC->GetPawn())
                if (UHeldItemComponent* H = P->FindComponentByClass<UHeldItemComponent>())
                    UE_LOG(LogTemp, Display, TEXT("[Grip] %s　AxisFix=%s　Nudge=%s"), *H->DebugString(), *UHeldItemComponent::GAxisFix.ToString(), *UHeldItemComponent::GNudge.ToString());
    }));

UHeldItemComponent::UHeldItemComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickInterval = 0.f;
    Def = &Grip::ForClass(TEXT("none"));
}

USkeletalMeshComponent* UHeldItemComponent::FindBodyMesh() const
{
    if (const ACharacter* C = Cast<ACharacter>(GetOwner())) return C->GetMesh();
    return GetOwner() ? GetOwner()->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
}

// 以結尾比對找骨頭：Mixamo 匯入可能是 mixamorig:RightHand、mixamorig_RightHand 或 RightHand
FName UHeldItemComponent::FindBone(const USkeletalMeshComponent* Mesh, const FString& Suffix) const
{
    if (!Mesh) return NAME_None;
    const int32 N = Mesh->GetNumBones();
    for (int32 i = 0; i < N; ++i)
    {
        const FString Name = Mesh->GetBoneName(i).ToString();
        if (Name.Equals(Suffix, ESearchCase::IgnoreCase) || Name.EndsWith(TEXT(":") + Suffix) || Name.EndsWith(TEXT("_") + Suffix)) return Mesh->GetBoneName(i);
    }
    return NAME_None;
}

void UHeldItemComponent::BeginPlay()
{
    Super::BeginPlay();
    ItemMesh = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("HeldItemMesh"));
    ItemMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);   // 手上的東西不擋人、不被物理推
    ItemMesh->SetGenerateOverlapEvents(false);
    ItemMesh->SetCastShadow(true);
    ItemMesh->RegisterComponent();
    ItemMesh->SetVisibility(false);
}

void UHeldItemComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (ItemMesh) { ItemMesh->DestroyComponent(); ItemMesh = nullptr; }
    Super::EndPlay(Reason);
}

void UHeldItemComponent::SetHeldItem(EItemId Id)
{
    if (Id == Held && ItemMesh && ItemMesh->IsVisible() == (Id != EItemId::None)) return;
    const EItemId Prev = Held;
    Held = Id;
    Rebuild();
    // 拿出武器的動作（2027-01-02）：只有玩家、且不是剛進遊戲載入的那一下；劍刀匕→拔劍，長柄與斧鎚→拔大劍，弓→拿弓，槍→拔槍
    if (Id != EItemId::None && Id != Prev && Def && GetWorld() && GetWorld()->GetTimeSeconds() > 3.f)
        if (ASkillCreatorCharacter* Player = Cast<ASkillCreatorCharacter>(GetOwner()))
        {
            const FName C = Def->Id;
            if      (C == TEXT("sword") || C == TEXT("blade") || C == TEXT("dagger"))                                   Player->PlayAction(TEXT("sword_draw"));
            else if (C == TEXT("halberd") || C == TEXT("spear") || C == TEXT("staff") || C == TEXT("axe") || C == TEXT("hammer")) Player->PlayAction(TEXT("greatsword_draw"));
            else if (C == TEXT("bow"))                                                                                  Player->PlayAction(TEXT("bow_equip"));
            else if (C == TEXT("gun"))                                                                                  Player->PlayAction(TEXT("gun_equip"));
        }
}

void UHeldItemComponent::Rebuild()
{
    if (!ItemMesh) return;
    if (Held == EItemId::None)
    {
        Def = &Grip::ForClass(TEXT("none"));
        ItemMesh->SetVisibility(false);
        ItemMesh->SetStaticMesh(nullptr);
        return;
    }
    const FItemData& Data = FItemRegistry::Get(Held);
    Def = &Grip::ForItem(Data);
    USkeletalMeshComponent* Body = FindBodyMesh();
    AttachBone = FindBone(Body, Def->bLeftHand ? TEXT("LeftHand") : TEXT("RightHand"));
    OffHandBone = FindBone(Body, Def->bLeftHand ? TEXT("RightHand") : TEXT("LeftHand"));
    if (AttachBone.IsNone())
    {
        if (!bWarnedNoBone) { UE_LOG(LogTemp, Warning, TEXT("[HeldItem] %s 找不到手骨頭（骨架不符骨架契約？），手持物不顯示"), *GetNameSafe(GetOwner())); bWarnedNoBone = true; }
        ItemMesh->SetVisibility(false);
        return;
    }
    bool bNeedBasicScale = false;
    UStaticMesh* Mesh = APhysicalItemActor::ResolveItemDisplayMesh(Held, bNeedBasicScale);   // 與掉落物同一套模型查找
    bBasicShape = bNeedBasicScale;
    ItemMesh->SetStaticMesh(Mesh);
    ItemMesh->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale, AttachBone);   // 直接掛在骨頭上（不需要預先建插槽）
    ItemMesh->SetVisibility(Mesh != nullptr);
    AppliedVersion = -1;
    ApplyTransform();
}

void UHeldItemComponent::ApplyTransform()
{
    if (!ItemMesh || !Def || Held == EItemId::None) return;
    AppliedVersion = GVersion;
    const float S = Def->Scale * (bBasicShape ? 6.25f * 1.5f / 100.f : 1.f);
    const FQuat Rot = GAxisFix.Quaternion() * Def->Rot.Quaternion() * GNudge.GetRotation();
    // 物品相對手骨頭：先把握點拉回原點（物品本地），再旋轉、縮放，再加微調位移
    const FVector Loc = Rot.RotateVector(-Def->GripPoint * S) + GNudge.GetTranslation();
    ItemMesh->SetRelativeTransform(FTransform(Rot, Loc, FVector(S)));
}

bool UHeldItemComponent::GetOffHandIKTarget(FTransform& Out) const
{
    if (Held == EItemId::None || !Def || !Def->bTwoHanded || !ItemMesh || !ItemMesh->IsVisible()) return false;
    const float S = Def->Scale * (bBasicShape ? 6.25f * 1.5f / 100.f : 1.f);
    const FTransform Item = ItemMesh->GetComponentTransform();
    const FVector P = Item.TransformPosition(Def->SecondGripPoint);   // 元件已含縮放，直接用物品本地座標
    Out = FTransform(Item.GetRotation() * Def->SecondGripRot.Quaternion(), P);
    return true;
}

void UHeldItemComponent::TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Dt, Type, Fn);
    if (bFollowActiveSlot)
        if (const UInventoryComponent* Inv = GetOwner() ? GetOwner()->FindComponentByClass<UInventoryComponent>() : nullptr)
        {
            const FItemStack S = Inv->GetActiveItem();
            const EItemId Want = S.IsEmpty() ? EItemId::None : S.ItemId;
            if (Want != Held) SetHeldItem(Want);
        }
    if (AppliedVersion != GVersion) ApplyTransform();
}

FString UHeldItemComponent::DebugString() const
{
    if (Held == EItemId::None || !Def) return TEXT("空手");
    return FString::Printf(TEXT("物品=%d　握法=%s　骨頭=%s　握點=%s　旋轉=%s　縮放=%.2f　雙手=%d　相對變換=%s"),
        int32(Held), *Def->Id.ToString(), *AttachBone.ToString(), *Def->GripPoint.ToString(), *Def->Rot.ToString(), Def->Scale, Def->bTwoHanded ? 1 : 0,
        ItemMesh ? *ItemMesh->GetRelativeTransform().ToString() : TEXT("-"));
}
