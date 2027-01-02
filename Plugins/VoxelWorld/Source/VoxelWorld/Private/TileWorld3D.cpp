#include "TileWorld3D.h"
#include "Misc/Paths.h"
#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "ElementalReactionTable.h"
#include "CaCellPacking.h"
#include "WorldScale.h"
#include "DiagLog.h"

// ============================================================
// 構造 / 解構
// ============================================================

FTileWorld3D::FTileWorld3D()
    : Rng(12345)
{}

FTileWorld3D::~FTileWorld3D()
{
    WaitForAsyncSave();
    ClearAllChunks();
    GpuSim.Release();
}

void FTileWorld3D::ClearAllChunks()
{
    for (auto& Pair : Chunks)
        delete Pair.Value;
    Chunks.Empty();
    DirtyChunks.Empty();
    PendingNeighborDirty.Empty();
    OccupiedCells.Empty();
    CaReactionQueue.Empty();
}

// ============================================================
// GPU CA（M-10 Phase 1-5 完成）
// ============================================================

void FTileWorld3D::InitGpu()
{
    GpuSim.Initialize();
}

void FTileWorld3D::UpdateGpuOrigin(int32 wx, int32 wy, int32 wz)
{
    GpuSim.SetOrigin(wx, wy, wz);
}

bool FTileWorld3D::InGpuZone(int32 x, int32 y, int32 z) const
{
    if (!GpuSim.IsAvailable()) { SC_EXIT(VoxelExit, "FTileWorld3D::InGpuZone", "GpuSim_IsAvailable"); return false; }
    return FMath::Abs(x - GpuSim.GetOriginX()) <= FCaGpuSimulator::ZoneW / 2 &&
           FMath::Abs(y - GpuSim.GetOriginY()) <= FCaGpuSimulator::ZoneH / 2 &&
           FMath::Abs(z - GpuSim.GetOriginZ()) <= FCaGpuSimulator::ZoneD / 2;
}

void FTileWorld3D::SetCellFromGpu(int32 x, int32 y, int32 z, uint32 PackedCell)
{
    // 只覆寫 GPU 會動到的欄位（MaterialID/CA_State/Variant），保留現有 Category——
    // GPU shader 完全不知道 ETileCategory，這個欄位的賦值權責不在這裡（見
    // docs/plan-m10-gpu-ca.md §五決策 1：目前全專案都還沒有任何地方真的填 Category）。
    FTileCell Cell = GetCell(x, y, z);
    Cell.MaterialID = CaCellPacking::UnpackMaterialID(PackedCell);
    Cell.CA_State    = CaCellPacking::UnpackTimer(PackedCell);
    Cell.Variant     = CaCellPacking::UnpackVariant(PackedCell);
    WriteCell(x, y, z, Cell);
}

// ── Phase 5 CVar：r.VoxelWorld.GpuCaAsync 1 開啟非同步 readback ──────────────
// 預設 0（sync）；在 PIE 測量完 Phase 4 確認 sync 是瓶頸後，設 1 啟用 Phase 5。
static TAutoConsoleVariable<int32> CVarGpuCaAsync(
    TEXT("r.VoxelWorld.GpuCaAsync"), 0,
    TEXT("0 = sync GPU CA (Phase 3/4)  1 = 1-frame async readback (Phase 5)"));

void FTileWorld3D::TickGpuZone()
{
    QUICK_SCOPE_CYCLE_COUNTER(STAT_CaGpu_TickTotal);

    // Phase 4 計時（每 10 秒 UE_LOG 一次，提供具體 ms 值）
    static double GpuTickLastLogTime = 0.0;
    const double TickStart = FPlatformTime::Seconds();

    const bool bAsync = CVarGpuCaAsync.GetValueOnGameThread() != 0;

    // ── Phase 5：先收上一幀 async 結果（若 GPU 已就緒）────────────────────────
    if (bAsync && GpuSim.HasPendingAsync())
    {
        GpuSim.TryCollectAsync([this](int32 wx, int32 wy, int32 wz, uint32 Cell)
        {
            SetCellFromGpu(wx, wy, wz, Cell);
        });
    }

    // Zone 中心是玩家所在格（UpdateGpuOrigin 設的），反推世界座標最小角。
    const int32 OX = GpuSim.GetOriginX() - FCaGpuSimulator::ZoneW / 2;
    const int32 OY = GpuSim.GetOriginY() - FCaGpuSimulator::ZoneH / 2;
    const int32 OZ = GpuSim.GetOriginZ() - FCaGpuSimulator::ZoneD / 2;
    constexpr int32 W = FCaGpuSimulator::ZoneW;
    constexpr int32 H = FCaGpuSimulator::ZoneH;
    constexpr int32 D = FCaGpuSimulator::ZoneD;

    // ── Phase 4：稀疏 chunk 打包（取代 4M 次 TMap::Find GetCell 呼叫）──────────
    // Zone = 128×256×128，chunk = 16³，zone 最多覆蓋 8×16×8 = 1024 個 chunk slot，
    // 其中大多數是 air chunk（不在 Chunks TMap），直接跳過。
    // 實際有地形的 chunk（~200-400 個）各自做一次 4096 元素的 flat array 讀取，
    // 大幅優於原版 4,194,304 次 TMap hash lookup。
    {
        QUICK_SCOPE_CYCLE_COUNTER(STAT_CaGpu_PackZone);

        TArray<uint32> PackedCells;
        PackedCells.SetNumZeroed(W * H * D);  // 預設 0 = Air = 無 physics bit

        const FIntVector ChunkMin = WorldToChunk(OX,         OY,         OZ);
        const FIntVector ChunkMax = WorldToChunk(OX + W - 1, OY + H - 1, OZ + D - 1);

        for (int32 CZ = ChunkMin.Z; CZ <= ChunkMax.Z; ++CZ)
        for (int32 CY = ChunkMin.Y; CY <= ChunkMax.Y; ++CY)
        for (int32 CX = ChunkMin.X; CX <= ChunkMax.X; ++CX)
        {
            FChunk3D* const* Found = Chunks.Find(FIntVector(CX, CY, CZ));
            if (!Found) { SC_EXIT(VoxelExit, "FTileWorld3D::TickGpuZone", "Found"); continue; }
            FChunk3D* Chunk = *Found;

            const int32 WX0 = CX * FChunk3D::Size;
            const int32 WY0 = CY * FChunk3D::Size;
            const int32 WZ0 = CZ * FChunk3D::Size;

            // chunk 中重疊 zone 的 local 範圍
            const int32 lxMin = FMath::Max(0, OX - WX0);
            const int32 lxMax = FMath::Min(FChunk3D::Size - 1, OX + W - 1 - WX0);
            const int32 lyMin = FMath::Max(0, OY - WY0);
            const int32 lyMax = FMath::Min(FChunk3D::Size - 1, OY + H - 1 - WY0);
            const int32 lzMin = FMath::Max(0, OZ - WZ0);
            const int32 lzMax = FMath::Min(FChunk3D::Size - 1, OZ + D - 1 - WZ0);

            for (int32 lz = lzMin; lz <= lzMax; ++lz)
            for (int32 ly = lyMin; ly <= lyMax; ++ly)
            for (int32 lx = lxMin; lx <= lxMax; ++lx)
            {
                const FTileCell& Cell = Chunk->CellAt(lx, ly, lz);
                if (Cell.MaterialID == 0) { SC_EXIT(VoxelExit, "FTileWorld3D::TickGpuZone", "Cell_MaterialID_0"); continue; }

                const int32 zx = WX0 + lx - OX;
                const int32 zy = WY0 + ly - OY;
                const int32 zz = WZ0 + lz - OZ;
                PackedCells[zz * H * W + zy * W + zx] =
                    CaCellPacking::Pack(Cell.MaterialID, Cell.CA_State, Cell.Variant);
            }
        }

        // ── 踢 GPU 工作（sync 或 async 路徑）────────────────────────────────────
        if (bAsync)
        {
            // Phase 5：BeginAsync 踢出去，下一幀 TryCollectAsync 收結果（1-frame latency）
            GpuSim.BeginAsync(MoveTemp(PackedCells), W, H, D, static_cast<uint32>(Frame));
        }
        else
        {
            // Phase 3/4 sync 路徑（Upload+Simulate+Download 各自 FlushRenderingCommands）
            if (!GpuSim.Upload(PackedCells, W, H, D)) { SC_EXIT(VoxelExit, "FTileWorld3D::TickGpuZone", "GpuSim_Upload_PackedCells_W_H_D"); return; }

            GpuSim.Simulate(static_cast<uint32>(Frame));

            GpuSim.Download([this, OX, OY, OZ](int32 lx, int32 ly, int32 lz, uint32 PackedCell)
            {
                SetCellFromGpu(OX + lx, OY + ly, OZ + lz, PackedCell);
            });
        }
    }

    // Phase 4 UE_LOG：每 10 秒輸出一次 GPU CA tick 總 ms（包含 pack + 所有 FlushRenderingCommands）
    const double TickEnd = FPlatformTime::Seconds();
    if (TickEnd - GpuTickLastLogTime >= 10.0)
    {
        GpuTickLastLogTime = TickEnd;
        const double TotalMs = (TickEnd - TickStart) * 1000.0;
        SC_DIAG(TileWorld3D, Info, TEXT("[M-10 Phase 4] TickGpuZone total=%.2fms  mode=%s  (PIE console: stat quick for per-step breakdown)"),
            TotalMs, bAsync ? TEXT("async") : TEXT("sync"));
    }
}

void FTileWorld3D::DestroyTile(int32 x, int32 y, int32 z, EDestroyReason Reason)
{
    EMaterialType OldMat = GetTile(x, y, z);
    if (OldMat == EMaterialType::Air) { SC_EXIT(VoxelExit, "FTileWorld3D::DestroyTile", "OldMat_EMaterialType_Air"); return; }
    // P-11: BreakToMaterial — 採礦/爆炸破壞後轉換為指定材質（Air = 直接清空）
    const FMaterialData& D = FMaterialRegistry::Get(OldMat);
    if (!TileOverrides.IsEmpty())
        if (const FTileOverride* O = TileOverrides.Find(FIntVector(x, y, z)))
            if (!FMath::IsNearlyEqual(O->BrittlenessMul, 1.f))
            {
                TPair<float, int32>& Acc = DestroyedBrittleness.FindOrAdd(OldMat);
                Acc.Key += O->BrittlenessMul;
                Acc.Value += 1;
            }
    SetTile(x, y, z, D.BreakToMaterial != EMaterialType::Air ? D.BreakToMaterial : EMaterialType::Air);
    if (OnTileDestroyed) OnTileDestroyed(x, y, z, OldMat, Reason);
}

// ============================================================
// 座標轉換
// ============================================================

int32 FTileWorld3D::FloorDiv(int32 a, int32 b)
{
    return a / b - (a % b != 0 && (a ^ b) < 0 ? 1 : 0);
}

int32 FTileWorld3D::PosMod(int32 a, int32 b)
{
    return ((a % b) + b) % b;
}

FIntVector FTileWorld3D::WorldToChunk(int32 x, int32 y, int32 z)
{
    return FIntVector(FloorDiv(x, FChunk3D::Size),
                      FloorDiv(y, FChunk3D::Size),
                      FloorDiv(z, FChunk3D::Size));
}

FIntVector FTileWorld3D::WorldToLocal(int32 x, int32 y, int32 z)
{
    return FIntVector(PosMod(x, FChunk3D::Size),
                      PosMod(y, FChunk3D::Size),
                      PosMod(z, FChunk3D::Size));
}

// ============================================================
// 基礎 Tile 存取
// ============================================================

bool FTileWorld3D::InBounds(int32 x, int32 y, int32 z) const
{
    if (Width <= 0 || Height <= 0 || Depth <= 0) { SC_EXIT(VoxelExit, "FTileWorld3D::InBounds", "Width_0_Height_0_Depth_0"); return true; }
    return x >= 0 && y >= 0 && z >= 0 && x < Width && y < Height && z < Depth;
}

FTileCell FTileWorld3D::GetCell(int32 x, int32 y, int32 z) const
{
    FIntVector CC = WorldToChunk(x, y, z);
    FIntVector LC = WorldToLocal(x, y, z);
    FChunk3D* const* Found = Chunks.Find(CC);
    if (!Found) { SC_EXIT(VoxelExit, "FTileWorld3D::GetCell", "Found"); return FTileCell{}; }
    return (*Found)->CellAt(LC.X, LC.Y, LC.Z);
}

EMaterialType FTileWorld3D::GetTile(int32 x, int32 y, int32 z) const
{
    return static_cast<EMaterialType>(GetCell(x, y, z).MaterialID);
}

void FTileWorld3D::SetTile(int32 x, int32 y, int32 z, EMaterialType Mat, uint8 CA_StateInit)
{
    FIntVector CC = WorldToChunk(x, y, z);
    FIntVector LC = WorldToLocal(x, y, z);
    FChunk3D&  C  = *GetOrCreateChunk(CC);
    FTileCell& Cell = C.CellAt(LC.X, LC.Y, LC.Z);
    Cell.MaterialID = static_cast<uint8>(Mat);
    if (!TileOverrides.IsEmpty()) TileOverrides.Remove(FIntVector(x, y, z));   // 材質被換掉＝臨時覆蓋一併清除
    // P-10: GasLifetime — 氣體以 GasLifetime 為 CA_State 初始壽命（僅在呼叫端未指定時使用）
    if (CA_StateInit == 0)
    {
        const FMaterialData& D = FMaterialRegistry::Get(Mat);
        if (D.Physics == EPhysicsCategory::Gas && D.GasLifetime > 0)
            CA_StateInit = static_cast<uint8>(WorldScale::CaTicks(static_cast<float>(D.GasLifetime)));   // 以 Grain 16 的步數校準，換算成目前步進頻率
    }
    Cell.CA_State   = CA_StateInit;
    Cell.Flags      = 0;
    C.MarkDirty(LC.X, LC.Y, LC.Z);
    DirtyChunks.Add(CC);
    MarkNeighborsDirty(CC, LC.X, LC.Y, LC.Z, true);   // SetTile＝玩家／遊戲邏輯的明確改動：相鄰 chunk 網格也要重建
    // [DigDiag] 挖開（變成空氣）時記下位置與是否在 chunk／大區塊邊界，供查「旁邊側面透明」；每 3 秒最多 12 筆，避免爆炸時洗版
    if (Mat == EMaterialType::Air)
    {
        static double WinStart = 0.0; static int32 WinCount = 0;
        const double Now = FPlatformTime::Seconds();
        if (Now - WinStart > 3.0) { WinStart = Now; WinCount = 0; }
        if (WinCount++ < 12)
        {
            constexpr int32 CS = FChunk3D::Size;
            const int32 Mult = WorldScale::MegaChunkMult;
            const auto FloorDiv = [](int32 A, int32 B) { return A >= 0 ? A / B : -((-A + B - 1) / B); };
            const FIntVector MC(FloorDiv(CC.X, Mult), FloorDiv(CC.Y, Mult), FloorDiv(CC.Z, Mult));
            const bool bChunkEdge = LC.X == 0 || LC.X == CS-1 || LC.Y == 0 || LC.Y == CS-1 || LC.Z == 0 || LC.Z == CS-1;
            const int32 InMcX = (CC.X - MC.X * Mult) * CS + LC.X, InMcY = (CC.Y - MC.Y * Mult) * CS + LC.Y, InMcZ = (CC.Z - MC.Z * Mult) * CS + LC.Z;
            const int32 McSide = Mult * CS;
            const bool bMcEdge = InMcX == 0 || InMcX == McSide-1 || InMcY == 0 || InMcY == McSide-1 || InMcZ == 0 || InMcZ == McSide-1;
            SC_DIAG(DigDiag, Info, TEXT("挖開 tile(%d,%d,%d)（X東西 Y向下 Z南北）｜chunk(%d,%d,%d) 區內(%d,%d,%d) 在chunk邊界=%d｜大區塊(%d,%d,%d) 區內(%d,%d,%d) 在大區塊邊界=%d｜隔壁chunk已載入(-X,+X,-Y,+Y,-Z,+Z)=%d%d%d%d%d%d"),
                x, y, z, CC.X, CC.Y, CC.Z, LC.X, LC.Y, LC.Z, bChunkEdge ? 1 : 0, MC.X, MC.Y, MC.Z, InMcX, InMcY, InMcZ, bMcEdge ? 1 : 0,
                Chunks.Contains(CC + FIntVector(-1,0,0)) ? 1 : 0, Chunks.Contains(CC + FIntVector(1,0,0)) ? 1 : 0,
                Chunks.Contains(CC + FIntVector(0,-1,0)) ? 1 : 0, Chunks.Contains(CC + FIntVector(0,1,0)) ? 1 : 0,
                Chunks.Contains(CC + FIntVector(0,0,-1)) ? 1 : 0, Chunks.Contains(CC + FIntVector(0,0,1)) ? 1 : 0);
        }
    }
    // 這一格不再是固體（挖開、燒掉、換成流體／氣體）→ 旁邊的靜水醒來
    if (FMaterialRegistry::Get(Mat).Physics != EPhysicsCategory::Static)
        WakeStillWaterAround(x, y, z);
}

void FTileWorld3D::SetFire(int32 x, int32 y, int32 z)
{
    if (GetCell(x, y, z).MaterialID != 0) { SC_EXIT(VoxelExit, "FTileWorld3D::SetFire", "GetCell_x_y_z_MaterialID_0"); return; }
    SetTile(x, y, z, EMaterialType::Fire, static_cast<uint8>(WorldScale::CaTicks(static_cast<float>(Rng.RandRange(30, 90)))));
}

// ============================================================
// 內部寫入（CA 模擬用，不建立新 chunk）
// ============================================================

void FTileWorld3D::WriteCell(int32 x, int32 y, int32 z, const FTileCell& Cell)
{
    FIntVector CC = WorldToChunk(x, y, z);
    FIntVector LC = WorldToLocal(x, y, z);
    FChunk3D** Found = Chunks.Find(CC);
    if (!Found) { SC_EXIT(VoxelExit, "FTileWorld3D::WriteCell", "Found"); return; }
    FChunk3D* C = *Found;
    C->CellAt(LC.X, LC.Y, LC.Z) = Cell;
    C->MarkDirty(LC.X, LC.Y, LC.Z);
    DirtyChunks.Add(CC);
    MarkNeighborsDirty(CC, LC.X, LC.Y, LC.Z);
}

bool FTileWorld3D::IsUpdated(int32 x, int32 y, int32 z) const
{
    FIntVector CC = WorldToChunk(x, y, z);
    FIntVector LC = WorldToLocal(x, y, z);
    FChunk3D* const* Found = Chunks.Find(CC);
    if (!Found) { SC_EXIT(VoxelExit, "FTileWorld3D::IsUpdated", "Found"); return true; }
    return (*Found)->IsUpdated(LC.X, LC.Y, LC.Z);
}

void FTileWorld3D::MarkUpdated(int32 x, int32 y, int32 z)
{
    FIntVector CC = WorldToChunk(x, y, z);
    FIntVector LC = WorldToLocal(x, y, z);
    FChunk3D** Found = Chunks.Find(CC);
    if (Found) (*Found)->MarkUpdated(LC.X, LC.Y, LC.Z);
}

bool FTileWorld3D::IsOccupied(int32 x, int32 y, int32 z) const
{
    return OccupiedCells.Contains(FIntVector(x, y, z));
}

void FTileWorld3D::MarkNeighborsDirty(FIntVector CC, int32 lx, int32 ly, int32 lz, bool bFlagNeighborMesh)
{
    constexpr int32 S = FChunk3D::Size;
    // 2026-12-27：除了排進 CA 髒集合，也要讓相鄰 chunk 重建網格。網格掃描只看 bMeshNeedsRebuild，
    // FlagMeshRebuild 先前從沒被呼叫過，所以挖在 chunk 邊界時，隔壁 chunk（可能屬於另一個大區塊）
    // 露出來的側面不會補上，看起來是透明的。
    auto AddNbr = [this, bFlagNeighborMesh](const FIntVector& N)
    {
        PendingNeighborDirty.Add(N);
        if (bFlagNeighborMesh) if (FChunk3D** Found = Chunks.Find(N)) if (*Found) (*Found)->FlagMeshRebuild();
    };
    if (lx == 0)   AddNbr(CC + FIntVector(-1, 0, 0));
    if (lx == S-1) AddNbr(CC + FIntVector( 1, 0, 0));
    if (ly == 0)   AddNbr(CC + FIntVector( 0,-1, 0));
    if (ly == S-1) AddNbr(CC + FIntVector( 0, 1, 0));
    if (lz == 0)   AddNbr(CC + FIntVector( 0, 0,-1));
    if (lz == S-1) AddNbr(CC + FIntVector( 0, 0, 1));
}

void FTileWorld3D::FlushNeighborDirty()
{
    for (const FIntVector& CC : PendingNeighborDirty)
        DirtyChunks.Add(CC);
    PendingNeighborDirty.Empty();
}

void FTileWorld3D::MarkNeighborsCaDirty(int32 x, int32 y, int32 z)
{
    FIntVector CC = WorldToChunk(x, y, z);
    FIntVector LC = WorldToLocal(x, y, z);
    MarkNeighborsDirty(CC, LC.X, LC.Y, LC.Z);
}

bool FTileWorld3D::IsSkyExposed(int32 x, int32 y, int32 z) const
{
    for (int32 yy = y - 1; yy >= 0; --yy)
        if (GetTile(x, yy, z) != EMaterialType::Air) { SC_EXIT(VoxelExit, "FTileWorld3D::IsSkyExposed", "GetTile_x_yy_z_EMaterialType_Air"); return false; }
    return true;
}

int32 FTileWorld3D::HeightEstimator(int32 x, int32 z) const
{
    // 從頂部(y=0)往下掃，返回第一個非 Air 格的 Y（即「地表」）
    for (int32 y = 0; y < Height; ++y)
    {
        if (InBounds(x, y, z) && GetTile(x, y, z) != EMaterialType::Air)
            { SC_EXIT(VoxelExit, "FTileWorld3D::HeightEstimator", "InBounds_x_y_z_GetTile_x_y_z_EMaterialType_Air"); return y; }
    }
    return Height > 0 ? Height - 1 : 0;
}

// ============================================================
// 實體佔用
// ============================================================

void FTileWorld3D::ClearOccupied()  { OccupiedCells.Empty(); }
void FTileWorld3D::SetOccupied(int32 x, int32 y, int32 z)
{
    OccupiedCells.Add(FIntVector(x, y, z));
}

// ============================================================
// CA Tick
// ============================================================

// ── 材質臨時屬性覆蓋（2026-12-25）──────────────────────────────────────────
void FTileWorld3D::ApplyTileOverride(int32 x, int32 y, int32 z, const FTileOverride& O, float DurationSec)
{
    if (!InBounds(x, y, z) || DurationSec <= 0.f) { SC_EXIT(VoxelExit, "FTileWorld3D::ApplyTileOverride", "InBounds_x_y_z_DurationSec_0_f"); return; }
    const FIntVector Key(x, y, z);
    const double Expire = FPlatformTime::Seconds() + DurationSec;
    if (FTileOverride* Old = TileOverrides.Find(Key))
    {
        Old->LuminanceDelta += O.LuminanceDelta;
        Old->HardnessMul    *= O.HardnessMul;
        if (O.HardnessSet >= 0.f)      Old->HardnessSet = O.HardnessSet;
        Old->BrittlenessMul *= O.BrittlenessMul;
        if (O.ConductivitySet >= 0.f)  Old->ConductivitySet = O.ConductivitySet;
        if (O.ContactSet >= 0)         Old->ContactSet = O.ContactSet;
        if (O.OpacitySet >= 0)         Old->OpacitySet = O.OpacitySet;
        Old->ExpireAt = FMath::Max(Old->ExpireAt, Expire);
    }
    else
    {
        FTileOverride N = O;
        N.ExpireAt = Expire;
        TileOverrides.Add(Key, N);
    }
    DirtyChunks.Add(WorldToChunk(x, y, z));
}

int32 FTileWorld3D::ApplyTileOverrideSphere(int32 cx, int32 cy, int32 cz, int32 Radius, const FTileOverride& O,
                                            float DurationSec, TFunction<bool(EMaterialType)> Filter)
{
    int32 Count = 0;
    const int32 R2 = Radius * Radius;
    for (int32 dx = -Radius; dx <= Radius; ++dx)
    for (int32 dy = -Radius; dy <= Radius; ++dy)
    for (int32 dz = -Radius; dz <= Radius; ++dz)
    {
        if (dx*dx + dy*dy + dz*dz > R2) { SC_EXIT(VoxelExit, "FTileWorld3D::ApplyTileOverrideSphere", "dx_dx_dy_dy_dz_dz_R2"); continue; }
        const int32 x = cx + dx, y = cy + dy, z = cz + dz;
        if (!InBounds(x, y, z)) { SC_EXIT(VoxelExit, "FTileWorld3D::ApplyTileOverrideSphere", "InBounds_x_y_z"); continue; }
        const EMaterialType M = GetTile(x, y, z);
        if (M == EMaterialType::Air) { SC_EXIT(VoxelExit, "FTileWorld3D::ApplyTileOverrideSphere", "M_EMaterialType_Air"); continue; }
        if (Filter && !Filter(M)) { SC_EXIT(VoxelExit, "FTileWorld3D::ApplyTileOverrideSphere", "Filter_Filter_M"); continue; }
        ApplyTileOverride(x, y, z, O, DurationSec);
        ++Count;
    }
    return Count;
}

FMaterialData FTileWorld3D::GetEffectiveMaterialData(int32 x, int32 y, int32 z) const
{
    FMaterialData D = FMaterialRegistry::Get(GetTile(x, y, z));
    if (TileOverrides.IsEmpty()) { SC_EXIT(VoxelExit, "FTileWorld3D::GetEffectiveMaterialData", "TileOverrides_IsEmpty"); return D; }
    if (const FTileOverride* O = TileOverrides.Find(FIntVector(x, y, z)))
    {
        D.LuminanceLevel = static_cast<uint8>(FMath::Clamp<int32>(D.LuminanceLevel + O->LuminanceDelta, 0, 15));
        D.Hardness       = O->HardnessSet >= 0.f ? O->HardnessSet : D.Hardness * O->HardnessMul;
        D.Brittleness   *= O->BrittlenessMul;
        if (O->ConductivitySet >= 0.f) D.ElectricalConductivity = O->ConductivitySet;
        if (O->ContactSet >= 0)        D.ContactEffect = static_cast<EContactEffect>(O->ContactSet);
        if (O->OpacitySet >= 0)        D.Opacity = static_cast<uint8>(FMath::Clamp(O->OpacitySet, 0, 255));
    }
    return D;
}

uint8 FTileWorld3D::GetEffectiveLuminance(int32 x, int32 y, int32 z, const FMaterialData& Base) const
{
    if (TileOverrides.IsEmpty()) { SC_EXIT(VoxelExit, "FTileWorld3D::GetEffectiveLuminance", "TileOverrides_IsEmpty"); return Base.LuminanceLevel; }
    if (const FTileOverride* O = TileOverrides.Find(FIntVector(x, y, z)))
        { SC_EXIT(VoxelExit, "FTileWorld3D::GetEffectiveLuminance", "const_FTileOverride_O_TileOverrides_Find_FIntVector_x_y_"); return static_cast<uint8>(FMath::Clamp<int32>(Base.LuminanceLevel + O->LuminanceDelta, 0, 15)); }
    return Base.LuminanceLevel;
}

float FTileWorld3D::GetEffectiveConductivity(int32 x, int32 y, int32 z, const FMaterialData& Base) const
{
    if (TileOverrides.IsEmpty()) { SC_EXIT(VoxelExit, "FTileWorld3D::GetEffectiveConductivity", "TileOverrides_IsEmpty"); return Base.ElectricalConductivity; }
    if (const FTileOverride* O = TileOverrides.Find(FIntVector(x, y, z)))
        if (O->ConductivitySet >= 0.f) { SC_EXIT(VoxelExit, "FTileWorld3D::GetEffectiveConductivity", "O_ConductivitySet_0_f"); return O->ConductivitySet; }
    return Base.ElectricalConductivity;
}

float FTileWorld3D::GetEffectiveHardness(int32 x, int32 y, int32 z, const FMaterialData& Base) const
{
    if (TileOverrides.IsEmpty()) { SC_EXIT(VoxelExit, "FTileWorld3D::GetEffectiveHardness", "TileOverrides_IsEmpty"); return Base.Hardness; }
    if (const FTileOverride* O = TileOverrides.Find(FIntVector(x, y, z)))
        { SC_EXIT(VoxelExit, "FTileWorld3D::GetEffectiveHardness", "const_FTileOverride_O_TileOverrides_Find_FIntVector_x_y_"); return O->HardnessSet >= 0.f ? O->HardnessSet : Base.Hardness * O->HardnessMul; }
    return Base.Hardness;
}

float FTileWorld3D::ConsumeBrittlenessMul(EMaterialType Mat)
{
    TPair<float, int32> Acc;
    if (!DestroyedBrittleness.RemoveAndCopyValue(Mat, Acc) || Acc.Value <= 0) { SC_EXIT(VoxelExit, "FTileWorld3D::ConsumeBrittlenessMul", "DestroyedBrittleness_RemoveAndCopyValue_Mat_Acc_Acc_Valu"); return 1.f; }
    return Acc.Key / static_cast<float>(Acc.Value);
}

void FTileWorld3D::PruneTileOverrides()
{
    if (TileOverrides.IsEmpty()) { SC_EXIT(VoxelExit, "FTileWorld3D::PruneTileOverrides", "TileOverrides_IsEmpty"); return; }
    const double Now = FPlatformTime::Seconds();
    for (auto It = TileOverrides.CreateIterator(); It; ++It)
    {
        if (It.Value().ExpireAt <= Now)
        {
            DirtyChunks.Add(WorldToChunk(It.Key().X, It.Key().Y, It.Key().Z));
            It.RemoveCurrent();
        }
    }
}

void FTileWorld3D::TickCa(float DeltaTime, int32 ActiveCX, int32 ActiveCY, int32 ActiveCZ, int32 SimRadius)
{
    if (DeltaTime <= 0.f)
    {
        Tick(ActiveCX, ActiveCY, ActiveCZ, SimRadius);
        SC_EXIT(VoxelExit, "FTileWorld3D::TickCa", "DeltaTime_0_f");
        return;
    }
    const float Interval = 1.f / WorldScale::CaStepsPerSecond;
    CaTimeAccum += FMath::Min(DeltaTime, 0.25f);
    int32 Steps = 0;
    while (CaTimeAccum >= Interval && Steps < WorldScale::CaMaxStepsPerFrame)
    {
        Tick(ActiveCX, ActiveCY, ActiveCZ, SimRadius);
        CaTimeAccum -= Interval;
        ++Steps;
    }
    // 落後超過上限的部分直接丟掉（CA 變慢，而不是越補越卡）
    if (CaTimeAccum > Interval * WorldScale::CaMaxStepsPerFrame) CaTimeAccum = 0.f;
}

void FTileWorld3D::Tick(int32 ActiveCX, int32 ActiveCY, int32 ActiveCZ, int32 SimRadius)
{
    ++Frame;
    PruneTileOverrides();

    // M-10 Phase 3：GPU CA zone 跟著玩家所在 chunk 移動（ActiveCX/Y/Z 就是呼叫端算好的玩家
    // chunk 座標，見 AVoxelWorldActor.cpp 的 PCX/PCY/PCZ），取 chunk 中心當 zone 中心。
    // 跟 CPU 主迴圈不一樣，GPU zone 涵蓋範圍跟 chunk dirty 篩選無關，每幀固定做一次。
    if (GpuSim.IsAvailable())
    {
        const int32 PlayerWX = ActiveCX * FChunk3D::Size + FChunk3D::Size / 2;
        const int32 PlayerWY = ActiveCY * FChunk3D::Size + FChunk3D::Size / 2;
        const int32 PlayerWZ = ActiveCZ * FChunk3D::Size + FChunk3D::Size / 2;
        UpdateGpuOrigin(PlayerWX, PlayerWY, PlayerWZ);
        TickGpuZone();
    }

    // 快照待模擬 chunk（從 DirtyChunks 篩選半徑內）
    TArray<FIntVector> ToProcess;
    ToProcess.Reserve(DirtyChunks.Num());
    for (const FIntVector& CC : DirtyChunks)
    {
        if (SimRadius <= 0 ||
            (FMath::Abs(CC.X - ActiveCX) <= SimRadius &&
             FMath::Abs(CC.Y - ActiveCY) <= SimRadius &&
             FMath::Abs(CC.Z - ActiveCZ) <= SimRadius))
        {
            ToProcess.Add(CC);
        }
    }
    // 2026-06-19 稽核發現：先前這裡無條件 DirtyChunks.Empty()，半徑外被篩掉的 chunk
    // 會直接永久遺失（玩家走遠時變 dirty 的格子，回來後也不會再模擬，除非被其他
    // SetTile/WriteCell 呼叫重新標記）。對應 Godot TileWorld3D.cs:156-165 會把超出
    // 半徑的 dirty chunk 留到下一幀——這裡改成只移除這次真的要處理的 chunk，其餘留著。
    for (const FIntVector& CC : ToProcess)
        DirtyChunks.Remove(CC);

    // 排序：ChunkY 大的（底部）先處理 → 砂礫正確落下
    ToProcess.Sort([](const FIntVector& A, const FIntVector& B) { return A.Y > B.Y; });

    // 清除本幀 Updated 旗標
    for (const FIntVector& CC : ToProcess)
    {
        if (FChunk3D** Found = Chunks.Find(CC))
            (*Found)->ClearUpdated();
    }

    // CA 模擬主循環
    for (const FIntVector& CC : ToProcess)
    {
        FChunk3D** Found = Chunks.Find(CC);
        if (!Found) { SC_EXIT(VoxelExit, "FTileWorld3D::Tick", "Found"); continue; }
        FChunk3D* C = *Found;
        if (!C->IsDirty()) { SC_EXIT(VoxelExit, "FTileWorld3D::Tick", "C_IsDirty"); continue; }

        // 記錄 dirty AABB 後清除（本幀新寫入的 cell 會重新展開 AABB）。
        // ±1 margin：CA 粒子會影響鄰格（對應 Godot TileWorld3D.cs:168-176），
        // 沒有這個 margin 會讓 dirty AABB 邊緣外一格的傳播延遲一幀才生效。
        int32 MinX = FMath::Max(0, C->DirtyMin[0] - 1), MaxX = FMath::Min(FChunk3D::Size - 1, C->DirtyMax[0] + 1);
        int32 MinY = FMath::Max(0, C->DirtyMin[1] - 1), MaxY = FMath::Min(FChunk3D::Size - 1, C->DirtyMax[1] + 1);
        int32 MinZ = FMath::Max(0, C->DirtyMin[2] - 1), MaxZ = FMath::Min(FChunk3D::Size - 1, C->DirtyMax[2] + 1);
        C->ClearDirty();

        for (int32 lz = MinZ; lz <= MaxZ; ++lz)
        for (int32 ly = MinY; ly <= MaxY; ++ly)
        for (int32 lx = MinX; lx <= MaxX; ++lx)
        {
            if (C->IsUpdated(lx, ly, lz)) { SC_EXIT(VoxelExit, "FTileWorld3D::Tick", "C_IsUpdated_lx_ly_lz"); continue; }
            const FTileCell& Cell = C->CellAt(lx, ly, lz);
            if (Cell.MaterialID == 0) { SC_EXIT(VoxelExit, "FTileWorld3D::Tick", "Cell_MaterialID_0"); continue; }

            int32 wx = CC.X * FChunk3D::Size + lx;
            int32 wy = CC.Y * FChunk3D::Size + ly;
            int32 wz = CC.Z * FChunk3D::Size + lz;

            // GPU zone 內的 Powder/Liquid 移動已由 TickGpuZone() 算過，CPU 不重算移動。
            // 但 Lava 的點火（TryIgniteAround）與元素 CA 反應（CheckElementalCaReactions）
            // 是化學反應，GPU shader 不負責，GPU zone 內仍要跑 CPU 版（Godot TileWorld3D.cs:287-288）。
            switch (FMaterialRegistry::GetPhysics(Cell.MaterialID))
            {
                case EPhysicsCategory::Powder:
                    if (!InGpuZone(wx, wy, wz)) UpdatePowder(wx, wy, wz);
                    break;
                case EPhysicsCategory::Liquid:
                    if (!InGpuZone(wx, wy, wz))
                    {
                        UpdateLiquid(wx, wy, wz);
                    }
                    else if (static_cast<EMaterialType>(Cell.MaterialID) == EMaterialType::Lava
                             && Frame % 3 == 0)
                    {
                        // GPU zone 內 Lava：僅執行點火 + 元素反應（移動由 GPU 負責）
                        TryIgniteAround(wx, wy, wz, 0.1f);
                        CheckElementalCaReactions(wx, wy, wz);
                    }
                    break;
                case EPhysicsCategory::Gas:    UpdateGas(wx, wy, wz);    break;
                case EPhysicsCategory::Static: UpdateStatic(wx, wy, wz); break;
                default: break;
            }
        }
    }

    // 套用 CA 元素反應（延遲寫入，避免 sweep 中途修改鄰格）
    for (const FCaReactionWrite& W : CaReactionQueue)
        SetTile(W.X, W.Y, W.Z, W.Mat);
    CaReactionQueue.Empty();

    // 跨 chunk 髒通知延遲刷新
    FlushNeighborDirty();
}

// ============================================================
// TryMove（CA 移動核心）
// ============================================================

bool FTileWorld3D::TryMove(int32 fx, int32 fy, int32 fz, int32 tx, int32 ty, int32 tz)
{
    // 垂直軸永遠需要邊界保護（Width=0 無限世界時跳過水平 InBounds，但 Y 仍有上限）
    if (ty < 0 || (Height > 0 && ty >= Height)) { SC_EXIT(VoxelExit, "FTileWorld3D::TryMove", "ty_0_Height_0_ty_Height"); return false; }
    if (Width > 0 && !InBounds(tx, ty, tz)) { SC_EXIT(VoxelExit, "FTileWorld3D::TryMove", "Width_0_InBounds_tx_ty_tz"); return false; }

    // CA 不主動建立新 chunk（目標 chunk 不存在 = 牆壁）
    FIntVector ToCC = WorldToChunk(tx, ty, tz);
    if (!Chunks.Contains(ToCC)) { SC_EXIT(VoxelExit, "FTileWorld3D::TryMove", "Chunks_Contains_ToCC"); return false; }

    FTileCell FromCell = GetCell(fx, fy, fz);
    FTileCell ToCell   = GetCell(tx, ty, tz);

    const FMaterialData& FromData = FMaterialRegistry::Get(static_cast<EMaterialType>(FromCell.MaterialID));
    const FMaterialData& ToData   = FMaterialRegistry::Get(static_cast<EMaterialType>(ToCell.MaterialID));

    bool bPassable = false;
    if (ToCell.MaterialID == 0)  // Air
        bPassable = true;
    else if (ToData.Physics == EPhysicsCategory::Liquid)
        // Godot TileWorld3D.cs:357-359：目標是 Liquid 且移入方比目標重 → 可取代（含 Powder 沉水）
        bPassable = (FromData.Density > ToData.Density);

    if (!bPassable || IsOccupied(tx, ty, tz) || IsUpdated(tx, ty, tz))
        { SC_EXIT(VoxelExit, "FTileWorld3D::TryMove", "bPassable_IsOccupied_tx_ty_tz_IsUpdated_tx_ty_tz"); return false; }

    WriteCell(fx, fy, fz, ToCell);
    WriteCell(tx, ty, tz, FromCell);
    MarkUpdated(tx, ty, tz);
    return true;
}

// ============================================================
// 物理分類更新
// ============================================================

void FTileWorld3D::UpdatePowder(int32 x, int32 y, int32 z)
{
    // Phase 1-B: Scale < 1 → 機率跳幀（低重力粉末慢落）
    const float GScale = WorldScale::GlobalGravityScale;
    if (GScale < 1.f && Rng.FRand() >= GScale) { SC_EXIT(VoxelExit, "FTileWorld3D::UpdatePowder", "GScale_1_f_Rng_FRand_GScale"); return; }

    // 垂直落下（Scale ≥ 1 → 多步，模擬更快落速）
    const int32 FallSteps = FMath::Max(1, FMath::RoundToInt(GScale));
    for (int32 s = 0; s < FallSteps; ++s)
        if (!TryMove(x, y, z, x, y+1, z)) { SC_EXIT(VoxelExit, "FTileWorld3D::UpdatePowder", "TryMove_x_y_z_x_y_1_z"); break; }

    // 對角落下（隨機起始方向防偏斜）
    static const int32 Dx[] = {-1,  1,  0,  0};
    static const int32 Dz[] = { 0,  0, -1,  1};
    int32 Start = Rng.RandHelper(4);
    for (int32 i = 0; i < 4; ++i)
    {
        int32 j = (Start + i) % 4;
        if (TryMove(x, y, z, x + Dx[j], y+1, z + Dz[j])) { SC_EXIT(VoxelExit, "FTileWorld3D::UpdatePowder", "TryMove_x_y_z_x_Dx_j_y_1_z_Dz_j"); return; }
    }
}

void FTileWorld3D::UpdateLiquid(int32 x, int32 y, int32 z)
{
    FTileCell Cell = GetCell(x, y, z);
    EMaterialType Mat = static_cast<EMaterialType>(Cell.MaterialID);
    const FMaterialData& D = FMaterialRegistry::Get(Mat);

    // [LiquidDiag]（2027-01-01，查「洞裡的水像散落的水 tile 在移動」）：每 3 秒彙整一次各液體被更新幾次，純診斷、不影響模擬
    {
        static int64 GCalls[4] = {0, 0, 0, 0};   // 0 流動水 1 靜水（直接略過） 2 熔岩 3 其他液體
        static double GLastLog = 0.0;
        ++GCalls[Mat == EMaterialType::Water ? 0 : Mat == EMaterialType::Water_Still ? 1 : Mat == EMaterialType::Lava ? 2 : 3];
        const double NowS = FPlatformTime::Seconds();
        if (NowS - GLastLog > 3.0)
        {
            SC_DIAG(LiquidDiag, Info, TEXT("近 %.1f 秒 UpdateLiquid 呼叫：流動水=%lld 靜水(略過)=%lld 熔岩=%lld 其他=%lld｜幀=%d 全域重力縮放=%.2f"),
                GLastLog > 0.0 ? NowS - GLastLog : 0.0, GCalls[0], GCalls[1], GCalls[2], GCalls[3], Frame, WorldScale::GlobalGravityScale);
            GCalls[0] = GCalls[1] = GCalls[2] = GCalls[3] = 0; GLastLog = NowS;
        }
    }

    // 2026-12-27：靜水（Water_Still，流速 0）不流動，只在「旁邊被挖開／被流動水碰到」時由 WakeStillWaterAround 變回流動水。
    // 之前流速 0 被夾成 0.001 → SkipN＝1000，靜水每 1000 幀就當流動水動一次，整片湖／海被一格一格擠散成「一堆散落的水 tile」。
    if (Mat == EMaterialType::Water_Still) { SC_EXIT(VoxelExit, "FTileWorld3D::UpdateLiquid", "Mat_EMaterialType_Water_Still"); return; }

    // P-6: LiquidFlowSpeed — 資料驅動幀跳過（原 Lava Frame%3 改由 FlowSpeed=0.333 控制）
    // G-3a 對齊：Lava FlowSpeed=0.333 → SkipN=3，行為不變（Godot TileWorld3D.cs:265）
    int32 SkipN = FMath::Max(1, FMath::RoundToInt(1.f / FMath::Max(0.001f, D.LiquidFlowSpeed)));
    if (SkipN > 1 && Frame % SkipN != 0) { SC_EXIT(VoxelExit, "FTileWorld3D::UpdateLiquid", "SkipN_1_Frame_SkipN_0"); return; }

    // 流動水碰到靜水 → 喚醒鄰格靜水（整座湖慢慢醒）
    if (Mat == EMaterialType::Water) WakeStillWaterAround(x, y, z);
    // 泥晾乾：旁邊沒有水時，每次更新約 0.2% 變回乾泥（半流體可硬化，你已定；機率是我補的）
    if (Mat == EMaterialType::Mud && !HasAdjacentWater(x, y, z) && Rng.FRand() < 0.002f)
    {
        SetTile(x, y, z, EMaterialType::Dirt_Dry);
        SC_EXIT(VoxelExit, "FTileWorld3D::UpdateLiquid", "Mat_EMaterialType_Mud_HasAdjacentWater_x_y_z_Rng_FRand_0");
        return;
    }

    // Phase 1-B: 低重力 → 液體垂直落下機率跳幀（橫向擴散不受影響）
    const float GScaleLiq = WorldScale::GlobalGravityScale;
    const bool bDoVerticalFall = (GScaleLiq >= 1.f || Rng.FRand() < GScaleLiq);
    if (bDoVerticalFall)
    {
        const int32 FallSteps = FMath::Max(1, FMath::RoundToInt(GScaleLiq));
        for (int32 s = 0; s < FallSteps; ++s)
            if (!TryMove(x, y, z, x, y+1, z)) { SC_EXIT(VoxelExit, "FTileWorld3D::UpdateLiquid", "TryMove_x_y_z_x_y_1_z"); break; }

        static const int32 Dx[] = {-1,  1,  0,  0};
        static const int32 Dz[] = { 0,  0, -1,  1};
        int32 Start = Rng.RandHelper(4);
        for (int32 i = 0; i < 4; ++i)
        {
            int32 j = (Start + i) % 4;
            if (TryMove(x, y, z, x + Dx[j], y+1, z + Dz[j])) { SC_EXIT(VoxelExit, "FTileWorld3D::UpdateLiquid", "TryMove_x_y_z_x_Dx_j_y_1_z_Dz_j"); return; }
        }
    }

    // P-6+P-7: Spread = FlowSpeed×3×(1-Viscosity)（Water→3, Lava 0.333×3×0.1≈1，對齊 G-3a）
    int32 Spread = FMath::Max(1, FMath::RoundToInt(D.LiquidFlowSpeed * 3.f * (1.f - D.LiquidViscosity)));
    int32 HX     = (Frame % 2 == 0) ? 1 : -1;
    int32 HZ     = (Frame % 4 < 2)  ? 1 : -1;
    // 半流體堆成小丘：黏度高時橫向擴散只有 (1−黏度)（至少 25%）的機率（泥 0.25、熔岩 0.25；機率是我補的）
    if (FMaterialRegistry::IsSemiFluid(Mat) && Rng.FRand() > FMath::Max(0.25f, 1.f - D.LiquidViscosity))
    {
        CheckElementalCaReactions(x, y, z);
        SC_EXIT(VoxelExit, "FTileWorld3D::UpdateLiquid", "FMaterialRegistry_IsSemiFluid_Mat_Rng_FRand_FMath_Max_0_");
        return;
    }
    for (int32 s = 1; s <= Spread; ++s)
        if (!TryMove(x, y, z, x + HX*s, y, z)) { SC_EXIT(VoxelExit, "FTileWorld3D::UpdateLiquid", "TryMove_x_y_z_x_HX_s_y_z"); break; }
    for (int32 s = 1; s <= Spread; ++s)
        if (!TryMove(x, y, z, x, y, z + HZ*s)) { SC_EXIT(VoxelExit, "FTileWorld3D::UpdateLiquid", "TryMove_x_y_z_x_y_z_HZ_s"); break; }

    if (Mat == EMaterialType::Lava)
        TryIgniteAround(x, y, z, 0.1f);  // G-3b：Godot TileWorld3D.cs:287 為 0.1f（原 0.005f 差 20 倍）

    CheckElementalCaReactions(x, y, z);
}

void FTileWorld3D::UpdateGas(int32 x, int32 y, int32 z)
{
    FTileCell Cell = GetCell(x, y, z);
    EMaterialType Mat = static_cast<EMaterialType>(Cell.MaterialID);

    // 水滅火
    if (Mat == EMaterialType::Fire && HasAdjacentWater(x, y, z))
    {
        ExtinguishFire(x, y, z);
        SC_EXIT(VoxelExit, "FTileWorld3D::UpdateGas", "Mat_EMaterialType_Fire_HasAdjacentWater_x_y_z");
        return;
    }
    // 下雨滅火（天氣系統）：暴露在天空下的火，依每秒機率換算成每個 CA 步的機率
    if (Mat == EMaterialType::Fire && RainExtinguishPerSecond > 0.f)
    {
        const float PerStep = RainExtinguishPerSecond / WorldScale::CaStepsPerSecond;   // 每秒機率 ÷ 每秒 CA 步數
        if (Rng.FRand() < PerStep && IsSkyExposed(x, y, z))
        {
            ExtinguishFire(x, y, z);
            SC_EXIT(VoxelExit, "FTileWorld3D::UpdateGas", "Rng_FRand_PerStep_IsSkyExposed_x_y_z");
            return;
        }
    }

    // 倒計時（CA_State > 0 則遞減，到 0 後消散）
    if (Cell.CA_State > 0)
    {
        --Cell.CA_State;
        WriteCell(x, y, z, Cell);
    }

    if (Mat == EMaterialType::Fire)
        TryIgniteAround(x, y, z, 0.02f);

    const FMaterialData& GD = FMaterialRegistry::Get(Mat);
    // P-8: GasUpwardSpeed — 直線上浮機率（>1.0 時夾到1；默認1.0=永遠試）
    const float UpChance   = FMath::Min(1.f, GD.GasUpwardSpeed);
    // P-9: GasHorizontalSpeed — 斜向/橫向擴散機率（<1.0 = 不一定擴散）
    const float HorizChance = FMath::Min(1.f, GD.GasHorizontalSpeed);

    // 上浮（Y- = 向上）；Phase 1-B: 低重力 → 氣體上浮更慢（機率跳幀）
    const float GScaleGas = WorldScale::GlobalGravityScale;
    const float EffectiveUpChance = UpChance * FMath::Clamp(GScaleGas, 0.1f, 3.f);
    if (Rng.FRand() < EffectiveUpChance)
    {
        const int32 UpSteps = FMath::Max(1, FMath::RoundToInt(GScaleGas));
        for (int32 s = 0; s < UpSteps; ++s)
            if (!TryMove(x, y, z, x, y-1, z)) { SC_EXIT(VoxelExit, "FTileWorld3D::UpdateGas", "TryMove_x_y_z_x_y_1_z"); break; }
        return;
    }

    static const int32 Dx[] = {-1,  1,  0,  0};
    static const int32 Dz[] = { 0,  0, -1,  1};
    int32 Start = Rng.RandHelper(4);
    for (int32 i = 0; i < 4; ++i)
    {
        int32 j = (Start + i) % 4;
        if (Rng.FRand() < HorizChance && TryMove(x, y, z, x + Dx[j], y-1, z + Dz[j])) { SC_EXIT(VoxelExit, "FTileWorld3D::UpdateGas", "Rng_FRand_HorizChance_TryMove_x_y_z_x_Dx_j_y_1_z_Dz_j"); return; }
    }

    // 倒計時歸零 → 消散（CA_State 在 WriteCell 後已是最新值）
    Cell = GetCell(x, y, z);  // 重讀（WriteCell 可能已更新）
    if (Cell.CA_State == 0)
    {
        if      (Mat == EMaterialType::Fire)  SetTile(x, y, z, EMaterialType::Ash);
        else                                  SetTile(x, y, z, EMaterialType::Air);   // 其餘氣體（蒸氣、霧氣、瘴氣…）壽命到就消散
    }
}

void FTileWorld3D::UpdateStatic(int32 x, int32 y, int32 z)
{
    FTileCell Cell = GetCell(x, y, z);
    // 火把遇水熄滅（你已定）：變回空氣，掉落由 OnTileDestroyed 以外的路徑不處理（熄滅不掉火把）
    if (Cell.MaterialID == static_cast<uint8>(EMaterialType::Torch) && HasAdjacentWater(x, y, z))
    {
        SetTile(x, y, z, EMaterialType::Air);
        SC_EXIT(VoxelExit, "FTileWorld3D::UpdateStatic", "Cell_MaterialID_static_cast_uint8_EMaterialType_Torch_Ha");
        return;
    }
    if (Cell.CA_State == 0) { SC_EXIT(VoxelExit, "FTileWorld3D::UpdateStatic", "Cell_CA_State_0"); return; }

    const FMaterialData& Data = FMaterialRegistry::Get(static_cast<EMaterialType>(Cell.MaterialID));
    if (!Data.bFlammable) { SC_EXIT(VoxelExit, "FTileWorld3D::UpdateStatic", "Data_bFlammable"); return; }

    --Cell.CA_State;
    if (Cell.CA_State == 0)
    {
        SetTile(x, y, z, EMaterialType::Ash);
        SC_EXIT(VoxelExit, "FTileWorld3D::UpdateStatic", "Cell_CA_State_0");
        return;
    }

    WriteCell(x, y, z, Cell);
    TryIgniteAround(x, y, z, 0.05f);

    // 在上方空氣格生成火焰（Y=0 是頂層天空，y-1 會越界）
    if (y > 0 && GetCell(x, y-1, z).MaterialID == 0)
        SetFire(x, y-1, z);
}

// ============================================================
// 火焰輔助
// ============================================================

void FTileWorld3D::IgniteMaterial(int32 x, int32 y, int32 z)
{
    FTileCell Cell = GetCell(x, y, z);
    const FMaterialData& Data = FMaterialRegistry::Get(static_cast<EMaterialType>(Cell.MaterialID));
    // P-1: AutoignitionTemp >= 0 的材質也可被引燃（即使 bFlammable=false，如 Grass）
    if ((!Data.bFlammable && Data.AutoignitionTemp < 0.f) || Cell.CA_State > 0) { SC_EXIT(VoxelExit, "FTileWorld3D::IgniteMaterial", "Data_bFlammable_Data_AutoignitionTemp_0_f_Cell_CA_State_"); return; }
    int32 Min = Data.bFlammable ? Data.BurnMin : 10;
    int32 Max = Data.bFlammable ? Data.BurnMax : 30;
    Cell.CA_State = static_cast<uint8>(WorldScale::CaTicks(static_cast<float>(Rng.RandRange(Min, Max))));
    WriteCell(x, y, z, Cell);
}

void FTileWorld3D::ExtinguishFire(int32 x, int32 y, int32 z)
{
    SetTile(x, y, z, EMaterialType::Steam,
            static_cast<uint8>(WorldScale::CaTicks(static_cast<float>(Rng.RandRange(60, 120)))));
}

void FTileWorld3D::TryIgniteAround(int32 x, int32 y, int32 z, float Chance)
{
    constexpr int32 Dx[] = { 1,-1, 0, 0, 0, 0};
    constexpr int32 Dy[] = { 0, 0, 1,-1, 0, 0};
    constexpr int32 Dz[] = { 0, 0, 0, 0, 1,-1};
    for (int32 i = 0; i < 6; ++i)
    {
        int32 NX = x+Dx[i], NY = y+Dy[i], NZ = z+Dz[i];
        // P-1: AutoignitionTemp — 低自燃溫度材質用更高機率被引燃（Grass 180°C >> 3×Chance）
        float AdjChance = Chance;
        if (InBounds(NX, NY, NZ))
        {
            const FMaterialData& ND = FMaterialRegistry::Get(GetTile(NX, NY, NZ));
            if (!ND.bFlammable && ND.AutoignitionTemp >= 0.f)
                AdjChance = Chance * FMath::Max(1.f, 300.f / FMath::Max(1.f, ND.AutoignitionTemp));
        }
        if (Rng.FRand() < AdjChance)
            IgniteMaterial(NX, NY, NZ);
    }
}

bool FTileWorld3D::HasAdjacentWater(int32 x, int32 y, int32 z) const
{
    constexpr int32 Dx[] = { 1,-1, 0, 0, 0, 0};
    constexpr int32 Dy[] = { 0, 0, 1,-1, 0, 0};
    constexpr int32 Dz[] = { 0, 0, 0, 0, 1,-1};
    for (int32 i = 0; i < 6; ++i)
        if (FMaterialRegistry::IsWater(GetTile(x+Dx[i], y+Dy[i], z+Dz[i]))) { SC_EXIT(VoxelExit, "FTileWorld3D::HasAdjacentWater", "FMaterialRegistry_IsWater_GetTile_x_Dx_i_y_Dy_i_z_Dz_i"); return true; }
    return false;
}

// 靜水（Water_Still）旁邊的格子被挖開／換成非固體，或有流動水碰到它 → 變回流動水（設定：docs/設定-地形材質與物品.md §五）
// 只喚醒直接相鄰的靜水，且不遞迴（避免大湖一次連鎖爆棧）；整座湖靠流動水每幀繼續喚醒鄰格慢慢醒來。
void FTileWorld3D::WakeStillWaterAround(int32 x, int32 y, int32 z)
{
    constexpr int32 Dx[] = { 1,-1, 0, 0, 0, 0};
    constexpr int32 Dy[] = { 0, 0, 1,-1, 0, 0};
    constexpr int32 Dz[] = { 0, 0, 0, 0, 1,-1};
    for (int32 i = 0; i < 6; ++i)
    {
        const int32 nx = x+Dx[i], ny = y+Dy[i], nz = z+Dz[i];
        FTileCell C = GetCell(nx, ny, nz);
        if (C.MaterialID == static_cast<uint8>(EMaterialType::Water_Still))
        {
            C.MaterialID = static_cast<uint8>(EMaterialType::Water);
            WriteCell(nx, ny, nz, C);
        }
    }
}

bool FTileWorld3D::HasAdjacentMaterial(int32 x, int32 y, int32 z, EMaterialType Mat) const
{
    constexpr int32 Dx[] = { 1,-1, 0, 0, 0, 0};
    constexpr int32 Dy[] = { 0, 0, 1,-1, 0, 0};
    constexpr int32 Dz[] = { 0, 0, 0, 0, 1,-1};
    for (int32 i = 0; i < 6; ++i)
        if (GetTile(x+Dx[i], y+Dy[i], z+Dz[i]) == Mat) { SC_EXIT(VoxelExit, "FTileWorld3D::HasAdjacentMaterial", "GetTile_x_Dx_i_y_Dy_i_z_Dz_i_Mat"); return true; }
    return false;
}

// ============================================================
// Gameplay 操作
// ============================================================

void FTileWorld3D::Explode(int32 cx, int32 cy, int32 cz, int32 Radius, float Chance, float Strength,
                           TArray<TPair<FIntVector, EMaterialType>>* OutDestroyed)
{
    TMap<EMaterialType, int32> DestroyedByMat;

    for (int32 dy = -Radius; dy <= Radius; ++dy)
    for (int32 dz = -Radius; dz <= Radius; ++dz)
    for (int32 dx = -Radius; dx <= Radius; ++dx)
    {
        const int32 D2 = dx*dx + dy*dy + dz*dz;
        if (D2 > Radius*Radius) { SC_EXIT(VoxelExit, "FTileWorld3D::Explode", "D2_Radius_Radius"); continue; }
        if (Chance < 1.f && Rng.FRand() >= Chance) { SC_EXIT(VoxelExit, "FTileWorld3D::Explode", "Chance_1_f_Rng_FRand_Chance"); continue; }
        int32 wx = cx+dx, wy = cy+dy, wz = cz+dz;
        EMaterialType Mat = GetTile(wx, wy, wz);
        if (Mat != EMaterialType::Air)
        {
            if (Strength >= 0.f)   // 抗爆門檻：強度不夠就保留
            {
                const float Eff = Strength * (1.f - 0.5f * FMath::Sqrt(static_cast<float>(D2)) / FMath::Max(1, Radius));
                if (Eff < FMaterialRegistry::Get(Mat).BlastResistance) { SC_EXIT(VoxelExit, "FTileWorld3D::Explode", "Eff_FMaterialRegistry_Get_Mat_BlastResistance"); continue; }
            }
            DestroyedByMat.FindOrAdd(Mat)++;
            if (OutDestroyed) OutDestroyed->Emplace(FIntVector(wx, wy, wz), Mat);
            DestroyTile(wx, wy, wz, EDestroyReason::Explosion);
            if (Rng.FRand() < 0.3f && wy > 0)
                SetFire(wx, wy-1, wz);
        }
    }

    if (!OutDestroyed && OnExplodeComplete && DestroyedByMat.Num() > 0)
        OnExplodeComplete(FIntVector(cx, cy, cz), DestroyedByMat);
}

FRaycastResult3D FTileWorld3D::Raycast(FVector Start, FVector Dir, float MaxDist) const
{
    FRaycastResult3D Result;
    if (!Dir.Normalize(1e-6)) { SC_EXIT(VoxelExit, "FTileWorld3D::Raycast", "Dir_Normalize_1e_6"); return Result; }

    int32 x = FMath::FloorToInt(Start.X);
    int32 y = FMath::FloorToInt(Start.Y);
    int32 z = FMath::FloorToInt(Start.Z);

    int32 sx = Dir.X >= 0 ? 1 : -1;
    int32 sy = Dir.Y >= 0 ? 1 : -1;
    int32 sz = Dir.Z >= 0 ? 1 : -1;

    double tDX = Dir.X != 0.0 ? FMath::Abs(1.0 / Dir.X) : TNumericLimits<double>::Max();
    double tDY = Dir.Y != 0.0 ? FMath::Abs(1.0 / Dir.Y) : TNumericLimits<double>::Max();
    double tDZ = Dir.Z != 0.0 ? FMath::Abs(1.0 / Dir.Z) : TNumericLimits<double>::Max();

    double tMX = Dir.X != 0.0 ? (sx > 0 ? (double)(x+1)-Start.X : Start.X-(double)x) * tDX : TNumericLimits<double>::Max();
    double tMY = Dir.Y != 0.0 ? (sy > 0 ? (double)(y+1)-Start.Y : Start.Y-(double)y) * tDY : TNumericLimits<double>::Max();
    double tMZ = Dir.Z != 0.0 ? (sz > 0 ? (double)(z+1)-Start.Z : Start.Z-(double)z) * tDZ : TNumericLimits<double>::Max();

    double t = 0.0;
    FIntVector Normal(0, 0, 0);

    while (t <= (double)MaxDist)
    {
        if (GetTile(x, y, z) != EMaterialType::Air)
        {
            Result.bHit       = true;
            Result.HitCell    = FIntVector(x, y, z);
            Result.FaceNormal = Normal;
            Result.Distance   = (float)t;
            SC_EXIT(VoxelExit, "FTileWorld3D::Raycast", "GetTile_x_y_z_EMaterialType_Air");
            return Result;
        }
        if (tMX < tMY && tMX < tMZ)
        { t = tMX; x += sx; Normal = FIntVector(-sx, 0,   0  ); tMX += tDX; }
        else if (tMY < tMZ)
        { t = tMY; y += sy; Normal = FIntVector( 0, -sy,  0  ); tMY += tDY; }
        else
        { t = tMZ; z += sz; Normal = FIntVector( 0,  0,  -sz ); tMZ += tDZ; }
    }
    return Result;
}

TArray<FTileCell> FTileWorld3D::SnapshotRegion(FIntVector Min, FIntVector Max) const
{
    TArray<FTileCell> Result;
    int32 W = Max.X-Min.X+1, H = Max.Y-Min.Y+1, D = Max.Z-Min.Z+1;
    Result.Reserve(W*H*D);
    for (int32 z = Min.Z; z <= Max.Z; ++z)
    for (int32 y = Min.Y; y <= Max.Y; ++y)
    for (int32 x = Min.X; x <= Max.X; ++x)
        Result.Add(GetCell(x, y, z));
    return Result;
}

void FTileWorld3D::RestoreRegion(FIntVector Min, FIntVector Max, const TArray<FTileCell>& Snapshot)
{
    int32 Idx = 0;
    for (int32 z = Min.Z; z <= Max.Z; ++z)
    for (int32 y = Min.Y; y <= Max.Y; ++y)
    for (int32 x = Min.X; x <= Max.X; ++x)
        WriteCell(x, y, z, Snapshot[Idx++]);
}

// ============================================================
// 元素 CA 反應
// ============================================================

// 在 UpdateLiquid 末尾呼叫：掃描 6 鄰格，處理兩條硬碼 CA 反應
// ・Water NativeElement 鄰格 Dirt → Sand（0.5%）
// ・Lava + Water NativeElement 鄰格 → Stone + Steam（3%）
void FTileWorld3D::CheckElementalCaReactions(int32 x, int32 y, int32 z)
{
    EMaterialType Mat = GetTile(x, y, z);
    const FMaterialData& MatData = FMaterialRegistry::Get(Mat);
    if (MatData.NativeElement == ESkillElementType::None) { SC_EXIT(VoxelExit, "FTileWorld3D::CheckElementalCaReactions", "MatData_NativeElement_ESkillElementType_None"); return; }

    constexpr int32 Dx[] = { 1,-1, 0, 0, 0, 0 };
    constexpr int32 Dy[] = { 0, 0, 1,-1, 0, 0 };
    constexpr int32 Dz[] = { 0, 0, 0, 0, 1,-1 };

    for (int32 i = 0; i < 6; ++i)
    {
        int32 nx = x + Dx[i], ny = y + Dy[i], nz = z + Dz[i];
        if (!InBounds(nx, ny, nz)) { SC_EXIT(VoxelExit, "FTileWorld3D::CheckElementalCaReactions", "InBounds_nx_ny_nz"); continue; }
        EMaterialType NMat = GetTile(nx, ny, nz);
        const FMaterialData& NData = FMaterialRegistry::Get(NMat);

        // Water（NativeElement） + Dirt 鄰格 → Sand（慢速 0.5%）
        if (MatData.NativeElement == ESkillElementType::Water &&
            NMat == EMaterialType::Dirt_Dry &&
            Rng.GetFraction() < 0.005f)
        {
            // 延遲寫入：在 CA sweep 結束後才套用，避免中途修改鄰格（CA 一致性）
            CaReactionQueue.Add({nx, ny, nz, EMaterialType::Sand});
        }

        // 岩漿主動碰水 → 岩漿變鵝卵石（圓石）＋水變蒸氣（3%；你已定：岩漿主動碰水→鵝卵石、蒸氣保留）
        if (Mat == EMaterialType::Lava &&
            NData.NativeElement == ESkillElementType::Water &&
            Rng.GetFraction() < 0.03f)
        {
            CaReactionQueue.Add({x,  y,  z,  EMaterialType::Stone_Cobble});
            CaReactionQueue.Add({nx, ny, nz, EMaterialType::Steam});
            return;
        }
        // 水碰岩漿 → 岩漿變黑曜石＋水變蒸氣（3%；你已定：水碰岩漿→黑曜石）。
        // 「誰主動」只能以「這一格正在更新的是哪個」近似：水格更新時遇到岩漿＝水碰岩漿。
        if (FMaterialRegistry::IsWater(Mat) && NMat == EMaterialType::Lava && Rng.GetFraction() < 0.03f)
        {
            CaReactionQueue.Add({nx, ny, nz, EMaterialType::Obsidian});
            CaReactionQueue.Add({x,  y,  z,  EMaterialType::Steam});
            SC_EXIT(VoxelExit, "FTileWorld3D::CheckElementalCaReactions", "FMaterialRegistry_IsWater_Mat_NMat_EMaterialType_Lava_Rn");
            return;
        }
    }
}

// 法術命中 API：根據衝擊元素與格子 NativeElement 查反應表，套用 CA 效果
void FTileWorld3D::ApplyElementalImpact(int32 x, int32 y, int32 z, ESkillElementType ImpactElement)
{
    if (!InBounds(x, y, z) || ImpactElement == ESkillElementType::None) { SC_EXIT(VoxelExit, "FTileWorld3D::ApplyElementalImpact", "InBounds_x_y_z_ImpactElement_ESkillElementType_None"); return; }

    EMaterialType Mat = GetTile(x, y, z);
    const FMaterialData& TileData = FMaterialRegistry::Get(Mat);

    // P-3: FreezeToMaterial — Ice 元素命中時直接轉換（優先於反應表）
    if (ImpactElement == ESkillElementType::Ice
        && TileData.FreezeToMaterial != EMaterialType::Air)
    {
        SetTile(x, y, z, TileData.FreezeToMaterial);
        return;
    }

    // P-2: MeltToMaterial — Fire 元素命中時直接轉換（優先於反應表）
    if (ImpactElement == ESkillElementType::Fire
        && TileData.MeltToMaterial != EMaterialType::Air)
    {
        SetTile(x, y, z, TileData.MeltToMaterial);
        return;
    }

    // P-4: Thunder — 感電傳播 BFS（不中斷，繼續查反應表）
    if (ImpactElement == ESkillElementType::Thunder)
        PropagateThunder(x, y, z);

    ESkillElementType TileElem = TileData.NativeElement;
    if (TileElem == ESkillElementType::None) { SC_EXIT(VoxelExit, "FTileWorld3D::ApplyElementalImpact", "TileElem_ESkillElementType_None"); return; }

    const FReactionDef* Reaction = FElementalReactionTable::Lookup(ImpactElement, TileElem);
    if (!Reaction) { SC_EXIT(VoxelExit, "FTileWorld3D::ApplyElementalImpact", "Reaction"); return; }

    if (Reaction->Name == TEXT("沸騰"))                          // Fire+Water → Steam
        SetTile(x, y, z, EMaterialType::Steam);
    else if (Reaction->Name == TEXT("流沙") && Mat == EMaterialType::Dirt_Dry)  // Water+Earth → Sand
        SetTile(x, y, z, EMaterialType::Sand);
    else if (Reaction->Name == TEXT("燃燒"))                    // Fire+Wood → ignite
        IgniteMaterial(x, y, z);
    else if (Reaction->Name == TEXT("熔鑄"))                    // Fire+Metal（反應 2026-12-25 由「熔爐」改名「熔鑄」；新設計：第一次熱＝熔融 8 秒，熔融中再被熱＝熔成岩漿）
    {
        if (HasTileOverride(x, y, z)) SetTile(x, y, z, EMaterialType::Lava);
        else
        {
            FTileOverride O;
            O.LuminanceDelta = 8; O.HardnessMul = 0.6f; O.ContactSet = static_cast<int32>(EContactEffect::Burning);
            ApplyTileOverride(x, y, z, O, 8.f);
        }
    }
}

// P-4: Thunder 感電傳播 BFS — 沿 ElectricalConductivity > Threshold 的鄰格擴散
void FTileWorld3D::PropagateThunder(int32 x, int32 y, int32 z, float Threshold, int32 MaxSteps)
{
    struct FThunderCell { int32 X, Y, Z; };
    TArray<FThunderCell> Queue;
    TSet<FIntVector> Visited;

    Queue.Add({x, y, z});
    Visited.Add({x, y, z});

    constexpr int32 Dx[] = { 1,-1, 0, 0, 0, 0};
    constexpr int32 Dy[] = { 0, 0, 1,-1, 0, 0};
    constexpr int32 Dz[] = { 0, 0, 0, 0, 1,-1};

    int32 Steps = 0;
    while (Queue.Num() > 0 && Steps < MaxSteps)
    {
        FThunderCell Cur = Queue[0];
        Queue.RemoveAt(0, 1, EAllowShrinking::No);
        ++Steps;

        const FMaterialData& D = FMaterialRegistry::Get(GetTile(Cur.X, Cur.Y, Cur.Z));
        if (GetEffectiveConductivity(Cur.X, Cur.Y, Cur.Z, D) < Threshold) { SC_EXIT(VoxelExit, "FTileWorld3D::PropagateThunder", "GetEffectiveConductivity_Cur_X_Cur_Y_Cur_Z_D_Threshold"); continue; }

        for (int32 i = 0; i < 6; ++i)
        {
            int32 NX = Cur.X + Dx[i], NY = Cur.Y + Dy[i], NZ = Cur.Z + Dz[i];
            FIntVector Key{NX, NY, NZ};
            if (!InBounds(NX, NY, NZ) || Visited.Contains(Key)) { SC_EXIT(VoxelExit, "FTileWorld3D::PropagateThunder", "InBounds_NX_NY_NZ_Visited_Contains_Key"); continue; }
            Visited.Add(Key);
            Queue.Add({NX, NY, NZ});
        }
    }
}

// ============================================================
// Chunk 管理
// ============================================================

FChunk3D* FTileWorld3D::GetOrCreateChunk(FIntVector CC)
{
    if (FChunk3D** Found = Chunks.Find(CC))
        { SC_EXIT(VoxelExit, "FTileWorld3D::GetOrCreateChunk", "FChunk3D_Found_Chunks_Find_CC"); return *Found; }
    FChunk3D* New = new FChunk3D(CC);
    Chunks.Add(CC, New);
    return New;
}

FChunk3D* FTileWorld3D::GetChunkAt(FIntVector CC) const
{
    FChunk3D* const* Found = Chunks.Find(CC);
    return Found ? *Found : nullptr;
}

void FTileWorld3D::SaveChunk(int32 cx, int32 cy, int32 cz, const FString& WorldDir)
{
    FIntVector CC(cx, cy, cz);
    FChunk3D** Found = Chunks.Find(CC);
    if (!Found || !(*Found)->bNeedsSave) { SC_EXIT(VoxelExit, "FTileWorld3D::SaveChunk", "Found_Found_bNeedsSave"); return; }
    WaitForAsyncSave();   // 背景可能正在寫同一個檔案

    FString Path = FString::Printf(TEXT("%s/chunks/%d_%d_%d.bin"), *WorldDir, cx, cy, cz);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);

    TUniquePtr<FArchive> Ar(IFileManager::Get().CreateFileWriter(*Path));
    if (!Ar) { SC_EXIT(VoxelExit, "FTileWorld3D::SaveChunk", "Ar"); return; }

    uint32 Magic = 0x434B3344u;  // 'CK3D'
    uint8  Ver   = 3;  // H-4：FTileCell 加 Variant 欄位（4→5 bytes）；Ver 3（2026-12-25）：chunk 邊長跟著 Grain，檔頭記 Grain 與 K，不符就拒收重生成
    int32  Grain = WorldScale::GrainCurrent;
    int32  K     = WorldScale::ChunkUnits;
    *Ar << Magic << Ver << Grain << K;
    Ar->Serialize((*Found)->Cells, sizeof((*Found)->Cells));
    (*Found)->bNeedsSave = false;
}

bool FTileWorld3D::TryLoadChunk(int32 cx, int32 cy, int32 cz, const FString& WorldDir)
{
    FString Path = FString::Printf(TEXT("%s/chunks/%d_%d_%d.bin"), *WorldDir, cx, cy, cz);
    TUniquePtr<FArchive> Ar(IFileManager::Get().CreateFileReader(*Path));
    if (!Ar) { SC_EXIT(VoxelExit, "FTileWorld3D::TryLoadChunk", "Ar"); return false; }

    uint32 Magic = 0; uint8 Ver = 0; int32 Grain = 0; int32 K = 0;
    *Ar << Magic << Ver;
    if (Magic != 0x434B3344u || Ver != 3) { SC_EXIT(VoxelExit, "FTileWorld3D::TryLoadChunk", "Magic_0x434B3344u_Ver_3"); return false; }
    *Ar << Grain << K;
    if (Grain != WorldScale::GrainCurrent || K != WorldScale::ChunkUnits) { SC_EXIT(VoxelExit, "FTileWorld3D::TryLoadChunk", "Grain_WorldScale_GrainCurrent_K_WorldScale_ChunkUnits"); return false; }

    FIntVector CC(cx, cy, cz);
    FChunk3D& C = *GetOrCreateChunk(CC);
    Ar->Serialize(C.Cells, sizeof(C.Cells));

    // 標記整個 chunk 為 dirty 供渲染初始化；載入自磁碟的 chunk 不需要重存
    C.DirtyMin[0] = C.DirtyMin[1] = C.DirtyMin[2] = 0;
    C.DirtyMax[0] = C.DirtyMax[1] = C.DirtyMax[2] = FChunk3D::Size - 1;
    C.bDirty = true;
    C.FlagMeshRebuild();
    C.bNeedsSave = false;
    DirtyChunks.Add(CC);
    return true;
}

bool FTileWorld3D::ReadChunkFileCells(int32 cx, int32 cy, int32 cz, const FString& WorldDir, TArray<uint8>& OutCells)
{
    FString Path = FString::Printf(TEXT("%s/chunks/%d_%d_%d.bin"), *WorldDir, cx, cy, cz);
    TUniquePtr<FArchive> Ar(IFileManager::Get().CreateFileReader(*Path));
    if (!Ar) { SC_EXIT(VoxelExit, "FTileWorld3D::ReadChunkFileCells", "Ar"); return false; }
    uint32 Magic = 0; uint8 Ver = 0; int32 Grain = 0; int32 K = 0;
    *Ar << Magic << Ver;
    if (Magic != 0x434B3344u || Ver != 3) { SC_EXIT(VoxelExit, "FTileWorld3D::ReadChunkFileCells", "Magic_0x434B3344u_Ver_3"); return false; }
    *Ar << Grain << K;
    if (Grain != WorldScale::GrainCurrent || K != WorldScale::ChunkUnits) { SC_EXIT(VoxelExit, "FTileWorld3D::ReadChunkFileCells", "Grain_WorldScale_GrainCurrent_K_WorldScale_ChunkUnits"); return false; }
    OutCells.SetNumUninitialized(sizeof(FChunk3D::Cells));
    Ar->Serialize(OutCells.GetData(), OutCells.Num());
    return !Ar->IsError();
}

bool FTileWorld3D::ApplyLoadedChunk(int32 cx, int32 cy, int32 cz, const TArray<uint8>& Cells)
{
    if (Cells.Num() != (int32)sizeof(FChunk3D::Cells)) { SC_EXIT(VoxelExit, "FTileWorld3D::ApplyLoadedChunk", "Cells_Num_int32_sizeof_FChunk3D_Cells"); return false; }
    FIntVector CC(cx, cy, cz);
    FChunk3D& C = *GetOrCreateChunk(CC);
    FMemory::Memcpy(C.Cells, Cells.GetData(), sizeof(C.Cells));
    C.DirtyMin[0] = C.DirtyMin[1] = C.DirtyMin[2] = 0;
    C.DirtyMax[0] = C.DirtyMax[1] = C.DirtyMax[2] = FChunk3D::Size - 1;
    C.bDirty = true;
    C.FlagMeshRebuild();
    C.bNeedsSave = false;
    DirtyChunks.Add(CC);
    return true;
}

FChunk3D* FTileWorld3D::EnsureChunkAt(int32 x, int32 y, int32 z)
{
    return GetOrCreateChunk(WorldToChunk(x, y, z));
}

void FTileWorld3D::WaitForAsyncSave()
{
    if (AsyncSaveFuture.IsValid()) AsyncSaveFuture.Wait();
    AsyncSaveFuture = TFuture<void>();
}

void FTileWorld3D::SaveDirtyChunksAsync(const FString& WorldDir)
{
    if (bAsyncSaving) { SC_DIAG(SaveDiag, Info, TEXT("上一批背景存檔還沒寫完，這次略過")); return; }
    AsyncSaveFuture = TFuture<void>();

    struct FJob { FIntVector CC; TArray<uint8> Bytes; };
    TArray<FJob> Jobs;
    const double T0 = FPlatformTime::Seconds();
    for (auto& Pair : Chunks)
    {
        FChunk3D* C = Pair.Value;
        if (!C->bNeedsSave) { SC_EXIT(VoxelExit, "FTileWorld3D::SaveDirtyChunksAsync", "C_bNeedsSave"); continue; }
        FJob& J = Jobs.AddDefaulted_GetRef();
        J.CC = Pair.Key;
        J.Bytes.SetNumUninitialized(sizeof(C->Cells));
        FMemory::Memcpy(J.Bytes.GetData(), C->Cells, sizeof(C->Cells));
        C->bNeedsSave = false;
    }
    if (Jobs.IsEmpty()) { SC_EXIT(VoxelExit, "FTileWorld3D::SaveDirtyChunksAsync", "Jobs_IsEmpty"); return; }
    SC_DIAG(SaveDiag, Info, TEXT("背景存檔：%d 個區塊（遊戲執行緒只複製資料，花 %.1f 毫秒）"), Jobs.Num(), (FPlatformTime::Seconds() - T0) * 1000.0);

    bAsyncSaving = true;
    FThreadSafeBool* Flag = &bAsyncSaving;
    AsyncSaveFuture = Async(EAsyncExecution::ThreadPool, [Jobs = MoveTemp(Jobs), WorldDir, Flag]()
    {
        const double B0 = FPlatformTime::Seconds();
        IFileManager::Get().MakeDirectory(*(WorldDir / TEXT("chunks")), true);
        for (const FJob& J : Jobs)
        {
            const FString Path = FString::Printf(TEXT("%s/chunks/%d_%d_%d.bin"), *WorldDir, J.CC.X, J.CC.Y, J.CC.Z);
            TUniquePtr<FArchive> Ar(IFileManager::Get().CreateFileWriter(*Path));
            if (!Ar) { SC_EXIT(VoxelExit, "FTileWorld3D::SaveDirtyChunksAsync", "Ar"); continue; }
            uint32 Magic = 0x434B3344u; uint8 Ver = 3;
            int32 Grain = WorldScale::GrainCurrent, K = WorldScale::ChunkUnits;
            *Ar << Magic << Ver << Grain << K;
            Ar->Serialize(const_cast<uint8*>(J.Bytes.GetData()), J.Bytes.Num());
        }
        SC_DIAG(SaveDiag, Info, TEXT("背景存檔完成：%d 個區塊，花 %.1f 秒"), Jobs.Num(), FPlatformTime::Seconds() - B0);
        *Flag = false;
    });
}

void FTileWorld3D::SaveDirtyChunks(const FString& WorldDir)
{
    WaitForAsyncSave();
    for (auto& Pair : Chunks)
        if (Pair.Value->bNeedsSave)
            SaveChunk(Pair.Key.X, Pair.Key.Y, Pair.Key.Z, WorldDir);
}

TArray<FIntVector> FTileWorld3D::EvictFarChunks(int32 cx, int32 cy, int32 cz,
                                                  int32 KeepRadius, const FString& WorldDir)
{
    TArray<FIntVector> Evicted;
    for (auto It = Chunks.CreateIterator(); It; ++It)
    {
        const FIntVector& CC = It.Key();
        bool bFar = (FMath::Abs(CC.X - cx) > KeepRadius ||
                     FMath::Abs(CC.Y - cy) > KeepRadius ||
                     FMath::Abs(CC.Z - cz) > KeepRadius);
        if (bFar)
        {
            if (It.Value()->bNeedsSave)
                SaveChunk(CC.X, CC.Y, CC.Z, WorldDir);
            FChunk3D* ToDelete = It.Value();
            Evicted.Add(CC);
            It.RemoveCurrent();
            delete ToDelete;
        }
    }
    return Evicted;
}
