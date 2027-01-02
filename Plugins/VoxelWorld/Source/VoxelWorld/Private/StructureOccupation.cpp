#include "StructureOccupation.h"
#include "DiagLog.h"
#include "StructurePlanner.h"
#include "BiomeRegistry.h"
#include "WorldNoise.h"
#include "Misc/FileHelper.h"

// ── 資料表（世界觀相關；之後只改這裡）──────────────────────────────────────
TArray<FSquadDef> FOccupationRegistry::BuildDefaultSquads()
{
    TArray<FSquadDef> Out;
    {
        FSquadDef S; S.Id = "GoblinHorde"; S.LeaderTypeId = "GoblinChief"; S.RespawnSeconds = 120.f;
        S.Members.Add({ "Goblin", 8, 14 }); S.Members.Add({ "GoblinShaman", 1, 2 });
        Out.Add(MoveTemp(S));
    }
    {
        FSquadDef S; S.Id = "GhostWarband"; S.LeaderTypeId = "GhostLord"; S.RespawnSeconds = 120.f;
        S.Members.Add({ "GhostWarrior", 6, 10 }); S.Members.Add({ "GhostMage", 2, 4 });
        Out.Add(MoveTemp(S));
    }
    {
        FSquadDef S; S.Id = "TownCaptives"; S.RespawnSeconds = 0.f;   // 俘虜：商人、鐵匠…（NPC 類型 Id；NPC 系統做好後對應）
        S.Members.Add({ "Merchant", 1, 2 }); S.Members.Add({ "Blacksmith", 1, 2 });
        Out.Add(MoveTemp(S));
    }
    return Out;
}

TArray<FOccupationRule> FOccupationRegistry::BuildDefaultRules()
{
    TArray<FOccupationRule> Out;
    FOccupationRule R;
    R.StructureDefId = "CityState"; R.Chance = 0.25f; R.MinFreeInRegion = 1; R.MaxOccupiedPerRegion = 1; R.LiberatedPriceMul = 0.9f;
    {   // 後備：哥布林（60）
        FOccupierDef O; O.Id = "Goblin"; O.DisplayName = TEXT("哥布林"); O.Weight = 60.f;
        O.PreferredBiomes = { "OakForest", "CherryForest", "Jungle", "Plain", "Steppe" };
        O.SquadId = "GoblinHorde"; O.CaptiveSquadId = "TownCaptives"; O.OverlayTemplateId = "CityState_Occupied_Goblin";
        R.Occupiers.Add(MoveTemp(O));
    }
    {   // 鬼族（40）
        FOccupierDef O; O.Id = "Ghost"; O.DisplayName = TEXT("鬼族"); O.Weight = 40.f;
        O.PreferredBiomes = { "Badlands", "Desert", "AshHighland" };
        O.SquadId = "GhostWarband"; O.CaptiveSquadId = "TownCaptives"; O.OverlayTemplateId = "CityState_Occupied_Ghost";
        R.Occupiers.Add(MoveTemp(O));
    }
    Out.Add(MoveTemp(R));
    return Out;
}

const TArray<FOccupationRule>& FOccupationRegistry::GetRules() { static const TArray<FOccupationRule> R = BuildDefaultRules(); return R; }
const TArray<FSquadDef>& FOccupationRegistry::GetSquads() { static const TArray<FSquadDef> S = BuildDefaultSquads(); return S; }
const FOccupationRule* FOccupationRegistry::FindRule(FName Id) { for (const FOccupationRule& R : GetRules()) if (R.StructureDefId == Id) return &R; return nullptr; }
const FOccupierDef* FOccupationRegistry::FindOccupier(const FOccupationRule& Rule, FName Id) { for (const FOccupierDef& O : Rule.Occupiers) if (O.Id == Id) return &O; return nullptr; }
const FSquadDef* FOccupationRegistry::FindSquad(FName Id) { for (const FSquadDef& S : GetSquads()) if (S.Id == Id) return &S; return nullptr; }

// ── 初始狀態 ──────────────────────────────────────────────────────────────
static uint32 IdHash(const FStructurePlacement& P, uint32 Seed, uint32 Salt)
{
    uint32 h = GetTypeHash(P.StructureId) ^ (Seed * 2654435761u) ^ (Salt * 0x9E3779B9u);
    h ^= h >> 16; h *= 0x7feb352dU; h ^= h >> 15; h *= 0x846ca68bU; h ^= h >> 16;
    return h;
}

FStructureState FStructureOccupation::InitialState(const FStructurePlanner& Planner, const FStructurePlacement& P, const TArray<FOccupationRule>& Rules)
{
    FStructureState Free;
    const FOccupationRule* Rule = nullptr;
    for (const FOccupationRule& R : Rules) if (R.StructureDefId == P.DefId) { Rule = &R; break; }
    if (!Rule || Rule->Occupiers.IsEmpty() || P.bForced) { SC_EXIT(VoxelExit, "FStructureOccupation::InitialState", "Rule_Rule_Occupiers_IsEmpty_P_bForced"); return Free; }

    const int32 DefIdx = Planner.FindDefIndex(P.DefId);
    if (DefIdx == INDEX_NONE) { SC_EXIT(VoxelExit, "FStructureOccupation::InitialState", "DefIdx_INDEX_NONE"); return Free; }
    const TArray<FStructurePlacement> All = Planner.PlanRegionForDef(DefIdx, FStructurePlanner::RegionOf(P.Center.X, P.Center.Z));
    const uint32 Seed = (uint32)Planner.GetSeed();

    // 區域內「擲中占領」的候選（不含強制的），依雜湊由小到大；最多接受 MaxOccupied、且至少留 MinFree 座
    TArray<const FStructurePlacement*> Cands;
    for (const FStructurePlacement& X : All)
        if (!X.bForced && ((IdHash(X, Seed, 1) % 10000) / 10000.f) < Rule->Chance) Cands.Add(&X);
    // TArray<T*>::Sort 會先對指標解參考，所以比較函式收的是參考，不是指標
    Cands.Sort([&](const FStructurePlacement& A, const FStructurePlacement& B) { return IdHash(A, Seed, 2) < IdHash(B, Seed, 2); });
    const int32 MaxOcc = FMath::Max(0, FMath::Min(Rule->MaxOccupiedPerRegion, All.Num() - Rule->MinFreeInRegion));
    bool bOccupied = false;
    for (int32 i = 0; i < FMath::Min(MaxOcc, Cands.Num()); ++i) if (Cands[i]->StructureId == P.StructureId) { bOccupied = true; break; }
    if (!bOccupied) { SC_EXIT(VoxelExit, "FStructureOccupation::InitialState", "bOccupied"); return Free; }

    // 依所在群系挑占領者：合適者依權重抽選；沒有合適者用第一個（後備）
    const FWorldNoise N(Planner.GetSeed(), Planner.GetWorldHeight(), Planner.GetSpawn());
    const FName BiomeId = FBiomeRegistry::QueryAt(N, P.Center.X, P.Center.Z).BiomeId;
    TArray<const FOccupierDef*> Fit;
    for (const FOccupierDef& O : Rule->Occupiers) if (O.PreferredBiomes.Contains(BiomeId)) Fit.Add(&O);
    if (Fit.IsEmpty()) Fit.Add(&Rule->Occupiers[0]);
    float Sum = 0.f; for (const FOccupierDef* O : Fit) Sum += FMath::Max(0.f, O->Weight);
    const FOccupierDef* Pick = Fit[0];
    if (Sum > 0.f)
    {
        float R = ((IdHash(P, Seed, 3) % 10000) / 10000.f) * Sum;
        for (const FOccupierDef* O : Fit) { R -= FMath::Max(0.f, O->Weight); if (R < 0.f) { Pick = O; break; } }
    }
    FStructureState S; S.State = StructureStateId::Occupied(); S.Occupier = Pick->Id; return S;
}

// ── 狀態表 ────────────────────────────────────────────────────────────────
void FStructureStateTable::SetSavePath(const FString& Path) { FScopeLock L(&Lock); SavePath = Path; }
void FStructureStateTable::Clear() { FScopeLock L(&Lock); Overrides.Empty(); }
int32 FStructureStateTable::NumOverrides() const { FScopeLock L(&Lock); return Overrides.Num(); }

bool FStructureStateTable::Save() const
{
    FScopeLock L(&Lock);
    if (SavePath.IsEmpty()) { SC_EXIT(VoxelExit, "FStructureStateTable::Save", "SavePath_IsEmpty"); return false; }
    FString Out;
    for (const TPair<FName, FStructureState>& P : Overrides)
        Out += FString::Printf(TEXT("%s|%s|%s|%d\n"), *P.Key.ToString(), *P.Value.State.ToString(), *P.Value.Occupier.ToString(), P.Value.bCaptivesFreed ? 1 : 0);
    return FFileHelper::SaveStringToFile(Out, *SavePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

bool FStructureStateTable::Load()
{
    FScopeLock L(&Lock);
    Overrides.Empty();
    if (SavePath.IsEmpty()) { SC_EXIT(VoxelExit, "FStructureStateTable::Load", "SavePath_IsEmpty"); return false; }
    FString Content;
    if (!FFileHelper::LoadFileToString(Content, *SavePath)) { SC_EXIT(VoxelExit, "FStructureStateTable::Load", "FFileHelper_LoadFileToString_Content_SavePath"); return false; }
    TArray<FString> Lines; Content.ParseIntoArrayLines(Lines);
    for (const FString& Line : Lines)
    {
        TArray<FString> F; Line.ParseIntoArray(F, TEXT("|"), false);
        if (F.Num() < 4) { SC_EXIT(VoxelExit, "FStructureStateTable::Load", "F_Num_4"); continue; }
        FStructureState S; S.State = FName(*F[1]); S.Occupier = F[2].IsEmpty() || F[2] == TEXT("None") ? NAME_None : FName(*F[2]); S.bCaptivesFreed = F[3] == TEXT("1");
        Overrides.Add(FName(*F[0]), S);
    }
    return true;
}

FStructureState FStructureStateTable::Get(const FStructurePlanner& Planner, const FStructurePlacement& P) const
{
    {
        FScopeLock L(&Lock);
        if (const FStructureState* Found = Overrides.Find(P.StructureId)) { SC_EXIT(VoxelExit, "FStructureStateTable::Get", "const_FStructureState_Found_Overrides_Find_P_StructureId"); return *Found; }
    }
    return FStructureOccupation::InitialState(Planner, P);
}

void FStructureStateTable::Set(FName StructureId, const FStructureState& S)
{
    {
        FScopeLock L(&Lock);
        Overrides.Add(StructureId, S);
    }
    Save();
}
