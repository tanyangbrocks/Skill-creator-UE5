#include "UEffectPlayer.h"
#include "DiagLog.h"
#include "UEffectRegistry.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraFunctionLibrary.h"
#include "TimerManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"

// 診斷前綴 [EffectPlayer]：查表結果、建立／重建、材質缺失只在狀態改變時印一次，不逐幀洗版。

UEffectPlayer* UEffectPlayer::Get(const UObject* WorldContext)
{
    const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
    return W ? W->GetSubsystem<UEffectPlayer>() : nullptr;
}

bool UEffectPlayer::HasMaterial(FName Id) const
{
    const UEffectRegistry* Reg = UEffectRegistry::Get();
    const FEffectEntry* E = Reg ? Reg->Find(Id) : nullptr;
    return E && !E->Material.IsNull();
}

AActor* UEffectPlayer::EnsureHolder()
{
    if (Holder && IsValid(Holder)) { SC_DECISION_CHANGE(EffectExit, "UEffectPlayer::EnsureHolder", false, "Holder_IsValid_Holder", TEXT("")); return Holder; }
    UWorld* W = GetWorld();
    if (!W) { SC_DECISION_CHANGE(EffectExit, "UEffectPlayer::EnsureHolder", false, "W", TEXT("")); return nullptr; }
    FActorSpawnParameters SP;
    SP.ObjectFlags |= RF_Transient;
    Holder = W->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SP);
    if (!Holder) { SC_DECISION_CHANGE(EffectExit, "UEffectPlayer::EnsureHolder", false, "Holder", TEXT("")); return nullptr; }
    USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("EffectRoot"));
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();
    Holder->SetActorEnableCollision(false);
    Holder->SetCanBeDamaged(false);
    Slots.Reset();   // 換了 Holder，舊零件都失效了
    SC_DIAG(EffectPlayer, Info, TEXT("建立零件容器 Actor"));
    return Holder;
}

UMaterialInstanceDynamic* UEffectPlayer::EnsureMid(FName Id)
{
    if (TObjectPtr<UMaterialInstanceDynamic>* Found = Mids.Find(Id))
        if (*Found && IsValid(*Found)) { SC_DECISION_CHANGE(EffectExit, "UEffectPlayer::EnsureMid", false, "Found_IsValid_Found", TEXT("")); return *Found; }
    const UEffectRegistry* Reg = UEffectRegistry::Get();
    UMaterialInterface* Base = Reg ? Reg->ResolveMaterial(Id) : nullptr;
    if (!Base)
    {
        static TSet<FName> Warned;
        if (!Warned.Contains(Id)) { Warned.Add(Id); SC_DIAG(EffectPlayer, Warn, TEXT("%s：登記表沒有材質（Reg=%d），略過"), *Id.ToString(), Reg != nullptr); }
        return nullptr;
    }
    UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, this);
    Mids.Add(Id, Mid);
    SC_DIAG(EffectPlayer, Info, TEXT("%s：建立材質實例（基底 %s）"), *Id.ToString(), *Base->GetName());
    return Mid;
}

UStaticMeshComponent* UEffectPlayer::MakePart(UStaticMesh* Mesh, UMaterialInterface* Mat)
{
    AActor* H = EnsureHolder();
    if (!H || !Mesh) { SC_DECISION_CHANGE(EffectExit, "UEffectPlayer::MakePart", false, "H_Mesh", TEXT("")); return nullptr; }
    UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(H);
    C->SetStaticMesh(Mesh);
    C->SetMaterial(0, Mat);
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetCastShadow(false);
    C->SetCanEverAffectNavigation(false);
    C->bReceivesDecals = false;
    C->SetMobility(EComponentMobility::Movable);
    C->SetupAttachment(H->GetRootComponent());
    C->RegisterComponent();
    return C;
}

void UEffectPlayer::Rebuild(FName Id, FSlot& S, const FShapeParams& P)
{
    for (TWeakObjectPtr<UStaticMeshComponent>& W : S.Parts)
        if (UStaticMeshComponent* C = W.Get()) C->DestroyComponent();
    S.Parts.Reset();

    UMaterialInstanceDynamic* Mid = EnsureMid(Id);
    if (!Mid) { SC_EXIT(EffectExit, "UEffectPlayer::Rebuild", "Mid"); S.bBuilt = false; return; }
    // 引擎內建形狀（每個 100 公分見方／直徑）：只是幾何，不是素材；外觀全由登記表的材質決定
    static UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    static UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    const bool bEdges = P.bFrame && P.Shape == EShape::Box;
    UStaticMesh* Mesh = P.Shape == EShape::Sphere ? Sphere : (P.Shape == EShape::Cylinder ? Cyl : Cube);
    const int32 N = bEdges ? 12 : 1;
    for (int32 i = 0; i < N; ++i)
        if (UStaticMeshComponent* C = MakePart(Mesh, Mid)) S.Parts.Add(C);
    S.BuiltShape = P.Shape; S.bBuiltFrame = P.bFrame; S.bBuilt = S.Parts.Num() == N;
    SC_DIAG(EffectPlayer, Info, TEXT("%s：重建 shape=%d frame=%d 零件=%d mesh=%s"), *Id.ToString(), static_cast<int32>(P.Shape), P.bFrame ? 1 : 0, S.Parts.Num(), Mesh ? *Mesh->GetName() : TEXT("null"));
}

void UEffectPlayer::SetPartsVisible(FSlot& S, bool bVisible)
{
    for (TWeakObjectPtr<UStaticMeshComponent>& W : S.Parts)
        if (UStaticMeshComponent* C = W.Get()) C->SetVisibility(bVisible);
}

void UEffectPlayer::ShowShape(FName Id, const FShapeParams& P)
{
    if (!GetWorld()) { SC_DECISION_CHANGE(EffectExit, "UEffectPlayer::ShowShape", false, "GetWorld", TEXT("")); return; }
    FSlot& S = Slots.FindOrAdd(Id);
    if (!S.bBuilt || S.BuiltShape != P.Shape || S.bBuiltFrame != P.bFrame) Rebuild(Id, S, P);
    if (!S.bBuilt) { SC_DECISION_CHANGE(EffectExit, "UEffectPlayer::ShowShape", false, "S_bBuilt", TEXT("")); return; }
    if (UMaterialInstanceDynamic* Mid = EnsureMid(Id)) Mid->SetVectorParameterValue(TEXT("Tint"), P.Tint);
    S.LastFrame = GFrameCounter;
    SetPartsVisible(S, true);

    const float F = FMath::Clamp(P.Fill, 0.01f, 1.f);
    if (P.bFrame && P.Shape == EShape::Box)
    {
        const FVector E = P.Extent, T(P.EdgeThicknessCm);
        int32 k = 0;
        for (int32 Axis = 0; Axis < 3; ++Axis)
        {
            const int32 A1 = (Axis + 1) % 3, A2 = (Axis + 2) % 3;
            for (int32 sx = -1; sx <= 1; sx += 2)
                for (int32 sy = -1; sy <= 1; sy += 2)
                {
                    UStaticMeshComponent* C = S.Parts.IsValidIndex(k) ? S.Parts[k].Get() : nullptr; ++k;
                    if (!C) { SC_EXIT(EffectExit, "UEffectPlayer::ShowShape", "C"); continue; }
                    FVector Off = FVector::ZeroVector; Off[A1] = E[A1] * sx; Off[A2] = E[A2] * sy;
                    FVector Size = T; Size[Axis] = E[Axis] * 2.f + T.X;
                    C->SetWorldLocationAndRotation(P.Center + Off, FQuat::Identity);
                    C->SetWorldScale3D(Size / 100.f);
                }
        }
    }
    else if (UStaticMeshComponent* C = S.Parts.Num() > 0 ? S.Parts[0].Get() : nullptr)
    {
        C->SetWorldLocationAndRotation(P.Center, FQuat::Identity);
        C->SetWorldScale3D(P.Extent * 2.f * (P.bFrame ? 1.f : F) / 100.f);   // 球與圓柱：直徑／高 100 公分，等比縮放
    }
}

void UEffectPlayer::HideShape(FName Id)
{
    if (FSlot* S = Slots.Find(Id)) SetPartsVisible(*S, false);
}

void UEffectPlayer::Tick(float)
{
    // 呼叫端這一幀（或上一幀）沒更新的實例＝已經停止，隱藏
    for (TPair<FName, FSlot>& It : Slots)
        if (It.Value.bBuilt && GFrameCounter > It.Value.LastFrame + 1)
            SetPartsVisible(It.Value, false);
}

void UEffectPlayer::Deinitialize()
{
    if (Holder && IsValid(Holder)) Holder->Destroy();
    Holder = nullptr; Slots.Reset(); Mids.Reset();
    Super::Deinitialize();
}

// ── Niagara 一次性／附著型 ───────────────────────────────────────

const FEffectEntry* UEffectPlayer::Resolve(FName Id, FName& OutUsed)
{
    const UEffectRegistry* Reg = UEffectRegistry::Get();
    if (!Reg) { SC_DECISION_CHANGE(EffectExit, "UEffectPlayer::Resolve", false, "Reg", TEXT("")); return nullptr; }
    FString Key = Id.ToString();
    for (;;)
    {
        const FEffectEntry* E = Reg->Find(FName(*Key));
        if (E && E->HasAsset()) { SC_EXIT(EffectExit, "UEffectPlayer::Resolve", "E_E_HasAsset"); OutUsed = FName(*Key); return E; }
        int32 Dot = INDEX_NONE;
        if (!Key.FindLastChar(TEXT('.'), Dot)) { SC_DECISION_CHANGE(EffectExit, "UEffectPlayer::Resolve", false, "Key_FindLastChar_TEXT_Dot", TEXT("")); return nullptr; }
        Key.LeftInline(Dot);
    }
}

UNiagaraComponent* UEffectPlayer::Play(FName Id, const FPlayParams& P)
{
    FName Used;
    const FEffectEntry* E = Resolve(Id, Used);
    if (!E)
    {
        // 診斷（每個 Id 只報一次，另每 10 秒彙整一次）：一次列出所有候選原因——登記表有沒有載入、這個 Id 有沒有列、列裡有沒有素材、素材路徑
        static TSet<FName> Reported;
        static double LastSummary = 0.0;
        const UEffectRegistry* Reg = UEffectRegistry::Get();
        if (!Reported.Contains(Id))
        {
            Reported.Add(Id);
            const FEffectEntry* Raw = Reg ? Reg->Find(Id) : nullptr;
            SC_DIAG(EffectPlayer, Warn, TEXT("略過 %s：登記表=%s 該 Id 有列=%d 列內有素材=%d 素材路徑=%s 世界=%s 位置=(%.0f,%.0f,%.0f)公分"),
                *Id.ToString(), Reg ? *FString::Printf(TEXT("已載入(%d 列)"), Reg->Effects.Num()) : TEXT("沒有（資產不存在或載入失敗）"),
                Raw != nullptr, Raw && Raw->HasAsset(), Raw ? *Raw->Asset.ToString() : TEXT("-"), *GetWorld()->GetName(), P.Location.X, P.Location.Y, P.Location.Z);
        }
        if (FPlatformTime::Seconds() - LastSummary > 10.0)
        {
            LastSummary = FPlatformTime::Seconds();
            int32 T = 0, W = 0;
            if (Reg) Reg->Summarize(T, W);
            SC_DIAG(EffectPlayer, Info, TEXT("彙整：登記表=%s 共 %d 列、有素材 %d 列；已報告略過 %d 種 Id；同時播放中 %d 個"), Reg ? TEXT("已載入") : TEXT("沒有"), T, W, Reported.Num(), Live.Num());
        }
        SC_EXIT(EffectExit, "UEffectPlayer::Play", "E");
        return nullptr;   // 沒登記或沒素材：略過（素材晚到不卡程式）
    }
    UWorld* W = GetWorld();
    if (!W) { SC_DECISION_CHANGE(EffectExit, "UEffectPlayer::Play", false, "W", TEXT("")); return nullptr; }
    Live.RemoveAll([](const TWeakObjectPtr<UNiagaraComponent>& C) { return !C.IsValid(); });
    if (Live.Num() >= MaxLive)
    {
        static double LastWarn = 0.0;
        if (FPlatformTime::Seconds() - LastWarn > 3.0) { LastWarn = FPlatformTime::Seconds(); SC_DIAG(EffectPlayer, Warn, TEXT("同時特效已達上限 %d，略過 %s"), MaxLive, *Id.ToString()); }
        return nullptr;
    }
    UNiagaraSystem* Sys = Cast<UNiagaraSystem>(E->Asset.LoadSynchronous());
    if (!Sys) { SC_DIAG(EffectPlayer, Warn, TEXT("%s→%s：資產載入失敗或不是 Niagara（%s）"), *Id.ToString(), *Used.ToString(), *E->Asset.ToString()); return nullptr; }

    const float Sc = FMath::Max(0.01f, E->DefaultScale * P.Scale);
    UNiagaraComponent* C = nullptr;
    if (P.AttachTo)
        C = UNiagaraFunctionLibrary::SpawnSystemAttached(Sys, P.AttachTo, P.Socket, P.Location, P.Rotation, FVector(Sc), EAttachLocation::KeepRelativeOffset, true, ENCPoolMethod::None, true);
    else
        C = UNiagaraFunctionLibrary::SpawnSystemAtLocation(W, Sys, P.Location, P.Rotation, FVector(Sc), true, true, ENCPoolMethod::None, true);
    if (!C) { SC_DIAG(EffectPlayer, Warn, TEXT("%s→%s：生成失敗（可能被距離剔除）"), *Id.ToString(), *Used.ToString()); return nullptr; }
    if (P.bUseTint && !E->ColorParam.IsNone()) C->SetVariableLinearColor(E->ColorParam, P.Tint);
    Live.Add(C);

    // 循環型素材（名稱含 Loop／Infinite／Rate）不會自己結束：依登記表時間停掉
    const FString AName = Sys->GetName();
    if (!P.bPersistent && (AName.Contains(TEXT("Loop")) || AName.Contains(TEXT("Infinite")) || AName.Contains(TEXT("Rate"))))
    {
        TWeakObjectPtr<UNiagaraComponent> Weak(C);
        FTimerHandle H;
        W->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([Weak]() { if (UNiagaraComponent* X = Weak.Get()) X->Deactivate(); }), FMath::Max(0.2f, E->DefaultDuration > 0.f ? E->DefaultDuration : 2.f), false);
    }
    static int32 LogN = 0;
    if (LogN++ < 200) SC_DIAG(EffectPlayer, Info, TEXT("播放 %s→%s 資產=%s 縮放=%.2f 附著=%d 位置=(%.0f,%.0f,%.0f)公分"), *Id.ToString(), *Used.ToString(), *AName, Sc, P.AttachTo != nullptr, P.Location.X, P.Location.Y, P.Location.Z);
    return C;
}

UNiagaraComponent* UEffectPlayer::PlayAt(const UObject* Ctx, FName Id, const FVector& Loc, float Scale, const FRotator& Rot)
{
    UEffectPlayer* Pl = Get(Ctx);
    if (!Pl) { SC_DECISION_CHANGE(EffectExit, "UEffectPlayer::PlayAt", false, "Pl", TEXT("")); return nullptr; }
    FPlayParams P; P.Location = Loc; P.Rotation = Rot; P.Scale = Scale;
    return Pl->Play(Id, P);
}

UNiagaraComponent* UEffectPlayer::PlayAttached(const UObject* Ctx, FName Id, USceneComponent* To, float Scale)
{
    UEffectPlayer* Pl = Get(Ctx);
    if (!Pl || !To) { SC_DECISION_CHANGE(EffectExit, "UEffectPlayer::PlayAttached", false, "Pl_To", TEXT("")); return nullptr; }
    FPlayParams P; P.AttachTo = To; P.Scale = Scale;
    return Pl->Play(Id, P);
}

void UEffectPlayer::DumpRegistry() const
{
    const UEffectRegistry* Reg = UEffectRegistry::Get();
    if (!Reg) { SC_DIAG(EffectPlayer, Warn, TEXT("Dump：載不到登記表 %s"), UEffectRegistry::DefaultPath()); return; }
    int32 Total = 0, With = 0;
    Reg->Summarize(Total, With);
    SC_DIAG(EffectPlayer, Info, TEXT("Dump：登記表共 %d 列、有素材 %d 列"), Total, With);
    for (const TPair<FName, FEffectEntry>& It : Reg->Effects)
        if (It.Value.HasAsset() || !It.Value.Material.IsNull())
            SC_DIAG(EffectPlayer, Info, TEXT("  %s ← %s%s"), *It.Key.ToString(), *It.Value.Asset.ToString(), It.Value.Asset.IsNull() ? *It.Value.Material.ToString() : TEXT(""));
}

void UEffectPlayer::PlayAllInFront(float Gap)
{
    UWorld* W = GetWorld();
    APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
    APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    const UEffectRegistry* Reg = UEffectRegistry::Get();
    if (!Pawn || !Reg) { SC_DIAG(EffectPlayer, Warn, TEXT("PlayAll：沒有玩家或登記表")); return; }
    PlayAllIds.Reset();
    for (const TPair<FName, FEffectEntry>& It : Reg->Effects) if (It.Value.HasAsset()) PlayAllIds.Add(It.Key);
    PlayAllIds.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
    PlayAllIdx = 0;
    PlayAllPos = Pawn->GetActorLocation() + Pawn->GetActorForwardVector() * 450.f;
    SC_DIAG(EffectPlayer, Info, TEXT("PlayAll：共 %d 個特效，每 %.1f 秒一個，位置在玩家前方 4.5 公尺"), PlayAllIds.Num(), Gap);
    W->GetTimerManager().SetTimer(PlayAllHandle, this, &UEffectPlayer::PlayAllStep, FMath::Max(0.3f, Gap), true, 0.f);
}

void UEffectPlayer::PlayAllStep()
{
    if (!PlayAllIds.IsValidIndex(PlayAllIdx)) { if (UWorld* W = GetWorld()) W->GetTimerManager().ClearTimer(PlayAllHandle); SC_DIAG(EffectPlayer, Info, TEXT("PlayAll 結束")); return; }
    const FName Id = PlayAllIds[PlayAllIdx++];
    SC_DIAG(EffectPlayer, Info, TEXT("PlayAll %d/%d：%s"), PlayAllIdx, PlayAllIds.Num(), *Id.ToString());
    FPlayParams P; P.Location = PlayAllPos;
    Play(Id, P);
}

// ── 主控台指令 ────────────────────────────────────────────────
static FAutoConsoleCommandWithWorldAndArgs GEffectPlayCmd(TEXT("Effect.Play"), TEXT("Effect.Play <特效Id> [縮放]：在玩家前方 4.5 公尺播放登記表裡的特效"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
    {
        UEffectPlayer* Pl = W ? W->GetSubsystem<UEffectPlayer>() : nullptr;
        APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
        APawn* Pawn = PC ? PC->GetPawn() : nullptr;
        if (!Pl || !Pawn || Args.Num() < 1) { SC_DIAG(EffectPlayer, Warn, TEXT("用法：Effect.Play <特效Id> [縮放]")); return; }
        UEffectPlayer::FPlayParams P;
        P.Location = Pawn->GetActorLocation() + Pawn->GetActorForwardVector() * 450.f;
        if (Args.Num() > 1) P.Scale = FCString::Atof(*Args[1]);
        if (!Pl->Play(FName(*Args[0]), P)) SC_DIAG(EffectPlayer, Warn, TEXT("%s：登記表沒有或沒素材"), *Args[0]);
    }));
static FAutoConsoleCommandWithWorldAndArgs GEffectPlayAllCmd(TEXT("Effect.PlayAll"), TEXT("Effect.PlayAll [間隔秒]：依序播出登記表裡所有有素材的特效"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
    {
        if (UEffectPlayer* Pl = W ? W->GetSubsystem<UEffectPlayer>() : nullptr) Pl->PlayAllInFront(Args.Num() > 0 ? FCString::Atof(*Args[0]) : 1.5f);
    }));
static FAutoConsoleCommandWithWorldAndArgs GEffectDumpCmd(TEXT("Effect.Dump"), TEXT("Effect.Dump：列出登記表哪些特效有素材"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W)
    {
        if (UEffectPlayer* Pl = W ? W->GetSubsystem<UEffectPlayer>() : nullptr) Pl->DumpRegistry();
    }));
