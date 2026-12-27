#include "NPCInteract.h"

// ── 選單 ───────────────────────────────────────────────────────────────────
const TArray<FNPCMenuOptionDef>& NPCMenu::AllOptions()
{
    static const TArray<FNPCMenuOptionDef> T = []()
    {
        TArray<FNPCMenuOptionDef> Out;
        auto Add = [&Out](const TCHAR* Id, const TCHAR* Label, bool bImpl)
        { FNPCMenuOptionDef D; D.Id = FName(Id); D.Label = FText::FromString(Label); D.bImplemented = bImpl; Out.Add(MoveTemp(D)); };
        Add(TEXT("Talk"),     TEXT("對話"),     true);
        Add(TEXT("Trade"),    TEXT("交易"),     true);
        Add(TEXT("Quest"),    TEXT("任務"),     true);
        Add(TEXT("Gift"),     TEXT("送禮"),     false);
        Add(TEXT("Inspect"),  TEXT("探查"),     true);
        Add(TEXT("Spar"),     TEXT("切磋"),     true);
        Add(TEXT("Threaten"), TEXT("威脅"),     true);
        Add(TEXT("Recruit"),  TEXT("邀請同行"), false);
        Add(TEXT("Info"),     TEXT("打聽消息"), false);
        Add(TEXT("Leave"),    TEXT("離開"),     true);
        return Out;
    }();
    return T;
}

const FNPCMenuOptionDef* NPCMenu::Find(FName Id)
{
    for (const FNPCMenuOptionDef& D : AllOptions()) if (D.Id == Id) return &D;
    return nullptr;
}

NPCMenu::FAvail NPCMenu::Availability(FName Id, const FContext& C)
{
    FAvail A;
    auto No = [&A](const TCHAR* Why) { A.bEnabled = false; A.Reason = FText::FromString(Why); return A; };
    const FNPCMenuOptionDef* Def = Find(Id);
    if (!Def) return No(TEXT("沒有這個選項"));
    if (Id == TEXT("Leave")) return A;
    if (!Def->bImplemented) return No(TEXT("（尚未開放）"));
    if (C.bUnconscious)
        return Id == TEXT("Spar") ? A : No(TEXT("對方昏迷中"));   // 昏迷者的「切磋」照樣能按，只會得到「……」
    if (C.bHostileOrFleeing) return No(TEXT("對方不理你"));
    if (Id == TEXT("Quest") && !C.bGivesQuests) return No(TEXT("沒有任務"));
    if (Id == TEXT("Trade"))
    {
        if (C.bOccupiedMerchant) return No(TEXT("城邦被占領，商人不營業"));
        if (C.Affection <= -50.f) return No(TEXT("不想跟你做生意"));
    }
    return A;
}

// ── 切磋 ───────────────────────────────────────────────────────────────────
Spar::EReply Spar::Decide(const FContext& C)
{
    if (C.bUnconscious) return EReply::Silent;
    if (C.Affection < 0.f) return EReply::RefuseAffection;
    if (C.HpFraction < MinNpcHpFraction) return EReply::RefuseHurt;
    if (C.bHungryOrThirsty) return EReply::RefuseNeeds;
    const float Roll = static_cast<float>((C.Seed * 2654435761u) % 1000u) / 1000.f;   // 確定性
    return Roll < C.Willingness ? EReply::Accept : EReply::RefuseUnwilling;
}

FString Spar::Line(EReply R, uint32 Seed)
{
    static const TArray<FString> Accept = { TEXT("好，點到為止！"), TEXT("來吧，讓我看看你的本事。") };
    static const TArray<FString> RefuseAff = { TEXT("我不想跟你動手。") };
    static const TArray<FString> RefuseHurt = { TEXT("我現在狀態不好，改天吧。") };
    static const TArray<FString> RefuseNeeds = { TEXT("我現在又餓又渴，沒力氣。") };
    static const TArray<FString> RefuseUnw = { TEXT("我只做生意，不打架。"), TEXT("我、我不敢……") , TEXT("改天吧。") };
    static const TArray<FString> Silent = { TEXT("……") };
    const TArray<FString>* L = &Silent;
    switch (R)
    {
    case EReply::Accept: L = &Accept; break;
    case EReply::RefuseAffection: L = &RefuseAff; break;
    case EReply::RefuseHurt: L = &RefuseHurt; break;
    case EReply::RefuseNeeds: L = &RefuseNeeds; break;
    case EReply::RefuseUnwilling: L = &RefuseUnw; break;
    default: break;
    }
    return (*L)[Seed % static_cast<uint32>(L->Num())];
}

// ── 威脅 ───────────────────────────────────────────────────────────────────
float Threaten::Margin(int32 PlayerLevel, bool bHoldingWeapon, float Temperament, int32 NpcLevel)
{
    return static_cast<float>(PlayerLevel) + (bHoldingWeapon ? 2.f : 0.f) + FMath::FloorToFloat(FMath::Max(0.f, Temperament) / 10.f) - static_cast<float>(NpcLevel);
}

Threaten::FResult Threaten::Evaluate(float M, float Courage)
{
    FResult R;
    const float Th = 4.f * FMath::Clamp(Courage, 0.f, 1.f);
    if (Courage >= 0.9f)   // 膽量極高：一律不屑或激怒
    {
        R.Outcome = (M < 0.f) ? EOutcome::Enraged : EOutcome::Scoff;
    }
    else if (M >= Th + 5.f) R.Outcome = EOutcome::Yield;
    else if (M >= Th)       R.Outcome = EOutcome::Retreat;
    else if (M >= Th - 5.f) R.Outcome = EOutcome::Scoff;
    else                    R.Outcome = EOutcome::Enraged;
    switch (R.Outcome)
    {
    case EOutcome::Yield:   R.AffectionDelta = -10; R.YieldCashFraction = 0.2f; break;
    case EOutcome::Retreat: R.AffectionDelta = -5;  R.FleeSeconds = 30.f; break;
    case EOutcome::Scoff:   R.AffectionDelta = -3;  break;
    case EOutcome::Enraged: R.AffectionDelta = -20; break;
    }
    return R;
}

FString Threaten::Line(EOutcome O, uint32 Seed)
{
    static const TArray<FString> Y = { TEXT("別、別動手！東西給你……"), TEXT("好好好，拿去，別傷我。") };
    static const TArray<FString> R = { TEXT("你、你別過來！"), TEXT("我、我先走了……") };
    static const TArray<FString> S = { TEXT("你嚇不到我。"), TEXT("就憑你？") };
    static const TArray<FString> E = { TEXT("你找死！"), TEXT("敢威脅我？") };
    const TArray<FString>& L = O == EOutcome::Yield ? Y : (O == EOutcome::Retreat ? R : (O == EOutcome::Scoff ? S : E));
    return L[Seed % static_cast<uint32>(L.Num())];
}

// ── 探查 ───────────────────────────────────────────────────────────────────
Inspect::FResult Inspect::Resolve(float Insight, float Stealth)
{
    FResult R;
    if (Insight < Stealth) { R.bNoticed = true; return R; }   // 只得第 1 層，且被察覺
    R.Layers = 2;
    if (Insight >= Stealth + Layer3Margin) R.Layers = 3;
    if (Insight >= Stealth + Layer4Margin) R.Layers = 4;
    return R;
}
