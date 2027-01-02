#include "UHeldItemComponent.h"
#include "ItemRegistry.h"
#include "UInventoryComponent.h"
#include "APhysicalItemActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "ASkillCreatorCharacter.h"
#include "Engine/StaticMesh.h"
#include "DiagLog.h"

FRotator UHeldItemComponent::GAxisFix = FRotator::ZeroRotator;
FTransform UHeldItemComponent::GNudge = FTransform::Identity;
int32 UHeldItemComponent::GVersion = 0;

// ── 主控台指令（調握法；2026-12-31）──
static FAutoConsoleCommand GCmdAxisFix(TEXT("Grip.AxisFix"), TEXT("Grip.AxisFix P Y R：全域手骨頭軸向修正（度）"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A)
    {
        if (A.Num() < 3) { SC_DIAG(HeldItemComponent, Warn, TEXT("用法：Grip.AxisFix P Y R")); return; }
        UHeldItemComponent::GAxisFix = FRotator(FCString::Atof(*A[0]), FCString::Atof(*A[1]), FCString::Atof(*A[2]));
        ++UHeldItemComponent::GVersion;
    }));
static FAutoConsoleCommand GCmdNudge(TEXT("Grip.Nudge"), TEXT("Grip.Nudge x y z pitch yaw roll：微調目前手持物（公分、度；疊加）"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A)
    {
        if (A.Num() < 6) { SC_DIAG(HeldItemComponent, Warn, TEXT("用法：Grip.Nudge x y z pitch yaw roll")); return; }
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
        if (!W) { SC_DECISION_CHANGE(CharacterExit, "UHeldItemComponent", false, "W", TEXT("")); return; }
        if (APlayerController* PC = W->GetFirstPlayerController())
            if (APawn* P = PC->GetPawn())
                if (UHeldItemComponent* H = P->FindComponentByClass<UHeldItemComponent>())
                    SC_DIAG(Grip, Info, TEXT("%s　AxisFix=%s　Nudge=%s"), *H->DebugString(), *UHeldItemComponent::GAxisFix.ToString(), *UHeldItemComponent::GNudge.ToString());
    }));

UHeldItemComponent::UHeldItemComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickInterval = 0.f;
    Def = &Grip::ForClass(TEXT("none"));
}

USkeletalMeshComponent* UHeldItemComponent::FindBodyMesh() const
{
    if (const ACharacter* C = Cast<ACharacter>(GetOwner())) { SC_DECISION_CHANGE(CharacterExit, "UHeldItemComponent::FindBodyMesh", false, "const_ACharacter_C_Cast_ACharacter_GetOwner", TEXT("")); return C->GetMesh(); }
    return GetOwner() ? GetOwner()->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
}

// 以結尾比對找骨頭：Mixamo 匯入可能是 mixamorig:RightHand、mixamorig_RightHand 或 RightHand
FName UHeldItemComponent::FindBone(const USkeletalMeshComponent* Mesh, const FString& Suffix) const
{
    if (!Mesh) { SC_DECISION_CHANGE(CharacterExit, "UHeldItemComponent::FindBone", false, "Mesh", TEXT("")); return NAME_None; }
    const int32 N = Mesh->GetNumBones();
    for (int32 i = 0; i < N; ++i)
    {
        const FString Name = Mesh->GetBoneName(i).ToString();
        if (Name.Equals(Suffix, ESearchCase::IgnoreCase) || Name.EndsWith(TEXT(":") + Suffix) || Name.EndsWith(TEXT("_") + Suffix)) { SC_DECISION_CHANGE(CharacterExit, "UHeldItemComponent::FindBone", false, "Name_Equals_Suffix_ESearchCase_IgnoreCase_Name_EndsWith_", TEXT("")); return Mesh->GetBoneName(i); }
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
    if (Id == Held && ItemMesh && ItemMesh->IsVisible() == (Id != EItemId::None)) { SC_DECISION_CHANGE(CharacterExit, "UHeldItemComponent::SetHeldItem", false, "Id_Held_ItemMesh_ItemMesh_IsVisible_Id_EItemId_None", TEXT("")); return; }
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
    if (!ItemMesh) { SC_DECISION_CHANGE(CharacterExit, "UHeldItemComponent::Rebuild", false, "ItemMesh", TEXT("")); return; }
    if (Held == EItemId::None)
    {
        Def = &Grip::ForClass(TEXT("none"));
        ItemMesh->SetVisibility(false);
        ItemMesh->SetStaticMesh(nullptr);
        SC_EXIT(CharacterExit, "UHeldItemComponent::Rebuild", "Held_EItemId_None");
        return;
    }
    const FItemData& Data = FItemRegistry::Get(Held);
    Def = &Grip::ForItem(Data);
    USkeletalMeshComponent* Body = FindBodyMesh();
    AttachBone = FindBone(Body, Def->bLeftHand ? TEXT("LeftHand") : TEXT("RightHand"));
    OffHandBone = FindBone(Body, Def->bLeftHand ? TEXT("RightHand") : TEXT("LeftHand"));
    if (AttachBone.IsNone())
    {
        if (!bWarnedNoBone) { SC_DIAG(HeldItem, Warn, TEXT("%s 找不到手骨頭（骨架不符骨架契約？），手持物不顯示"), *GetNameSafe(GetOwner())); bWarnedNoBone = true; }
        ItemMesh->SetVisibility(false);
        SC_EXIT(CharacterExit, "UHeldItemComponent::Rebuild", "AttachBone_IsNone");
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
    if (!ItemMesh || !Def || Held == EItemId::None) { SC_DECISION_CHANGE(CharacterExit, "UHeldItemComponent::ApplyTransform", false, "ItemMesh_Def_Held_EItemId_None", TEXT("")); return; }
    AppliedVersion = GVersion;
    const float S = Def->Scale * (bBasicShape ? 6.25f * 1.5f / 100.f : 1.f);
    const FQuat Rot = GAxisFix.Quaternion() * Def->Rot.Quaternion() * GNudge.GetRotation();
    // 物品相對手骨頭：先把握點拉回原點（物品本地），再旋轉、縮放，再加微調位移
    const FVector Loc = Rot.RotateVector(-Def->GripPoint * S) + GNudge.GetTranslation();
    ItemMesh->SetRelativeTransform(FTransform(Rot, Loc, FVector(S)));
}

bool UHeldItemComponent::GetMeleeSegment(FVector& OutBase, FVector& OutTip, float& OutThicknessCm) const
{
    if (Held == EItemId::None || !Def || !ItemMesh || !ItemMesh->IsVisible() || !ItemMesh->GetStaticMesh()) { SC_DECISION_CHANGE(CharacterExit, "UHeldItemComponent::GetMeleeSegment", false, "Held_EItemId_None_Def_ItemMesh_ItemMesh_IsVisible_ItemMe", TEXT("")); return false; }
    static const TSet<FName> Linear = { FName(TEXT("sword")), FName(TEXT("blade")), FName(TEXT("dagger")), FName(TEXT("halberd")), FName(TEXT("spear")),
                                        FName(TEXT("staff")), FName(TEXT("axe")), FName(TEXT("hammer")), FName(TEXT("whip")) };
    if (!Linear.Contains(Def->Id)) { SC_DECISION_CHANGE(CharacterExit, "UHeldItemComponent::GetMeleeSegment", false, "Linear_Contains_Def_Id", TEXT("")); return false; }
    const FBox Box = ItemMesh->GetStaticMesh()->GetBoundingBox();   // 物品本地、未縮放
    if (!Box.IsValid) { SC_DECISION_CHANGE(CharacterExit, "UHeldItemComponent::GetMeleeSegment", false, "Box_IsValid", TEXT("")); return false; }
    const FVector Size = Box.GetSize(), Ctr = Box.GetCenter();
    int32 A = 0;   // 最長的軸＝武器的長度方向（不假設模型朝哪個軸，所以不同來源的模型都能用）
    for (int32 i = 1; i < 3; ++i) if (Size[i] > Size[A]) A = i;
    if (Size[A] < KINDA_SMALL_NUMBER) { SC_DECISION_CHANGE(CharacterExit, "UHeldItemComponent::GetMeleeSegment", false, "Size_A_KINDA_SMALL_NUMBER", TEXT("")); return false; }
    const float G = Def->GripPoint[A];   // 握點在長度軸上的位置
    const float End = (FMath::Abs(Box.Max[A] - G) >= FMath::Abs(Box.Min[A] - G)) ? Box.Max[A] : Box.Min[A];   // 離握點較遠的那一端＝打擊端
    FVector BaseL = Ctr, TipL = Ctr; BaseL[A] = G; TipL[A] = End;
    const FTransform T = ItemMesh->GetComponentTransform();   // 已含握法縮放
    OutBase = T.TransformPosition(BaseL);
    OutTip  = T.TransformPosition(TipL);
    const float Thin = FMath::Min(Size[(A + 1) % 3], Size[(A + 2) % 3]);
    OutThicknessCm = Thin * 0.5f * FMath::Abs(T.GetScale3D().X);
    return true;
}

bool UHeldItemComponent::GetOffHandIKTarget(FTransform& Out) const
{
    if (Held == EItemId::None || !Def || !Def->bTwoHanded || !ItemMesh || !ItemMesh->IsVisible()) { SC_DECISION_CHANGE(CharacterExit, "UHeldItemComponent::GetOffHandIKTarget", false, "Held_EItemId_None_Def_Def_bTwoHanded_ItemMesh_ItemMesh_I", TEXT("")); return false; }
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

    // [HeldDiag] 手持物有沒有接在手上（2027-01-02 使用者回報：揮劍時握柄沒接上手，劍和上臂平行且隔一段距離）。
    // 一次記齊所有候選原因：握點世界座標離手骨頭多遠（正常應接近 0）、物品長軸 vs 前臂方向、縮放與相對變換、掛的父元件與骨頭、動畫狀態、這一幀的動畫是否已更新。
    if (Held != EItemId::None && Def && ItemMesh && ItemMesh->IsVisible() && GetOwner() && GetWorld())
    {
        static double LastHeldDiag = 0.0;
        const double NowD = FPlatformTime::Seconds();
        const ASkillCreatorCharacter* OwnerChar = Cast<ASkillCreatorCharacter>(GetOwner());
        if (OwnerChar && OwnerChar->IsPlayerControlled() && NowD - LastHeldDiag > 0.5)
        {
            LastHeldDiag = NowD;
            USkeletalMeshComponent* Body = FindBodyMesh();
            if (Body && !AttachBone.IsNone())
            {
                const float S = Def->Scale * (bBasicShape ? 6.25f * 1.5f / 100.f : 1.f);
                const FVector HandW = Body->GetSocketLocation(AttachBone);
                const FTransform IT = ItemMesh->GetComponentTransform();
                const FVector GripW = IT.TransformPosition(Def->GripPoint);   // 握點（物品本地）換成世界座標
                const FName ForeB = FindBone(Body, TEXT("RightForeArm")), ArmB = FindBone(Body, TEXT("RightArm"));
                FVector ForeDir = FVector::ZeroVector, ArmDir = FVector::ZeroVector;
                if (!ForeB.IsNone()) ForeDir = (HandW - Body->GetSocketLocation(ForeB)).GetSafeNormal();
                if (!ArmB.IsNone() && !ForeB.IsNone()) ArmDir = (Body->GetSocketLocation(ForeB) - Body->GetSocketLocation(ArmB)).GetSafeNormal();
                const FVector ItemZ = IT.GetUnitAxis(EAxis::Z);
                const UAnimInstance* AIn = Body->GetAnimInstance();
                SC_DIAG(HeldDiag, Info, TEXT("物品=%d 握法=%s 骨頭=%s｜手骨頭世界=%s 物品原點世界=%s｜握點離手骨頭=%.1fcm（應≈0）物品原點離手骨頭=%.1fcm（預期≈|握點|×縮放=%.1f）｜物品長軸·前臂=%.2f 長軸·上臂=%.2f 前臂·上臂=%.2f"),
                    int32(Held), *Def->Id.ToString(), *AttachBone.ToString(), *HandW.ToCompactString(), *IT.GetLocation().ToCompactString(),
                    FVector::Dist(GripW, HandW), FVector::Dist(IT.GetLocation(), HandW), Def->GripPoint.Size() * S,
                    FVector::DotProduct(ItemZ, ForeDir), FVector::DotProduct(ItemZ, ArmDir), FVector::DotProduct(ForeDir, ArmDir));
                SC_DIAG(HeldDiag, Info, TEXT("縮放：物品元件世界=%.3f 相對=%.3f 身體網格世界=%.3f 相對=%.3f｜Def縮放=%.3f 基本形狀=%d｜父元件=%s 父骨頭=%s 可見=%d｜身體網格：使用動畫藍圖=%d 動畫實例=%s 是角色主網格=%d 擁有者=%s 永遠更新姿勢=%d 跳過骨架更新=%d｜AxisFix=%s Nudge=%s"),
                    IT.GetScale3D().X, ItemMesh->GetRelativeScale3D().X, Body->GetComponentScale().X, Body->GetRelativeScale3D().X, Def->Scale, bBasicShape ? 1 : 0,
                    *GetNameSafe(ItemMesh->GetAttachParent()), *ItemMesh->GetAttachSocketName().ToString(), ItemMesh->IsVisible() ? 1 : 0,
                    Body->GetAnimationMode() == EAnimationMode::AnimationBlueprint ? 1 : 0, *GetNameSafe(AIn),
                    OwnerChar->GetMesh() == Body ? 1 : 0, *GetNameSafe(OwnerChar),
                    Body->VisibilityBasedAnimTickOption == EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones ? 1 : 0, Body->bNoSkeletonUpdate ? 1 : 0,
                    *GAxisFix.ToString(), *GNudge.ToString());
            }
        }
    }
}

FString UHeldItemComponent::DebugString() const
{
    if (Held == EItemId::None || !Def) { SC_DECISION_CHANGE(CharacterExit, "UHeldItemComponent::DebugString", false, "Held_EItemId_None_Def", TEXT("")); return TEXT("空手"); }
    return FString::Printf(TEXT("物品=%d　握法=%s　骨頭=%s　握點=%s　旋轉=%s　縮放=%.2f　雙手=%d　相對變換=%s"),
        int32(Held), *Def->Id.ToString(), *AttachBone.ToString(), *Def->GripPoint.ToString(), *Def->Rot.ToString(), Def->Scale, Def->bTwoHanded ? 1 : 0,
        ItemMesh ? *ItemMesh->GetRelativeTransform().ToString() : TEXT("-"));
}
