// 天空天體繪製（2027-01-02；docs/plan-天體素材接線.md §四，C3 階段）。
// 世界子系統：每幀讀 UCelestialSubsystem 的天象，把七顆太陽、月亮（月相＋外飾）、主星座與兩個伴星座畫成天球上面向相機的面片。
// 完全獨立：不改 ASkyController。面片自己生在一個隱藏 Actor 上，材質與貼圖查 UCelestialTextureRegistry（資料不齊就什麼都不畫並記 log）。
#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UCelestialSkySubsystem.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UCelestialSubsystem;
class UCelestialTextureRegistry;
class UTexture2D;

UCLASS()
class SKILLCREATORRUNTIME_API UCelestialSkySubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UCelestialSkySubsystem, STATGROUP_Tickables); }
    virtual bool IsTickableInEditor() const override { return false; }

private:
    struct FQuad
    {
        UStaticMeshComponent* Comp = nullptr;
        UMaterialInstanceDynamic* Mid = nullptr;
        FName TexId;                    // 目前貼的貼圖 Id（沒變就不重設）
        bool bVisible = false;
    };

    // 天球半徑（cm）與各天體的視角直徑（度）；先用可調常數，實機看了再調（計畫 §五-3）
    static constexpr double SkyRadiusCm = 800000.0;
    static constexpr float  SunAngleDeg = 7.f;
    static constexpr float  MoonAngleDeg = 6.f;
    static constexpr float  ConAngleDeg = 45.f;
    // 月盤貼圖畫在外飾畫布中央的尺寸比（包內說明：月盤約 592 px 置於 1024 外飾中央）
    static constexpr float  MoonInOrnament = 592.f / 1024.f;

    TWeakObjectPtr<AActor> Holder;
    const UCelestialTextureRegistry* Reg = nullptr;
    TArray<FQuad> Suns;                 // 與 Table.Suns 同序
    FQuad MoonDisk, MoonOrn;
    FQuad ConProj[3], ConStars[3];      // 0 主、1 前伴、2 後伴
    bool bReady = false;
    bool bInitTried = false;
    float LogTimer = 0.f;

    FQuad MakeQuad(const TCHAR* Name, int32 SortPriority);
    void Place(FQuad& Q, const FVector& Center, float AzimuthDeg, float ElevDeg, float AngleDeg, float SquareScale, FName TexId, float Opacity, const FLinearColor& Tint);
    void Hide(FQuad& Q);
    FVector DirOf(float AzimuthDeg, float ElevDeg) const;
};
