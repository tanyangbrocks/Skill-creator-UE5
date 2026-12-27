#include "UMapComponent.h"
#include "UMapWidget.h"
#include "ASkillCreatorCharacter.h"
#include "ANPCCharacter.h"
#include "UQuestSubsystem.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "MapGenerator3D.h"
#include "MaterialRegistry.h"
#include "WorldScale.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

UMapComponent::UMapComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickInterval = 1.0f;   // 每秒探索一次就夠
}

int32 UMapComponent::CellTiles() const { return FMath::Max(1, FMath::RoundToInt(WorldScale::Units(CellUnits))); }

void UMapComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Fn)
{
    Super::TickComponent(DeltaTime, TickType, Fn);
    const ASkillCreatorCharacter* P = Cast<ASkillCreatorCharacter>(GetOwner());
    if (!P || !P->IsAlive()) return;
    const FGridPos G = P->GetPosition();
    RevealAround(FIntPoint(G.X, G.Z));
}

bool UMapComponent::IsOpen() const { return Widget.IsValid() && Widget->IsInViewport(); }

void UMapComponent::ToggleMap()
{
    if (UMapWidget* W = Widget.Get()) { if (W->IsInViewport()) { W->RemoveFromParent(); Widget.Reset(); return; } }
    APlayerController* PC = Cast<APlayerController>(Cast<APawn>(GetOwner()) ? Cast<APawn>(GetOwner())->GetController() : nullptr);
    if (!PC) return;
    UMapWidget* W = CreateWidget<UMapWidget>(PC, UMapWidget::StaticClass());
    if (!W) return;
    W->Bind(this);
    W->AddToViewport(40);
    Widget = W;
}

void UMapComponent::RevealAround(const FIntPoint& PlayerTileXZ)
{
    AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(GetWorld());
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    if (!VW || !TW) return;
    const int32 Cell = CellTiles();
    const int32 R = FMath::CeilToInt(WorldScale::Units(RevealRadiusUnits) / Cell);
    const FIntPoint C0(FMath::FloorToInt(static_cast<float>(PlayerTileXZ.X) / Cell), FMath::FloorToInt(static_cast<float>(PlayerTileXZ.Y) / Cell));
    int32 NewCells = 0;
    for (int32 dz = -R; dz <= R; ++dz)
        for (int32 dx = -R; dx <= R; ++dx)
        {
            if (dx * dx + dz * dz > R * R) continue;
            const FIntPoint K(C0.X + dx, C0.Y + dz);
            if (Explored.Contains(K)) continue;
            if (++NewCells > 600) return;   // 每次最多新探索 600 格，免得一次算太久
            const int32 X = K.X * Cell + Cell / 2, Z = K.Y * Cell + Cell / 2;
            if (X < 1 || Z < 1 || X >= TW->Width - 1 || Z >= TW->Depth - 1) continue;
            const int32 SurfaceY = VW->GetMapGenerator().GetHeightAt(X, Z);
            if (SurfaceY <= 0 || SurfaceY >= TW->Height - 1) continue;
            const EMaterialType Mat = TW->GetTile(X, SurfaceY, Z);
            FLinearColor Col = (Mat == EMaterialType::Air) ? FLinearColor(0.30f, 0.50f, 0.28f) : FMaterialRegistry::GetColor(Mat, 128);   // 區塊還沒載入時先用草地色
            const float H01 = 1.f - static_cast<float>(SurfaceY) / static_cast<float>(TW->Height);   // Y 越小越高
            const float Shade = 0.7f + 0.5f * H01;                                                   // 越高越亮，立體感
            Col = FLinearColor(FMath::Clamp(Col.R * Shade, 0.f, 1.f), FMath::Clamp(Col.G * Shade, 0.f, 1.f), FMath::Clamp(Col.B * Shade, 0.f, 1.f), 1.f);
            Explored.Add(K, Col.ToFColor(true).DWColor());
        }
}

FIntPoint UMapComponent::Paint(UTexture2D* Tex) const
{
    const ASkillCreatorCharacter* P = Cast<ASkillCreatorCharacter>(GetOwner());
    if (!Tex || !P) return FIntPoint::ZeroValue;
    const int32 Cell = CellTiles();
    const FGridPos G = P->GetPosition();
    const FIntPoint PC(FMath::FloorToInt(static_cast<float>(G.X) / Cell), FMath::FloorToInt(static_cast<float>(G.Z) / Cell));
    const int32 Half = WindowCells / 2;

    TArray<FColor> Px; Px.Init(FColor(18, 20, 26, 255), WindowCells * WindowCells);   // 未探索＝深色
    for (int32 y = 0; y < WindowCells; ++y)
        for (int32 x = 0; x < WindowCells; ++x)
            if (const uint32* C = Explored.Find(FIntPoint(PC.X + x - Half, PC.Y + y - Half))) Px[y * WindowCells + x] = FColor(*C);

    auto Plot = [&](const FIntPoint& CellPos, int32 Size, const FColor& Col)
    {
        const int32 CX = CellPos.X - PC.X + Half, CY = CellPos.Y - PC.Y + Half;
        for (int32 dy = -Size / 2; dy <= Size / 2; ++dy)
            for (int32 dx = -Size / 2; dx <= Size / 2; ++dx)
            {
                const int32 px = FMath::Clamp(CX + dx, 0, WindowCells - 1), py = FMath::Clamp(CY + dy, 0, WindowCells - 1);   // 超出視窗＝畫在邊緣（提示方向）
                Px[py * WindowCells + px] = Col;
            }
    };
    auto CellOf = [Cell](int32 TX, int32 TZ) { return FIntPoint(FMath::FloorToInt(static_cast<float>(TX) / Cell), FMath::FloorToInt(static_cast<float>(TZ) / Cell)); };

    // 標記層：商人（金，只畫已探索範圍內的）、追蹤中任務的目標（橘紅）、床（青）、玩家（白）
    for (TActorIterator<ANPCCharacter> It(GetWorld()); It; ++It)
        if (It->IsAlive() && !It->Behavior.MerchantId.IsNone())
        {
            const FIntPoint K = CellOf(It->GridPosition.X, It->GridPosition.Z);
            if (Explored.Contains(K)) Plot(K, 5, FColor(255, 215, 60, 255));
        }
    if (UQuestSubsystem* QS = UQuestSubsystem::Get(this))
        for (const FQuestInstance& Q : QS->Quests)
            if (Q.State == EQuestState::Active && Q.bTracked)
                for (const FQuestObjective& O : Q.Objectives)
                    if (O.Type == TEXT("Reach")) Plot(CellOf(O.Pos.X, O.Pos.Z), 7, FColor(255, 110, 40, 255));
    if (P->bHasBedSpawn) Plot(CellOf(P->BedSpawnTile.X, P->BedSpawnTile.Z), 5, FColor(80, 230, 230, 255));
    Plot(PC, 5, FColor::White);   // 玩家

    FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
    void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
    FMemory::Memcpy(Data, Px.GetData(), Px.Num() * sizeof(FColor));
    Mip.BulkData.Unlock();
    Tex->UpdateResource();
    return PC;
}

void UMapComponent::FillSave(TArray<FString>& Out) const
{
    Out.Reset();
    Out.Reserve(Explored.Num());
    for (const TPair<FIntPoint, uint32>& P : Explored) Out.Add(FString::Printf(TEXT("%d,%d,%u"), P.Key.X, P.Key.Y, P.Value));
}

void UMapComponent::ApplySave(const TArray<FString>& In)
{
    Explored.Reset();
    for (const FString& S : In)
    {
        TArray<FString> F; S.ParseIntoArray(F, TEXT(","), false);
        if (F.Num() == 3) Explored.Add(FIntPoint(FCString::Atoi(*F[0]), FCString::Atoi(*F[1])), static_cast<uint32>(FCString::Strtoui64(*F[2], nullptr, 10)));
    }
}
