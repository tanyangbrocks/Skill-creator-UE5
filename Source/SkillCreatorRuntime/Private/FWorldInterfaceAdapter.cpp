#include "FWorldInterfaceAdapter.h"
#include "DiagLog.h"
#include "UEffectPlayer.h"
#include "Engine/Engine.h"
#include "AVoxelWorldActor.h"
#include "AEnemyManager.h"
#include "AEnemy.h"
#include "ASkillCreatorCharacter.h"
#include "TileWorld3D.h"
#include "Chunk3D.h"
#include "EngineUtils.h"

ICreature* FWorldInterfaceAdapter::GetEntityAt(FGridPos Pos)
{
    if (EnemyMgr)
        for (AEnemy* E : EnemyMgr->GetEnemies())
            if (E && E->GetPosition() == Pos)
                { SC_EXIT(RuntimeExit, "FWorldInterfaceAdapter::GetEntityAt", "E_E_GetPosition_Pos"); return E; }

    if (VoxelWorld)
        for (TActorIterator<ASkillCreatorCharacter> It(VoxelWorld->GetWorld()); It; ++It)
            if (It->GetPosition() == Pos)
                { SC_EXIT(RuntimeExit, "FWorldInterfaceAdapter::GetEntityAt", "It_GetPosition_Pos"); return *It; }

    return nullptr;
}

EMaterialType FWorldInterfaceAdapter::GetMaterialAt(FGridPos Pos)
{
    FTileWorld3D* TW = VoxelWorld ? VoxelWorld->GetTileWorld() : nullptr;
    return TW ? TW->GetTile(Pos.X, Pos.Y, Pos.Z) : EMaterialType::Air;
}

// 直接掃 chunk 的材質陣列（不逐格走 GetTile 的 chunk 查詢）；沒載入的 chunk 視為沒有東西（跳過）
void FWorldInterfaceAdapter::CollectMaterialsInBox(FGridPos Min, FGridPos Max, TSet<EMaterialType>& OutMaterials)
{
    FTileWorld3D* TW = VoxelWorld ? VoxelWorld->GetTileWorld() : nullptr;
    if (!TW) { SC_EXIT(RuntimeExit, "FWorldInterfaceAdapter::CollectMaterialsInBox", "TW"); return; }
    constexpr int32 S = FChunk3D::Size;
    auto FloorDiv = [](int32 A, int32 B) { return A >= 0 ? A / B : -((-A + B - 1) / B); };
    bool bSeen[256] = {};
    for (int32 cz = FloorDiv(Min.Z, S); cz <= FloorDiv(Max.Z, S); ++cz)
    for (int32 cy = FloorDiv(Min.Y, S); cy <= FloorDiv(Max.Y, S); ++cy)
    for (int32 cx = FloorDiv(Min.X, S); cx <= FloorDiv(Max.X, S); ++cx)
    {
        const FChunk3D* Chunk = TW->GetChunkAt(FIntVector(cx, cy, cz));
        if (!Chunk) { SC_EXIT(RuntimeExit, "FWorldInterfaceAdapter::CollectMaterialsInBox", "Chunk"); continue; }
        const int32 X0 = FMath::Max(Min.X, cx * S) - cx * S, X1 = FMath::Min(Max.X, cx * S + S - 1) - cx * S;
        const int32 Y0 = FMath::Max(Min.Y, cy * S) - cy * S, Y1 = FMath::Min(Max.Y, cy * S + S - 1) - cy * S;
        const int32 Z0 = FMath::Max(Min.Z, cz * S) - cz * S, Z1 = FMath::Min(Max.Z, cz * S + S - 1) - cz * S;
        for (int32 lz = Z0; lz <= Z1; ++lz)
        for (int32 ly = Y0; ly <= Y1; ++ly)
        {
            const FTileCell* Row = &Chunk->Cells[FChunk3D::Idx(0, ly, lz)];
            for (int32 lx = X0; lx <= X1; ++lx) bSeen[Row[lx].MaterialID] = true;
        }
    }
    for (int32 m = 0; m < 256; ++m)
        if (bSeen[m]) OutMaterials.Add(static_cast<EMaterialType>(m));
}

TArray<ICreature*> FWorldInterfaceAdapter::GetEntitiesNear(FGridPos Pos, float Radius)
{
    TArray<ICreature*> Out;

    if (EnemyMgr)
        for (AEnemy* E : EnemyMgr->GetEnemies())
            if (E && E->IsAlive() && Pos.EuclideanDistance(E->GetPosition()) <= Radius)
                Out.Add(E);

    if (VoxelWorld)
        for (TActorIterator<ASkillCreatorCharacter> It(VoxelWorld->GetWorld()); It; ++It)
            if (Pos.EuclideanDistance(It->GetPosition()) <= Radius)
                Out.Add(*It);

    return Out;
}

FEntityPropertyValue FWorldInterfaceAdapter::GetEntityProperty(ICreature* Entity, FName Property)
{
    if (!Entity) { SC_EXIT(RuntimeExit, "FWorldInterfaceAdapter::GetEntityProperty", "Entity"); return FEntityPropertyValue(); }
    if (Property == TEXT("hp")) { SC_EXIT(RuntimeExit, "FWorldInterfaceAdapter::GetEntityProperty", "Property_TEXT_hp"); return FEntityPropertyValue::FromFloat(Entity->GetHp()); }
    if (Property == TEXT("maxHp")) { SC_EXIT(RuntimeExit, "FWorldInterfaceAdapter::GetEntityProperty", "Property_TEXT_maxHp"); return FEntityPropertyValue::FromFloat(Entity->GetMaxHp()); }
    // "faction" 等其他屬性目前沒有共通的資料來源（ICreature 沒有 faction 欄位），
    // 留給未來擴充——回傳 None 而不是猜一個值。
    return FEntityPropertyValue();
}

void FWorldInterfaceAdapter::DestroyTile(FGridPos Pos, EDestroyReason /*Reason*/)
{
    FTileWorld3D* TW = VoxelWorld ? VoxelWorld->GetTileWorld() : nullptr;
    if (TW) TW->SetTile(Pos.X, Pos.Y, Pos.Z, EMaterialType::Air);
}

void FWorldInterfaceAdapter::ApplyForce(ICreature* /*Entity*/, float /*Dx*/, float /*Dz*/)
{
    // 最小化實作：目前沒有任何呼叫端用到（NPC 感知系統只讀不寫），
    // ICreature 介面本身也沒有提供「施加位移」的方法可以呼叫，留待真正需要時再設計。
}

void FWorldInterfaceAdapter::SpawnEffect(FName EffectType, FGridPos Pos, const TMap<FName, float>& Params)
{
    // 2027-01-02 接上特效播放器：EffectType 當特效 Id（EffectIds.h；可帶 .變體），Params 的 "scale" 乘上縮放。沒素材靜默略過。
    UWorld* W = nullptr;
    if (GEngine) for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
        if (Ctx.World() && (Ctx.WorldType == EWorldType::Game || Ctx.WorldType == EWorldType::PIE)) { SC_EXIT(RuntimeExit, "FWorldInterfaceAdapter::SpawnEffect", "Ctx_World_Ctx_WorldType_EWorldType_Game_Ctx_WorldType_EW"); W = Ctx.World(); break; }
    AVoxelWorldActor* VW = W ? AVoxelWorldActor::FindInWorld(W) : nullptr;
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    if (!W || !TW) { SC_EXIT(RuntimeExit, "FWorldInterfaceAdapter::SpawnEffect", "W_TW"); return; }
    const float* Sc = Params.Find(FName(TEXT("scale")));
    UEffectPlayer::PlayAt(W, EffectType, WorldScale::TileToWorld(Pos.X, Pos.Y, Pos.Z, TW->Height), Sc ? *Sc : 1.f);
}

void FWorldInterfaceAdapter::SetEntityProperty(ICreature* /*Entity*/, FName /*Property*/, FEntityPropertyValue /*Value*/)
{
    // 最小化實作：ICreature 介面本身是唯讀查詢介面（Get*() 系列），沒有對應的 setter
    // 可以呼叫；要支援寫入屬性需要先擴充 ICreature，留待真正需要時再設計。
}

ICreature* FWorldInterfaceAdapter::CreateEntity(FName /*Type*/, FGridPos /*Pos*/, const TMap<FName, FEntityPropertyValue>& /*Params*/)
{
    // 最小化實作：「依名稱生成任意實體」需要一個完整的工廠系統對應每種 Type 字串，
    // 目前沒有任何呼叫端需要它，先回傳 nullptr，避免猜測性設計。
    return nullptr;
}
