#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UMusicDirectorSubsystem.generated.h"

// 音樂導演（2027-01-01）：決定「現在該播哪一首」，UAudioSubsystem 只負責照 Id 播。
// 優先序：面板音樂（T 面板、技能編輯器，後開的蓋過先開的）＞ 所在結構的音樂（城邦 CityState → Music.Village，停留／離開各去彈跳 2 秒）＞ 地下（Music.Underground）＞ 夜晚（Music.Grassland.Night）＞ 白天（Music.Grassland.Day）。
// 世界音樂只在世界裡（找得到 AVoxelWorldActor）才管；標題畫面的音樂由 ASkillCreatorGameMode 起手。
// 面板關閉時還原的是「當下該播的那首」（不是開面板前的舊曲），所以開面板期間天亮或出地下也不會還原到過期的曲子。
// 日夜：UGameClockSubsystem::IsDay()（04:30～19:30 為白天）；地下：UUndergroundSubsystem::IsUnderground()（自帶遲滯與去彈跳）。
// 診斷 log 前綴 [MusicDir]。
class FWorldNoise;

UCLASS()
class SKILLCREATORRUNTIME_API UMusicDirectorSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    UMusicDirectorSubsystem();
    virtual ~UMusicDirectorSubsystem() override;
    virtual void Deinitialize() override;
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UMusicDirectorSubsystem, STATGROUP_Tickables); }
    virtual bool IsTickableInEditor() const override { return false; }

    /** 開面板：Key 是面板名（同一個 Key 重複呼叫只會更新），MusicId 是面板音樂。找不到導演時直接播 */
    static void PanelOn(const UObject* WorldCtx, FName Key, FName MusicId, float FadeSec = 1.5f);
    /** 關面板：移除該 Key，還原成當下該播的音樂（可能是另一個面板的、地下、夜晚或白天） */
    static void PanelOff(const UObject* WorldCtx, FName Key, float FadeSec = 2.f);

    /** 目前世界（不含面板）該播的音樂 Id */
    FName GetWorldMusicId() const;
    /** 結構定義 Id → 音樂 Id（城邦 CityState → Music.Village）；沒有對應回 NAME_None。要加別的結構在 .cpp 的表裡加一行 */
    static FName MusicForStructure(FName StructureDefId);

private:
    struct FPanelMusic { FName Key; FName Id; };
    TArray<FPanelMusic> Panels;
    FName LastApplied;
    // 結構音樂（去彈跳）：UUndergroundSubsystem 約 4 Hz 回報所在結構，站在占地邊緣會來回跳，穩定 2 秒才算
    FName StableStructure;
    FName PendingStructure;
    float PendingStructureSec = 0.f;
    float Accum = 0.f;
    // 海邊（夜晚＋靠海 → Music.SeasideNight）：玩家本人或周圍一圈取樣點有水深（海洋）才算靠海，穩定 2 秒才採用
    TUniquePtr<FWorldNoise> Noise;
    bool  bNearSeaStable = false;
    bool  bNearSeaPending = false;
    float PendingSeaSec = 0.f;
    float SeaSampleTimer = 0.f;
    bool  SampleNearSea();

    void Evaluate(float FadeSec);
};
