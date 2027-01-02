// 結構與群系的偵錯指令（2026-12-25；docs/plan-biome-structure-generation.md P5-1）
// 在遊戲主控台（~）輸入；輸出到 Log（搜尋 [Structure]）並顯示在螢幕上 12 秒。
//   Structure.Defs                      列出所有結構定義（層、區域下限／上限、間距、機率、模板是否存在）
//   Structure.Here                      目前位置的群系、水深、海床、島嶼、氣候值、涵蓋這裡的結構
//   Structure.List [半徑（遊戲單位）=190]          列出附近的結構（依距離排序，含方位與座標）
//   Structure.Goto <結構Id> [inside]    傳送到最近的某種結構（預設傳到地表上方；地下結構用 inside 才傳進空腔，可能掉進尚未生成的區塊）
//   Structure.Stats [區域半徑=2]        統計玩家周圍 (2n+1)² 個區域內每種結構的數量，標出超出上下限的
//   Structure.State <結構Id> <Free|Occupied|Liberated> [占領者Id]   設定結構的占領狀態並存檔（只影響之後才生成的區塊外觀；已生成的區塊不會重蓋）
//   Structure.Occupation                列出附近 750 單位內有占領規則的結構的狀態（含占領者、編隊）
// 只在有 AVoxelWorldActor 的世界有用。

#include "HAL/IConsoleManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "MapGenerator3D.h"
#include "StructurePlanner.h"
#include "StructureTemplate.h"
#include "StructureOccupation.h"
#include "BiomeRegistry.h"
#include "WorldNoise.h"
#include "WorldScale.h"
#include "DiagLog.h"

namespace
{
    void Say(const FString& S, FColor C = FColor::Cyan)
    {
        SC_DIAG(Structure, Info, TEXT("%s"), *S);
        if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 12.f, C, S);
    }

    struct FCtx
    {
        AVoxelWorldActor*       VW = nullptr;
        const FStructurePlanner* Planner = nullptr;
        APawn*                  Pawn = nullptr;
        int32                   Height = WorldScale::DefaultWorldHeight;
        FGridPos                P;                  // 玩家所在格
        bool Valid() const { return VW && Planner && Pawn; }
    };

    FCtx MakeCtx(UWorld* World)
    {
        FCtx C;
        if (!World) { SC_EXIT(VoxelExit, "檔案", "World"); Say(TEXT("沒有世界"), FColor::Red); return C; }
        C.VW = AVoxelWorldActor::FindInWorld(World);
        if (!C.VW) { SC_EXIT(VoxelExit, "檔案", "C_VW"); Say(TEXT("這個世界沒有 AVoxelWorldActor"), FColor::Red); return C; }
        C.Planner = C.VW->GetMapGenerator().GetStructurePlanner();
        if (!C.Planner) { SC_EXIT(VoxelExit, "檔案", "C_Planner"); Say(TEXT("結構規劃器還沒建立（世界尚未初始化）"), FColor::Red); return C; }
        APlayerController* PC = World->GetFirstPlayerController();
        C.Pawn = PC ? PC->GetPawn() : nullptr;
        if (!C.Pawn) { SC_EXIT(VoxelExit, "檔案", "C_Pawn"); Say(TEXT("找不到玩家 Pawn"), FColor::Red); return C; }
        C.Height = C.VW->GetTileWorld()->Height > 0 ? C.VW->GetTileWorld()->Height : WorldScale::DefaultWorldHeight;
        C.P = WorldScale::WorldToTile(C.Pawn->GetActorLocation(), C.Height);
        return C;
    }

    const TCHAR* LayerName(EStructureLayer L)
    {
        switch (L) { case EStructureLayer::Surface: return TEXT("地表"); case EStructureLayer::Underground: return TEXT("地下"); case EStructureLayer::Sky: return TEXT("空中"); case EStructureLayer::Seabed: return TEXT("海床"); }
        return TEXT("?");
    }

    FString Compass(double DX, double DZ)
    {
        // 體素 X＝東、Z＝南
        static const TCHAR* const N[] = { TEXT("東"), TEXT("東南"), TEXT("南"), TEXT("西南"), TEXT("西"), TEXT("西北"), TEXT("北"), TEXT("東北") };
        const double Ang = FMath::Atan2(DZ, DX);                     // 0＝東、π/2＝南
        const int32 Idx = ((int32)FMath::RoundToInt(Ang / (PI / 4.0)) + 8) % 8;
        return N[Idx];
    }

    void CmdDefs(const TArray<FString>&, UWorld* World)
    {
        FCtx C = MakeCtx(World); if (!C.Valid()) return;
        const TArray<FStructureDef>& Defs = C.Planner->GetDefs();
        Say(FString::Printf(TEXT("結構定義 %d 種（種子 %d、世界高度 %d、出生點 %d,%d）"), Defs.Num(), C.Planner->GetSeed(), C.Planner->GetWorldHeight(), C.Planner->GetSpawn().X, C.Planner->GetSpawn().Y));
        for (const FStructureDef& D : Defs)
            Say(FString::Printf(TEXT("%s｜%s｜%s｜半徑 %d～%d｜每區域 %d～%d｜間距 %d｜機率 %.0f%%｜模板 %s"),
                *D.Id.ToString(), D.DisplayName, LayerName(D.Layer), D.RadiusMin, D.RadiusMax, D.RegionMin, D.RegionMax, D.SpacingCells, D.UnitProb * 100.f,
                FStructureTemplateRegistry::Find(D.TemplateId) ? TEXT("有") : TEXT("沒有（只規劃、不蓋章）")));
    }

    void CmdHere(const TArray<FString>&, UWorld* World)
    {
        FCtx C = MakeCtx(World); if (!C.Valid()) return;
        const FWorldNoise N(C.Planner->GetSeed(), C.Planner->GetWorldHeight(), C.Planner->GetSpawn());
        const FBiomeDef& B = FBiomeRegistry::QueryAt(N, C.P.X, C.P.Z);
        const float X = (float)C.P.X, Z = (float)C.P.Z;
        Say(FString::Printf(TEXT("位置 (%d, %d, %d)｜群系 %s（%s）｜溫度 %.2f 濕度 %.2f 品種 %.2f"), C.P.X, C.P.Y, C.P.Z, *B.BiomeId.ToString(), B.DisplayName, N.Temperature(X, Z), N.Humidity(X, Z), N.Variant(X, Z)));
        Say(FString::Printf(TEXT("自然地表 Y=%d｜海床 Y=%d｜水深 %d（海平面 Y=%d）｜浮空碎島群範圍 %s｜島 %s（島頂 Y=%d、島底 Y=%d）"),
            N.SurfaceY(C.P.X, C.P.Z), N.SeabedY(C.P.X, C.P.Z), N.WaterDepth(C.P.X, C.P.Z), N.SeaLevelY(),
            N.IsSkyZone(C.P.X, C.P.Z) ? TEXT("是") : TEXT("否"), N.IsIsland(C.P.X, C.P.Z) ? TEXT("有") : TEXT("無"), N.IslandTopY(), N.IslandBottomY(C.P.X, C.P.Z)));
        const FIntPoint R = FStructurePlanner::RegionOf(C.P.X, C.P.Z);
        Say(FString::Printf(TEXT("區域 (%d, %d)｜出生點距離 %.0f 格"), R.X, R.Y, FMath::Sqrt(FMath::Square((double)C.P.X - C.Planner->GetSpawn().X) + FMath::Square((double)C.P.Z - C.Planner->GetSpawn().Y))));
        const TArray<FStructurePlacement> In = C.Planner->PlacementsNear(C.P.X, C.P.Z, 0);
        if (In.IsEmpty()) Say(TEXT("這裡不在任何結構的水平占地內"));
        for (const FStructurePlacement& P : In)
            Say(FString::Printf(TEXT("在結構內：%s（%s），中心 (%d, %d, %d)，半徑 %d"), *P.DefId.ToString(), *P.StructureId.ToString(), P.Center.X, P.Center.Y, P.Center.Z, P.Radius), FColor::Yellow);
    }

    void CmdList(const TArray<FString>& Args, UWorld* World)
    {
        FCtx C = MakeCtx(World); if (!C.Valid()) return;
        const int32 Radius = Args.Num() > 0 ? FMath::Clamp(FCString::Atoi(*Args[0]), 4, 1000) * WorldScale::GrainCurrent : 190 * WorldScale::GrainCurrent;
        TArray<FStructurePlacement> Near = C.Planner->PlacementsNear(C.P.X, C.P.Z, Radius);
        auto DistTo = [&](const FStructurePlacement& P) { return FMath::Sqrt(FMath::Square((double)P.Center.X - C.P.X) + FMath::Square((double)P.Center.Z - C.P.Z)); };
        Near.Sort([&](const FStructurePlacement& A, const FStructurePlacement& B) { return DistTo(A) < DistTo(B); });
        Say(FString::Printf(TEXT("半徑 %d 格內共 %d 座結構（最多列 30）"), Radius, Near.Num()));
        for (int32 i = 0; i < FMath::Min(30, Near.Num()); ++i)
        {
            const FStructurePlacement& P = Near[i];
            FString StateText;
            if (const FStructureStateTable* St = C.VW->GetMapGenerator().GetStructureStates())
                if (FOccupationRegistry::FindRule(P.DefId))
                {
                    const FStructureState S = St->Get(*C.Planner, P);
                    StateText = FString::Printf(TEXT("｜狀態 %s%s"), *S.State.ToString(), S.Occupier.IsNone() ? TEXT("") : *FString::Printf(TEXT("（%s）"), *S.Occupier.ToString()));
                }
            Say(FString::Printf(TEXT("%2d. %s｜距離 %.0f 格 往%s｜中心 (%d, %d, %d)｜半徑 %d%s%s"), i + 1, *P.DefId.ToString(), DistTo(P),
                *Compass((double)P.Center.X - C.P.X, (double)P.Center.Z - C.P.Z), P.Center.X, P.Center.Y, P.Center.Z, P.Radius, P.bForced ? TEXT("｜出生點保證") : TEXT(""), *StateText));
        }
    }

    void CmdGoto(const TArray<FString>& Args, UWorld* World)
    {
        FCtx C = MakeCtx(World); if (!C.Valid()) return;
        if (Args.Num() < 1) { SC_EXIT(VoxelExit, "檔案", "Args_Num_1"); Say(TEXT("用法：Structure.Goto <結構Id> [inside]（Id 見 Structure.Defs，例如 GoblinStronghold）"), FColor::Yellow); return; }
        const FName DefId(*Args[0]);
        const int32 DefIdx = C.Planner->FindDefIndex(DefId);
        if (DefIdx == INDEX_NONE) { SC_EXIT(VoxelExit, "檔案", "DefIdx_INDEX_NONE"); Say(FString::Printf(TEXT("沒有這種結構：%s"), *Args[0]), FColor::Red); return; }
        const bool bInside = Args.Num() > 1 && Args[1].Equals(TEXT("inside"), ESearchCase::IgnoreCase);
        TArray<FStructurePlacement> Near = C.Planner->PlacementsNear(C.P.X, C.P.Z, 750 * WorldScale::GrainCurrent);
        const FStructurePlacement* Best = nullptr; double BestD = DBL_MAX;
        for (const FStructurePlacement& P : Near)
        {
            if (P.DefId != DefId) { SC_EXIT(VoxelExit, "檔案", "P_DefId_DefId"); continue; }
            const double D = FMath::Sqrt(FMath::Square((double)P.Center.X - C.P.X) + FMath::Square((double)P.Center.Z - C.P.Z));
            if (D < BestD) { BestD = D; Best = &P; }
        }
        if (!Best) { SC_EXIT(VoxelExit, "檔案", "Best"); Say(FString::Printf(TEXT("750 單位內沒有 %s"), *Args[0]), FColor::Yellow); return; }

        const FStructureDef& Def = C.Planner->GetDefs()[DefIdx];
        const FWorldNoise N(C.Planner->GetSeed(), C.Planner->GetWorldHeight(), C.Planner->GetSpawn());
        int32 TargetY = Best->Center.Y;
        if (Def.Layer == EStructureLayer::Surface || Def.Layer == EStructureLayer::Sky || Def.Layer == EStructureLayer::Seabed)
        {
            // 站在結構旁邊的空中（地面上方 14 格）：以結構中心 Y 為地面
            TargetY = Best->Center.Y - 14;
        }
        else if (!bInside)
        {
            // 地下結構：傳到地表上方（安全，區塊一定會生成）；自己往下挖
            const int32 SurfY = N.SeabedY(Best->Center.X, Best->Center.Z);
            TargetY = SurfY - 14;
            Say(FString::Printf(TEXT("地下結構：中心在 Y=%d（地表 Y≈%d，往下約 %d 格）；要直接傳進去用 Structure.Goto %s inside"), Best->Center.Y, SurfY, Best->Center.Y - SurfY, *Args[0]), FColor::Yellow);
        }
        const FVector Loc = WorldScale::TileToWorld(Best->Center.X, TargetY, Best->Center.Z, C.Height);
        C.Pawn->SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
        Say(FString::Printf(TEXT("傳送到 %s（%s）：距離原位置 %.0f 格，中心 (%d, %d, %d)，半徑 %d"), *Best->DefId.ToString(), *Best->StructureId.ToString(), BestD, Best->Center.X, Best->Center.Y, Best->Center.Z, Best->Radius), FColor::Green);
    }

    void CmdStats(const TArray<FString>& Args, UWorld* World)
    {
        FCtx C = MakeCtx(World); if (!C.Valid()) return;
        const int32 N = Args.Num() > 0 ? FMath::Clamp(FCString::Atoi(*Args[0]), 0, 8) : 2;
        const FIntPoint R0 = FStructurePlanner::RegionOf(C.P.X, C.P.Z);
        const TArray<FStructureDef>& Defs = C.Planner->GetDefs();
        Say(FString::Printf(TEXT("統計：以區域 (%d, %d) 為中心 %d×%d 個區域（每區域 %d×%d 格）；括號＝合格單元數"), R0.X, R0.Y, 2 * N + 1, 2 * N + 1, FStructurePlanner::RegionSize, FStructurePlanner::RegionSize));
        int32 Warn = 0;
        for (int32 d = 0; d < Defs.Num(); ++d)
        {
            const FStructureDef& D = Defs[d];
            int32 Total = 0, Lo = INT_MAX, Hi = 0;
            FString PerRegion;
            for (int32 rz = -N; rz <= N; ++rz)
            for (int32 rx = -N; rx <= N; ++rx)
            {
                FStructurePlanner::FDiag Diag;
                const int32 Cnt = C.Planner->PlanRegionForDef(d, FIntPoint(R0.X + rx, R0.Y + rz), &Diag).Num();
                Total += Cnt; Lo = FMath::Min(Lo, Cnt); Hi = FMath::Max(Hi, Cnt);
                PerRegion += FString::Printf(TEXT("%d(%d) "), Cnt, Diag.Eligible);
                const bool bOver = Cnt > D.RegionMax;
                const bool bUnder = Diag.Eligible >= D.MinEligibleForMin && Cnt < FMath::Min(D.RegionMin, Diag.Eligible);
                if (bOver || bUnder) { ++Warn; Say(FString::Printf(TEXT("⚠ %s 區域 (%d, %d)：數量 %d 超出 [%d, %d]（合格 %d）"), *D.Id.ToString(), R0.X + rx, R0.Y + rz, Cnt, D.RegionMin, D.RegionMax, Diag.Eligible), FColor::Red); }
            }
            Say(FString::Printf(TEXT("%s：共 %d 座｜每區域 %d～%d（上下限 %d～%d）｜%s"), *D.Id.ToString(), Total, Lo, Hi, D.RegionMin, D.RegionMax, *PerRegion));
        }
        Say(Warn == 0 ? TEXT("沒有任何超出上下限的區域") : *FString::Printf(TEXT("共 %d 個區域超出上下限，請回報種子與區域座標"), Warn), Warn == 0 ? FColor::Green : FColor::Red);
    }

    void CmdState(const TArray<FString>& Args, UWorld* World)
    {
        FCtx C = MakeCtx(World); if (!C.Valid()) return;
        FStructureStateTable* St = C.VW->GetMapGenerator().GetStructureStates();
        if (!St || Args.Num() < 2) { SC_EXIT(VoxelExit, "檔案", "St_Args_Num_2"); Say(TEXT("用法：Structure.State <結構Id> <Free|Occupied|Liberated> [占領者Id]（結構Id 見 Structure.List 的 Id，例如 CityState_3_-1）"), FColor::Yellow); return; }
        // 結構 Id 在 List 沒印出來，這裡從附近找：接受完整 Id 或「最近的一座該種結構」
        const FName Wanted(*Args[0]);
        const FStructurePlacement* Found = nullptr;
        TArray<FStructurePlacement> Near = C.Planner->PlacementsNear(C.P.X, C.P.Z, 750 * WorldScale::GrainCurrent);
        double BestD = DBL_MAX;
        for (const FStructurePlacement& P : Near)
        {
            const double D = FMath::Sqrt(FMath::Square((double)P.Center.X - C.P.X) + FMath::Square((double)P.Center.Z - C.P.Z));
            if ((P.StructureId == Wanted || P.DefId == Wanted) && D < BestD) { BestD = D; Found = &P; }
        }
        if (!Found) { SC_EXIT(VoxelExit, "檔案", "Found"); Say(FString::Printf(TEXT("750 單位內找不到 %s"), *Args[0]), FColor::Red); return; }
        FStructureState S; S.State = FName(*Args[1]);
        if (Args.Num() > 2) S.Occupier = FName(*Args[2]);
        St->Set(Found->StructureId, S);
        Say(FString::Printf(TEXT("%s 設為 %s%s，已存檔（%d 筆覆寫）。已生成的區塊不會重蓋外觀"), *Found->StructureId.ToString(), *S.State.ToString(), S.Occupier.IsNone() ? TEXT("") : *FString::Printf(TEXT("（%s）"), *S.Occupier.ToString()), St->NumOverrides()), FColor::Green);
    }

    void CmdOccupation(const TArray<FString>&, UWorld* World)
    {
        FCtx C = MakeCtx(World); if (!C.Valid()) return;
        const FStructureStateTable* St = C.VW->GetMapGenerator().GetStructureStates();
        if (!St) { SC_EXIT(VoxelExit, "檔案", "St"); Say(TEXT("沒有結構狀態表"), FColor::Red); return; }
        int32 Count = 0;
        for (const FStructurePlacement& P : C.Planner->PlacementsNear(C.P.X, C.P.Z, 750 * WorldScale::GrainCurrent))
        {
            const FOccupationRule* Rule = FOccupationRegistry::FindRule(P.DefId);
            if (!Rule) { SC_EXIT(VoxelExit, "檔案", "Rule"); continue; }
            const FStructureState S = St->Get(*C.Planner, P);
            const double D = FMath::Sqrt(FMath::Square((double)P.Center.X - C.P.X) + FMath::Square((double)P.Center.Z - C.P.Z));
            FString Squad;
            if (const FOccupierDef* Occ = FOccupationRegistry::FindOccupier(*Rule, S.Occupier)) Squad = FString::Printf(TEXT("｜占領者 %s｜編隊 %s"), Occ->DisplayName, *Occ->SquadId.ToString());
            Say(FString::Printf(TEXT("%s｜%s｜距離 %.0f 格｜%s%s%s"), *P.StructureId.ToString(), *P.DefId.ToString(), D, *S.State.ToString(), *Squad, P.bForced ? TEXT("｜出生點保證") : TEXT("")),
                S.State == StructureStateId::Occupied() ? FColor::Orange : FColor::Cyan);
            ++Count;
        }
        Say(FString::Printf(TEXT("750 單位內有占領規則的結構共 %d 座"), Count));
    }

    FAutoConsoleCommandWithWorldAndArgs GState(TEXT("Structure.State"), TEXT("Structure.State <結構Id> <Free|Occupied|Liberated> [占領者Id]：設定占領狀態並存檔"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CmdState));
    FAutoConsoleCommandWithWorldAndArgs GOcc(TEXT("Structure.Occupation"), TEXT("列出附近有占領規則的結構的狀態"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CmdOccupation));
    FAutoConsoleCommandWithWorldAndArgs GDefs(TEXT("Structure.Defs"), TEXT("列出所有結構定義"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CmdDefs));
    FAutoConsoleCommandWithWorldAndArgs GHere(TEXT("Structure.Here"), TEXT("目前位置的群系、水深、島嶼、涵蓋這裡的結構"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CmdHere));
    FAutoConsoleCommandWithWorldAndArgs GList(TEXT("Structure.List"), TEXT("Structure.List [半徑（遊戲單位）=190]：列出附近的結構"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CmdList));
    FAutoConsoleCommandWithWorldAndArgs GGoto(TEXT("Structure.Goto"), TEXT("Structure.Goto <結構Id> [inside]：傳送到最近的某種結構"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CmdGoto));
    FAutoConsoleCommandWithWorldAndArgs GStats(TEXT("Structure.Stats"), TEXT("Structure.Stats [區域半徑=2]：統計周圍區域的結構數量並檢查上下限"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CmdStats));
}
