#include "UWalletComponent.h"
#include "DiagLog.h"

int32 UWalletComponent::AddCoins(EItemId Item, int32 Count)
{
    if (Count <= 0 || !FCurrencyRegistry::IsCoin(Item)) { SC_EXIT(RuntimeExit, "UWalletComponent::AddCoins", "Count_0_FCurrencyRegistry_IsCoin_Item"); return Count; }
    const int32 Room = FCurrencyRegistry::MaxPerSlot - Wallet.CountOf(Item);
    const int32 Put = FMath::Clamp(Count, 0, Room);
    if (Put > 0) Wallet.Add(Item, Put);
    return Count - Put;
}

void UWalletComponent::FillSave(TMap<FName, int32>& Out) const
{
    Out.Reset();
    for (const TPair<EItemId, int32>& P : Wallet.Counts)
        if (const FDenomination* D = FCurrencyRegistry::FindByItem(P.Key)) Out.Add(D->Id, P.Value);
}

void UWalletComponent::ApplySave(const TMap<FName, int32>& In)
{
    Wallet.Counts.Reset();
    for (const TPair<FName, int32>& P : In)
        for (const FDenomination& D : FCurrencyRegistry::All())
            if (D.Id == P.Key) { SC_EXIT(RuntimeExit, "UWalletComponent::ApplySave", "D_Id_P_Key"); Wallet.Add(D.Item, FMath::Clamp(P.Value, 0, FCurrencyRegistry::MaxPerSlot)); break; }
}
