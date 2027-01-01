#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "USoundRegistry.h"
#include "UAudioSubsystem.generated.h"

class UAudioComponent;
class UQuartzClockHandle;

// 音樂層＋音效層（docs/plan-audio-registry.md §六）。
// 音效／介面音：Play2D／PlayAt；音樂：PlayMusic／StopMusic（永遠只有一首，換曲交叉淡化）。
// 音量：四條匯流排＋主音量，皆為 0～1 乘數，存在 GameUserSettings.ini。診斷 log 前綴 [Audio]。
UCLASS()
class SKILLCREATORRUNTIME_API UAudioSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    static UAudioSubsystem* Get(const UObject* WorldCtx);

    UAudioComponent* Play2D(FName Id);
    UAudioComponent* PlayAt(FName Id, const FVector& Location);

    /** 同一首正在播就不重播；FadeSec 為 0 立即切換 */
    void PlayMusic(FName Id, float FadeSec = 2.f);
    void StopMusic(float FadeSec = 2.f);
    FName GetCurrentMusicId() const { return CurrentMusicId; }

    void  SetBusVolume(EAudioBus Bus, float Volume01);
    float GetBusVolume(EAudioBus Bus) const;
    void  SetMasterVolume(float Volume01);
    float GetMasterVolume() const { return MasterVolume; }

    /** 列出登記表所有 Id 到 log（Audio.List 用） */
    void LogAllIds() const;

private:
    UAudioComponent* PlayInternal(FName Id, const FVector* Loc);
    /** 播放清單的一首播完：接下一首（只處理目前這個音樂元件，被停掉或淡出的不理） */
    void OnMusicFinished(UAudioComponent* Comp);
    /** 開場＋循環：Quartz 時鐘一小節＝開場長度，開場在時鐘啟動那一刻播，循環版排在下一小節起點（樣本精度）。失敗回 false，呼叫端退回只播循環版 */
    bool StartIntroThenLoop(USoundBase* Intro, USoundBase* Loop, float Vol, float FadeSec);
    /** 停掉開場元件與 Quartz 時鐘（切曲／停止時用；先清參照再停，避免被當成播完事件） */
    void StopIntroAndClock();
    USoundBase* PickSound(FName Id, const FSoundEntry& Entry);
    float EffectiveVolume(EAudioBus Bus) const;
    void  ApplyMusicVolume();
    void  LoadVolumes();
    void  SaveVolumes() const;
    static const TCHAR* BusName(EAudioBus Bus);

    float BusVolumes[(int32)EAudioBus::Count];
    float MasterVolume = 1.f;

    UPROPERTY() TObjectPtr<UAudioComponent> MusicComp;
    UPROPERTY() TObjectPtr<UAudioComponent> FadingOutComp;
    UPROPERTY() TObjectPtr<UAudioComponent> IntroComp;
    UPROPERTY() TObjectPtr<UQuartzClockHandle> MusicClock;
    FName  CurrentMusicId;
    FName  PlaylistId;       // 目前輪播的清單 Id；換成別的 Id 才從第一首重來
    int32  PlaylistIndex = 0;
    float  CurrentMusicBaseVol = 1.f;   // 該曲目本身的音量（未乘匯流排與主音量）

    TMap<FName, double> LastPlayTime;
    TMap<FName, int32>  SkippedByInterval;
    TSet<FName>         WarnedIds;
    double              LastSkipLogTime = 0.0;
    int32               PlayCount = 0;
};
