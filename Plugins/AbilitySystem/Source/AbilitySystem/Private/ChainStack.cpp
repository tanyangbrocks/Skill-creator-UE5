#include "ChainStack.h"
#include "DiagLog.h"

int32 FChainStack::Declare(FChainLayer Layer)
{
    if (!CanDeclare()) { SC_EXIT(SpellExit, "FChainStack::Declare", "CanDeclare"); return INDEX_NONE; }
    Layer.Id = NextId++;
    Layer.bResolved = false;
    Timer = FMath::Max(0.f, Layer.WindowSec);   // 每次有新層加入，窗口重新計時
    CurrentWindow = Timer;
    const int32 Id = Layer.Id;
    Layers.Add(MoveTemp(Layer));
    return Id;
}

void FChainStack::Tick(float DeltaTime)
{
    if (!IsOpen()) { SC_EXIT(SpellExit, "FChainStack::Tick", "IsOpen"); return; }
    Timer -= DeltaTime;
    if (Timer <= 0.f) Resolve();
}

void FChainStack::CloseAndResolve()
{
    if (IsOpen()) Resolve();
}

void FChainStack::CancelLayer(FChainLayer& L, bool bSuppressed)
{
    if (L.bNegated || L.bSuppressed || L.bResolved) { SC_EXIT(SpellExit, "FChainStack::CancelLayer", "L_bNegated_L_bSuppressed_L_bResolved"); return; }
    if (bSuppressed) L.bSuppressed = true; else L.bNegated = true;
    if (L.OnCancelled) L.OnCancelled(bSuppressed);
    if (OnLayerFinished) OnLayerFinished(L, bSuppressed ? EChainOutcome::Suppressed : EChainOutcome::Negated);
}

void FChainStack::Resolve()
{
    bResolving = true;   // 結算中：不可再宣告
    // 優先級壓制：別人的某一層優先級比這一層高，這一層不結算（§11.1「高優先級直接壓制，不進入連鎖」）
    for (FChainLayer& L : Layers)
        for (const FChainLayer& Other : Layers)
            if (Other.OwnerKey != L.OwnerKey && Other.Priority > L.Priority) { SC_EXIT(SpellExit, "FChainStack::Resolve", "Other_OwnerKey_L_OwnerKey_Other_Priority_L_Priority"); CancelLayer(L, /*bSuppressed=*/true); break; }
    // 由頂端往底部結算（LIFO）；結算過程中上層可以無效化下層
    for (int32 i = Layers.Num() - 1; i >= 0; --i)
    {
        FChainLayer& L = Layers[i];
        if (L.bNegated || L.bSuppressed) { SC_EXIT(SpellExit, "FChainStack::Resolve", "L_bNegated_L_bSuppressed"); continue; }
        L.bResolved = true;
        if (L.Resolve) L.Resolve(*this, i);
        if (OnLayerFinished) OnLayerFinished(L, EChainOutcome::Resolved);
    }
    Layers.Reset();
    Timer = 0.f;
    bResolving = false;
}

int32 FChainStack::NegateBelow(int32 AboveIndex, uint64 CasterKey, ENegateScope Scope)
{
    if (Scope == ENegateScope::None) { SC_EXIT(SpellExit, "FChainStack::NegateBelow", "Scope_ENegateScope_None"); return 0; }
    int32 Count = 0;
    const int32 Start = FMath::Min(AboveIndex, Layers.Num()) - 1;
    for (int32 i = Start; i >= 0; --i)
    {
        FChainLayer& L = Layers[i];
        const bool bValid = !(L.OwnerKey == CasterKey || L.bResolved || L.bNegated || L.bSuppressed);
        if (bValid) { CancelLayer(L, false); ++Count; }
        if (Scope == ENegateScope::Top) { SC_EXIT(SpellExit, "FChainStack::NegateBelow", "Scope_ENegateScope_Top"); break; }
    }
    return Count;
}

int32 FChainStack::CancelOwner(uint64 OwnerKey)
{
    int32 Count = 0;
    for (FChainLayer& L : Layers)
        if (L.OwnerKey == OwnerKey && !L.bResolved && !L.bNegated && !L.bSuppressed) { CancelLayer(L, false); ++Count; }
    return Count;
}

bool FChainStack::HasPendingFor(uint64 OwnerKey) const
{
    for (const FChainLayer& L : Layers)
        if (L.OwnerKey == OwnerKey && !L.bResolved && !L.bNegated && !L.bSuppressed) { SC_EXIT(SpellExit, "FChainStack::HasPendingFor", "L_OwnerKey_OwnerKey_L_bResolved_L_bNegated_L_bSuppressed"); return true; }
    return false;
}

bool FChainStack::HasPendingLabel(uint64 OwnerKey, const FString& Label) const
{
    for (const FChainLayer& L : Layers)
        if (L.OwnerKey == OwnerKey && L.Label == Label && !L.bResolved && !L.bNegated && !L.bSuppressed) { SC_EXIT(SpellExit, "FChainStack::HasPendingLabel", "L_OwnerKey_OwnerKey_L_Label_Label_L_bResolved_L_bNegated"); return true; }
    return false;
}

int32 ChainPriority::LawTier(FName LawId)
{
    static const TMap<FName, int32> Tiers = {
        { TEXT("create"), 8 }, { TEXT("dimension"), 8 }, { TEXT("world"), 8 }, { TEXT("chaos"), 8 },       // 根源法則
        { TEXT("yin_yang"), 7 }, { TEXT("extreme"), 7 }, { TEXT("infinite"), 7 },                          // 極限法則
        { TEXT("cycle"), 6 }, { TEXT("life_death"), 6 }, { TEXT("soul"), 6 },                              // 天道法則
        { TEXT("time"), 5 }, { TEXT("space"), 5 }, { TEXT("genesis"), 5 }, { TEXT("causality"), 5 } };      // 基軸法則
    const int32* T = Tiers.Find(LawId);
    return T ? *T : 0;
}

int32 ChainPriority::LawTierOf(const TArray<FName>& EngraveIds)
{
    int32 Best = 0;
    for (const FName& Id : EngraveIds)
    {
        const FString S = Id.ToString();
        if (S.StartsWith(TEXT("law_"))) Best = FMath::Max(Best, LawTier(FName(*S.RightChop(4))));
    }
    return Best;
}

int32 ChainPriority::ElementTierOf(const TArray<FName>& EngraveIds)
{
    TSet<FName> Elements;
    for (const FName& Id : EngraveIds) if (Id.ToString().StartsWith(TEXT("elem_"))) Elements.Add(Id);
    return Elements.Num() >= 1 ? 1 : 0;   // 有元素＞沒元素；兩種以上不大於一種（2026-12-28 你定案）
}

int32 ChainPriority::Compose(int32 LawTier, int32 ManaLayer, int32 ElementTier)
{
    return LawTier * 10000 + FMath::Clamp(ManaLayer, 0, 99) * 100 + FMath::Clamp(ElementTier, 0, 99);
}

int32 ChainPriority::FromEngraveIds(const TArray<FName>& EngraveIds)
{
    int32 BestLaw = 0;
    TSet<FName> Elements;
    for (const FName& Id : EngraveIds)
    {
        const FString S = Id.ToString();
        if (S.StartsWith(TEXT("law_"))) BestLaw = FMath::Max(BestLaw, LawTier(FName(*S.RightChop(4))));
        else if (S.StartsWith(TEXT("elem_"))) Elements.Add(Id);
    }
    if (BestLaw > 0) { SC_EXIT(SpellExit, "ChainPriority::FromEngraveIds", "BestLaw_0"); return BestLaw; }
    return Elements.Num() >= 2 ? 2 : (Elements.Num() == 1 ? 1 : 0);
}
