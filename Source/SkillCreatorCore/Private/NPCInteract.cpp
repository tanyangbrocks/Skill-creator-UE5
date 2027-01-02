#include "NPCInteract.h"
#include "DiagLog.h"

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
        Add(TEXT("Gift"),     TEXT("送禮"),     true);
        Add(TEXT("Inspect"),  TEXT("探查"),     true);
        Add(TEXT("Spar"),     TEXT("切磋"),     true);
        Add(TEXT("Threaten"), TEXT("威脅"),     true);
        Add(TEXT("Steal"),    TEXT("偷竊"),     true);
        Add(TEXT("Recruit"),  TEXT("邀請同行"), true);
        Add(TEXT("Info"),     TEXT("打聽消息"), true);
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
    if (!Def) { SC_EXIT(CoreExit, "NPCMenu::Availability", "Def"); return No(TEXT("沒有這個選項")); }
    if (Id == TEXT("Leave")) { SC_EXIT(CoreExit, "NPCMenu::Availability", "Id_TEXT_Leave"); return A; }
    if (!Def->bImplemented) { SC_EXIT(CoreExit, "NPCMenu::Availability", "Def_bImplemented"); return No(TEXT("（尚未開放）")); }
    if (C.bUnconscious)
        { SC_EXIT(CoreExit, "NPCMenu::Availability", "C_bUnconscious"); return (Id == TEXT("Spar") || Id == TEXT("Steal")) ? A : No(TEXT("對方昏迷中")); }
    if (C.bHostileOrFleeing) { SC_EXIT(CoreExit, "NPCMenu::Availability", "C_bHostileOrFleeing"); return No(TEXT("對方不理你")); }
    if (Id == TEXT("Quest") && !C.bGivesQuests) { SC_EXIT(CoreExit, "NPCMenu::Availability", "Id_TEXT_Quest_C_bGivesQuests"); return No(TEXT("沒有任務")); }
    if (Id == TEXT("Trade"))
    {
        if (C.bOccupiedMerchant) { SC_EXIT(CoreExit, "NPCMenu::Availability", "C_bOccupiedMerchant"); return No(TEXT("城邦被占領，商人不營業")); }
        if (C.bShopClosed) { SC_EXIT(CoreExit, "NPCMenu::Availability", "C_bShopClosed"); A.bEnabled = false; A.Reason = FText::FromString(FString::Printf(TEXT("已收攤（營業時間 %s）"), *C.ShopHoursText)); return A; }
        if (C.Affection <= -50.f) { SC_EXIT(CoreExit, "NPCMenu::Availability", "C_Affection_50_f"); return No(TEXT("不想跟你做生意")); }
    }
    return A;
}

// ── 切磋 ───────────────────────────────────────────────────────────────────
Spar::EReply Spar::Decide(const FContext& C)
{
    if (C.bUnconscious) { SC_EXIT(CoreExit, "Spar::Decide", "C_bUnconscious"); return EReply::Silent; }
    if (C.Affection < 0.f) { SC_EXIT(CoreExit, "Spar::Decide", "C_Affection_0_f"); return EReply::RefuseAffection; }
    if (C.HpFraction < MinNpcHpFraction) { SC_EXIT(CoreExit, "Spar::Decide", "C_HpFraction_MinNpcHpFraction"); return EReply::RefuseHurt; }
    if (C.bHungryOrThirsty) { SC_EXIT(CoreExit, "Spar::Decide", "C_bHungryOrThirsty"); return EReply::RefuseNeeds; }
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
    if (Insight < Stealth) { SC_EXIT(CoreExit, "Inspect::Resolve", "Insight_Stealth"); R.bNoticed = true; return R; }
    R.Layers = 2;
    if (Insight >= Stealth + Layer3Margin) R.Layers = 3;
    if (Insight >= Stealth + Layer4Margin) R.Layers = 4;
    return R;
}

// ── 送禮 ───────────────────────────────────────────────────────────────────
Gift::FResult Gift::Evaluate(int64 VP, int32 GivenToday, uint32 Seed)
{
    FResult R;
    static const TArray<FString> Lines = { TEXT("謝謝，我很喜歡！"), TEXT("哎呀，太客氣了。"), TEXT("這份心意我收下了。") };
    static const TArray<FString> Poor  = { TEXT("……（收下了，沒說什麼）"), TEXT("嗯，謝謝。") };
    static const TArray<FString> Enough = { TEXT("你今天已經送得夠多了，別再破費了。") };
    if (GivenToday >= RewardsPerDay) { SC_EXIT(CoreExit, "Gift::Evaluate", "GivenToday_RewardsPerDay"); R.Line = Enough[0]; return R; }
    R.AffectionDelta = FMath::Clamp(FMath::RoundToInt(1.f + FMath::Log2(1.f + static_cast<float>(FMath::Max<int64>(0, VP))) / 1.5f), 1, 10);
    const TArray<FString>& L = VP < 5 ? Poor : Lines;
    R.Line = L[Seed % static_cast<uint32>(L.Num())];
    return R;
}

// ── 偷竊 ───────────────────────────────────────────────────────────────────
float Steal::Chance(float PlayerStealth, float NpcAlertness)
{
    return FMath::Clamp(0.5f + (PlayerStealth - NpcAlertness) * 0.01f, 0.1f, 0.9f);
}
bool Steal::Succeeds(float PlayerStealth, float NpcAlertness, uint32 Seed)
{
    const float Roll = static_cast<float>((Seed * 2654435761u) % 1000u) / 1000.f;
    return Roll < Chance(PlayerStealth, NpcAlertness);
}
FString Steal::Line(bool bSuccess, uint32 Seed)
{
    static const TArray<FString> Ok = { TEXT("（你得手了，對方沒有察覺。）"), TEXT("（悄悄摸走了，神不知鬼不覺。）") };
    static const TArray<FString> Fail = { TEXT("喂！你的手在幹什麼？！"), TEXT("小偷！抓住他！") };
    const TArray<FString>& L = bSuccess ? Ok : Fail;
    return L[Seed % static_cast<uint32>(L.Num())];
}

// ── 邀請同行 ───────────────────────────────────────────────────────────────
int64 Recruit::FeeVP(int32 NpcLevel) { return 50 + 10 * static_cast<int64>(FMath::Max(0, NpcLevel)); }
Recruit::EReply Recruit::Check(float Affection, bool bMerchant, float HpFraction, int32 Companions, bool bUnconscious)
{
    if (bUnconscious) { SC_EXIT(CoreExit, "Recruit::Check", "bUnconscious"); return EReply::Silent; }
    if (bMerchant) { SC_EXIT(CoreExit, "Recruit::Check", "bMerchant"); return EReply::RefuseMerchant; }
    if (Affection < MinAffection) { SC_EXIT(CoreExit, "Recruit::Check", "Affection_MinAffection"); return EReply::RefuseAffection; }
    if (HpFraction < 0.5f) { SC_EXIT(CoreExit, "Recruit::Check", "HpFraction_0_5f"); return EReply::RefuseHurt; }
    if (Companions >= MaxCompanions) { SC_EXIT(CoreExit, "Recruit::Check", "Companions_MaxCompanions"); return EReply::RefuseFull; }
    return EReply::Accept;
}
FString Recruit::Line(EReply R, uint32 Seed)
{
    static const TArray<FString> Ok = { TEXT("好，我跟你走一段。"), TEXT("反正閒著，一起走吧。") };
    static const TArray<FString> Aff = { TEXT("我跟你還沒熟到那個程度。") };
    static const TArray<FString> Mer = { TEXT("我的生意要顧，走不開。") };
    static const TArray<FString> Hurt = { TEXT("我現在傷得不輕，養好再說。") };
    static const TArray<FString> Full = { TEXT("你身邊的人已經夠多了。") };
    static const TArray<FString> Silent = { TEXT("……") };
    const TArray<FString>* L = &Silent;
    switch (R) { case EReply::Accept: L = &Ok; break; case EReply::RefuseAffection: L = &Aff; break; case EReply::RefuseMerchant: L = &Mer; break;
                 case EReply::RefuseHurt: L = &Hurt; break; case EReply::RefuseFull: L = &Full; break; default: break; }
    return (*L)[Seed % static_cast<uint32>(L->Num())];
}

// ── 打聽消息 ───────────────────────────────────────────────────────────────
const TArray<Info::FRumor>& Info::Rumors()
{
    static const TArray<FRumor> T = []()
    {
        TArray<FRumor> Out;
        auto Add = [&Out](const TCHAR* Id, const TCHAR* Text, float Min) { FRumor R; R.Id = FName(Id); R.Text = Text; R.MinAffection = Min; Out.Add(MoveTemp(R)); };
        // 通用占位傳聞【我補的；世界觀相關・之後會調整】
        Add(TEXT("rumor_cave"),    TEXT("聽說地底下有發光的洞窟，裡面的水晶很值錢，不過蜘蛛也多。"), 0.f);
        Add(TEXT("rumor_night"),   TEXT("夜裡別在外頭亂晃，魔獸會變多。找張床睡一覺最安全。"), 0.f);
        Add(TEXT("rumor_ore"),     TEXT("往深處挖，礦就越好；不過沒有像樣的鎬，連石頭都啃不動。"), 0.f);
        Add(TEXT("rumor_merchant"),TEXT("旅行商人偶爾會帶些稀罕貨，運氣好能買到護符。"), 0.f);
        Add(TEXT("rumor_water"),   TEXT("水邊的魔獸比較少，不過別在水裡待太久，會喘不過氣。"), 0.f);
        Add(TEXT("rumor_bomb"),    TEXT("硫磺加木炭能做火藥，有了火藥就能炸開擋路的大石。"), 10.f);
        Add(TEXT("rumor_bargain"), TEXT("跟商人殺價別太狠，他們有自己的底線，出價離譜只會惹火人。"), 10.f);
        Add(TEXT("rumor_hidden"),  TEXT("有些人身上帶著好東西，探查一下就知道，不過心思細的人會察覺。"), 20.f);
        return Out;
    }();
    return T;
}

const Info::FRumor* Info::Pick(float Affection, uint32 Seed)
{
    TArray<const FRumor*> Ok;
    for (const FRumor& R : Rumors()) if (Affection >= R.MinAffection) Ok.Add(&R);
    return Ok.IsEmpty() ? nullptr : Ok[Seed % static_cast<uint32>(Ok.Num())];
}

FString Info::DirectionName(float Dx, float Dz)
{
    if (FMath::Abs(Dx) < 0.5f && FMath::Abs(Dz) < 0.5f) { SC_EXIT(CoreExit, "Info::DirectionName", "FMath_Abs_Dx_0_5f_FMath_Abs_Dz_0_5f"); return TEXT("就在這附近"); }
    const float Ang = FMath::RadiansToDegrees(FMath::Atan2(Dz, Dx));   // 0＝東，90＝南
    static const TCHAR* const N[] = { TEXT("東"), TEXT("東南"), TEXT("南"), TEXT("西南"), TEXT("西"), TEXT("西北"), TEXT("北"), TEXT("東北") };
    const int32 Idx = (FMath::RoundToInt(Ang / 45.f) % 8 + 8) % 8;
    return N[Idx];
}
