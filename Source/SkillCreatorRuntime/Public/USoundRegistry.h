#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "USoundRegistry.generated.h"

class USoundBase;
class USoundClass;
class USoundAttenuation;

// 音訊匯流排（docs/plan-audio-registry.md §五）：音樂、音效、環境、介面各一條，各有獨立音量。
UENUM(BlueprintType, meta=(ScriptName="SkillAudioBus"))   // 避免與引擎 UAudioBus 在 Python 同名
enum class EAudioBus : uint8
{
    Music,
    Sfx,
    Ambient,
    Ui,
    Count UMETA(Hidden)
};

// 一個事件 Id 對應的音檔與播放參數。
USTRUCT(BlueprintType)
struct SKILLCREATORRUNTIME_API FSoundEntry
{
    GENERATED_BODY()

    /** 多個＝隨機變體 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<TSoftObjectPtr<USoundBase>> Sounds;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) EAudioBus Bus = EAudioBus::Sfx;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float VolumeMin = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float VolumeMax = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float PitchMin = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float PitchMax = 1.f;
    /** 音樂「先播開場、再接循環」：開場音檔（不循環，播完剛好接上 Sounds[0] 的循環版）。由 Quartz 時鐘以樣本精度排程接續；Quartz 不可用時退回只播循環版。需為音樂匯流排 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USoundBase> IntroSound;
    /** 音樂播放清單：true＝Sounds 依序播放（每首不循環，播完接下一首，最後一首接回第一首，無限輪播）；false＝Sounds 是隨機變體。只有音樂匯流排的 Id 用得到 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bPlaylist = false;
    /** 同一 Id 的最短重播間隔（秒），0＝不限制 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float MinIntervalSec = 0.f;
    /** 3D 音效才需要，選填 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USoundAttenuation> Attenuation;
};

// 音訊登記表：事件 Id（FName，如 Sfx.Dig.Stone、Music.Explore）→ 音檔與參數。
// C++ 只用 Id 查表，不寫檔案路徑。資產：/Game/Data/DA_SoundRegistry，由 scripts/make_sound_registry.py 建立並填滿。
UCLASS(BlueprintType)
class SKILLCREATORRUNTIME_API USoundRegistry : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, Category = "Audio") TMap<FName, FSoundEntry> Entries;
    /** 選填：匯流排對應的 USoundClass（掛在播放元件上，留給之後的閃避與低通；音量不靠它） */
    UPROPERTY(EditAnywhere, Category = "Audio") TMap<EAudioBus, TSoftObjectPtr<USoundClass>> BusClasses;

    const FSoundEntry* Find(FName Id) const { return Entries.Find(Id); }

    /** 載入（並快取）預設登記表；資產還沒建立回傳 nullptr */
    static const USoundRegistry* Get();
    static const TCHAR* DefaultPath() { return TEXT("/Game/Data/DA_SoundRegistry.DA_SoundRegistry"); }
};
