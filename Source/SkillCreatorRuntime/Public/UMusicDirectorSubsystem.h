#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UMusicDirectorSubsystem.generated.h"

// 音樂導演（2027-01-01）：決定「現在該播哪一首」，UAudioSubsystem 只負責照 Id 播。
// 優先序：面板音樂（T 面板、技能編輯器，後開的蓋過先開的）＞ 地下（Music.Underground）＞ 夜晚（Music.Grassland.Night）＞ 白天（Music.Grassland.Day）。
// 世界音樂只在世界裡（找得到 AVoxelWorldActor）才管；標題畫面的音樂由 ASkillCreatorGameMode 起手。
// 面板關閉時還原的是「當下該播的那首」（不是開面板前的舊曲），所以開面板期間天亮或出地下也不會還原到過期的曲子。
// 日夜：UGameClockSubsystem::IsDay()（04:30～19:30 為白天）；地下：UUndergroundSubsystem::IsUnderground()（自帶遲滯與去彈跳）。
// 診斷 log 前綴 [MusicDir]。
UCLASS()
class SKILLCREATORRUNTIME_API UMusicDirectorSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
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

private:
    struct FPanelMusic { FName Key; FName Id; };
    TArray<FPanelMusic> Panels;
    FName LastApplied;
    float Accum = 0.f;

    void Evaluate(float FadeSec);
};
