#include "UQuestSubsystem.h"
#include "DiagLog.h"
#include "EmotionHooks.h"
#include "UEffectPlayer.h"
#include "EffectIds.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "ASkillCreatorCharacter.h"
#include "ANPCCharacter.h"
#include "UInventoryComponent.h"
#include "UWalletComponent.h"
#include "UGameClockSubsystem.h"
#include "Currency.h"
#include "WorldScale.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

UQuestSubsystem* UQuestSubsystem::Get(const UObject* Ctx)
{
    const UWorld* W = Ctx ? GEngine->GetWorldFromContextObject(Ctx, EGetWorldErrorMode::ReturnNull) : nullptr;
    UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
    return GI ? GI->GetSubsystem<UQuestSubsystem>() : nullptr;
}

int64 UQuestSubsystem::NowTick() const
{
    if (const UGameInstance* GI = GetGameInstance())
        if (const UGameClockSubsystem* C = GI->GetSubsystem<UGameClockSubsystem>()) { SC_EXIT(RuntimeExit, "UQuestSubsystem::NowTick", "const_UGameClockSubsystem_C_GI_GetSubsystem_UGameClockSu"); return C->TotalTicks; }
    return 0;
}

FQuestInstance* UQuestSubsystem::Find(FName Id)
{
    for (FQuestInstance& Q : Quests) if (Q.Id == Id) return &Q;
    return nullptr;
}

FQuestInstance* UQuestSubsystem::FindActiveFrom(FName GiverId)
{
    for (FQuestInstance& Q : Quests) if (Q.GiverId == GiverId && Q.State == EQuestState::Active) return &Q;
    return nullptr;
}

int32 UQuestSubsystem::ActiveCount() const { int32 N = 0; for (const FQuestInstance& Q : Quests) if (Q.State == EQuestState::Active) ++N; return N; }
int32 UQuestSubsystem::TrackedCount() const { int32 N = 0; for (const FQuestInstance& Q : Quests) if (Q.State == EQuestState::Active && Q.bTracked) ++N; return N; }

bool UQuestSubsystem::Accept(const FQuestInstance& In, int64 Now)
{
    FQuestInstance Q = In;
    Q.State = EQuestState::Active;
    Q.DeadlineTick = Q.DeadlineDays > 0.f ? Now + static_cast<int64>(Q.DeadlineDays * UGameClockSubsystem::TicksPerDay) : 0;
    for (int32& P : Q.Progress) P = 0;
    Q.bTracked = TrackedCount() < Quest::MaxTracked;   // 沒滿 3 個就自動追蹤
    if (FQuestInstance* Old = Find(Q.Id))
    {
        if (Old->State != EQuestState::Abandoned) { SC_EXIT(RuntimeExit, "UQuestSubsystem::Accept", "Old_State_EQuestState_Abandoned"); return false; }
        *Old = Q;
    }
    else Quests.Add(Q);
    bHasOffer = false;
    return true;
}

void UQuestSubsystem::Abandon(FName Id)
{
    if (FQuestInstance* Q = Find(Id)) if (Q->State == EQuestState::Active) { Q->State = EQuestState::Abandoned; Q->bTracked = false; for (int32& P : Q->Progress) P = 0; }
}

bool UQuestSubsystem::SetTracked(FName Id, bool bTrack)
{
    FQuestInstance* Q = Find(Id);
    if (!Q || Q->State != EQuestState::Active) { SC_EXIT(RuntimeExit, "UQuestSubsystem::SetTracked", "Q_Q_State_EQuestState_Active"); return false; }
    if (bTrack && !Q->bTracked && TrackedCount() >= Quest::MaxTracked) { SC_EXIT(RuntimeExit, "UQuestSubsystem::SetTracked", "bTrack_Q_bTracked_TrackedCount_Quest_MaxTracked"); return false; }
    Q->bTracked = bTrack;
    return true;
}

void UQuestSubsystem::NotifyKill(FName Target)
{
    for (FQuestInstance& Q : Quests)
    {
        if (Q.State != EQuestState::Active) { SC_EXIT(RuntimeExit, "UQuestSubsystem::NotifyKill", "Q_State_EQuestState_Active"); continue; }
        for (int32 i = 0; i < Q.Objectives.Num(); ++i)
            if (Q.Objectives[i].Type == TEXT("Hunt") && Q.Objectives[i].Target == Target && Q.Progress.IsValidIndex(i))
                Q.Progress[i] = FMath::Min(Q.Progress[i] + 1, Q.Objectives[i].Count);
    }
}

void UQuestSubsystem::NotifyGather(FName Mat)
{
    for (FQuestInstance& Q : Quests)
    {
        if (Q.State != EQuestState::Active) { SC_EXIT(RuntimeExit, "UQuestSubsystem::NotifyGather", "Q_State_EQuestState_Active"); continue; }
        for (int32 i = 0; i < Q.Objectives.Num(); ++i)
            if (Q.Objectives[i].Type == TEXT("Gather") && Q.Objectives[i].Target == Mat && Q.Progress.IsValidIndex(i))
                Q.Progress[i] = FMath::Min(Q.Progress[i] + 1, Q.Objectives[i].Count);
    }
}

void UQuestSubsystem::NotifyCraft(EItemId Item, int32 Count)
{
    for (FQuestInstance& Q : Quests)
    {
        if (Q.State != EQuestState::Active) { SC_EXIT(RuntimeExit, "UQuestSubsystem::NotifyCraft", "Q_State_EQuestState_Active"); continue; }
        for (int32 i = 0; i < Q.Objectives.Num(); ++i)
            if (Q.Objectives[i].Type == TEXT("Craft") && Q.Objectives[i].Item == Item && Q.Progress.IsValidIndex(i))
                Q.Progress[i] = FMath::Min(Q.Progress[i] + Count, Q.Objectives[i].Count);
    }
}

void UQuestSubsystem::UpdateReach(const FIntVector& P)
{
    const float R = WorldScale::Units(Quest::ReachRadiusUnits);
    for (FQuestInstance& Q : Quests)
    {
        if (Q.State != EQuestState::Active) { SC_EXIT(RuntimeExit, "UQuestSubsystem::UpdateReach", "Q_State_EQuestState_Active"); continue; }
        for (int32 i = 0; i < Q.Objectives.Num(); ++i)
        {
            if (Q.Objectives[i].Type != TEXT("Reach") || !Q.Progress.IsValidIndex(i) || Q.Progress[i] >= 1) { SC_EXIT(RuntimeExit, "UQuestSubsystem::UpdateReach", "Q_Objectives_i_Type_TEXT_Reach_Q_Progress_IsValidIndex_i"); continue; }
            const float Dx = static_cast<float>(P.X - Q.Objectives[i].Pos.X), Dz = static_cast<float>(P.Z - Q.Objectives[i].Pos.Z);
            if (Dx * Dx + Dz * Dz <= R * R) Q.Progress[i] = 1;
        }
    }
}

void UQuestSubsystem::ExpireOverdue(int64 Now)
{
    for (FQuestInstance& Q : Quests)
        if (Q.State == EQuestState::Active && Q.DeadlineTick > 0 && Now > Q.DeadlineTick)
        {
            Q.State = EQuestState::Failed; Q.bTracked = false;
            if (UWorld* W = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr) EmotionHooks::Send(W->GetFirstPlayerController() ? W->GetFirstPlayerController()->GetPawn() : nullptr, TEXT("quest_failed"));   // 情緒：任務逾時失敗
        }
}

int32 UQuestSubsystem::CountInBag(const ASkillCreatorCharacter* P, EItemId Item)
{
    int32 N = 0;
    if (P && P->InventoryComp) for (const FItemStack& S : P->InventoryComp->Slots) if (S.ItemId == Item) N += S.Count;
    return N;
}

bool UQuestSubsystem::CanComplete(FName Id, const ASkillCreatorCharacter* P) const
{
    for (const FQuestInstance& Q : Quests)
        if (Q.Id == Id && Q.State == EQuestState::Active)
            return Quest::AllDone(Q, [P](EItemId I) { return CountInBag(P, I); });
    return false;
}

bool UQuestSubsystem::Complete(FName Id, ASkillCreatorCharacter* P, ANPCCharacter* Giver, FString& OutMsg)
{
    FQuestInstance* Q = Find(Id);
    if (!Q || Q->State != EQuestState::Active || !P) { SC_EXIT(RuntimeExit, "UQuestSubsystem::Complete", "Q_Q_State_EQuestState_Active_P"); OutMsg = TEXT("沒有這個任務。"); return false; }
    if (!CanComplete(Id, P)) { SC_EXIT(RuntimeExit, "UQuestSubsystem::Complete", "CanComplete_Id_P"); OutMsg = TEXT("還沒完成。"); return false; }
    // Collect：從背包扣
    for (const FQuestObjective& O : Q->Objectives)
    {
        if (O.Type != TEXT("Collect") || !P->InventoryComp) { SC_EXIT(RuntimeExit, "UQuestSubsystem::Complete", "O_Type_TEXT_Collect_P_InventoryComp"); continue; }
        int32 Left = O.Count;
        for (int32 i = 0; i < P->InventoryComp->Slots.Num() && Left > 0; ++i)
            if (P->InventoryComp->Slots[i].ItemId == O.Item)
            { const int32 T = FMath::Min(Left, P->InventoryComp->Slots[i].Count); P->InventoryComp->Consume(i, T); Left -= T; }
    }
    if (P->WalletComp) P->WalletComp->Wallet.AddVP(Q->RewardVP);
    P->GainXp(static_cast<float>(Q->RewardXp));
    if (Giver) Giver->AddAffection(static_cast<float>(Q->RewardAffection));
    Q->State = EQuestState::Completed; Q->bTracked = false;
    UEffectPlayer::PlayAttached(P, FName(EffectId::QuestDone), P->GetRootComponent());   // 特效：完成任務（2027-01-02）
    EmotionHooks::Send(P, TEXT("quest_done"));          // 情緒（2026-12-31）：完成任務；委託人道謝
    EmotionHooks::Send(P, TEXT("praised"), 0.8f);
    OutMsg = FString::Printf(TEXT("任務完成：%s　獎勵 %s、經驗 %d、好感 +%d"), *Q->Title, *FCurrencyRegistry::Describe(Q->RewardVP), Q->RewardXp, Q->RewardAffection);
    return true;
}

void UQuestSubsystem::FillSave(TArray<FString>& Out) const
{
    Out.Reset();
    for (const FQuestInstance& Q : Quests) Out.Add(Quest::Serialize(Q));
}

void UQuestSubsystem::ApplySave(const TArray<FString>& In)
{
    Quests.Reset();
    for (const FString& S : In) { FQuestInstance Q; if (Quest::Deserialize(S, Q)) Quests.Add(Q); }
}
