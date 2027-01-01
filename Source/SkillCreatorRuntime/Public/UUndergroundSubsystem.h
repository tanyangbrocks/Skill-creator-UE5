// 地下管理子系統（2027-01-01；docs/plan-地下管理.md）：回答「玩家現在在地下的哪一層」，並提供給音樂、環境音、視覺、AI 使用。
// 判斷規則在 SkillCreatorCore 的 Depth::（純 C++、可離線測試）：深度帶是資料表（Id＋世界高度比例範圍＋標籤）；
// 「在地下」＝低於自然地表 3 格以上且頭頂有遮蔽；換層與進出地下有遲滯與去彈跳，並輸出轉場進度（交叉淡入音樂用）。
// 另外回報玩家目前身在哪一座結構（水晶洞窟、城邦…）裡，音樂可以依結構 Id 切換。
// 音樂系統接法：綁 OnBandChanged／OnUndergroundChanged／OnStructureChanged，或每幀讀 GetUndergroundBlend()／GetTransition()。
#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DepthBands.h"
#include "WorldNoise.h"   // TUniquePtr<FWorldNoise> 的解構在每個引用此標頭的檔都會被實體化，不能只前向宣告
#include "UUndergroundSubsystem.generated.h"


UCLASS()
class SKILLCREATORRUNTIME_API UUndergroundSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    UUndergroundSubsystem();
    virtual ~UUndergroundSubsystem() override;   // TUniquePtr<FWorldNoise>（不完整型別）的解構要放在 cpp
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UUndergroundSubsystem, STATGROUP_Tickables); }
    virtual bool IsTickableInEditor() const override { return false; }
    virtual void Deinitialize() override;

    // ── 目前狀態 ──
    bool    IsUnderground() const { return Tracker.IsUnderground(); }
    FName   GetBandId() const;                 // 深度帶 Id；不在地下＝"surface"
    FString GetBandName() const;               // 顯示名稱（資料）
    bool    BandHasTag(FName Tag) const;       // 目前這層有沒有這個標籤（mine、water、cavern、deep、hot…）
    float   GetDepthUnits() const { return LastDepthUnits; }    // 低於自然地表的深度（格；地表以上為負）
    float   GetFraction() const { return LastFraction; }        // 身體中心 Y ÷ 世界高度（0＝頂、1＝底）
    bool    IsSkyExposed() const { return LastReading.bSkyExposed; }
    // 平滑的「地下程度」0～1：0＝地表、1＝完全在地下（約 3 秒漸變）；音樂的地表／地下交叉淡入直接用它
    float   GetUndergroundBlend() const { return Tracker.GetUndergroundBlend(); }
    // 轉場：從哪一層（Id）到哪一層、進度 0～1（換層瞬間 0、約 3 秒後 1）
    void    GetTransition(FName& OutFrom, FName& OutTo, float& OutAlpha) const;
    // 玩家目前身在哪座結構裡（結構定義 Id，例如水晶洞窟、城邦；不在任何結構內＝None）
    FName   GetStructureDefId() const { return CurrentStructure; }
    const Depth::FTable& GetTable() const { return Table; }

    // ── 事件（音樂系統綁這些）──
    DECLARE_MULTICAST_DELEGATE_TwoParams(FOnBandChanged, FName /*新的層 Id（surface＝回到地表）*/, FName /*舊的*/);
    FOnBandChanged OnBandChanged;
    DECLARE_MULTICAST_DELEGATE_OneParam(FOnUndergroundChanged, bool /*是否在地下*/);
    FOnUndergroundChanged OnUndergroundChanged;
    DECLARE_MULTICAST_DELEGATE_TwoParams(FOnStructureChanged, FName /*新的結構定義 Id（None＝離開）*/, FName /*舊的*/);
    FOnStructureChanged OnStructureChanged;

private:
    Depth::FTable   Table = Depth::DefaultTable();
    Depth::FTracker Tracker;
    Depth::FReading LastReading;
    float LastDepthUnits = 0.f, LastFraction = 0.f;
    float SampleTimer = 0.f;
    FName CurrentStructure;
    TUniquePtr<FWorldNoise> Noise;
    TWeakObjectPtr<class AVoxelWorldActor> VoxelCache;

    class AVoxelWorldActor* Voxel();
    FName IdOf(int32 BandIdx) const;
    bool  GetPlayerTile(FIntVector& Out) const;
    void  Sample(const FIntVector& PT);
};
