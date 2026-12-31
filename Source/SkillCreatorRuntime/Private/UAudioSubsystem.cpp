#include "UAudioSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundAttenuation.h"
#include "Misc/ConfigCacheIni.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Quartz/QuartzSubsystem.h"
#include "Quartz/AudioMixerClockHandle.h"
#include "Sound/QuartzQuantizationUtilities.h"

namespace
{
    const TCHAR* GAudioSection = TEXT("/Script/SkillCreatorRuntime.AudioSettings");

    bool ParseBus(const FString& S, EAudioBus& Out)
    {
        if (S.Equals(TEXT("Music"), ESearchCase::IgnoreCase))   { Out = EAudioBus::Music;   return true; }
        if (S.Equals(TEXT("Sfx"), ESearchCase::IgnoreCase))     { Out = EAudioBus::Sfx;     return true; }
        if (S.Equals(TEXT("Ambient"), ESearchCase::IgnoreCase)) { Out = EAudioBus::Ambient; return true; }
        if (S.Equals(TEXT("Ui"), ESearchCase::IgnoreCase))      { Out = EAudioBus::Ui;      return true; }
        return false;
    }
}

const TCHAR* UAudioSubsystem::BusName(EAudioBus Bus)
{
    switch (Bus)
    {
    case EAudioBus::Music:   return TEXT("Music");
    case EAudioBus::Sfx:     return TEXT("Sfx");
    case EAudioBus::Ambient: return TEXT("Ambient");
    case EAudioBus::Ui:      return TEXT("Ui");
    default:                 return TEXT("?");
    }
}

void UAudioSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    for (float& V : BusVolumes) V = 1.f;
    LoadVolumes();

    const USoundRegistry* Reg = USoundRegistry::Get();
    int32 WithSounds = 0, NullSoft = 0;
    if (Reg)
    {
        for (const TPair<FName, FSoundEntry>& P : Reg->Entries)
        {
            if (P.Value.Sounds.Num() > 0) ++WithSounds;
            for (const TSoftObjectPtr<USoundBase>& S : P.Value.Sounds) if (S.IsNull()) ++NullSoft;
        }
    }
    UE_LOG(LogTemp, Log, TEXT("[Audio] Init registry=%s entries=%d withSounds=%d nullSoftRefs=%d busClasses=%d | vol master=%.2f music=%.2f sfx=%.2f ambient=%.2f ui=%.2f"),
        Reg ? TEXT("OK") : TEXT("MISSING"), Reg ? Reg->Entries.Num() : 0, WithSounds, NullSoft, Reg ? Reg->BusClasses.Num() : 0,
        MasterVolume, BusVolumes[0], BusVolumes[1], BusVolumes[2], BusVolumes[3]);
}

void UAudioSubsystem::Deinitialize()
{
    if (MusicComp)     { MusicComp->Stop(); }
    if (FadingOutComp) { FadingOutComp->Stop(); }
    MusicComp = nullptr;
    FadingOutComp = nullptr;
    Super::Deinitialize();
}

UAudioSubsystem* UAudioSubsystem::Get(const UObject* WorldCtx)
{
    if (!WorldCtx) return nullptr;
    const UWorld* World = WorldCtx->GetWorld();
    if (!World) return nullptr;
    if (UGameInstance* GI = World->GetGameInstance()) return GI->GetSubsystem<UAudioSubsystem>();
    return nullptr;
}

float UAudioSubsystem::GetBusVolume(EAudioBus Bus) const
{
    return (int32)Bus >= 0 && (int32)Bus < (int32)EAudioBus::Count ? BusVolumes[(int32)Bus] : 1.f;
}

float UAudioSubsystem::EffectiveVolume(EAudioBus Bus) const
{
    return MasterVolume * GetBusVolume(Bus);
}

void UAudioSubsystem::SetBusVolume(EAudioBus Bus, float Volume01)
{
    if ((int32)Bus < 0 || (int32)Bus >= (int32)EAudioBus::Count) return;
    BusVolumes[(int32)Bus] = FMath::Clamp(Volume01, 0.f, 1.f);
    SaveVolumes();
    if (Bus == EAudioBus::Music) ApplyMusicVolume();
    UE_LOG(LogTemp, Log, TEXT("[Audio] SetBusVolume %s=%.2f"), BusName(Bus), BusVolumes[(int32)Bus]);
}

void UAudioSubsystem::SetMasterVolume(float Volume01)
{
    MasterVolume = FMath::Clamp(Volume01, 0.f, 1.f);
    SaveVolumes();
    ApplyMusicVolume();
    UE_LOG(LogTemp, Log, TEXT("[Audio] SetMasterVolume %.2f"), MasterVolume);
}

void UAudioSubsystem::ApplyMusicVolume()
{
    const float V = CurrentMusicBaseVol * EffectiveVolume(EAudioBus::Music);
    if (MusicComp && (MusicComp->IsPlaying() || IntroComp)) MusicComp->SetVolumeMultiplier(V);
    if (IntroComp) IntroComp->SetVolumeMultiplier(V);
}

void UAudioSubsystem::LoadVolumes()
{
    float V;
    if (GConfig->GetFloat(GAudioSection, TEXT("Master"), V, GGameUserSettingsIni)) MasterVolume = FMath::Clamp(V, 0.f, 1.f);
    for (int32 i = 0; i < (int32)EAudioBus::Count; ++i)
        if (GConfig->GetFloat(GAudioSection, BusName((EAudioBus)i), V, GGameUserSettingsIni)) BusVolumes[i] = FMath::Clamp(V, 0.f, 1.f);
}

void UAudioSubsystem::SaveVolumes() const
{
    GConfig->SetFloat(GAudioSection, TEXT("Master"), MasterVolume, GGameUserSettingsIni);
    for (int32 i = 0; i < (int32)EAudioBus::Count; ++i)
        GConfig->SetFloat(GAudioSection, BusName((EAudioBus)i), BusVolumes[i], GGameUserSettingsIni);
    GConfig->Flush(false, GGameUserSettingsIni);
}

USoundBase* UAudioSubsystem::PickSound(FName Id, const FSoundEntry& Entry)
{
    TArray<int32> Valid;
    for (int32 i = 0; i < Entry.Sounds.Num(); ++i) if (!Entry.Sounds[i].IsNull()) Valid.Add(i);
    if (Valid.Num() == 0)
    {
        if (!WarnedIds.Contains(Id)) { WarnedIds.Add(Id); UE_LOG(LogTemp, Warning, TEXT("[Audio] Id=%s 沒有任何音檔（Sounds 空或全為 null）"), *Id.ToString()); }
        return nullptr;
    }
    const int32 Pick = Entry.bPlaylist ? Valid[PlaylistIndex % Valid.Num()] : Valid[FMath::RandRange(0, Valid.Num() - 1)];
    USoundBase* S = Entry.Sounds[Pick].LoadSynchronous();
    if (!S && !WarnedIds.Contains(Id))
    {
        WarnedIds.Add(Id);
        UE_LOG(LogTemp, Warning, TEXT("[Audio] Id=%s 音檔載入失敗：%s"), *Id.ToString(), *Entry.Sounds[Pick].ToSoftObjectPath().ToString());
    }
    return S;
}

UAudioComponent* UAudioSubsystem::PlayInternal(FName Id, const FVector* Loc)
{
    const USoundRegistry* Reg = USoundRegistry::Get();
    const FSoundEntry* Entry = Reg ? Reg->Find(Id) : nullptr;
    if (!Entry)
    {
        if (!WarnedIds.Contains(Id)) { WarnedIds.Add(Id); UE_LOG(LogTemp, Warning, TEXT("[Audio] 查不到事件 Id=%s（registry=%s）"), *Id.ToString(), Reg ? TEXT("OK") : TEXT("MISSING")); }
        return nullptr;
    }
    UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
    if (!World) { UE_LOG(LogTemp, Warning, TEXT("[Audio] Id=%s 播放失敗：GameInstance 沒有 World"), *Id.ToString()); return nullptr; }

    const double Now = FPlatformTime::Seconds();
    if (Entry->MinIntervalSec > 0.f)
    {
        if (const double* Last = LastPlayTime.Find(Id))
        {
            if (Now - *Last < Entry->MinIntervalSec)
            {
                ++SkippedByInterval.FindOrAdd(Id);
                if (Now - LastSkipLogTime > 3.0)
                {
                    LastSkipLogTime = Now;
                    FString S;
                    for (const TPair<FName, int32>& P : SkippedByInterval) S += FString::Printf(TEXT(" %s×%d"), *P.Key.ToString(), P.Value);
                    UE_LOG(LogTemp, Log, TEXT("[Audio] 因 MinInterval 略過累計:%s"), *S);
                }
                return nullptr;
            }
        }
        LastPlayTime.Add(Id, Now);
    }

    USoundBase* Sound = PickSound(Id, *Entry);
    if (!Sound) return nullptr;

    const float Vol = FMath::FRandRange(FMath::Min(Entry->VolumeMin, Entry->VolumeMax), FMath::Max(Entry->VolumeMin, Entry->VolumeMax)) * EffectiveVolume(Entry->Bus);
    const float Pitch = FMath::FRandRange(FMath::Min(Entry->PitchMin, Entry->PitchMax), FMath::Max(Entry->PitchMin, Entry->PitchMax));

    UAudioComponent* Comp = nullptr;
    if (Loc)
        Comp = UGameplayStatics::SpawnSoundAtLocation(World, Sound, *Loc, FRotator::ZeroRotator, Vol, Pitch, 0.f, Entry->Attenuation.LoadSynchronous());
    else
        Comp = UGameplayStatics::SpawnSound2D(World, Sound, Vol, Pitch);

    if (Comp)
        if (const TSoftObjectPtr<USoundClass>* SC = Reg->BusClasses.Find(Entry->Bus))
            if (USoundClass* C = SC->LoadSynchronous()) Comp->SoundClassOverride = C;

    ++PlayCount;
    const FString Where = Loc ? FString::Printf(TEXT("at(%.0f,%.0f,%.0f)cm"), Loc->X, Loc->Y, Loc->Z) : FString(TEXT("2D"));
    UE_LOG(LogTemp, Log, TEXT("[Audio] Play #%d id=%s bus=%s sound=%s vol=%.2f pitch=%.2f %s comp=%s"),
        PlayCount, *Id.ToString(), BusName(Entry->Bus), *Sound->GetName(), Vol, Pitch, *Where, Comp ? TEXT("OK") : TEXT("NULL"));
    return Comp;
}

UAudioComponent* UAudioSubsystem::Play2D(FName Id) { return PlayInternal(Id, nullptr); }
UAudioComponent* UAudioSubsystem::PlayAt(FName Id, const FVector& Location) { return PlayInternal(Id, &Location); }

void UAudioSubsystem::PlayMusic(FName Id, float FadeSec)
{
    if (Id == CurrentMusicId && MusicComp && (MusicComp->IsPlaying() || (IntroComp && IntroComp->IsPlaying())))
    {
        UE_LOG(LogTemp, Log, TEXT("[Audio] PlayMusic %s 已在播放，略過"), *Id.ToString());
        return;
    }
    const USoundRegistry* Reg = USoundRegistry::Get();
    const FSoundEntry* Entry = Reg ? Reg->Find(Id) : nullptr;
    UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
    if (!Entry || !World)
    {
        UE_LOG(LogTemp, Warning, TEXT("[Audio] PlayMusic 失敗 id=%s entry=%s world=%s"), *Id.ToString(), Entry ? TEXT("OK") : TEXT("NONE"), World ? TEXT("OK") : TEXT("NONE"));
        return;
    }
    if (Entry->bPlaylist && PlaylistId != Id) { PlaylistId = Id; PlaylistIndex = 0; }
    USoundBase* Sound = PickSound(Id, *Entry);
    if (!Sound) return;

    // 上一次還在淡出的直接停掉，目前這首改成淡出（先把 MusicComp 清掉再停，避免 Stop 觸發的播完事件被當成「播完要接下一首」）
    if (FadingOutComp) { FadingOutComp->Stop(); FadingOutComp = nullptr; }
    StopIntroAndClock();
    if (UAudioComponent* Old = MusicComp)
    {
        MusicComp = nullptr;
        if (FadeSec > 0.f) { Old->FadeOut(FadeSec, 0.f); FadingOutComp = Old; }
        else Old->Stop();
    }

    CurrentMusicBaseVol = FMath::FRandRange(FMath::Min(Entry->VolumeMin, Entry->VolumeMax), FMath::Max(Entry->VolumeMin, Entry->VolumeMax));
    const float Vol = CurrentMusicBaseVol * EffectiveVolume(EAudioBus::Music);
    if (USoundBase* Intro = Entry->IntroSound.IsNull() ? nullptr : Entry->IntroSound.LoadSynchronous())
    {
        if (StartIntroThenLoop(Intro, Sound, Vol, FadeSec))
        {
            CurrentMusicId = Id;
            return;
        }
        UE_LOG(LogTemp, Warning, TEXT("[Audio] 開場＋循環啟動失敗，退回只播循環版 id=%s"), *Id.ToString());
    }
    UAudioComponent* Comp = UGameplayStatics::SpawnSound2D(World, Sound, FadeSec > 0.f ? 0.f : Vol, 1.f, 0.f, nullptr, /*bPersistAcrossLevelTransition*/ true, /*bAutoDestroy*/ false);
    if (Comp)
    {
        if (const TSoftObjectPtr<USoundClass>* SC = Reg->BusClasses.Find(EAudioBus::Music))
            if (USoundClass* C = SC->LoadSynchronous()) Comp->SoundClassOverride = C;
        if (FadeSec > 0.f) Comp->FadeIn(FadeSec, Vol);
        if (Entry->bPlaylist) Comp->OnAudioFinishedNative.AddUObject(this, &UAudioSubsystem::OnMusicFinished);
    }
    MusicComp = Comp;
    CurrentMusicId = Id;
    UE_LOG(LogTemp, Log, TEXT("[Audio] PlayMusic id=%s sound=%s vol=%.2f fade=%.1fs playlist=%d 第%d首 loop=%d comp=%s"), *Id.ToString(), *Sound->GetName(), Vol, FadeSec,
           Entry->bPlaylist ? 1 : 0, PlaylistIndex, Sound->IsLooping() ? 1 : 0, Comp ? TEXT("OK") : TEXT("NULL"));
    if (Entry->bPlaylist && Sound->IsLooping())
        UE_LOG(LogTemp, Warning, TEXT("[Audio] 播放清單 %s 的音檔 %s 設成循環，播不完所以不會換下一首；匯入腳本應把清單音檔的 looping 關掉"), *Id.ToString(), *Sound->GetName());
}

void UAudioSubsystem::StopIntroAndClock()
{
    UAudioComponent* I = IntroComp;
    UQuartzClockHandle* Clock = MusicClock;
    IntroComp = nullptr;
    MusicClock = nullptr;
    if (I) I->Stop();
    if (Clock)
    {
        UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
        if (World) Clock->StopClock(World, /*CancelPendingEvents*/ true, Clock);
    }
}

bool UAudioSubsystem::StartIntroThenLoop(USoundBase* Intro, USoundBase* Loop, float Vol, float FadeSec)
{
    UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
    UQuartzSubsystem* Quartz = World ? UQuartzSubsystem::Get(World) : nullptr;
    const float IntroSec = Intro ? Intro->GetDuration() : 0.f;
    if (!World || !Quartz || !Quartz->IsQuartzEnabled() || !Loop || IntroSec < 0.25f || IntroSec > 60.f)
    {
        UE_LOG(LogTemp, Warning, TEXT("[Audio] Quartz 不可用或開場長度異常：world=%d quartz=%d introSec=%.3f"), World ? 1 : 0, Quartz ? 1 : 0, IntroSec);
        return false;
    }

    // 時鐘：拍號 1/4（一小節＝一個四分音符＝8 個 tick），每 tick＝開場長度/8 秒，所以「一小節＝開場長度」
    FQuartzClockSettings Settings;
    Settings.TimeSignature.NumBeats = 1;
    Settings.TimeSignature.BeatType = EQuartzTimeSignatureQuantization::QuarterNote;
    const FName ClockName(TEXT("SkillCreatorMusicClock"));
    UQuartzClockHandle* Clock = Quartz->CreateNewClock(World, ClockName, Settings, /*bOverrideSettingsIfClockExists*/ true, /*bUseAudioEngineClockManager*/ true);
    if (!Clock)
    {
        UE_LOG(LogTemp, Warning, TEXT("[Audio] CreateNewClock 失敗"));
        return false;
    }
    FOnQuartzCommandEventBP NoDelegate;
    FQuartzQuantizationBoundary Immediately(EQuartzCommandQuantization::None);
    Clock->SetSecondsPerTick(World, Immediately, NoDelegate, Clock, IntroSec / 8.f);

    UAudioComponent* IntroC = UGameplayStatics::CreateSound2D(World, Intro, Vol, 1.f, 0.f, nullptr, /*bPersistAcrossLevelTransition*/ true, /*bAutoDestroy*/ false);
    UAudioComponent* LoopC = UGameplayStatics::CreateSound2D(World, Loop, Vol, 1.f, 0.f, nullptr, true, false);
    if (!IntroC || !LoopC)
    {
        UE_LOG(LogTemp, Warning, TEXT("[Audio] 建立開場／循環元件失敗 intro=%d loop=%d"), IntroC ? 1 : 0, LoopC ? 1 : 0);
        if (IntroC) IntroC->DestroyComponent();
        if (LoopC) LoopC->DestroyComponent();
        return false;
    }
    if (const USoundRegistry* Reg = USoundRegistry::Get())
        if (const TSoftObjectPtr<USoundClass>* SC = Reg->BusClasses.Find(EAudioBus::Music))
            if (USoundClass* C = SC->LoadSynchronous()) { IntroC->SoundClassOverride = C; LoopC->SoundClassOverride = C; }

    // 開場：時鐘啟動那一刻（小節 0）開始；循環版：下一個小節起點（不在時鐘啟動時觸發），所以剛好在開場結束的那個樣本接上
    FQuartzQuantizationBoundary IntroAt(EQuartzCommandQuantization::Bar, 1.f, EQuarztQuantizationReference::BarRelative, /*bFireOnClockStart*/ true);
    FQuartzQuantizationBoundary LoopAt(EQuartzCommandQuantization::Bar, 1.f, EQuarztQuantizationReference::BarRelative, /*bFireOnClockStart*/ false);
    IntroC->PlayQuantized(World, Clock, IntroAt, NoDelegate, 0.f, FadeSec, Vol);
    LoopC->PlayQuantized(World, Clock, LoopAt, NoDelegate);
    Clock->StartClock(World, Clock);

    IntroComp = IntroC;
    MusicComp = LoopC;
    MusicClock = Clock;
    UE_LOG(LogTemp, Log, TEXT("[Audio] 開場＋循環：開場 %s %.3fs（%.0f 樣本@48k）、循環 %s，每 tick %.4fs，一小節＝開場長度，clock=%s"),
           *Intro->GetName(), IntroSec, IntroSec * 48000.f, *Loop->GetName(), IntroSec / 8.f, *ClockName.ToString());
    return true;
}

void UAudioSubsystem::OnMusicFinished(UAudioComponent* Comp)
{
    if (!Comp || Comp != MusicComp || CurrentMusicId.IsNone()) return;
    const FName Id = CurrentMusicId;
    const USoundRegistry* Reg = USoundRegistry::Get();
    const FSoundEntry* Entry = Reg ? Reg->Find(Id) : nullptr;
    if (!Entry || !Entry->bPlaylist) return;
    MusicComp = nullptr;
    CurrentMusicId = NAME_None;   // 讓 PlayMusic 不會把它當成「已在播放」略過
    ++PlaylistIndex;
    UE_LOG(LogTemp, Log, TEXT("[Audio] 清單 %s 播完一首，接第 %d 首（共 %d 檔，循環）"), *Id.ToString(), PlaylistIndex, Entry->Sounds.Num());
    PlayMusic(Id, 1.5f);
}

void UAudioSubsystem::StopMusic(float FadeSec)
{
    if (!MusicComp) { UE_LOG(LogTemp, Log, TEXT("[Audio] StopMusic：目前沒有音樂")); return; }
    StopIntroAndClock();
    UAudioComponent* Old = MusicComp;
    UE_LOG(LogTemp, Log, TEXT("[Audio] StopMusic id=%s fade=%.1fs"), *CurrentMusicId.ToString(), FadeSec);
    MusicComp = nullptr;
    CurrentMusicId = NAME_None;
    PlaylistId = NAME_None;
    if (FadeSec > 0.f)
    {
        if (FadingOutComp) FadingOutComp->Stop();
        Old->FadeOut(FadeSec, 0.f);
        FadingOutComp = Old;
    }
    else Old->Stop();
}

void UAudioSubsystem::LogAllIds() const
{
    const USoundRegistry* Reg = USoundRegistry::Get();
    if (!Reg) { UE_LOG(LogTemp, Warning, TEXT("[Audio] List：registry MISSING")); return; }
    UE_LOG(LogTemp, Log, TEXT("[Audio] List：共 %d 個 Id"), Reg->Entries.Num());
    for (const TPair<FName, FSoundEntry>& P : Reg->Entries)
        UE_LOG(LogTemp, Log, TEXT("[Audio]   %s bus=%s variants=%d interval=%.2f"), *P.Key.ToString(), BusName(P.Value.Bus), P.Value.Sounds.Num(), P.Value.MinIntervalSec);
}

// ── 測試用主控台指令 ──────────────────────────────────────────────────────────
namespace
{
    UAudioSubsystem* AudioFromWorld(UWorld* W)
    {
        if (!W && GEngine)
            for (const FWorldContext& C : GEngine->GetWorldContexts()) if (C.World() && C.World()->IsGameWorld()) { W = C.World(); break; }
        return UAudioSubsystem::Get(W);
    }

    FAutoConsoleCommandWithWorldAndArgs GAudioPlay(TEXT("Audio.Play"), TEXT("Audio.Play <事件Id>：播放音效"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
        { if (UAudioSubsystem* S = AudioFromWorld(W)) { if (A.Num() > 0) S->Play2D(FName(*A[0])); } }));

    FAutoConsoleCommandWithWorldAndArgs GAudioMusic(TEXT("Audio.Music"), TEXT("Audio.Music <事件Id> [淡入秒數]：播放音樂"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
        { if (UAudioSubsystem* S = AudioFromWorld(W)) { if (A.Num() > 0) S->PlayMusic(FName(*A[0]), A.Num() > 1 ? FCString::Atof(*A[1]) : 2.f); } }));

    FAutoConsoleCommandWithWorldAndArgs GAudioStopMusic(TEXT("Audio.StopMusic"), TEXT("Audio.StopMusic [淡出秒數]"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
        { if (UAudioSubsystem* S = AudioFromWorld(W)) S->StopMusic(A.Num() > 0 ? FCString::Atof(*A[0]) : 2.f); }));

    FAutoConsoleCommandWithWorldAndArgs GAudioVol(TEXT("Audio.Vol"), TEXT("Audio.Vol <Music|Sfx|Ambient|Ui|Master> <0~1>"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
        {
            UAudioSubsystem* S = AudioFromWorld(W);
            if (!S || A.Num() < 2) return;
            const float V = FCString::Atof(*A[1]);
            EAudioBus B;
            if (A[0].Equals(TEXT("Master"), ESearchCase::IgnoreCase)) S->SetMasterVolume(V);
            else if (ParseBus(A[0], B)) S->SetBusVolume(B, V);
            else UE_LOG(LogTemp, Warning, TEXT("[Audio] 不認得匯流排 %s"), *A[0]);
        }));

    FAutoConsoleCommandWithWorldAndArgs GAudioList(TEXT("Audio.List"), TEXT("Audio.List：列出登記表所有事件 Id"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W)
        { if (UAudioSubsystem* S = AudioFromWorld(W)) S->LogAllIds(); }));
}
