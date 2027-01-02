#include "Quest.h"
#include "DiagLog.h"
#include "Trade.h"
#include "ItemRegistry.h"
#include "WorldScale.h"

float Quest::CountMult(int32 Tier)
{
    static const float M[] = { 1.f, 1.5f, 2.f, 3.f, 4.f };
    return M[FMath::Clamp(Tier, 1, 5) - 1];
}
float Quest::RewardMult(int32 Tier)
{
    static const float M[] = { 1.0f, 1.2f, 1.4f, 1.7f, 2.0f };
    return M[FMath::Clamp(Tier, 1, 5) - 1];
}
int64 Quest::BountyVP(FName T)
{
    if (T == TEXT("melee")) { SC_EXIT(CoreExit, "Quest::BountyVP", "T_TEXT_melee"); return 15; }
    if (T == TEXT("ranged")) { SC_EXIT(CoreExit, "Quest::BountyVP", "T_TEXT_ranged"); return 25; }
    if (T == TEXT("patrol")) { SC_EXIT(CoreExit, "Quest::BountyVP", "T_TEXT_patrol"); return 20; }
    if (T == TEXT("heavy")) { SC_EXIT(CoreExit, "Quest::BountyVP", "T_TEXT_heavy"); return 80; }
    return 10;
}
FString Quest::TargetName(FName T)
{
    if (T == TEXT("melee")) { SC_EXIT(CoreExit, "Quest::TargetName", "T_TEXT_melee"); return TEXT("近戰魔獸"); }
    if (T == TEXT("ranged")) { SC_EXIT(CoreExit, "Quest::TargetName", "T_TEXT_ranged"); return TEXT("遠程魔獸"); }
    if (T == TEXT("patrol")) { SC_EXIT(CoreExit, "Quest::TargetName", "T_TEXT_patrol"); return TEXT("巡邏魔獸"); }
    if (T == TEXT("heavy")) { SC_EXIT(CoreExit, "Quest::TargetName", "T_TEXT_heavy"); return TEXT("重裝魔獸"); }
    if (T == TEXT("Ore_Iron")) { SC_EXIT(CoreExit, "Quest::TargetName", "T_TEXT_Ore_Iron"); return TEXT("鐵礦"); }
    if (T == TEXT("Ore_Coal")) { SC_EXIT(CoreExit, "Quest::TargetName", "T_TEXT_Ore_Coal"); return TEXT("煤礦"); }
    if (T == TEXT("Ore_Copper")) { SC_EXIT(CoreExit, "Quest::TargetName", "T_TEXT_Ore_Copper"); return TEXT("銅礦"); }
    if (T == TEXT("Stone_Cobble")) { SC_EXIT(CoreExit, "Quest::TargetName", "T_TEXT_Stone_Cobble"); return TEXT("圓石"); }
    if (T == TEXT("Wood")) { SC_EXIT(CoreExit, "Quest::TargetName", "T_TEXT_Wood"); return TEXT("木頭"); }
    return T.ToString();
}

int64 Quest::GatherValueVP(FName M)
{
    if (M == TEXT("Ore_Iron")) { SC_EXIT(CoreExit, "Quest::GatherValueVP", "M_TEXT_Ore_Iron"); return 15; }
    if (M == TEXT("Ore_Coal")) { SC_EXIT(CoreExit, "Quest::GatherValueVP", "M_TEXT_Ore_Coal"); return 6; }
    if (M == TEXT("Ore_Copper")) { SC_EXIT(CoreExit, "Quest::GatherValueVP", "M_TEXT_Ore_Copper"); return 8; }
    if (M == TEXT("Stone_Cobble")) { SC_EXIT(CoreExit, "Quest::GatherValueVP", "M_TEXT_Stone_Cobble"); return 2; }
    if (M == TEXT("Wood")) { SC_EXIT(CoreExit, "Quest::GatherValueVP", "M_TEXT_Wood"); return 3; }
    return 2;
}

namespace
{
    struct FCollectTpl { const TCHAR* Title; EItemId Item; int32 Count; };
    struct FHuntTpl    { const TCHAR* Title; const TCHAR* Target; int32 Count; float Days; };
    struct FGatherTpl  { const TCHAR* Title; const TCHAR* Material; int32 Count; };
    struct FCraftTpl   { const TCHAR* Title; EItemId Item; int32 Count; };
    // 模板池（資料；世界觀相關・之後會調整）
    const TArray<FCollectTpl>& CollectPool()
    {
        static const TArray<FCollectTpl> P = {
            { TEXT("柴火不夠了"), EItemId::MaterialPlank, 10 },
            { TEXT("想吃點莓果"), EItemId::ConsumableBerry, 5 },
            { TEXT("補充煤炭"), EItemId::OreCoal, 8 },
            { TEXT("補充鐵料"), EItemId::OreIronRaw, 8 },
            { TEXT("火把訂單"), EItemId::ConsumableTorch, 6 },
        };
        return P;
    }
    const TArray<FGatherTpl>& GatherPool()
    {
        static const TArray<FGatherTpl> P = {
            { TEXT("礦坑缺鐵"), TEXT("Ore_Iron"), 6 }, { TEXT("爐子要煤"), TEXT("Ore_Coal"), 8 }, { TEXT("砍些柴"), TEXT("Wood"), 10 }, { TEXT("鋪路用的石頭"), TEXT("Stone_Cobble"), 20 },
        };
        return P;
    }
    const TArray<FCraftTpl>& CraftPool()
    {
        static const TArray<FCraftTpl> P = {
            { TEXT("做一批火把"), EItemId::ConsumableTorch, 8 }, { TEXT("需要繩索"), EItemId::MaterialRope, 3 }, { TEXT("玻璃瓶訂單"), EItemId::MaterialBottle, 6 },
        };
        return P;
    }
    const TArray<FHuntTpl>& HuntPool()
    {
        static const TArray<FHuntTpl> P = {
            { TEXT("清掃附近的魔獸"), TEXT("melee"),  5, 2.f },
            { TEXT("遠處的射手"),     TEXT("ranged"), 3, 2.f },
            { TEXT("巡邏者太多了"),   TEXT("patrol"), 3, 2.f },
            { TEXT("那頭大傢伙"),     TEXT("heavy"),  1, 3.f },
        };
        return P;
    }
}

FQuestInstance Quest::Generate(FName GiverId, int64 Day, int32 Tier, FIntVector GiverTile)
{
    FQuestInstance Q;
    Tier = FMath::Clamp(Tier, 1, 5);
    const uint32 Seed = FCrc::StrCrc32(*GiverId.ToString()) + static_cast<uint32>(Day) * 2654435761u;
    Q.GiverId = GiverId; Q.Tier = Tier;
    Q.Id = FName(*FString::Printf(TEXT("q_%s_%lld"), *GiverId.ToString(), Day));
    FQuestObjective O;
    const uint32 Kind = (Seed >> 3) % 5;   // 0 Collect、1 Hunt、2 Gather、3 Craft、4 Reach
    if (Kind == 2)
    {
        const FGatherTpl& T = GatherPool()[(Seed >> 5) % static_cast<uint32>(GatherPool().Num())];
        Q.Title = T.Title; O.Type = TEXT("Gather"); O.Target = FName(T.Material);
        O.Count = FMath::Max(1, FMath::RoundToInt(T.Count * CountMult(Tier)));
    }
    else if (Kind == 3)
    {
        const FCraftTpl& T = CraftPool()[(Seed >> 5) % static_cast<uint32>(CraftPool().Num())];
        Q.Title = T.Title; O.Type = TEXT("Craft"); O.Item = T.Item;
        O.Count = FMath::Max(1, FMath::RoundToInt(T.Count * CountMult(Tier)));
    }
    else if (Kind == 4)
    {
        // 前往發布者周圍 60～100 格外的某個方位（8 方位）；到達半徑 8 格
        static const int32 Dirs[8][2] = { {1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1},{0,-1},{1,-1} };
        const int32 D = (Seed >> 7) % 8;
        const float Dist = (60.f + static_cast<float>((Seed >> 11) % 41)) * WorldScale::Units(1.f);
        Q.Title = TEXT("去那邊看看"); O.Type = TEXT("Reach"); O.Count = 1;
        O.Pos = FIntVector(GiverTile.X + FMath::RoundToInt(Dirs[D][0] * Dist), GiverTile.Y, GiverTile.Z + FMath::RoundToInt(Dirs[D][1] * Dist));
    }
    else if (Kind == 0)
    {
        const FCollectTpl& T = CollectPool()[(Seed >> 5) % static_cast<uint32>(CollectPool().Num())];
        Q.Title = T.Title; O.Type = TEXT("Collect"); O.Item = T.Item;
        O.Count = FMath::Max(1, FMath::RoundToInt(T.Count * CountMult(Tier)));
    }
    else
    {
        const FHuntTpl& T = HuntPool()[(Seed >> 5) % static_cast<uint32>(HuntPool().Num())];
        Q.Title = T.Title; O.Type = TEXT("Hunt"); O.Target = FName(T.Target);
        O.Count = FMath::Max(1, FMath::RoundToInt(T.Count * CountMult(Tier)));
        Q.DeadlineDays = T.Days;
    }
    Q.Objectives.Add(O); Q.Progress.Add(0);
    Q.RewardVP = ComputeRewardVP(Q);
    if (O.Type == TEXT("Reach"))   // Reach：100 ＋ 距離（格）× 1.5，再乘獎勵倍率
    {
        const float DistUnits = (FMath::Abs(O.Pos.X - GiverTile.X) + FMath::Abs(O.Pos.Z - GiverTile.Z)) / FMath::Max(1.f, WorldScale::Units(1.f));
        Q.RewardVP = static_cast<int64>(FMath::RoundToDouble((100.0 + 1.5 * DistUnits) * RewardMult(Tier)));
    }
    Q.RewardXp = FMath::RoundToInt(static_cast<float>(Q.RewardVP) * 0.3f * (O.Type == TEXT("Hunt") ? 0.5f : 1.f));
    Q.RewardAffection = FMath::RoundToInt(5.f + (Tier - 1) * 2.5f);   // +5～+15
    return Q;
}

int64 Quest::ComputeRewardVP(const FQuestInstance& Q)
{
    double Sum = 0.0;
    for (const FQuestObjective& O : Q.Objectives)
    {
        if (O.Type == TEXT("Collect") || O.Type == TEXT("Craft")) Sum += static_cast<double>(ItemPrice::BaseVP(O.Item)) * O.Count * 1.5;
        else if (O.Type == TEXT("Hunt")) Sum += static_cast<double>(BountyVP(O.Target)) * O.Count * 1.2;
        else if (O.Type == TEXT("Gather")) Sum += static_cast<double>(GatherValueVP(O.Target)) * O.Count * 1.5;
        else if (O.Type == TEXT("Reach")) Sum += 100.0;   // 距離獎勵在 Generate 依實際距離重算
    }
    return static_cast<int64>(FMath::RoundToDouble(Sum * RewardMult(Q.Tier)));
}

int32 Quest::ComputeRewardXp(const FQuestInstance& Q)
{
    bool bHunt = false;
    for (const FQuestObjective& O : Q.Objectives) if (O.Type == TEXT("Hunt")) bHunt = true;
    return FMath::RoundToInt(static_cast<float>(ComputeRewardVP(Q)) * 0.3f * (bHunt ? 0.5f : 1.f));
}

bool Quest::ObjectiveDone(const FQuestInstance& Q, int32 I, TFunctionRef<int32(EItemId)> CountInBag)
{
    if (!Q.Objectives.IsValidIndex(I)) { SC_EXIT(CoreExit, "Quest::ObjectiveDone", "Q_Objectives_IsValidIndex_I"); return false; }
    const FQuestObjective& O = Q.Objectives[I];
    if (O.Type == TEXT("Collect")) { SC_EXIT(CoreExit, "Quest::ObjectiveDone", "O_Type_TEXT_Collect"); return CountInBag(O.Item) >= O.Count; }
    return Q.Progress.IsValidIndex(I) && Q.Progress[I] >= O.Count;
}

bool Quest::AllDone(const FQuestInstance& Q, TFunctionRef<int32(EItemId)> CountInBag)
{
    for (int32 i = 0; i < Q.Objectives.Num(); ++i) if (!ObjectiveDone(Q, i, CountInBag)) return false;
    return Q.Objectives.Num() > 0;
}

FString Quest::Describe(const FQuestInstance& Q, TFunctionRef<int32(EItemId)> CountInBag)
{
    FString Out = FString::Printf(TEXT("%s\n"), *Q.Title);
    for (int32 i = 0; i < Q.Objectives.Num(); ++i)
    {
        const FQuestObjective& O = Q.Objectives[i];
        if (O.Type == TEXT("Collect"))
            Out += FString::Printf(TEXT("  收集 %s %d/%d\n"), *FItemRegistry::Get(O.Item).DisplayName.ToString(), FMath::Min(CountInBag(O.Item), O.Count), O.Count);
        else if (O.Type == TEXT("Hunt"))
            Out += FString::Printf(TEXT("  擊敗 %s %d/%d\n"), *TargetName(O.Target), Q.Progress.IsValidIndex(i) ? FMath::Min(Q.Progress[i], O.Count) : 0, O.Count);
        else if (O.Type == TEXT("Gather"))
            Out += FString::Printf(TEXT("  挖掘 %s %d/%d\n"), *TargetName(O.Target), Q.Progress.IsValidIndex(i) ? FMath::Min(Q.Progress[i], O.Count) : 0, O.Count);
        else if (O.Type == TEXT("Craft"))
            Out += FString::Printf(TEXT("  合成 %s %d/%d\n"), *FItemRegistry::Get(O.Item).DisplayName.ToString(), Q.Progress.IsValidIndex(i) ? FMath::Min(Q.Progress[i], O.Count) : 0, O.Count);
        else if (O.Type == TEXT("Reach"))
        {
            const float U = FMath::Max(1.f, WorldScale::Units(1.f));
            Out += FString::Printf(TEXT("  前往座標（%d, %d）格附近（半徑 %d 格）%s\n"), FMath::RoundToInt(O.Pos.X / U), FMath::RoundToInt(O.Pos.Z / U), FMath::RoundToInt(ReachRadiusUnits),
                (Q.Progress.IsValidIndex(i) && Q.Progress[i] >= 1) ? TEXT("【已到達】") : TEXT(""));
        }
    }
    Out += FString::Printf(TEXT("  獎勵：%lld VP、經驗 %d、好感 +%d"), Q.RewardVP, Q.RewardXp, Q.RewardAffection);
    return Out;
}

FString Quest::Serialize(const FQuestInstance& Q)
{
    auto Clean = [](FString S) { S.ReplaceInline(TEXT("|"), TEXT("/")); S.ReplaceInline(TEXT(";"), TEXT(",")); return S; };
    FString Objs;
    for (int32 i = 0; i < Q.Objectives.Num(); ++i)
    {
        const FQuestObjective& O = Q.Objectives[i];
        if (i) Objs += TEXT(";");
        Objs += FString::Printf(TEXT("%s,%d,%s,%d,%d,%d,%d,%d"), *O.Type.ToString(), static_cast<int32>(O.Item), *O.Target.ToString(), O.Count, Q.Progress.IsValidIndex(i) ? Q.Progress[i] : 0, O.Pos.X, O.Pos.Y, O.Pos.Z);
    }
    return FString::Printf(TEXT("%s|%s|%s|%d|%d|%lld|%lld|%d|%d|%f|%lld|%d|%d|%s"),
        *Q.Id.ToString(), *Q.GiverId.ToString(), *Clean(Q.Title), Q.Tier, static_cast<int32>(Q.State), Q.RewardVP, Q.DeadlineTick,
        Q.RewardAffection, Q.RewardXp, Q.DeadlineDays, static_cast<int64>(0), Q.bTracked ? 1 : 0, 0, *Objs);
}

bool Quest::Deserialize(const FString& S, FQuestInstance& Out)
{
    TArray<FString> F; S.ParseIntoArray(F, TEXT("|"), false);
    if (F.Num() < 14) { SC_EXIT(CoreExit, "Quest::Deserialize", "F_Num_14"); return false; }
    Out = FQuestInstance();
    Out.Id = FName(*F[0]); Out.GiverId = FName(*F[1]); Out.Title = F[2];
    Out.Tier = FCString::Atoi(*F[3]); Out.State = static_cast<EQuestState>(FCString::Atoi(*F[4]));
    Out.RewardVP = FCString::Atoi64(*F[5]); Out.DeadlineTick = FCString::Atoi64(*F[6]);
    Out.RewardAffection = FCString::Atoi(*F[7]); Out.RewardXp = FCString::Atoi(*F[8]);
    Out.DeadlineDays = FCString::Atof(*F[9]); Out.bTracked = FCString::Atoi(*F[11]) != 0;
    TArray<FString> Os; F[13].ParseIntoArray(Os, TEXT(";"), true);
    for (const FString& OS : Os)
    {
        TArray<FString> P; OS.ParseIntoArray(P, TEXT(","), false);
        if (P.Num() < 5) { SC_EXIT(CoreExit, "Quest::Deserialize", "P_Num_5"); return false; }
        FQuestObjective O; O.Type = FName(*P[0]); O.Item = static_cast<EItemId>(FCString::Atoi(*P[1])); O.Target = FName(*P[2]); O.Count = FCString::Atoi(*P[3]);
        if (P.Num() >= 8) O.Pos = FIntVector(FCString::Atoi(*P[5]), FCString::Atoi(*P[6]), FCString::Atoi(*P[7]));
        Out.Objectives.Add(O); Out.Progress.Add(FCString::Atoi(*P[4]));
    }
    return Out.Id != NAME_None && Out.Objectives.Num() > 0;
}
