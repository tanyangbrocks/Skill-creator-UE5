#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ICapturable.h"
#include "ACritter.generated.h"

class UStaticMeshComponent;
class AVoxelWorldActor;

// 小生物（2027-01-02；docs/plan-生物捕捉系統.md §六）：蝴蝶、蜜蜂、兔子、青蛙…體型很小、沒有威脅（不攻擊玩家）、
// 會逃跑或四處活動；用「網」捕捉（網力 > 掙脫力）。種類資料在 CaptureModel.h 的 Capture::Critters()（字串 Id）。
// 第一版：沒有戰鬥介面（不能被打，HP 只用在眷屬紀錄）；外觀先用引擎內建球體當佔位（素材記錄表 M31）。
UCLASS()
class SKILLCREATORRUNTIME_API ACritter : public AActor, public ICapturable
{
    GENERATED_BODY()
public:
    ACritter();
    void InitCritter(FName InId);
    FName GetCritterId() const { return CritterId; }
    float GetBodyRadiusCm() const;
    virtual void Tick(float DeltaTime) override;

    // ── ICapturable ──
    virtual Capture::Target GetCaptureTarget() const override { return Capture::Target::Critter; }
    virtual FName   GetCaptureSpeciesId() const override { return CritterId; }
    virtual FString GetCaptureDisplayName() const override;
    virtual float   GetCaptureHpFrac() const override { return 1.f; }
    virtual float   GetCaptureLimit() const override;          // 掙脫力
    virtual float   GetCaptureBonusPct() const override;
    virtual void    OnCaptureBegin(float Seconds) override;
    virtual void    OnCaptureFailed(AActor* Capturer) override;
    virtual void    OnCaptureSucceeded(AActor* Capturer) override;
    virtual void    FillCompanionRecord(Companion::FRecord& Out) const override;
    virtual AActor* GetCaptureActor() override { return this; }

    float LifetimeSeconds = 180.f;   // 太久沒被遇到就消失（小生物子系統也會在離玩家太遠時移除）

private:
    UPROPERTY() FName CritterId;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
    const Capture::FCritter* Def = nullptr;
    FVector Home = FVector::ZeroVector;
    FVector Heading = FVector::ZeroVector;
    float Age = 0.f, RepickTimer = 0.f, BoundLeft = 0.f, FleeLeft = 0.f;

    bool FindGround(const FVector& AtCm, FVector& OutGroundCm) const;
    AVoxelWorldActor* Voxel() const;
    float SpeedUnits(bool bFlee) const;
};
