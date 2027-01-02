#include "ACritter.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "MaterialRegistry.h"
#include "WorldScale.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"

namespace
{
    bool IsSolidTile(EMaterialType M)
    {
        if (M == EMaterialType::Air) return false;
        const EPhysicsCategory P = FMaterialRegistry::Get(M).Physics;
        return P == EPhysicsCategory::Static || P == EPhysicsCategory::Powder;
    }
}

ACritter::ACritter()
{
    PrimaryActorTick.bCanEverTick = true;
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
    RootComponent = Mesh;
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);   // 不擋玩家；被丟出的捕捉道具用距離判定
    Mesh->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));   // 佔位外觀（素材記錄表 M31）
    if (Sphere.Succeeded()) Mesh->SetStaticMesh(Sphere.Object);
}

void ACritter::InitCritter(FName InId)
{
    CritterId = InId;
    Def = Capture::FindCritter(std::string(TCHAR_TO_UTF8(*InId.ToString())));
    Home = GetActorLocation();
    const float S = Def ? Def->SizeUnits : 0.2f;
    Mesh->SetWorldScale3D(FVector(WorldScale::GeCm(S) / 100.f));
    Heading = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f).GetSafeNormal();
}

float ACritter::GetBodyRadiusCm() const { return WorldScale::GeCm(Def ? Def->SizeUnits : 0.2f) * 0.5f + WorldScale::GeCm(0.15f); }   // 多留一點容錯，丟得到

AVoxelWorldActor* ACritter::Voxel() const { return AVoxelWorldActor::FindInWorld(GetWorld()); }

bool ACritter::FindGround(const FVector& AtCm, FVector& OutGroundCm) const
{
    AVoxelWorldActor* VW = Voxel();
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    if (!TW) return false;
    const FGridPos G = WorldScale::WorldToTile(AtCm, TW->Height);
    const int32 R = WorldScale::UnitsI(3.f);   // 上下各找 3 格
    for (int32 y = G.Y - R; y <= G.Y + R; ++y)   // Y 增大＝向下；由上往下找「腳下是固體、頭上是空氣」
    {
        if (IsSolidTile(TW->GetTile(G.X, y, G.Z)) && !IsSolidTile(TW->GetTile(G.X, y - 1, G.Z)))
        {
            OutGroundCm = WorldScale::TileToWorld(FGridPos(G.X, y - 1, G.Z), TW->Height);
            return true;
        }
    }
    return false;
}

float ACritter::SpeedUnits(bool bFlee) const
{
    if (!Def) return 0.f;
    const std::string& M = Def->Move;
    float V = M == "fly" ? 1.6f : M == "hop" ? 1.2f : M == "ground" ? 1.5f : M == "tree" ? 1.0f : M == "crawl" ? 0.3f : 0.f;   // 格/秒；水中與鑽地的不位移
    return bFlee ? V * 2.5f : V;
}

void ACritter::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Age += DeltaTime;
    if (Age > LifetimeSeconds) { Destroy(); return; }
    if (BoundLeft > 0.f) { BoundLeft -= DeltaTime; return; }   // 被網罩住：定身
    if (!Def) return;
    const std::string& M = Def->Move;
    if (M == "water" || M == "burrow") return;   // 水中與鑽地的：原地（第一版）

    // 逃跑：玩家靠太近就往反方向跑（蜜蜂、蝙蝠不逃）
    const APawn* P = UGameplayStatics::GetPlayerPawn(this, 0);
    FVector Dir = Heading;
    bool bFlee = FleeLeft > 0.f;
    if (FleeLeft > 0.f) FleeLeft -= DeltaTime;
    if (P && Def->Id != "critter_bee" && Def->Id != "critter_bat")
    {
        const FVector ToMe = GetActorLocation() - P->GetActorLocation();
        const float Trig = WorldScale::GeCm(M == "fly" ? 2.f : 4.f);
        if (ToMe.SizeSquared2D() < Trig * Trig) { Dir = FVector(ToMe.X, ToMe.Y, 0.f).GetSafeNormal(); bFlee = true; }
    }
    if (!bFlee)
    {
        RepickTimer -= DeltaTime;
        if (RepickTimer <= 0.f)
        {
            RepickTimer = FMath::FRandRange(1.5f, 4.f);
            Heading = FMath::FRand() < 0.3f ? FVector::ZeroVector : FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f).GetSafeNormal();
            if (FVector::DistSquared2D(GetActorLocation(), Home) > FMath::Square(WorldScale::GeCm(6.f)))   // 離家太遠就往回走
                Heading = FVector(Home.X - GetActorLocation().X, Home.Y - GetActorLocation().Y, 0.f).GetSafeNormal();
        }
        Dir = Heading;
    }
    const float Step = WorldScale::GeCm(SpeedUnits(bFlee)) * DeltaTime;
    if (Dir.IsNearlyZero() || Step <= 0.f) return;
    FVector Next = GetActorLocation() + Dir * Step;
    FVector Ground;
    if (!FindGround(Next, Ground)) { Heading = -Heading; return; }   // 前面沒地（懸崖、洞）就轉向
    const float Hover = M == "fly" ? WorldScale::GeCm(FMath::Lerp(1.0f, 2.5f, 0.5f + 0.5f * FMath::Sin(Age * 1.3f))) : 0.f;
    Next.Z = Ground.Z + Hover;
    SetActorLocation(Next);
}

FString ACritter::GetCaptureDisplayName() const { return Def ? FString(UTF8_TO_TCHAR(Def->Name.c_str())) : CritterId.ToString(); }
float   ACritter::GetCaptureLimit() const { return Def ? Def->Escape : 0.2f; }
float   ACritter::GetCaptureBonusPct() const { return Def ? Def->BonusPct : 0.f; }
void    ACritter::OnCaptureBegin(float Seconds) { BoundLeft = Seconds; }
void    ACritter::OnCaptureFailed(AActor*) { BoundLeft = 0.f; FleeLeft = 5.f; }      // 網沒抓住：逃跑 5 秒
void    ACritter::OnCaptureSucceeded(AActor*) { Destroy(); }

void ACritter::FillCompanionRecord(Companion::FRecord& Out) const
{
    Out.SpeciesId = std::string(TCHAR_TO_UTF8(*CritterId.ToString()));
    Out.Category = "critter";
    Out.DisplayName = std::string(TCHAR_TO_UTF8(*GetCaptureDisplayName()));
    Out.Level = 1;
    Out.Hp = Out.MaxHp = Def ? static_cast<float>(Def->Hp) : 1.f;
}
