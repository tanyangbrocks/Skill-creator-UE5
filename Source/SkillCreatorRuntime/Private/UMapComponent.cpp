#include "UMapComponent.h"
#include "DiagLog.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "UMapWidget.h"
#include "ASkillCreatorHUD.h"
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
    if (!P || !P->IsAlive()) { SC_EXIT(RuntimeExit, "UMapComponent::TickComponent", "P_P_IsAlive"); return; }
    const FGridPos G = P->GetPosition();
    RevealAround(FIntPoint(G.X, G.Z));
}

void UMapComponent::ToggleMap()
{
    // 交給 HUD 的面板轉接（ASkillCreatorHUD::ToggleMap）：UI 專用輸入模式、游標、再按 M 關閉
    const APawn* Pawn = Cast<APawn>(GetOwner());
    APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
    if (ASkillCreatorHUD* HUD = PC ? PC->GetHUD<ASkillCreatorHUD>() : nullptr) HUD->ToggleMap();
}

const TCHAR* UMapComponent::MarkerTypeName(int32 Type)
{
    static const TCHAR* const N[] = { TEXT("圖釘"), TEXT("旗幟"), TEXT("房屋"), TEXT("危險"), TEXT("資源"), TEXT("目標") };
    return N[FMath::Clamp(Type, 0, MarkerTypeCount - 1)];
}

void UMapComponent::AddMarker(const FIntPoint& Tile, uint8 Type, const FString& Label)
{
    FUserMarker M; M.Tile = Tile; M.Type = Type; M.Label = Label;
    UserMarkers.Add(M);
    bMapDirty = true;
}

int32 UMapComponent::FindMarkerNear(const FIntPoint& Tile, float TileRadius) const
{
    int32 Best = INDEX_NONE; float BestD = TileRadius * TileRadius;
    for (int32 i = 0; i < UserMarkers.Num(); ++i)
    {
        const float D = FVector2D::DistSquared(FVector2D(UserMarkers[i].Tile), FVector2D(Tile));
        if (D <= BestD) { BestD = D; Best = i; }
    }
    return Best;
}

bool UMapComponent::RemoveMarkerNear(const FIntPoint& Tile, float TileRadius)
{
    const int32 I = FindMarkerNear(Tile, TileRadius);
    if (I == INDEX_NONE) { SC_EXIT(RuntimeExit, "UMapComponent::RemoveMarkerNear", "I_INDEX_NONE"); return false; }
    UserMarkers.RemoveAt(I);
    bMapDirty = true;
    return true;
}

FIntPoint UMapComponent::PixelToTile(const FVector2D& Px) const
{
    const float Scale = static_cast<float>(ViewCells) / WindowCells;           // 每個像素是幾個探索格
    const int32 Cell = CellTiles();
    const float CX = LastCenterCell.X + (Px.X - WindowCells * 0.5f) * Scale;
    const float CZ = LastCenterCell.Y + (Px.Y - WindowCells * 0.5f) * Scale;
    return FIntPoint(FMath::RoundToInt(CX * Cell + Cell * 0.5f), FMath::RoundToInt(CZ * Cell + Cell * 0.5f));
}

void UMapComponent::RevealAround(const FIntPoint& PlayerTileXZ)
{
    AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(GetWorld());
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    if (!VW || !TW) { SC_EXIT(RuntimeExit, "UMapComponent::RevealAround", "VW_TW"); return; }
    const int32 Cell = CellTiles();
    const int32 R = FMath::CeilToInt(WorldScale::Units(RevealRadiusUnits) / Cell);
    const FIntPoint C0(FMath::FloorToInt(static_cast<float>(PlayerTileXZ.X) / Cell), FMath::FloorToInt(static_cast<float>(PlayerTileXZ.Y) / Cell));
    int32 NewCells = 0;
    const int32 Before = Explored.Num();
    for (int32 dz = -R; dz <= R; ++dz)
        for (int32 dx = -R; dx <= R; ++dx)
        {
            if (dx * dx + dz * dz > R * R) { SC_EXIT(RuntimeExit, "UMapComponent::RevealAround", "dx_dx_dz_dz_R_R"); continue; }
            const FIntPoint K(C0.X + dx, C0.Y + dz);
            if (Explored.Contains(K)) { SC_EXIT(RuntimeExit, "UMapComponent::RevealAround", "Explored_Contains_K"); continue; }
            if (++NewCells > 600) { SC_EXIT(RuntimeExit, "UMapComponent::RevealAround", "NewCells_600"); return; }
            const int32 X = K.X * Cell + Cell / 2, Z = K.Y * Cell + Cell / 2;
            if (X < 1 || Z < 1 || X >= TW->Width - 1 || Z >= TW->Depth - 1) { SC_EXIT(RuntimeExit, "UMapComponent::RevealAround", "X_1_Z_1_X_TW_Width_1_Z_TW_Depth_1"); continue; }
            const int32 SurfaceY = VW->GetMapGenerator().GetHeightAt(X, Z);
            if (SurfaceY <= 0 || SurfaceY >= TW->Height - 1) { SC_EXIT(RuntimeExit, "UMapComponent::RevealAround", "SurfaceY_0_SurfaceY_TW_Height_1"); continue; }
            const EMaterialType Mat = TW->GetTile(X, SurfaceY, Z);
            FLinearColor Col = (Mat == EMaterialType::Air) ? FLinearColor(0.30f, 0.50f, 0.28f) : FMaterialRegistry::GetColor(Mat, 128);   // 區塊還沒載入時先用草地色
            const float H01 = 1.f - static_cast<float>(SurfaceY) / static_cast<float>(TW->Height);   // Y 越小越高
            const float Shade = 0.7f + 0.5f * H01;                                                   // 越高越亮，立體感
            Col = FLinearColor(FMath::Clamp(Col.R * Shade, 0.f, 1.f), FMath::Clamp(Col.G * Shade, 0.f, 1.f), FMath::Clamp(Col.B * Shade, 0.f, 1.f), 1.f);
            Explored.Add(K, Col.ToFColor(true).DWColor());
        }
    if (Explored.Num() != Before) bMapDirty = true;
}

FIntPoint UMapComponent::Paint(UTexture2D* Tex) const
{
    const ASkillCreatorCharacter* P = Cast<ASkillCreatorCharacter>(GetOwner());
    if (!Tex || !P) { SC_EXIT(RuntimeExit, "UMapComponent::Paint", "Tex_P"); return FIntPoint::ZeroValue; }
    const int32 Cell = CellTiles();
    const FGridPos G = P->GetPosition();
    const FIntPoint PC(FMath::FloorToInt(static_cast<float>(G.X) / Cell), FMath::FloorToInt(static_cast<float>(G.Z) / Cell));
    const FIntPoint Center(PC.X + FMath::RoundToInt(PanCells.X), PC.Y + FMath::RoundToInt(PanCells.Y));
    const_cast<UMapComponent*>(this)->LastCenterCell = Center;
    RenderTo(Tex, WindowCells, ViewCells, Center, false);
    return PC;
}

void UMapComponent::PaintMini(UTexture2D* Tex, int32 Size) const
{
    const ASkillCreatorCharacter* P = Cast<ASkillCreatorCharacter>(GetOwner());
    if (!Tex || !P) { SC_EXIT(RuntimeExit, "UMapComponent::PaintMini", "Tex_P"); return; }
    const int32 Cell = CellTiles();
    const FGridPos G = P->GetPosition();
    RenderTo(Tex, Size, MiniViewCells, FIntPoint(FMath::FloorToInt(static_cast<float>(G.X) / Cell), FMath::FloorToInt(static_cast<float>(G.Z) / Cell)), true);
}

void UMapComponent::RenderTo(UTexture2D* Tex, int32 Size, int32 InViewCells, const FIntPoint& Center, bool bMini) const
{
    const ASkillCreatorCharacter* P = Cast<ASkillCreatorCharacter>(GetOwner());
    if (!Tex || !P) { SC_EXIT(RuntimeExit, "UMapComponent::RenderTo", "Tex_P"); return; }
    const int32 Cell = CellTiles();
    const FGridPos G = P->GetPosition();
    const FIntPoint PC(FMath::FloorToInt(static_cast<float>(G.X) / Cell), FMath::FloorToInt(static_cast<float>(G.Z) / Cell));   // 玩家所在探索格
    const int32 Half = Size / 2;
    const float Scale = static_cast<float>(InViewCells) / Size;   // 每個像素＝幾個探索格（<1 放大、>1 縮小）

    TArray<FColor> Px; Px.Init(FColor(18, 20, 26, 255), Size * Size);   // 未探索＝深色
    for (int32 y = 0; y < Size; ++y)
        for (int32 x = 0; x < Size; ++x)
        {
            const FIntPoint K(Center.X + FMath::FloorToInt((x - Half) * Scale), Center.Y + FMath::FloorToInt((y - Half) * Scale));
            if (const uint32* C = Explored.Find(K)) Px[y * Size + x] = FColor(*C);
        }

    auto ToPixel = [&](const FIntPoint& CellPos) { return FIntPoint(Half + FMath::RoundToInt((CellPos.X - Center.X) / Scale), Half + FMath::RoundToInt((CellPos.Y - Center.Y) / Scale)); };
    auto Plot = [&](const FIntPoint& CellPos, int32 Sz, const FColor& Col, bool bClamp)
    {
        FIntPoint PP = ToPixel(CellPos);
        if (!bClamp && (PP.X < 0 || PP.Y < 0 || PP.X >= Size || PP.Y >= Size)) { SC_EXIT(RuntimeExit, "UMapComponent::RenderTo", "bClamp_PP_X_0_PP_Y_0_PP_X_Size_PP_Y_Size"); return; }
        PP.X = FMath::Clamp(PP.X, 0, Size - 1); PP.Y = FMath::Clamp(PP.Y, 0, Size - 1);   // 超出視窗＝畫在邊緣（提示方向）
        for (int32 dy = -Sz / 2; dy <= Sz / 2; ++dy)
            for (int32 dx = -Sz / 2; dx <= Sz / 2; ++dx)
            {
                const int32 px = FMath::Clamp(PP.X + dx, 0, Size - 1), py = FMath::Clamp(PP.Y + dy, 0, Size - 1);
                Px[py * Size + px] = Col;
            }
    };
    auto CellOf = [Cell](int32 TX, int32 TZ) { return FIntPoint(FMath::FloorToInt(static_cast<float>(TX) / Cell), FMath::FloorToInt(static_cast<float>(TZ) / Cell)); };

    // 使用者標記的圖樣（7×7）與顏色
    static const char* const Shapes[MarkerTypeCount][7] = {
        { "...#...", "..###..", ".#####.", "#######", ".#####.", "..###..", "...#..." },   // 圖釘（菱形）
        { "##.....", "####...", "#####..", "#####..", "#......", "#......", "#......" },   // 旗幟
        { "...#...", "..###..", ".#####.", "#######", ".#...#.", ".#...#.", ".#####." },   // 房屋
        { "...#...", "..###..", "..###..", ".#####.", ".#####.", "#######", "#######" },   // 危險（三角）
        { ".#####.", "#######", "#######", ".#####.", "..###..", "...#...", "......." },   // 資源（寶石）
        { "...#...", "...#...", "...#...", "#######", "...#...", "...#...", "...#..." },   // 目標（十字）
    };
    static const FColor ShapeColors[MarkerTypeCount] = { FColor(235, 60, 60), FColor(70, 130, 255), FColor(80, 210, 90), FColor(250, 220, 40), FColor(255, 150, 40), FColor(190, 90, 240) };
    auto PlotShape = [&](const FIntPoint& TileXZ, int32 Type)
    {
        const FIntPoint PP = ToPixel(CellOf(TileXZ.X, TileXZ.Y));
        if (bMini)   // 小地圖：圖樣太大，改畫 3×3 的彩色點
        {
            if (PP.X < 2 || PP.Y < 2 || PP.X >= Size - 2 || PP.Y >= Size - 2) { SC_EXIT(RuntimeExit, "UMapComponent::RenderTo", "PP_X_2_PP_Y_2_PP_X_Size_2_PP_Y_Size_2"); return; }
            for (int32 dy = -1; dy <= 1; ++dy) for (int32 dx = -1; dx <= 1; ++dx) Px[(PP.Y + dy) * Size + PP.X + dx] = ShapeColors[Type];
            SC_EXIT(RuntimeExit, "UMapComponent::RenderTo", "bMini");
            return;
        }
        if (PP.X < 4 || PP.Y < 4 || PP.X >= Size - 4 || PP.Y >= Size - 4) { SC_EXIT(RuntimeExit, "UMapComponent::RenderTo", "PP_X_4_PP_Y_4_PP_X_Size_4_PP_Y_Size_4"); return; }
        for (int32 pass = 0; pass < 2; ++pass)   // 先畫黑色外框（偏移 ±1），再畫本體
            for (int32 oy = (pass == 0 ? -1 : 0); oy <= (pass == 0 ? 1 : 0); ++oy)
                for (int32 ox = (pass == 0 ? -1 : 0); ox <= (pass == 0 ? 1 : 0); ++ox)
                    for (int32 sy = 0; sy < 7; ++sy)
                        for (int32 sx = 0; sx < 7; ++sx)
                            if (Shapes[Type][sy][sx] == '#')
                            {
                                const int32 px = PP.X - 3 + sx + ox, py = PP.Y - 3 + sy + oy;
                                if (px >= 0 && py >= 0 && px < Size && py < Size)
                                    Px[py * Size + px] = pass == 0 ? FColor(0, 0, 0, 255) : ShapeColors[Type];
                            }
    };

    // 標記層：商人（金，只畫已探索範圍內的）、追蹤中任務的目標（橘紅）、床（青）、使用者標記、玩家（白）
    const int32 DotSz = bMini ? 3 : 5;
    for (TActorIterator<ANPCCharacter> It(GetWorld()); It; ++It)
        if (It->IsAlive() && !It->Behavior.MerchantId.IsNone())
        {
            const FIntPoint K = CellOf(It->GridPosition.X, It->GridPosition.Z);
            if (Explored.Contains(K)) Plot(K, DotSz, FColor(255, 215, 60, 255), false);
        }
    if (UQuestSubsystem* QS = UQuestSubsystem::Get(this))
        for (const FQuestInstance& Q : QS->Quests)
            if (Q.State == EQuestState::Active && Q.bTracked)
                for (const FQuestObjective& O : Q.Objectives)
                    if (O.Type == TEXT("Reach")) Plot(CellOf(O.Pos.X, O.Pos.Z), bMini ? 3 : 7, FColor(255, 110, 40, 255), true);
    if (P->bHasBedSpawn) Plot(CellOf(P->BedSpawnTile.X, P->BedSpawnTile.Z), DotSz, FColor(80, 230, 230, 255), false);
    for (const FUserMarker& M : UserMarkers) PlotShape(M.Tile, M.Type);
    Plot(PC, DotSz, FColor::White, false);   // 玩家

    if (bMini)   // 圓形遮罩：圓外全透明（小地圖外觀是圓的）
    {
        const float R = Half - 1.f;
        for (int32 y = 0; y < Size; ++y)
            for (int32 x = 0; x < Size; ++x)
            {
                const float Dx = x + 0.5f - Half, Dy = y + 0.5f - Half;
                const float D2 = Dx * Dx + Dy * Dy;
                if (D2 > R * R) Px[y * Size + x] = FColor(0, 0, 0, 0);
                else if (D2 > (R - 1.5f) * (R - 1.5f)) Px[y * Size + x] = FColor(70, 95, 140, 255);   // 外圈線
            }
    }

    FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
    void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
    FMemory::Memcpy(Data, Px.GetData(), Px.Num() * sizeof(FColor));
    Mip.BulkData.Unlock();
    Tex->UpdateResource();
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

void UMapComponent::FillMarkerSave(TArray<FString>& Out) const
{
    Out.Reset();
    for (const FUserMarker& M : UserMarkers)
    {
        FString L = M.Label; L.ReplaceInline(TEXT("|"), TEXT("/"));
        Out.Add(FString::Printf(TEXT("%d|%d|%d|%s"), M.Tile.X, M.Tile.Y, static_cast<int32>(M.Type), *L));
    }
}

void UMapComponent::ApplyMarkerSave(const TArray<FString>& In)
{
    UserMarkers.Reset();
    for (const FString& S : In)
    {
        TArray<FString> F; S.ParseIntoArray(F, TEXT("|"), false);
        if (F.Num() >= 3) AddMarker(FIntPoint(FCString::Atoi(*F[0]), FCString::Atoi(*F[1])), static_cast<uint8>(FMath::Clamp(FCString::Atoi(*F[2]), 0, MarkerTypeCount - 1)), F.Num() >= 4 ? F[3] : FString());
    }
}

bool UMapComponent::SaveToWorldDir(const FString& WorldDir)
{
    if (WorldDir.IsEmpty() || !bMapDirty) { SC_EXIT(RuntimeExit, "UMapComponent::SaveToWorldDir", "WorldDir_IsEmpty_bMapDirty"); return true; }
    TArray<FString> Lines, E, M;
    Lines.Add(TEXT("SkillCreatorMap v1"));
    FillSave(E); FillMarkerSave(M);
    Lines.Reserve(E.Num() + M.Num() + 1);
    for (const FString& S : E) Lines.Add(TEXT("E:") + S);
    for (const FString& S : M) Lines.Add(TEXT("M:") + S);
    IFileManager::Get().MakeDirectory(*WorldDir, true);
    const bool bOk = FFileHelper::SaveStringArrayToFile(Lines, *(WorldDir / TEXT("map.dat")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    if (bOk) bMapDirty = false;
    return bOk;
}

bool UMapComponent::LoadFromWorldDir(const FString& WorldDir)
{
    TArray<FString> Lines, E, M;
    const bool bHas = !WorldDir.IsEmpty() && FFileHelper::LoadFileToStringArray(Lines, *(WorldDir / TEXT("map.dat")));
    if (bHas)
        for (const FString& L : Lines)
        {
            if (L.StartsWith(TEXT("E:"))) E.Add(L.Mid(2));
            else if (L.StartsWith(TEXT("M:"))) M.Add(L.Mid(2));
        }
    ApplySave(E); ApplyMarkerSave(M);   // 沒有檔案＝空白地圖（換世界時不能沿用上個世界的探索）
    PanCells = FVector2D::ZeroVector;
    bMapDirty = false;
    return bHas;
}
