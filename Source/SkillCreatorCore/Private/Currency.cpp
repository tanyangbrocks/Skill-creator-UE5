#include "Currency.h"
#include "DiagLog.h"

static TArray<FDenomination> BuildDenominations()
{
    TArray<FDenomination> Out;
    auto Add = [&Out](const TCHAR* Id, const TCHAR* Cur, EItemId Item, int64 VP, float W, int32 Tier, const TCHAR* Name)
    {
        FDenomination D; D.Id = FName(Id); D.CurrencyId = FName(Cur); D.Item = Item; D.VP = VP; D.WeightKg = W; D.Tier = Tier; D.Name = FText::FromString(Name);
        Out.Add(MoveTemp(D));
    };
    // 銅錢 3 階（名稱暫名；×100 進階）
    Add(TEXT("Coin_Copper_1"), TEXT("copper"), EItemId::CoinCopper1, 1,       0.004f, 1, TEXT("銅錢(小)"));
    Add(TEXT("Coin_Copper_2"), TEXT("copper"), EItemId::CoinCopper2, 100,     0.004f, 2, TEXT("銅錢(中)"));
    Add(TEXT("Coin_Copper_3"), TEXT("copper"), EItemId::CoinCopper3, 10000,   0.006f, 3, TEXT("銅錢(大)"));
    // 泰克通用幣：固定 1,000 VP
    Add(TEXT("Coin_Tech"),     TEXT("tech"),   EItemId::CoinTech,    1000,    0.005f, 1, TEXT("泰克幣"));
    // 魔晶 5 種：10^4、10^6、10^8、10^10、10^12
    Add(TEXT("Coin_Mana_1"),   TEXT("mana"),   EItemId::CoinMana1,   10000LL,           0.010f, 1, TEXT("魔晶白"));
    Add(TEXT("Coin_Mana_2"),   TEXT("mana"),   EItemId::CoinMana2,   1000000LL,         0.015f, 2, TEXT("魔晶綠"));
    Add(TEXT("Coin_Mana_3"),   TEXT("mana"),   EItemId::CoinMana3,   100000000LL,       0.020f, 3, TEXT("魔晶藍"));
    Add(TEXT("Coin_Mana_4"),   TEXT("mana"),   EItemId::CoinMana4,   10000000000LL,     0.025f, 4, TEXT("魔晶紫"));
    Add(TEXT("Coin_Mana_5"),   TEXT("mana"),   EItemId::CoinMana5,   1000000000000LL,   0.030f, 5, TEXT("魔晶紅"));
    // 靈石 4 品質：10^5、10^7、10^9、10^11（靈石下 ≈ 10 個魔晶白）
    Add(TEXT("Coin_Spirit_1"), TEXT("spirit"), EItemId::CoinSpirit1, 100000LL,          0.050f, 1, TEXT("靈石(下)"));
    Add(TEXT("Coin_Spirit_2"), TEXT("spirit"), EItemId::CoinSpirit2, 10000000LL,        0.060f, 2, TEXT("靈石(中)"));
    Add(TEXT("Coin_Spirit_3"), TEXT("spirit"), EItemId::CoinSpirit3, 1000000000LL,      0.070f, 3, TEXT("靈石(上)"));
    Add(TEXT("Coin_Spirit_4"), TEXT("spirit"), EItemId::CoinSpirit4, 100000000000LL,    0.080f, 4, TEXT("靈石(極品)"));
    Out.Sort([](const FDenomination& A, const FDenomination& B) { return A.VP < B.VP; });
    return Out;
}

const TArray<FDenomination>& FCurrencyRegistry::All()
{
    static const TArray<FDenomination> T = BuildDenominations();
    return T;
}

const FDenomination* FCurrencyRegistry::FindByItem(EItemId Item)
{
    for (const FDenomination& D : All()) if (D.Item == Item) return &D;
    return nullptr;
}

int64 FCurrencyRegistry::ValueOf(EItemId Item)
{
    const FDenomination* D = FindByItem(Item);
    return D ? D->VP : 0;
}

FString FCurrencyRegistry::Describe(int64 VP, FName CurrencyId)
{
    if (CurrencyId.IsNone()) CurrencyId = TEXT("copper");
    TArray<const FDenomination*> Ds;
    for (const FDenomination& D : All()) if (D.CurrencyId == CurrencyId) Ds.Add(&D);
    if (Ds.IsEmpty() || VP <= 0) { SC_EXIT(CoreExit, "FCurrencyRegistry::Describe", "Ds_IsEmpty_VP_0"); return TEXT("0"); }
    FString Out;
    for (int32 i = Ds.Num() - 1; i >= 0; --i)
    {
        const int64 N = VP / Ds[i]->VP;
        if (N <= 0) { SC_EXIT(CoreExit, "FCurrencyRegistry::Describe", "N_0"); continue; }
        VP -= N * Ds[i]->VP;
        if (!Out.IsEmpty()) Out += TEXT(" ");
        Out += FString::Printf(TEXT("%lld %s"), N, *Ds[i]->Name.ToString());
    }
    if (VP > 0) { if (!Out.IsEmpty()) Out += TEXT(" "); Out += FString::Printf(TEXT("%lld VP"), VP); }   // 不到最低階的零頭
    return Out;
}

// ── 錢袋 ───────────────────────────────────────────────────────────────────

int64 FWallet::TotalVP() const
{
    int64 T = 0;
    for (const TPair<EItemId, int32>& P : Counts) T += FCurrencyRegistry::ValueOf(P.Key) * P.Value;
    return T;
}

bool FWallet::Add(EItemId Item, int32 N)
{
    if (N <= 0 || !FCurrencyRegistry::IsCoin(Item)) { SC_EXIT(CoreExit, "FWallet::Add", "N_0_FCurrencyRegistry_IsCoin_Item"); return false; }
    int32& C = Counts.FindOrAdd(Item);
    if (C + N > FCurrencyRegistry::MaxPerSlot) { SC_EXIT(CoreExit, "FWallet::Add", "C_N_FCurrencyRegistry_MaxPerSlot"); return false; }
    C += N;
    return true;
}

bool FWallet::Remove(EItemId Item, int32 N)
{
    int32* C = Counts.Find(Item);
    if (N <= 0 || !C || *C < N) { SC_EXIT(CoreExit, "FWallet::Remove", "N_0_C_C_N"); return false; }
    *C -= N;
    if (*C == 0) Counts.Remove(Item);
    return true;
}

bool FWallet::AddVP(int64 VP, FName CurrencyId)
{
    if (CurrencyId.IsNone()) CurrencyId = TEXT("copper");
    bool bAll = true;
    const TArray<FDenomination>& All = FCurrencyRegistry::All();
    for (int32 i = All.Num() - 1; i >= 0 && VP > 0; --i)
    {
        if (All[i].CurrencyId != CurrencyId) { SC_EXIT(CoreExit, "FWallet::AddVP", "All_i_CurrencyId_CurrencyId"); continue; }
        int64 N = VP / All[i].VP;
        if (N <= 0) { SC_EXIT(CoreExit, "FWallet::AddVP", "N_0"); continue; }
        const int32 Room = FCurrencyRegistry::MaxPerSlot - CountOf(All[i].Item);
        const int32 Put = static_cast<int32>(FMath::Min<int64>(N, Room));
        if (Put > 0) Add(All[i].Item, Put);
        if (Put < N) bAll = false;
        VP -= static_cast<int64>(Put) * All[i].VP;
        if (Put < N) VP -= (N - Put) * All[i].VP;   // 放不下的部分當作溢出（呼叫端可轉成掉落物），不再往低階拆
    }
    return bAll && VP == 0;
}

float FWallet::WeightKg() const
{
    float W = 0.f;
    for (const TPair<EItemId, int32>& P : Counts)
        if (const FDenomination* D = FCurrencyRegistry::FindByItem(P.Key)) W += D->WeightKg * P.Value;
    return W * FCurrencyRegistry::WalletWeightFactor;
}

// ── 付款與找零 ─────────────────────────────────────────────────────────────

namespace WalletPay
{
    // 從 Pool（面額→可用數量）選出總值 ≥ Amount 的組合；回傳選到的面額數量，失敗回空
    static bool PickPayment(const TMap<EItemId, int32>& Pool, int64 Amount, TMap<EItemId, int32>& OutUse)
    {
        OutUse.Reset();
        TMap<EItemId, int32> Left = Pool;
        int64 Remaining = Amount;
        const TArray<FDenomination>& All = FCurrencyRegistry::All();
        // ① 由大到小取整（只取不超過剩餘的面額）
        for (int32 i = All.Num() - 1; i >= 0 && Remaining > 0; --i)
        {
            const int32* Have = Left.Find(All[i].Item);
            if (!Have || *Have <= 0) { SC_EXIT(CoreExit, "FWallet::WeightKg", "Have_Have_0"); continue; }
            const int64 Need = Remaining / All[i].VP;
            const int32 Take = static_cast<int32>(FMath::Min<int64>(Need, *Have));
            if (Take <= 0) { SC_EXIT(CoreExit, "FWallet::WeightKg", "Take_0"); continue; }
            OutUse.FindOrAdd(All[i].Item) += Take;
            Left[All[i].Item] -= Take;
            Remaining -= static_cast<int64>(Take) * All[i].VP;
        }
        // ② 剩下的：用最小的「夠大」單枚；沒有就拿最大的不夠的繼續
        while (Remaining > 0)
        {
            const FDenomination* Best = nullptr;
            for (const FDenomination& D : All)   // 由小到大
            {
                const int32* Have = Left.Find(D.Item);
                if (Have && *Have > 0 && D.VP >= Remaining) { SC_EXIT(CoreExit, "FWallet::WeightKg", "Have_Have_0_D_VP_Remaining"); Best = &D; break; }
            }
            if (!Best)
                for (int32 i = All.Num() - 1; i >= 0; --i)
                {
                    const int32* Have = Left.Find(All[i].Item);
                    if (Have && *Have > 0) { SC_EXIT(CoreExit, "FWallet::WeightKg", "Have_Have_0"); Best = &All[i]; break; }
                }
            if (!Best) { SC_EXIT(CoreExit, "FWallet::WeightKg", "Best"); return false; }
            OutUse.FindOrAdd(Best->Item) += 1;
            Left[Best->Item] -= 1;
            Remaining -= Best->VP;
        }
        return true;
    }

    // 用 Pool 的實際面額湊出剛好 Amount（由大到小）；湊不出回 false
    static bool MakeChange(const TMap<EItemId, int32>& Pool, int64 Amount, TMap<EItemId, int32>& OutUse)
    {
        OutUse.Reset();
        int64 Remaining = Amount;
        const TArray<FDenomination>& All = FCurrencyRegistry::All();
        for (int32 i = All.Num() - 1; i >= 0 && Remaining > 0; --i)
        {
            const int32* Have = Pool.Find(All[i].Item);
            if (!Have || *Have <= 0) { SC_EXIT(CoreExit, "FWallet::WeightKg", "Have_Have_0"); continue; }
            const int32 Take = static_cast<int32>(FMath::Min<int64>(Remaining / All[i].VP, *Have));
            if (Take <= 0) { SC_EXIT(CoreExit, "FWallet::WeightKg", "Take_0"); continue; }
            OutUse.Add(All[i].Item, Take);
            Remaining -= static_cast<int64>(Take) * All[i].VP;
        }
        return Remaining == 0;
    }

    static int64 SumOf(const TMap<EItemId, int32>& M)
    {
        int64 T = 0;
        for (const TPair<EItemId, int32>& P : M) T += FCurrencyRegistry::ValueOf(P.Key) * P.Value;
        return T;
    }

    FResult CanPay(const FWallet& Payer, const FWallet& Payee, int64 AmountVP)
    {
        FResult R;
        if (AmountVP <= 0) { SC_EXIT(CoreExit, "FWallet::WeightKg", "AmountVP_0"); R.bOk = true; return R; }
        if (Payer.TotalVP() < AmountVP) { SC_EXIT(CoreExit, "FWallet::WeightKg", "Payer_TotalVP_AmountVP"); R.Reason = FText::FromString(TEXT("錢不夠")); return R; }
        TMap<EItemId, int32> Use;
        if (!PickPayment(Payer.Counts, AmountVP, Use)) { SC_EXIT(CoreExit, "FWallet::WeightKg", "PickPayment_Payer_Counts_AmountVP_Use"); R.Reason = FText::FromString(TEXT("錢不夠")); return R; }
        const int64 Paid = SumOf(Use);
        const int64 Change = Paid - AmountVP;
        if (Change > 0)
        {
            TMap<EItemId, int32> ChangeCoins;
            if (!MakeChange(Payee.Counts, Change, ChangeCoins)) { SC_EXIT(CoreExit, "FWallet::WeightKg", "MakeChange_Payee_Counts_Change_ChangeCoins"); R.Reason = FText::FromString(TEXT("對方找不開")); return R; }
        }
        // 對方錢袋放得下嗎（單格上限）
        for (const TPair<EItemId, int32>& P : Use)
            if (Payee.CountOf(P.Key) + P.Value > FCurrencyRegistry::MaxPerSlot) { SC_EXIT(CoreExit, "FWallet::WeightKg", "Payee_CountOf_P_Key_P_Value_FCurrencyRegistry_MaxPerSlot"); R.Reason = FText::FromString(TEXT("對方錢袋放不下")); return R; }
        R.bOk = true; R.ChangeVP = Change;
        return R;
    }

    FResult Pay(FWallet& Payer, FWallet& Payee, int64 AmountVP)
    {
        FResult R = CanPay(Payer, Payee, AmountVP);
        if (!R.bOk || AmountVP <= 0) { SC_EXIT(CoreExit, "FWallet::WeightKg", "R_bOk_AmountVP_0"); return R; }
        TMap<EItemId, int32> Use, ChangeCoins;
        PickPayment(Payer.Counts, AmountVP, Use);
        if (R.ChangeVP > 0) MakeChange(Payee.Counts, R.ChangeVP, ChangeCoins);
        // 一次性改兩邊（前面已確認都做得到）
        for (const TPair<EItemId, int32>& P : Use) { Payer.Remove(P.Key, P.Value); Payee.Add(P.Key, P.Value); }
        for (const TPair<EItemId, int32>& P : ChangeCoins) { Payee.Remove(P.Key, P.Value); Payer.Add(P.Key, P.Value); }
        return R;
    }
}
