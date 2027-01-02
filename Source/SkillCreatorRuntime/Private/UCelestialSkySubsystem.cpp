#include "UCelestialSkySubsystem.h"
#include "DiagLog.h"
#include "UCelestialSubsystem.h"
#include "UCelestialTextureRegistry.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogCelestialSky, Log, All);

bool UCelestialSkySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    const UWorld* W = Cast<UWorld>(Outer);
    return W && W->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UCelestialSkySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Collection.InitializeDependency<UCelestialSubsystem>();
    Super::Initialize(Collection);
}

void UCelestialSkySubsystem::Deinitialize()
{
    if (AActor* H = Holder.Get()) H->Destroy();
    Holder.Reset();
    Suns.Reset();
    MoonDisk = FQuad(); MoonOrn = FQuad();
    for (int32 i = 0; i < 3; ++i) { ConProj[i] = FQuad(); ConStars[i] = FQuad(); }
    Super::Deinitialize();
}

// 方位角（度）：北 0、東 90、南 180、西 270；仰角（度）。軸向對應：UE 的 +X＝東、+Y＝北、+Z＝上（南北若反了，只要改這一處）
FVector UCelestialSkySubsystem::DirOf(float AzimuthDeg, float ElevDeg) const
{
    const float Az = FMath::DegreesToRadians(AzimuthDeg), El = FMath::DegreesToRadians(ElevDeg);
    return FVector(FMath::Sin(Az) * FMath::Cos(El), FMath::Cos(Az) * FMath::Cos(El), FMath::Sin(El));
}

UCelestialSkySubsystem::FQuad UCelestialSkySubsystem::MakeQuad(const TCHAR* Name, int32 SortPriority)
{
    FQuad Q;
    AActor* H = Holder.Get();
    UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    UMaterialInterface* Mat = Reg ? Reg->BillboardMaterial.LoadSynchronous() : nullptr;
    if (!H || !Plane || !Mat)
    {
        UE_LOG(LogCelestialSky, Warning, TEXT("[CelestialSky] 建面片失敗 %s：holder=%d plane=%d material=%d"), Name, H != nullptr, Plane != nullptr, Mat != nullptr);
        SC_EXIT(RuntimeExit, "UCelestialSkySubsystem::MakeQuad", "H_Plane_Mat");
        return Q;
    }
    UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(H, Name);
    C->SetStaticMesh(Plane);
    C->SetMobility(EComponentMobility::Movable);
    C->SetupAttachment(H->GetRootComponent());
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetCastShadow(false);
    C->bAffectDynamicIndirectLighting = false;
    C->bReceivesDecals = false;
    C->SetCanEverAffectNavigation(false);
    C->TranslucencySortPriority = SortPriority;
    C->RegisterComponent();
    Q.Mid = UMaterialInstanceDynamic::Create(Mat, C);
    C->SetMaterial(0, Q.Mid);
    C->SetVisibility(false);
    Q.Comp = C;
    return Q;
}

void UCelestialSkySubsystem::Hide(FQuad& Q)
{
    if (Q.Comp && Q.bVisible) { Q.Comp->SetVisibility(false); Q.bVisible = false; }
}

void UCelestialSkySubsystem::Place(FQuad& Q, const FVector& Center, float AzimuthDeg, float ElevDeg, float AngleDeg, float SquareScale, FName TexId, float Opacity, const FLinearColor& Tint)
{
    if (!Q.Comp || !Q.Mid) { SC_EXIT(RuntimeExit, "UCelestialSkySubsystem::Place", "Q_Comp_Q_Mid"); return; }
    if (Q.TexId != TexId)
    {
        UTexture2D* Tex = Reg ? Reg->Resolve(TexId) : nullptr;
        if (!Tex)
        {
            UE_LOG(LogCelestialSky, Warning, TEXT("[CelestialSky] 登記表查不到貼圖 %s"), *TexId.ToString());
            Q.TexId = TexId;           // 記住，避免每幀重查與重複警告
            Q.Mid->SetTextureParameterValue(TEXT("Tex"), nullptr);
            Hide(Q);
            SC_EXIT(RuntimeExit, "UCelestialSkySubsystem::Place", "Tex");
            return;
        }
        Q.Mid->SetTextureParameterValue(TEXT("Tex"), Tex);
        UE_LOG(LogCelestialSky, Log, TEXT("[CelestialSky] %s 換貼圖 %s → %s"), *Q.Comp->GetName(), *Q.TexId.ToString(), *TexId.ToString());
        Q.TexId = TexId;
    }
    else if (!Reg || !Reg->Textures.Contains(TexId))
    {
        Hide(Q);
        SC_EXIT(RuntimeExit, "UCelestialSkySubsystem::Place", "Reg_Reg_Textures_Contains_TexId");
        return;
    }
    const FVector Dir = DirOf(AzimuthDeg, ElevDeg);
    FVector ZAxis = -Dir;                                           // 面片的 +Z 面朝向相機
    FVector XAxis = FVector::CrossProduct(FVector::UpVector, ZAxis);
    XAxis = XAxis.SizeSquared() < 1e-4 ? FVector::ForwardVector : XAxis.GetSafeNormal();
    const FRotator Rot = FRotationMatrix::MakeFromZX(ZAxis, XAxis).Rotator();
    const double Side = 2.0 * SkyRadiusCm * FMath::Tan(FMath::DegreesToRadians(AngleDeg) * 0.5) * SquareScale;   // 面片邊長 cm
    Q.Comp->SetWorldLocationAndRotation(Center + Dir * SkyRadiusCm, Rot);
    Q.Comp->SetWorldScale3D(FVector(Side / 100.0));                 // 引擎 Plane 邊長 100 cm
    Q.Mid->SetScalarParameterValue(TEXT("Opacity"), Opacity);
    Q.Mid->SetVectorParameterValue(TEXT("Tint"), Tint);
    if (!Q.bVisible) { Q.Comp->SetVisibility(true); Q.bVisible = true; }
}

void UCelestialSkySubsystem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    UWorld* W = GetWorld();
    UCelestialSubsystem* Cel = W ? W->GetSubsystem<UCelestialSubsystem>() : nullptr;
    APlayerController* PC = W ? UGameplayStatics::GetPlayerController(W, 0) : nullptr;
    if (!Cel || !PC || !PC->PlayerCameraManager) { SC_EXIT(RuntimeExit, "UCelestialSkySubsystem::Tick", "Cel_PC_PC_PlayerCameraManager"); return; }

    if (!bReady)
    {
        if (bInitTried) { SC_EXIT(RuntimeExit, "UCelestialSkySubsystem::Tick", "bInitTried"); return; }
        bInitTried = true;
        Reg = UCelestialTextureRegistry::Get();
        UE_LOG(LogCelestialSky, Log, TEXT("[CelestialSky] 初始化：登記表=%s 貼圖 %d 張 材質=%s"),
            Reg ? TEXT("有") : TEXT("沒有（先跑 make_celestial_registry.py）"), Reg ? Reg->Textures.Num() : 0, (Reg && !Reg->BillboardMaterial.IsNull()) ? TEXT("有") : TEXT("沒有"));
        if (!Reg || Reg->BillboardMaterial.IsNull()) { SC_EXIT(RuntimeExit, "UCelestialSkySubsystem::Tick", "Reg_Reg_BillboardMaterial_IsNull"); return; }
        FActorSpawnParameters P; P.ObjectFlags |= RF_Transient;
        AActor* H = W->SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator, P);
        if (!H) { SC_EXIT(RuntimeExit, "UCelestialSkySubsystem::Tick", "H"); return; }
        USceneComponent* Root = NewObject<USceneComponent>(H, TEXT("Root"));
        H->SetRootComponent(Root); Root->RegisterComponent();
        Holder = H;
        const Celestial::FTable& T = Cel->GetTable();
        for (size_t i = 0; i < T.Suns.size(); ++i) Suns.Add(MakeQuad(*FString::Printf(TEXT("Sun%d"), int32(i)), 10));
        MoonDisk = MakeQuad(TEXT("MoonDisk"), 20);
        MoonOrn  = MakeQuad(TEXT("MoonOrn"), 21);
        for (int32 i = 0; i < 3; ++i)
        {
            ConProj[i]  = MakeQuad(*FString::Printf(TEXT("ConProj%d"), i), 0);
            ConStars[i] = MakeQuad(*FString::Printf(TEXT("ConStars%d"), i), 1);
        }
        bReady = true;
        UE_LOG(LogCelestialSky, Log, TEXT("[CelestialSky] 面片建立完成：太陽 %d、月 2、星座 6；天球半徑 %.0f cm"), Suns.Num(), SkyRadiusCm);
    }
    if (!bReady) { SC_EXIT(RuntimeExit, "UCelestialSkySubsystem::Tick", "bReady"); return; }

    const Celestial::FTable& T = Cel->GetTable();
    const Celestial::FSample& S = Cel->GetCurrent();
    const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();

    // 太陽：天上的才畫
    int32 VisSuns = 0;
    for (FQuad& Q : Suns) Hide(Q);
    for (const Celestial::FSunState& St : S.Suns)
    {
        if (!St.bUp || St.DefIdx < 0 || St.DefIdx >= Suns.Num()) { SC_EXIT(RuntimeExit, "UCelestialSkySubsystem::Tick", "St_bUp_St_DefIdx_0_St_DefIdx_Suns_Num"); continue; }
        FString Id = UTF8_TO_TCHAR(T.Suns[size_t(St.DefIdx)].Id.c_str());
        Id.RemoveFromStart(TEXT("sun_"));
        Place(Suns[St.DefIdx], Cam, St.AzimuthDeg, St.Elevation01 * 80.f, SunAngleDeg, 1.f, FName(*(TEXT("Sun.") + Id)), 1.f, FLinearColor::White);
        ++VisSuns;
    }

    // 月亮：月盤（依月相換圖）＋外飾（新月關閉、殘月降強度）
    const Celestial::FMoonState& M = S.Moon;
    const int32 PhaseIdx = M.PhaseIdx & 7;
    bool bMoonShown = false;
    if (M.bUp && PhaseIdx != 0)
    {
        FString PhaseId = UTF8_TO_TCHAR(Celestial::PhaseId(PhaseIdx));
        FName DiskTex(*(TEXT("Moon.") + PhaseId));
        if (S.bDemonNight && (PhaseIdx == 1 || PhaseIdx == 7)) DiskTex = FName(TEXT("Moon.DarkSample"));   // 魔神夜：暗色樣本
        const FLinearColor MoonTint = FLinearColor::LerpUsingHSV(FLinearColor::White, FLinearColor(M.Color.R, M.Color.G, M.Color.B), 0.35f);
        const float DiskScale = 1.f / 0.9f;                                   // 月盤可見直徑＝512 畫布的 90%
        Place(MoonDisk, Cam, M.AzimuthDeg, M.Elevation01 * 80.f, MoonAngleDeg, DiskScale, DiskTex, 1.f, MoonTint);
        const float OrnOpacity = (PhaseIdx == 1 || PhaseIdx == 7) ? 0.5f : 1.f;
        Place(MoonOrn, Cam, M.AzimuthDeg, M.Elevation01 * 80.f, MoonAngleDeg, DiskScale / MoonInOrnament, FName(TEXT("Moon.Ornaments")), OrnOpacity, FLinearColor::White);
        bMoonShown = true;
    }
    else { Hide(MoonDisk); Hide(MoonOrn); }

    // 星座：主星座＋兩側伴星座（較暗）；投影層與星點層疊放；隨夜晚進度從東向西橫越
    const int32 Gods[3] = { S.MainGod, S.CompanionPrev, S.CompanionNext };
    const float AzOff[3] = { 0.f, -32.f, 32.f };
    int32 VisCons = 0;
    for (int32 i = 0; i < 3; ++i)
    {
        const int32 G = Gods[i];
        if (G < 0 || G >= int32(T.Gods.size()) || S.StarVisibility <= 0.01f) { SC_EXIT(RuntimeExit, "UCelestialSkySubsystem::Tick", "G_0_G_int32_T_Gods_size_S_StarVisibility_0_01f"); Hide(ConProj[i]); Hide(ConStars[i]); continue; }
        const FString Id = UTF8_TO_TCHAR(T.Gods[size_t(G)].Id.c_str());
        const float P01 = FMath::Clamp(S.NightProgress01, 0.f, 1.f);
        const float Az = 90.f + 180.f * P01 + AzOff[i];
        const float El = 20.f + 50.f * FMath::Sin(PI * P01) - (i ? 6.f : 0.f);
        const float Op = S.StarVisibility * (i ? 0.5f : 1.f);
        Place(ConProj[i],  Cam, Az, El, ConAngleDeg, 1.f, FName(*(TEXT("Con.") + Id + TEXT(".Projection"))), Op, FLinearColor::White);
        Place(ConStars[i], Cam, Az, El, ConAngleDeg, 1.f, FName(*(TEXT("Con.") + Id + TEXT(".Stars"))),      Op, FLinearColor::White);
        ++VisCons;
    }

    LogTimer += DeltaTime;
    if (LogTimer >= 3.f)
    {
        LogTimer = 0.f;
        UE_LOG(LogCelestialSky, Log, TEXT("[CelestialSky] 太陽 %d 顆、月 %s 相 %d 仰 %.2f 方位 %.0f、星座 %d 組；夜=%d 星空可見度 %.2f 進度 %.2f 魔神夜=%d 垂象=%d；相機 (%.0f,%.0f,%.0f) 登記表貼圖 %d"),
            VisSuns, bMoonShown ? TEXT("顯示") : TEXT("隱藏"), PhaseIdx, M.Elevation01, M.AzimuthDeg, VisCons,
            S.bNight ? 1 : 0, S.StarVisibility, S.NightProgress01, S.bDemonNight ? 1 : 0, S.bFullMoonNight ? 1 : 0, Cam.X, Cam.Y, Cam.Z, Reg ? Reg->Textures.Num() : 0);
    }
}
