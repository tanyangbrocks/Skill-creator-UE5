// Log 管理器的狀態快照提供者（docs/plan-log管理器.md 3.5）：每 10 秒與每次傾印時記一行「現在世界是什麼狀態」
#include "DiagLog.h"
#include "ASkillCreatorCharacter.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

namespace
{
    FString PlayerSnapshot()
    {
        if (!GEngine) { SC_EXIT(RuntimeExit, "檔案", "GEngine"); return TEXT("（沒有 GEngine）"); }
        UWorld* World = nullptr;
        for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
            if (Ctx.World() && (Ctx.WorldType == EWorldType::Game || Ctx.WorldType == EWorldType::PIE)) { SC_EXIT(RuntimeExit, "檔案", "Ctx_World_Ctx_WorldType_EWorldType_Game_Ctx_WorldType_EW"); World = Ctx.World(); break; }
        if (!World) { SC_EXIT(RuntimeExit, "檔案", "World"); return TEXT("（沒有遊戲世界：選單或載入中）"); }
        APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
        APawn* Pawn = PC ? PC->GetPawn() : nullptr;
        FString S = FString::Printf(TEXT("世界=%s 秒=%.1f 暫停=%d 控制器=%d 玩家=%d"), *World->GetMapName(), World->GetTimeSeconds(), World->IsPaused() ? 1 : 0, PC ? 1 : 0, Pawn ? 1 : 0);
        if (PC)
            S += FString::Printf(TEXT(" 顯示游標=%d 算繪=%d"), PC->bShowMouseCursor ? 1 : 0,
                (World->GetGameViewport() && World->GetGameViewport()->bDisableWorldRendering) ? 0 : 1);
        if (Pawn)
        {
            const FVector L = Pawn->GetActorLocation(), V = Pawn->GetVelocity();
            S += FString::Printf(TEXT(" 位置=(%.0f,%.0f,%.0f) 速度=%.0f"), L.X, L.Y, L.Z, V.Size());
            if (const ACharacter* Ch = Cast<ACharacter>(Pawn))
                if (const UCharacterMovementComponent* M = Ch->GetCharacterMovement())
                    S += FString::Printf(TEXT(" 移動模式=%d 落地=%d"), (int32)M->MovementMode.GetValue(), M->IsMovingOnGround() ? 1 : 0);
            if (const ASkillCreatorCharacter* P = Cast<ASkillCreatorCharacter>(Pawn))
                S += FString::Printf(TEXT(" 生命=%.0f/%.0f"), P->GetHp(), P->GetMaxHp());
        }
        return S;
    }

    FString FrameSnapshot()
    {
        const double Dt = FApp::GetDeltaTime();
        return FString::Printf(TEXT("幀=%llu 幀時間=%.1fms 記憶體=%.0fMB"), (uint64)GFrameCounter, Dt * 1000.0,
            (double)FPlatformMemory::GetStats().UsedPhysical / (1024.0 * 1024.0));
    }

    struct FRegisterDiagSnapshots
    {
        FRegisterDiagSnapshots()
        {
            SCDiag::RegisterSnapshot(TEXT("玩家"), []() { return PlayerSnapshot(); });
            SCDiag::RegisterSnapshot(TEXT("效能"), []() { return FrameSnapshot(); });
        }
    };
    FRegisterDiagSnapshots GRegisterDiagSnapshots;
}
