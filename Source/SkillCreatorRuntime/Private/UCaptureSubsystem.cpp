#include "UCaptureSubsystem.h"
#include "DiagLog.h"
#include "ACaptureProjectile.h"
#include "ICapturable.h"
#include "ANPCCharacter.h"
#include "ASkillCreatorCharacter.h"
#include "ASkillCreatorGameMode.h"
#include "UDroppedItemManager.h"
#include "UGameClockSubsystem.h"
#include "USpecialStatusComponent.h"
#include "UInventoryComponent.h"
#include "ToolPowerAdapter.h"
#include "BroadcastHooks.h"
#include "ItemRegistry.h"
#include "WorldScale.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"

namespace
{
    std::string U8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
    constexpr float NetResolveSeconds = 0.6f;
}

bool UCaptureSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    const UWorld* W = Cast<UWorld>(Outer);
    return W && W->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

bool UCaptureSubsystem::Throw(ASkillCreatorCharacter* Thrower, int32 HotbarIdx, EItemId ItemId)
{
    UWorld* W = GetWorld();
    if (!W || !Thrower || !Thrower->InventoryComp) { SC_DECISION_CHANGE(ItemExit, "UCaptureSubsystem::Throw", false, "W_Thrower_Thrower_InventoryComp", TEXT("")); return false; }
    const FName DevName = FItemRegistry::Get(ItemId).CaptureDeviceId;
    const Capture::FDevice* Dev = Capture::FindDevice(U8(DevName.ToString()));
    if (!Dev) { SC_DECISION_CHANGE(ItemExit, "UCaptureSubsystem::Throw", false, "Dev", TEXT("")); return false; }
    if (Thrower->CompanionSpace.IsFull())
    {
        TMap<FString, FString> A; A.Add(TEXT("count"), FString::FromInt(Thrower->CompanionSpace.Count())); A.Add(TEXT("cap"), FString::FromInt(Thrower->CompanionSpace.Capacity));
        BroadcastHooks::Send(Thrower, TEXT("capture_space_full"), A);
        SC_EXIT(ItemExit, "UCaptureSubsystem::Throw", "Thrower_CompanionSpace_IsFull");
        return false;
    }
    APlayerController* PC = Cast<APlayerController>(Thrower->GetController());
    if (!PC) { SC_DECISION_CHANGE(ItemExit, "UCaptureSubsystem::Throw", false, "PC", TEXT("")); return false; }
    FVector CamLoc; FRotator CamRot;
    PC->GetPlayerViewPoint(CamLoc, CamRot);
    const FVector Dir = CamRot.Vector();
    const FVector SpawnPos = Thrower->GetActorLocation() + Thrower->GetActorForwardVector() * WorldScale::GeCm(0.75f) + FVector(0.f, 0.f, WorldScale::GeCm(1.0f));
    ACaptureProjectile* P = W->SpawnActor<ACaptureProjectile>(ACaptureProjectile::StaticClass(), SpawnPos, FRotator::ZeroRotator);
    if (!P) { SC_DECISION_CHANGE(ItemExit, "UCaptureSubsystem::Throw", false, "P", TEXT("")); return false; }
    if (!Thrower->InventoryComp->Consume(HotbarIdx, 1)) { SC_EXIT(ItemExit, "UCaptureSubsystem::Throw", "Thrower_InventoryComp_Consume_HotbarIdx_1"); P->Destroy(); return false; }
    P->Init(this, ItemId, DevName, Thrower, Dir * WorldScale::GeCm(Dev->ThrowSpeedUnits) + FVector(0.f, 0.f, WorldScale::GeCm(1.5f)), WorldScale::GeCm(Dev->RangeUnits));
    return true;
}

void UCaptureSubsystem::RefundItem(EItemId ItemId, const FVector& At)
{
    UWorld* W = GetWorld();
    AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(W);
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    UDroppedItemManager* Drop = W ? W->GetSubsystem<UDroppedItemManager>() : nullptr;
    if (TW && Drop) Drop->SpawnDrop(ItemId, 1, WorldScale::WorldToTile(At, TW->Height));
}

void UCaptureSubsystem::OnProjectileMiss(FName DeviceId, EItemId ItemId, const FVector& At)
{
    const Capture::FDevice* Dev = Capture::FindDevice(U8(DeviceId.ToString()));
    if (Dev && FMath::FRand() < Dev->RecoverOnMiss) RefundItem(ItemId, At);   // 落空：捆繩 50%、網 100% 可撿回
}

void UCaptureSubsystem::OnProjectileHit(FName DeviceId, EItemId ItemId, AActor* ThrowerActor, AActor* TargetActor, const FVector& At)
{
    const Capture::FDevice* Dev = Capture::FindDevice(U8(DeviceId.ToString()));
    ICapturable* T = CaptureUtil::AsCapturable(TargetActor);
    ASkillCreatorCharacter* Thrower = Cast<ASkillCreatorCharacter>(ThrowerActor);
    if (!Dev || !T || !Thrower) { SC_EXIT(ItemExit, "UCaptureSubsystem::OnProjectileHit", "Dev_T_Thrower"); RefundItem(ItemId, At); return; }
    const FString Name = T->GetCaptureDisplayName();

    // 道具與目標是否相符：捆繩捕獸與 NPC、網只捕小生物
    if (!Capture::DeviceAccepts(Dev->Kind, T->GetCaptureTarget()))
    {
        TMap<FString, FString> A; A.Add(TEXT("name"), Name);
        A.Add(TEXT("why"), Dev->Kind == Capture::Device::Net ? TEXT("這個網只能捕捉小生物") : TEXT("請用網來捕捉小生物"));
        BroadcastHooks::Send(Thrower, TEXT("capture_wrong_device"), A);
        RefundItem(ItemId, At);   // 用錯道具：不消耗
        SC_EXIT(ItemExit, "UCaptureSubsystem::OnProjectileHit", "Capture_DeviceAccepts_Dev_Kind_T_GetCaptureTarget");
        return;
    }
    if (Thrower->CompanionSpace.IsFull())
    {
        TMap<FString, FString> A; A.Add(TEXT("count"), FString::FromInt(Thrower->CompanionSpace.Count())); A.Add(TEXT("cap"), FString::FromInt(Thrower->CompanionSpace.Capacity));
        BroadcastHooks::Send(Thrower, TEXT("capture_space_full"), A);
        RefundItem(ItemId, At);
        SC_EXIT(ItemExit, "UCaptureSubsystem::OnProjectileHit", "Thrower_CompanionSpace_IsFull");
        return;
    }

    // 力：道具基礎值經過裝備、天氣、狀態修飾
    const bool bNet = Dev->Kind == Capture::Device::Net;
    const float Power = ToolPowerAdapter::Get(Thrower, bNet ? FName(TEXT("net")) : FName(TEXT("capture")), Dev->Power);

    Capture::FOutput Out;
    if (bNet) Out = Capture::EvaluateNet(Power, T->GetCaptureLimit(), T->GetCaptureBonusPct());
    else
    {
        Capture::FInput In;
        In.Power = Power; In.Limit = T->GetCaptureLimit(); In.HpFrac = T->GetCaptureHpFrac(); In.BonusPct = T->GetCaptureBonusPct();
        In.Curve = Capture::FindCurve(U8(T->GetCaptureCurveId().ToString())); In.bCalamity = T->GetCaptureCurveId() == TEXT("calamity");
        // 狀態倍率：睡眠（NPC 睡著的版本之後接）＋異常狀態（麻痺、石化、冰凍、恐懼、暈眩；其他減益＝1.1）
        std::vector<std::string> St; int32 OtherDebuffs = 0;
        if (T->IsCaptureAsleep()) St.push_back("Sleep");
        if (const USpecialStatusComponent* SS = TargetActor->FindComponentByClass<USpecialStatusComponent>())
        {
            TArray<FStatusDisplaySnapshot> Snap; SS->GetStatusSnapshots(Snap);
            for (const FStatusDisplaySnapshot& X : Snap)
            {
                const FString Id = X.StatusId.ToString();
                if (Id == TEXT("Paralysis")) St.push_back("Paralysis");
                else if (Id == TEXT("Petrification")) St.push_back("Petrify");
                else if (Id == TEXT("Frozen")) St.push_back("Freeze");
                else if (Id == TEXT("Fear") || Id == TEXT("ExtremeFear")) St.push_back("Fear");
                else if (Id == TEXT("Dizzy")) St.push_back("Stun");
                else if (X.Polarity == EAbnormalPolarity::Negative) ++OtherDebuffs;
            }
        }
        In.StatusMul = Capture::StatusMul(St, OtherDebuffs);
        Out = Capture::Evaluate(In);
    }
    if (!Out.bCanAttempt)
    {
        TMap<FString, FString> A; A.Add(TEXT("name"), Name);
        BroadcastHooks::Send(Thrower, bNet ? TEXT("net_too_weak") : TEXT("capture_no_power"), A);
        RefundItem(ItemId, At);   // 捕捉力不足：不判定、不消耗
        SC_EXIT(ItemExit, "UCaptureSubsystem::OnProjectileHit", "Out_bCanAttempt");
        return;
    }

    FSession S;
    S.Target = TargetActor; S.Thrower = Thrower; S.ItemId = ItemId; S.DeviceId = DeviceId; S.bNet = bNet; S.Chance = Out.Chance; S.Location = At;
    if (bNet) { S.FailShake = FMath::FRand() < Out.Chance ? 0 : 1; S.ResolveAt = NetResolveSeconds; }
    else
    {
        float Rolls[Capture::Shakes];
        for (int32 i = 0; i < Capture::Shakes; ++i) Rolls[i] = FMath::FRand();
        S.FailShake = Capture::RunShakes(Out.ShakeChance, Rolls);
        // 成功＝三次都過，在第 3 次收緊結束時揭曉；失敗＝在第 n 次收緊到一半時掙脫
        S.ResolveAt = S.FailShake == 0 ? Capture::Shakes * Capture::ShakeSeconds : (static_cast<float>(S.FailShake) - 0.5f) * Capture::ShakeSeconds;
    }
    T->OnCaptureBegin(S.ResolveAt + 0.2f);   // 被捆住定身
    Sessions.Add(S);
}

void UCaptureSubsystem::Tick(float DeltaTime)
{
    for (int32 i = Sessions.Num() - 1; i >= 0; --i)
    {
        FSession& S = Sessions[i];
        S.Elapsed += DeltaTime;
        if (!S.Target.IsValid() || !S.Thrower.IsValid()) { SC_EXIT(ItemExit, "UCaptureSubsystem::Tick", "S_Target_IsValid_S_Thrower_IsValid"); Sessions.RemoveAt(i); continue; }
        if (S.Elapsed < S.ResolveAt) { SC_EXIT(ItemExit, "UCaptureSubsystem::Tick", "S_Elapsed_S_ResolveAt"); continue; }
        FSession Done = S;
        Sessions.RemoveAt(i);
        Resolve(Done);
    }
}

void UCaptureSubsystem::Resolve(FSession& S)
{
    AActor* TargetActor = S.Target.Get();
    ASkillCreatorCharacter* Thrower = Cast<ASkillCreatorCharacter>(S.Thrower.Get());
    ICapturable* T = CaptureUtil::AsCapturable(TargetActor);
    if (!TargetActor || !Thrower || !T) { SC_DECISION_CHANGE(ItemExit, "UCaptureSubsystem::Resolve", false, "TargetActor_Thrower_T", TEXT("")); return; }
    const Capture::FDevice* Dev = Capture::FindDevice(U8(S.DeviceId.ToString()));
    const FString Name = T->GetCaptureDisplayName();
    const FVector Loc = TargetActor->GetActorLocation();
    const bool bNpc = T->GetCaptureTarget() == Capture::Target::Npc;

    // 目擊者（給通緝系統）：目標周圍的其他 NPC；這裡只收集，不判斷視線與法律
    TArray<AActor*> Witnesses;
    if (bNpc && GetWorld())
        for (TActorIterator<ANPCCharacter> It(GetWorld()); It; ++It)
            if (*It != TargetActor && FVector::DistSquared(It->GetActorLocation(), Loc) <= FMath::Square(WorldScale::GeCm(Capture::WitnessRadiusUnits))) Witnesses.Add(*It);

    if (S.FailShake == 0)
    {
        Companion::FRecord R;
        T->FillCompanionRecord(R);
        R.RecordId = U8(FGuid::NewGuid().ToString(EGuidFormats::Digits));
        R.DeviceId = U8(S.DeviceId.ToString());
        if (const UGameInstance* GI = GetWorld()->GetGameInstance()) if (const UGameClockSubsystem* Clk = GI->GetSubsystem<UGameClockSubsystem>()) R.CapturedAtTicks = Clk->TotalTicks;
        if (const ASkillCreatorGameMode* GM = GetWorld()->GetAuthGameMode<ASkillCreatorGameMode>()) R.CapturedWorldId = U8(GM->GetCurrentWorldSave().Id);
        if (!Thrower->CompanionSpace.Add(R))   // 飛行途中空間被占滿了：當失敗處理（退回道具）
        {
            T->OnCaptureFailed(Thrower);
            RefundItem(S.ItemId, Loc);
            SC_EXIT(ItemExit, "UCaptureSubsystem::Resolve", "Thrower_CompanionSpace_Add_R");
            return;
        }
        TMap<FString, FString> A; A.Add(TEXT("name"), Name);
        BroadcastHooks::Send(Thrower, TEXT("capture_success"), A);
        if (bNpc) OnNpcCaptureAttempt.Broadcast(Thrower, TargetActor, Witnesses, Loc, true);
        T->OnCaptureSucceeded(Thrower);   // 從世界移除（不掉落、不給經驗）
        SC_EXIT(ItemExit, "UCaptureSubsystem::Resolve", "S_FailShake_0");
        return;
    }

    // 失敗：掙脫
    TMap<FString, FString> A; A.Add(TEXT("name"), Name); A.Add(TEXT("shake"), FString::FromInt(S.FailShake));
    BroadcastHooks::Send(Thrower, TEXT("capture_fail"), A);
    T->OnCaptureFailed(Thrower);
    if (bNpc) OnNpcCaptureAttempt.Broadcast(Thrower, TargetActor, Witnesses, Loc, false);
    if (Dev && S.bNet && FMath::FRand() >= Dev->BreakOnUse) RefundItem(S.ItemId, Loc);   // 網沒破（70%／85%）：掉在地上可撿回；捆繩一定消耗
}

// ── console：Capture.Dump（眷屬空間數量）、Capture.Critter <Id>（在玩家前方生一隻小生物，測試用）──
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "UCritterSubsystem.h"
static FAutoConsoleCommandWithWorldAndArgs GCaptureDumpCmd(TEXT("Capture.Dump"), TEXT("列出眷屬空間（總數、容量、各分類數量）"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W)
    {
        ASkillCreatorCharacter* P = W ? Cast<ASkillCreatorCharacter>(UGameplayStatics::GetPlayerPawn(W, 0)) : nullptr;
        if (!P) { SC_DIAG(Capture, Info, TEXT("找不到玩家")); return; }
        const Companion::FSpace& S = P->CompanionSpace;
        SC_DIAG(Capture, Info, TEXT("眷屬空間 %d／%d　NPC %d　獸 %d　小生物 %d"), S.Count(), S.Capacity, S.CountOf("npc"), S.CountOf("beast"), S.CountOf("critter"));
        for (const Companion::FRecord* R : S.Filter())
            SC_DIAG(Capture, Info, TEXT(" %s　%s　%s　%s　HP %.0f／%.0f"), UTF8_TO_TCHAR(R->Category.c_str()), UTF8_TO_TCHAR(R->DisplayName.c_str()), UTF8_TO_TCHAR(R->SpeciesId.c_str()), UTF8_TO_TCHAR(R->TierId.c_str()), R->Hp, R->MaxHp);
    }));
static FAutoConsoleCommandWithWorldAndArgs GCaptureCritterCmd(TEXT("Capture.Critter"), TEXT("在玩家前方 3 格生一隻小生物：Capture.Critter <Id，例 critter_rabbit>"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
    {
        const APawn* P = W ? UGameplayStatics::GetPlayerPawn(W, 0) : nullptr;
        UCritterSubsystem* CS = W ? W->GetSubsystem<UCritterSubsystem>() : nullptr;
        if (!P || !CS || Args.Num() < 1) { SC_DIAG(Capture, Info, TEXT("用法：Capture.Critter <Id>")); return; }
        CS->SpawnAt(FName(*Args[0]), P->GetActorLocation() + P->GetActorForwardVector() * WorldScale::GeCm(3.f));
    }));
