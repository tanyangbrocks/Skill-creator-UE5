#pragma once
#include "CoreMinimal.h"
#include "AWorldUnit.h"
#include "ICollectible.h"
#include "AForageEntity.generated.h"

// 通用採集植物（野莓叢等）：資料來自 FForageRegistry（Core/ForageDef.h），採完變空叢、過 RespawnSeconds 再結果。
// 沿用 AWeedEntity 的生成與自毀模式（由 ASkillCreatorCharacter::TickWeedGrowth 的 random tick 生成）。
UCLASS()
class SKILLCREATORRUNTIME_API AForageEntity : public AWorldUnit, public ICollectible
{
    GENERATED_BODY()
public:
    AForageEntity();

    FName ForageId;          // 生成方在 SpawnActor 後設定（資料表 Id）

    virtual void Collect(APlayerController* Collector) override;
    virtual bool CanBeCollected(const APlayerController* Collector) const override { return bRipe; }
    virtual void Tick(float DeltaTime) override;

private:
    bool  bRipe = true;
    float RegrowTimer = 0.f;
    void  ApplyRipeVisual();
};
