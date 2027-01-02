#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UEffectRegistry.generated.h"

class UMaterialInterface;
class USoundBase;

// 特效登記表（docs/plan-asset-registry.md §5-2；特效 Id 清單見 docs/設定-特效素材表.md）。
// 「播哪個特效」與「特效怎麼做」分開：呼叫端只說特效 Id（EffectIds.h 的常數，例如 EffectId::SlashLight），
// Id 對應哪個資產、什麼形態、預設大小與時間，全在這張表。換素材＝改表裡那一列，呼叫端、資料、存檔都不動。
// 資產：/Game/Data/DA_EffectRegistry，由 scripts/make_effect_registry.py 依特效素材表建立並補齊所有 Id 的空列（可重複執行，已填的資產不會被覆蓋）。
// 表裡沒這個 Id、或這列還沒有資產時：Find 回傳 nullptr／HasAsset 為 false，呼叫端略過不播，不會壞（素材晚到也不卡程式）。
// 本表不依賴 Niagara 模組：資產用 UObject 軟引用存（Niagara System 或 StaticMesh），真正播放的元件在實作播放器時才引入 Niagara。

UENUM(BlueprintType)
enum class EEffectKind : uint8   // 只能在尾端追加
{
    None         UMETA(DisplayName = "未指定"),
    Niagara      UMETA(DisplayName = "Niagara 粒子／緞帶"),
    MeshMaterial UMETA(DisplayName = "網格＋發光材質"),
    Decal        UMETA(DisplayName = "貼花"),
    PostProcess  UMETA(DisplayName = "後製"),
};

UENUM(BlueprintType)
enum class EEffectSource : uint8   // 對應素材記錄表的「來源類型」；只能在尾端追加
{
    Placeholder  UMETA(DisplayName = "佔位／無資產"),
    AiBuilt      UMETA(DisplayName = "AI 建置"),
    Imported     UMETA(DisplayName = "外部匯入"),
    Unknown      UMETA(DisplayName = "來源不明（待確認）"),
};

USTRUCT(BlueprintType)
struct SKILLCREATORRUNTIME_API FEffectEntry
{
    GENERATED_BODY()
    /** 形態：決定播放時怎麼用 Asset／Material */
    UPROPERTY(EditAnywhere, BlueprintReadWrite) EEffectKind Kind = EEffectKind::None;
    /** Niagara System 或 StaticMesh（依 Kind）；空＝這個特效還沒有素材 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<UObject> Asset;
    /** MeshMaterial／Decal 用的材質（Niagara 不用） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<UMaterialInterface> Material;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USoundBase> Sound;
    /** 預設大小倍率與持續秒數；呼叫端可再乘上自己的值（例如武器長度） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float DefaultScale = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float DefaultDuration = 0.5f;
    /** 預設顏色；bUseCallerTint＝true 時以呼叫端給的顏色（例如元素色）為準 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FLinearColor DefaultTint = FLinearColor::White;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bUseCallerTint = true;
    /** true＝跟著擁有者移動（護罩、光環）；false＝留在原地 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bAttachToOwner = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) EEffectSource Source = EEffectSource::Placeholder;
    /** 來源說明（外部匯入要寫網址、作者、授權；同步記錄在素材記錄表） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FString SourceNote;
    /** 批次（1＝第一批、2、3）；只做管理用 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Batch = 3;
    /** Niagara 的顏色使用者參數名（每個 Fab 包各不相同；空＝不設顏色，照素材原色）。2027-01-02 新增，只能在尾端追加 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ColorParam;

    bool HasAsset() const { return !Asset.IsNull(); }
};

UCLASS(BlueprintType)
class SKILLCREATORRUNTIME_API UEffectRegistry : public UDataAsset
{
    GENERATED_BODY()
public:
    /** key＝特效 Id（snake_case，見 EffectIds.h） */
    UPROPERTY(EditAnywhere, Category = "Effects") TMap<FName, FEffectEntry> Effects;

    /** 載入（並快取）預設登記表；資產還沒建立回傳 nullptr */
    static const UEffectRegistry* Get();

    /** 查表；沒有這個 Id 回傳 nullptr（呼叫端略過不播） */
    const FEffectEntry* Find(FName Id) const { return Effects.Find(Id); }
    /** 這個 Id 在表裡、而且已經有素材 */
    bool HasAsset(FName Id) const { const FEffectEntry* E = Find(Id); return E && E->HasAsset(); }
    /** 載入該列的主要資產（LoadSynchronous）；沒有或載不到回傳 nullptr */
    UObject* ResolveAsset(FName Id) const;
    UMaterialInterface* ResolveMaterial(FName Id) const;

    /** 一次回報：總數、有素材的數量、各批次缺幾個（診斷用，也給 Effect.Dump 指令用） */
    void Summarize(int32& OutTotal, int32& OutWithAsset) const;

    static const TCHAR* DefaultPath() { return TEXT("/Game/Data/DA_EffectRegistry.DA_EffectRegistry"); }
};
