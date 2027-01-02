#include "UWeatherSubsystem.h"
#include "DiagLog.h"
#include "UGameClockSubsystem.h"
#include "UCombatantRegistrySubsystem.h"
#include "UPhenomenonSubsystem.h"
#include "USpecialStatusComponent.h"
#include "AbnormalStatusEffects.h"
#include "ICombatant.h"
#include "IElementalTarget.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "WorldNoise.h"
#include "BiomeRegistry.h"
#include "MaterialRegistry.h"
#include "WorldScale.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"

DEFINE_LOG_CATEGORY_STATIC(LogWeather, Log, All);

namespace
{
    // 群系的平時空氣品質指數（資料；瘴氣、火山灰地區偏高）。沒列的＝25
    float AqiBaseOfBiome(const FName& Biome)
    {
        static const TMap<FName, float> T = { { FName("Swamp"), 60.f }, { FName("AshHighland"), 80.f } };
        const float* V = T.Find(Biome);
        return V ? *V : 25.f;
    }
    FString Utf(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
}

bool UWeatherSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    const UWorld* W = Cast<UWorld>(Outer);
    return W && W->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

AVoxelWorldActor* UWeatherSubsystem::Voxel()
{
    if (!VoxelCache.IsValid()) VoxelCache = AVoxelWorldActor::FindInWorld(GetWorld());
    return VoxelCache.Get();
}

int64 UWeatherSubsystem::NowTicks() const
{
    const UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
    const UGameClockSubsystem* Clock = GI ? GI->GetSubsystem<UGameClockSubsystem>() : nullptr;
    return Clock ? Clock->TotalTicks : 0;
}

bool UWeatherSubsystem::GetPlayerTile(FIntVector& Out, ICombatant** OutC) const
{
    UWorld* W = GetWorld();
    APawn* P = W ? UGameplayStatics::GetPlayerPawn(W, 0) : nullptr;
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    ICombatant* C = (Reg && P) ? Reg->FindByActor(P) : nullptr;
    if (!C) { SC_DECISION_CHANGE(FlowExit, "UWeatherSubsystem::GetPlayerTile", false, "C", TEXT("")); return false; }
    const FGridPos G = C->GetPosition();
    Out = FIntVector(G.X, G.Y, G.Z);
    if (OutC) *OutC = C;
    return true;
}

Weather::FClimate UWeatherSubsystem::ClimateOfCell(int32 CX, int32 CZ)
{
    if (const Weather::FClimate* C = ClimateCache.Find(FIntPoint(CX, CZ))) { SC_DECISION_CHANGE(FlowExit, "UWeatherSubsystem::ClimateOfCell", false, "const_Weather_FClimate_C_ClimateCache_Find_FIntPoint_CX_", TEXT("")); return *C; }
    Weather::FClimate Out;
    if (AVoxelWorldActor* V = Voxel())
    {
        FBiomeRegistry::Initialize();
        const FWorldNoise Noise(V->WorldSeed, V->WorldHeight);
        const float Region = WorldScale::Units(RegionUnits);
        const int32 WX = FMath::RoundToInt((float(CX) + 0.5f) * Region), WZ = FMath::RoundToInt((float(CZ) + 0.5f) * Region);
        Out.Temp = Noise.Temperature(float(WX), float(WZ));
        Out.Humid = Noise.Humidity(float(WX), float(WZ));
        const FBiomeDef& B = FBiomeRegistry::QueryAt(Noise, WX, WZ);
        Out.BiomeId = std::string(TCHAR_TO_UTF8(*B.BiomeId.ToString()));
        Out.AqiBase = AqiBaseOfBiome(B.BiomeId);
    }
    ClimateCache.Add(FIntPoint(CX, CZ), Out);
    return Out;
}

Weather::FSample UWeatherSubsystem::CellSample(int32 CX, int32 CZ, int64 Ticks, double WX, double WZ)
{
    int Force = -1; float FI = 1.f;
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    for (const FOverride& O : Overrides)
        if (O.DefIdx >= 0 && Now < O.ExpireTime && FVector2D::DistSquared(O.Center, FVector2D(WX, WZ)) <= double(O.Radius) * double(O.Radius)) { SC_EXIT(FlowExit, "UWeatherSubsystem::CellSample", "O_DefIdx_0_Now_O_ExpireTime_FVector2D_DistSquared_O_Cent"); Force = O.DefIdx; FI = O.Intensity; break; }
    const AVoxelWorldActor* V = Voxel();
    const uint64 Seed = V ? uint64(uint32(V->WorldSeed)) * 0x9E3779B1ull + 77ull : 77ull;
    return Weather::Query(Table, Seed, CX, CZ, Ticks, ClimateOfCell(CX, CZ), Force, FI);
}

Weather::FSample UWeatherSubsystem::SampleAt(double TileX, double TileZ) const
{
    UWeatherSubsystem* Self = const_cast<UWeatherSubsystem*>(this);   // 快取氣候用，邏輯上不改變狀態
    const double R = double(WorldScale::Units(RegionUnits));
    const int32 CX = int32(FMath::FloorToDouble(TileX / R)), CZ = int32(FMath::FloorToDouble(TileZ / R));
    const double FX = TileX / R - double(CX), FZ = TileZ / R - double(CZ);
    const double Fade = double(FadeUnits) / double(RegionUnits);
    const int64 Ticks = NowTicks();
    auto Weight = [Fade](double F, int32& Step) -> float   // 回傳鄰格權重（0～0.5）；Step＝鄰格方向
    {
        if (F < Fade) { SC_EXIT(FlowExit, "UWeatherSubsystem::SampleAt", "F_Fade"); Step = -1; return float(0.5 * (1.0 - F / Fade)); }
        if (F > 1.0 - Fade) { SC_EXIT(FlowExit, "UWeatherSubsystem::SampleAt", "F_1_0_Fade"); Step = +1; return float(0.5 * (1.0 - (1.0 - F) / Fade)); }
        Step = 0; return 0.f;
    };
    int32 SX = 0, SZ = 0; const float WXn = Weight(FX, SX), WZn = Weight(FZ, SZ);
    auto Row = [&](int32 CZrow) -> Weather::FSample
    {
        const Weather::FSample A = Self->CellSample(CX, CZrow, Ticks, TileX, TileZ);
        if (SX == 0) { SC_DECISION_CHANGE(FlowExit, "UWeatherSubsystem::SampleAt", false, "SX_0", TEXT("")); return A; }
        return Weather::Blend(A, Self->CellSample(CX + SX, CZrow, Ticks, TileX, TileZ), WXn);
    };
    const Weather::FSample Own = Row(CZ);
    if (SZ == 0) { SC_DECISION_CHANGE(FlowExit, "UWeatherSubsystem::SampleAt", false, "SZ_0", TEXT("")); return Own; }
    return Weather::Blend(Own, Row(CZ + SZ), WZn);
}

void UWeatherSubsystem::AddOverride(FVector2D CenterTile, float RadiusTiles, FName WeatherId, float Seconds, float Intensity)
{
    FOverride O; O.Center = CenterTile; O.Radius = RadiusTiles; O.Intensity = Intensity;
    // 空 Id＝強制晴天（用「晴天」這個天氣當覆寫內容）
    O.DefIdx = Table.Find(WeatherId.IsNone() ? std::string("clear") : std::string(TCHAR_TO_UTF8(*WeatherId.ToString())));
    if (O.DefIdx < 0) { SC_EXIT(FlowExit, "UWeatherSubsystem::AddOverride", "O_DefIdx_0"); UE_LOG(LogWeather, Warning, TEXT("[Weather] 找不到天氣 Id：%s"), *WeatherId.ToString()); return; }
    O.ExpireTime = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0) + double(Seconds);
    Overrides.Add(O);
}

FString UWeatherSubsystem::GetDominantName() const
{
    const Weather::FWeatherDef* D = GetDominantDef();
    return D ? Utf(D->Name) : FString(TEXT("—"));
}

FVector2D UWeatherSubsystem::GetWindVector() const
{
    // 風向＝風吹來的方向（度，0＝北）；吹往的方向相反。以 X＝東、Y＝南為畫面座標：北風往南吹＝(0,+1)
    const float A = FMath::DegreesToRadians(Current.WindDirDeg);
    return FVector2D(-FMath::Sin(A), FMath::Cos(A));
}

FString UWeatherSubsystem::GetForecastLine1() const
{
    const Weather::FSample& S = Current;
    return FString::Printf(TEXT("%s　%.0f°C　%s風 %.1f m/s　濕度 %d%%"), *GetDominantName(), S.TemperatureC, UTF8_TO_TCHAR(Weather::WindDirLabel(S.WindDirDeg)), S.WindSpeed, FMath::RoundToInt(S.Humidity * 100.f));
}

FString UWeatherSubsystem::GetForecastLine2() const
{
    const Weather::FSample& S = Current;
    return FString::Printf(TEXT("UV %.0f（%s）　空氣 %.0f（%s）　降雨機率 %d%%"), S.UvIndex, UTF8_TO_TCHAR(Weather::UvLabel(S.UvIndex)), S.Aqi, UTF8_TO_TCHAR(Weather::AqiLabel(S.Aqi)), FMath::RoundToInt(S.RainChancePct));
}

FString UWeatherSubsystem::GetForecastText() const { return GetForecastLine1() + TEXT("\n") + GetForecastLine2(); }

void UWeatherSubsystem::Tick(float Dt)
{
    Super::Tick(Dt);
    FIntVector PT;
    if (!GetPlayerTile(PT)) { SC_DECISION_CHANGE(FlowExit, "UWeatherSubsystem::Tick", false, "GetPlayerTile_PT", TEXT("")); return; }
    RefreshTimer -= Dt;
    if (RefreshTimer <= 0.f)
    {
        RefreshTimer = 0.25f;
        const double Now = GetWorld()->GetTimeSeconds();
        Overrides.RemoveAll([Now](const FOverride& O) { return Now >= O.ExpireTime; });
        Current = SampleAt(double(PT.X), double(PT.Z));
        const Weather::FWeatherDef* D = GetDominantDef();
        const FName NewId = D ? FName(UTF8_TO_TCHAR(D->Id.c_str())) : NAME_None;
        if (NewId != CurrentId) { const FName Old = CurrentId; CurrentId = NewId; OnWeatherChanged.Broadcast(NewId, Old); }
        if (AVoxelWorldActor* V0 = Voxel()) if (FTileWorld3D* TW0 = V0->GetTileWorld()) bPlayerExposed = TW0->IsSkyExposed(PT.X, FMath::Max(0, PT.Y - WorldScale::PlayerH), PT.Z);
        // 下雨滅火：暴露在天空下的火，每秒熄滅機率（CA 端讀這個值）
        if (AVoxelWorldActor* V = Voxel())
            if (FTileWorld3D* TW = V->GetTileWorld())
            {
                float Rate = 0.f;
                if (Current.EventIdx >= 0)
                    for (const Weather::FEffect& E : Table.Defs[size_t(Current.EventIdx)].Effects)
                        if (E.Kind == "extinguish_fire") Rate = E.A * Current.EventIntensity;
                TW->RainExtinguishPerSecond = Rate;
            }
    }
    RunEffects(Dt, PT);
}

void UWeatherSubsystem::RunEffects(float Dt, const FIntVector& PT)
{
    const Weather::FWeatherDef* Ev = (Current.EventIdx >= 0 && Current.EventIntensity >= 0.15f) ? &Table.Defs[size_t(Current.EventIdx)] : nullptr;
    bool bPuddleEffect = false;
    if (Ev)
    {
        for (const Weather::FEffect& E : Ev->Effects)
        {
            if (E.Kind == "apply_status") ApplyStatusEffect(E, *Ev, PT);
            else if (E.Kind == "snow_layer") TickSnow(Dt, E, PT);
            else if (E.Kind == "puddle") { bPuddleEffect = true; TickPuddles(Dt, &E, PT); }
            else if (E.Kind == "lightning") TickLightning(Dt, E, PT);
        }
    }
    if (!bPuddleEffect) TickPuddles(Dt, nullptr, PT);   // 雨停：積水開始蒸發
}

void UWeatherSubsystem::ApplyStatusEffect(const Weather::FEffect& E, const Weather::FWeatherDef& Def, const FIntVector& PT)
{
    // 每個（天氣，效果）各自的間隔（B 秒）；強度太低（淡入初期）不施加
    const double Now = GetWorld()->GetTimeSeconds();
    const FString Key = Utf(Def.Id) + TEXT(":") + Utf(E.Id);
    double& Last = StatusLast.FindOrAdd(Key);
    if (Now - Last < double(FMath::Max(0.5f, E.B))) { SC_DECISION_CHANGE(FlowExit, "UWeatherSubsystem::ApplyStatusEffect", false, "Now_Last_double_FMath_Max_0_5f_E_B", TEXT("")); return; }
    if (Current.EventIntensity < 0.3f) { SC_DECISION_CHANGE(FlowExit, "UWeatherSubsystem::ApplyStatusEffect", false, "Current_EventIntensity_0_3f", TEXT("")); return; }
    Last = Now;
    UWorld* W = GetWorld();
    UCombatantRegistrySubsystem* Reg = W->GetSubsystem<UCombatantRegistrySubsystem>();
    AVoxelWorldActor* V = Voxel();
    FTileWorld3D* TW = V ? V->GetTileWorld() : nullptr;
    if (!Reg) { SC_DECISION_CHANGE(FlowExit, "UWeatherSubsystem::ApplyStatusEffect", false, "Reg", TEXT("")); return; }
    const float R = WorldScale::Units(SimRadiusUnits);
    for (ICombatant* C : Reg->GetAllAlive())   // 玩家、敵人、NPC 一視同仁（天氣影響所有暴露在外的實體）
    {
        if (!C || !C->IsAlive()) { SC_EXIT(FlowExit, "UWeatherSubsystem::ApplyStatusEffect", "C_C_IsAlive"); continue; }
        const FGridPos G = C->GetPosition();
        if (FVector2D::DistSquared(FVector2D(G.X, G.Z), FVector2D(PT.X, PT.Z)) > R * R) { SC_EXIT(FlowExit, "UWeatherSubsystem::ApplyStatusEffect", "FVector2D_DistSquared_FVector2D_G_X_G_Z_FVector2D_PT_X_P"); continue; }
        if (Def.bNeedsSkyExposure && TW && !TW->IsSkyExposed(G.X, FMath::Max(0, G.Y - WorldScale::PlayerH), G.Z)) { SC_EXIT(FlowExit, "UWeatherSubsystem::ApplyStatusEffect", "Def_bNeedsSkyExposure_TW_TW_IsSkyExposed_G_X_FMath_Max_0"); continue; }
        USpecialStatusComponent* SS = C->GetSpecialStatusComp();
        if (!SS) { SC_EXIT(FlowExit, "UWeatherSubsystem::ApplyStatusEffect", "SS"); continue; }
        TUniquePtr<FAbnormalStatusEffect> St;
        if (E.Id == "Wet")            St = MakeUnique<FWetStatus>(E.A);
        else if (E.Id == "Frostbite") St = MakeUnique<FFrostbiteStatus>(3.f);
        else if (E.Id == "Dust")      St = MakeUnique<FDustStatus>(E.A);
        if (St) SS->ApplyStatus(MoveTemp(St), C->AsElementalTarget());
    }
}

void UWeatherSubsystem::TickSnow(float Dt, const Weather::FEffect& E, const FIntVector& PT)
{
    AVoxelWorldActor* V = Voxel(); FTileWorld3D* TW = V ? V->GetTileWorld() : nullptr;
    if (!TW) { SC_DECISION_CHANGE(FlowExit, "UWeatherSubsystem::TickSnow", false, "TW", TEXT("")); return; }
    SnowAcc += E.A * Current.EventIntensity * Dt;   // 每秒要鋪幾欄
    const int32 R = FMath::RoundToInt(WorldScale::Units(12.f));   // 只在玩家周圍 12 格鋪雪
    int32 Budget = 120;   // 每幀最多 120 個 SetTile，避免網格重建卡頓
    while (SnowAcc >= 1.f && Budget-- > 0)
    {
        SnowAcc -= 1.f;
        const int32 X = PT.X + FMath::RandRange(-R, R), Z = PT.Z + FMath::RandRange(-R, R);
        if ((X - PT.X) * (X - PT.X) + (Z - PT.Z) * (Z - PT.Z) > R * R) { SC_EXIT(FlowExit, "UWeatherSubsystem::TickSnow", "X_PT_X_X_PT_X_Z_PT_Z_Z_PT_Z_R_R"); continue; }
        const int32 Ty = TW->HeightEstimator(X, Z);   // 這欄由上往下第一個非空氣格（Y 向下增大）
        if (Ty <= 0 || !TW->InBounds(X, Ty, Z)) { SC_EXIT(FlowExit, "UWeatherSubsystem::TickSnow", "Ty_0_TW_InBounds_X_Ty_Z"); continue; }
        const EMaterialType Top = TW->GetTile(X, Ty, Z);
        if (Top == EMaterialType::Snow || FMaterialRegistry::GetPhysics(static_cast<uint8>(Top)) != EPhysicsCategory::Static) { SC_EXIT(FlowExit, "UWeatherSubsystem::TickSnow", "Top_EMaterialType_Snow_FMaterialRegistry_GetPhysics_stat"); continue; }
        if (TW->GetTile(X, Ty - 1, Z) == EMaterialType::Air) TW->SetTile(X, Ty - 1, Z, EMaterialType::Snow);   // 第一版只鋪 1 tile 薄雪（計畫第五節）
    }
    if (SnowAcc > 50.f) SnowAcc = 0.f;
}

// 臨時積水：下雨時在暴露的固體地表上放一格靜水，雨停後倒數蒸發（不存檔；E＝nullptr 表示現在沒在下雨）
void UWeatherSubsystem::TickPuddles(float Dt, const Weather::FEffect* E, const FIntVector& PT)
{
    AVoxelWorldActor* V = Voxel(); FTileWorld3D* TW = V ? V->GetTileWorld() : nullptr;
    if (!TW) { SC_DECISION_CHANGE(FlowExit, "UWeatherSubsystem::TickPuddles", false, "TW", TEXT("")); return; }
    if (E)
    {
        const int32 Cap = FMath::RoundToInt(E->A * 2000.f);
        PuddleAcc += 30.f * Current.EventIntensity * Dt;
        const int32 R = FMath::RoundToInt(WorldScale::Units(12.f));
        int32 Budget = 40;
        while (PuddleAcc >= 1.f && Budget-- > 0)
        {
            PuddleAcc -= 1.f;
            if (Puddles.Num() >= Cap) { SC_EXIT(FlowExit, "UWeatherSubsystem::TickPuddles", "Puddles_Num_Cap"); PuddleAcc = 0.f; break; }
            const int32 X = PT.X + FMath::RandRange(-R, R), Z = PT.Z + FMath::RandRange(-R, R);
            if ((X - PT.X) * (X - PT.X) + (Z - PT.Z) * (Z - PT.Z) > R * R) { SC_EXIT(FlowExit, "UWeatherSubsystem::TickPuddles", "X_PT_X_X_PT_X_Z_PT_Z_Z_PT_Z_R_R"); continue; }
            const int32 Ty = TW->HeightEstimator(X, Z);
            if (Ty <= 0 || !TW->InBounds(X, Ty, Z)) { SC_EXIT(FlowExit, "UWeatherSubsystem::TickPuddles", "Ty_0_TW_InBounds_X_Ty_Z"); continue; }
            const EMaterialType Top = TW->GetTile(X, Ty, Z);
            if (FMaterialRegistry::GetPhysics(static_cast<uint8>(Top)) != EPhysicsCategory::Static || Top == EMaterialType::Snow) { SC_EXIT(FlowExit, "UWeatherSubsystem::TickPuddles", "FMaterialRegistry_GetPhysics_static_cast_uint8_Top_EPhys"); continue; }
            if (TW->GetTile(X, Ty - 1, Z) != EMaterialType::Air) { SC_EXIT(FlowExit, "UWeatherSubsystem::TickPuddles", "TW_GetTile_X_Ty_1_Z_EMaterialType_Air"); continue; }
            TW->SetTile(X, Ty - 1, Z, EMaterialType::Water_Still);
            FPuddle P; P.Pos = FIntVector(X, Ty - 1, Z); Puddles.Add(P);
        }
        for (FPuddle& P : Puddles) P.TimeLeft = -1.f;   // 還在下雨：不倒數
    }
    else if (Puddles.Num() > 0)
    {
        constexpr float EvaporateSeconds = 30.f;   // 雨停後 30 秒內蒸發（我補的）
        for (int32 i = Puddles.Num() - 1; i >= 0; --i)
        {
            FPuddle& P = Puddles[i];
            if (P.TimeLeft < 0.f) P.TimeLeft = EvaporateSeconds * FMath::FRandRange(0.3f, 1.f);   // 各自不同時蒸發
            P.TimeLeft -= Dt;
            if (P.TimeLeft > 0.f) { SC_EXIT(FlowExit, "UWeatherSubsystem::TickPuddles", "P_TimeLeft_0_f"); continue; }
            const EMaterialType M = TW->GetTile(P.Pos.X, P.Pos.Y, P.Pos.Z);
            if (M == EMaterialType::Water_Still || M == EMaterialType::Water) TW->SetTile(P.Pos.X, P.Pos.Y, P.Pos.Z, EMaterialType::Air);
            Puddles.RemoveAtSwap(i);
        }
    }
}

// 落雷：每 A～B 秒在玩家 C 格內挑最突出的一點（樣本中最高的地表；玩家頭頂也算一個候選）呼叫現象系統的落雷
void UWeatherSubsystem::TickLightning(float Dt, const Weather::FEffect& E, const FIntVector& PT)
{
    LightningTimer -= Dt;
    if (LightningTimer > 0.f || Current.EventIntensity < 0.5f) { SC_DECISION_CHANGE(FlowExit, "UWeatherSubsystem::TickLightning", false, "LightningTimer_0_f_Current_EventIntensity_0_5f", TEXT("")); return; }
    LightningTimer = FMath::FRandRange(FMath::Max(1.f, E.A), FMath::Max(E.A + 1.f, E.B));
    AVoxelWorldActor* V = Voxel(); FTileWorld3D* TW = V ? V->GetTileWorld() : nullptr;
    UPhenomenonSubsystem* Ph = GetWorld()->GetSubsystem<UPhenomenonSubsystem>();
    if (!TW || !Ph) { SC_DECISION_CHANGE(FlowExit, "UWeatherSubsystem::TickLightning", false, "TW_Ph", TEXT("")); return; }
    const int32 R = FMath::RoundToInt(WorldScale::Units(FMath::Max(4.f, E.C)));
    int32 BestX = PT.X, BestY = PT.Y - WorldScale::PlayerH, BestZ = PT.Z;   // 候選一：玩家頭頂
    for (int32 i = 0; i < 24; ++i)
    {
        const int32 X = PT.X + FMath::RandRange(-R, R), Z = PT.Z + FMath::RandRange(-R, R);
        if ((X - PT.X) * (X - PT.X) + (Z - PT.Z) * (Z - PT.Z) > R * R) { SC_EXIT(FlowExit, "UWeatherSubsystem::TickLightning", "X_PT_X_X_PT_X_Z_PT_Z_Z_PT_Z_R_R"); continue; }
        const int32 Ty = TW->HeightEstimator(X, Z);
        if (Ty > 0 && Ty < BestY) { BestX = X; BestY = Ty; BestZ = Z; }   // Y 愈小愈高
    }
    Ph->LightningStrike(FGridPos(BestX, BestY, BestZ));
    const float DistUnits = FMath::Sqrt(float((BestX - PT.X) * (BestX - PT.X) + (BestZ - PT.Z) * (BestZ - PT.Z))) / float(WorldScale::GrainCurrent);
    OnLightning.Broadcast(DistUnits);
}

// ── console 指令（固定前綴 [Weather]）：測試用 ──
static FAutoConsoleCommandWithWorldAndArgs GWeatherDumpCmd(TEXT("Weather.Dump"), TEXT("列出目前天氣與各項預報量"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W)
    {
        const UWeatherSubsystem* WS = W ? W->GetSubsystem<UWeatherSubsystem>() : nullptr;
        if (!WS) { SC_EXIT(FlowExit, "UWeatherSubsystem::TickLightning", "WS"); UE_LOG(LogWeather, Log, TEXT("[Weather] 沒有天氣子系統")); return; }
        const Weather::FSample& S = WS->GetCurrent();
        UE_LOG(LogWeather, Log, TEXT("[Weather] %s　強度 %.2f　事件 %s　雲量 %.2f　降水種類 %d 強度 %.2f　能見度 %.2f　移速 ×%.2f　暴露 %d\n[Weather] %s"),
            *WS->GetDominantName(), S.DominantIntensity, S.EventIdx >= 0 ? *FString(UTF8_TO_TCHAR(WS->GetTable().Defs[size_t(S.EventIdx)].Id.c_str())) : TEXT("無"),
            S.CloudCover, S.PrecipKind, S.PrecipIntensity, S.Visibility, S.MoveSpeedMul, WS->IsPlayerExposed() ? 1 : 0, *WS->GetForecastText());
    }));
static FAutoConsoleCommandWithWorldAndArgs GWeatherSetCmd(TEXT("Weather.Set"), TEXT("強制玩家周圍 64 格內的天氣：Weather.Set <天氣 Id> [強度] [秒數，預設 120]；Id 例：clear、heavy_rain、snow、blizzard、thunderstorm、sandstorm"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
    {
        UWeatherSubsystem* WS = W ? W->GetSubsystem<UWeatherSubsystem>() : nullptr;
        APawn* P = W ? UGameplayStatics::GetPlayerPawn(W, 0) : nullptr;
        UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
        ICombatant* C = (Reg && P) ? Reg->FindByActor(P) : nullptr;
        if (!WS || !C || Args.Num() < 1) { SC_EXIT(FlowExit, "UWeatherSubsystem::TickLightning", "WS_C_Args_Num_1"); UE_LOG(LogWeather, Log, TEXT("[Weather] 用法：Weather.Set <天氣 Id> [強度 0～1] [秒數]")); return; }
        const float I = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 1.f, Sec = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 120.f;
        const FGridPos G = C->GetPosition();
        WS->AddOverride(FVector2D(G.X, G.Z), WorldScale::Units(64.f), FName(*Args[0]), Sec, I);
        UE_LOG(LogWeather, Log, TEXT("[Weather] 覆寫：%s 強度 %.2f，%.0f 秒"), *Args[0], I, Sec);
    }));
static FAutoConsoleCommandWithWorldAndArgs GWeatherClearCmd(TEXT("Weather.Clear"), TEXT("取消所有天氣覆寫，回到自然排程"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W)
    {
        if (UWeatherSubsystem* WS = W ? W->GetSubsystem<UWeatherSubsystem>() : nullptr) { WS->ClearOverrides(); UE_LOG(LogWeather, Log, TEXT("[Weather] 已取消覆寫")); }
    }));
