#pragma once
#include "CoreMinimal.h"
#include "StructureDef.h"

// 結構占領與狀態（2026-12-25；docs/設定-生物群系與地形.md §十一、§十二）。
// ⚠ 世界觀相關（城邦、占領、哥布林、鬼族…）之後會大調整：這裡只有「資料表＋通用演算法」，
//   演算法不認識任何具體的占領者或敵人；改世界觀＝改 FOccupationRegistry 的資料列。
//   狀態與占領者 Id 全用 FName（存檔存字串，改名不壞檔）。
// 尚未做（需要敵人與 NPC 系統，P6 後段）：依 FSquadDef 實際刷怪、俘虜 NPC、解放判定、商人營業。

// 敵人編隊（資料）：成員用「敵人類型 Id」（FName），之後敵人系統有了再對應
struct FSquadMember
{
    FName EnemyTypeId;
    int32 Min = 1, Max = 1;
};

struct FSquadDef
{
    FName Id;
    TArray<FSquadMember> Members;
    FName LeaderTypeId = NAME_None;          // 頭目／首領
    float RespawnSeconds = 120.f;            // 占領期間的補怪間隔；補到初始數量為止
};

struct FOccupierDef
{
    FName        Id;
    const TCHAR* DisplayName = TEXT("");
    float        Weight = 1.f;               // 同時合適時的抽選權重（哥布林 60／鬼族 40）
    TArray<FName> PreferredBiomes;           // 城邦所在群系屬於這些時，這個占領者合適
    FName        SquadId;                    // 占領期間內部的敵人編隊
    FName        CaptiveSquadId = NAME_None; // 牢籠裡的俘虜（NPC 類型 Id；之後 NPC 系統用）
    FName        OverlayTemplateId;          // 占領外觀：疊在原模板上的結構模板 Id
};

struct FOccupationRule
{
    FName StructureDefId;                    // 哪一種結構會被占領（例如 CityState）
    float Chance = 0.25f;                    // 每座被占領的機率
    int32 MinFreeInRegion = 1;               // 同區域至少保留幾座不被占領
    int32 MaxOccupiedPerRegion = 1;          // 同區域最多幾座被占領
    float LiberatedPriceMul = 0.9f;          // 解放後商人物價係數
    TArray<FOccupierDef> Occupiers;          // 第一個是「沒有合適的」時的後備
};

// 狀態 Id（FName，不用列舉）
namespace StructureStateId
{
    inline FName Free()      { return FName("Free"); }
    inline FName Occupied()  { return FName("Occupied"); }
    inline FName Liberated() { return FName("Liberated"); }
}

struct FStructureState
{
    FName State = FName("Free");
    FName Occupier = NAME_None;
    bool  bCaptivesFreed = false;
    bool operator==(const FStructureState& O) const { return State == O.State && Occupier == O.Occupier && bCaptivesFreed == O.bCaptivesFreed; }
};

class VOXELWORLD_API FOccupationRegistry
{
public:
    static const TArray<FOccupationRule>& GetRules();
    static const FOccupationRule* FindRule(FName StructureDefId);
    static const FOccupierDef* FindOccupier(const FOccupationRule& Rule, FName OccupierId);
    static const TArray<FSquadDef>& GetSquads();
    static const FSquadDef* FindSquad(FName SquadId);
    static TArray<FOccupationRule> BuildDefaultRules();
    static TArray<FSquadDef> BuildDefaultSquads();
};

class FStructurePlanner;

// 初始狀態（純函數；只由種子與規劃結果決定）：
//  機率 → 區域保底（至少留 MinFree 座不被占領、最多 MaxOccupied 座）→ 出生點保證的那座永遠自由 → 依群系挑占領者（權重抽選）。
class VOXELWORLD_API FStructureOccupation
{
public:
    static FStructureState InitialState(const FStructurePlanner& Planner, const FStructurePlacement& P,
                                        const TArray<FOccupationRule>& Rules = FOccupationRegistry::GetRules());
};

// 執行期的狀態表：只存「與初始狀態不同的」覆寫（占領被解放等玩家造成的變化），寫入檔案後讀回。
// thread-safe（背景 chunk 生成會查詢）。檔案：<世界資料夾>/structures.txt，每行「結構Id|狀態|占領者|俘虜已釋放(0/1)」。
class VOXELWORLD_API FStructureStateTable
{
public:
    void SetSavePath(const FString& Path);                  // 空字串＝不寫檔
    bool Load();
    bool Save() const;
    void Clear();

    FStructureState Get(const FStructurePlanner& Planner, const FStructurePlacement& P) const;
    void Set(FName StructureId, const FStructureState& S);  // 寫入覆寫並立即存檔
    int32 NumOverrides() const;

private:
    mutable FCriticalSection Lock;
    TMap<FName, FStructureState> Overrides;
    FString SavePath;
};
