// 技能符文的遊戲端提供者（docs/plan-技能符文.md R3，2026-01-01；未編譯未實測）。
// 技能核心只問「符文 Id＋參數」，這裡用「符文 Id → 函式」的登記表回答；新增符文＝登記一個函式，不動列舉、不動編譯器。
// 同時補上符文需要的注入點：自己的實體 Id、依 Id 取任何存活實體（含自己與友方）、「任意」的候選實體清單、投射物數量。
// 世界觀相關的內容（狀態、元素、材質、實體種類、武器類別）一律以 Id 字串比對資料，不寫死名稱。
#include "SpellHostRunes.h"
#include "DiagLog.h"
#include "SpellHost.h"
#include "ICombatant.h"
#include "IElementalTarget.h"
#include "UCombatantRegistrySubsystem.h"
#include "ASkillCreatorCharacter.h"
#include "AEnemy.h"
#include "ASpellProjectile.h"
#include "UEmotionComponent.h"
#include "USpecialStatusComponent.h"
#include "UElementalAuraComponent.h"
#include "UInventoryComponent.h"
#include "ItemRegistry.h"
#include "GripData.h"
#include "MaterialType.h"
#include "ElementType.h"
#include "CreatureTypes.h"
#include "TileWorld3D.h"
#include "WorldScale.h"
#include "ActivityHooks.h"
#include "UCombatStateSubsystem.h"
#include "USpellCaster.h"
#include "Engine/GameInstance.h"
#include "UGameClockSubsystem.h"
#include "UWeatherSubsystem.h"
#include "UUndergroundSubsystem.h"
#include "EntityActionLog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"

namespace
{
    using FProviders = TMap<FName, SpellHost::FRuneProviderFn>;
    FProviders& Providers() { static FProviders P; return P; }

    UCombatantRegistrySubsystem* RegOf(const FSpellHostEnv& Env)
    {
        UWorld* W = Env.World.Get();
        return W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    }
    ICombatant* ById(const FSpellHostEnv& Env, int32 Id)
    {
        UCombatantRegistrySubsystem* Reg = RegOf(Env);
        if (!Reg || Id < 0) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Reg_Id_0", TEXT("")); return nullptr; }
        for (ICombatant* E : Reg->GetAllAlive())
            if (E->AsElementalTarget()->GetEntityId() == Id) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "E_AsElementalTarget_GetEntityId_Id", TEXT("")); return E; }
        return nullptr;
    }
    int32 IdOf(ICombatant* C) { return C ? C->AsElementalTarget()->GetEntityId() : -1; }
    FRuneValue EntityValue(ICombatant* C) { return FRuneValue::Ent(IdOf(C)); }   // 沒有對象＝Id -1（執行端當「沒有實體」）

    bool NameEquals(const UEnum* E, int64 V, FName Id)
    {
        return E && E->GetNameStringByValue(V).Equals(Id.ToString(), ESearchCase::IgnoreCase);
    }

    // ── 各符文的提供者 ────────────────────────────────────────────
    // 眼前敵人：準心（攝影機前向）射線打到的敵人；沒打到就取離射線垂直距離最近的敵人。兩者是同一個判準（打到＝距離接近 0），所以直接取距離最小。
    // 目前沒有判斷地形遮擋（隔著牆也算）；射線起點用施法者的位置，玩家的攝影機位置要核對（電腦端）。
    FRuneValue EyeEnemy(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        ISpellCasterHost* Host = Env.GetHost();
        UCombatantRegistrySubsystem* Reg = RegOf(Env);
        if (!Host || !Reg || !Host->HostActor()) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Host_Reg_Host_HostActor", TEXT("")); return FRuneValue::Ent(-1); }
        const FVector O = Host->HostActor()->GetActorLocation();
        const FVector Dir = Host->HostAimDir().GetSafeNormal();
        const double MaxCm = WorldScale::GeCm(Q.Num1 > 0.f ? Q.Num1 : 30.f);
        ICombatant* Best = nullptr; double BestPerp = TNumericLimits<double>::Max();
        for (ICombatant* E : Reg->GetAllHostileTo(Host->HostCombatant()))
        {
            AActor* A = E->AsActor();
            if (!A) { SC_EXIT(SpellExit, "檔案", "A"); continue; }
            const FVector To = A->GetActorLocation() - O;
            const double T = FVector::DotProduct(To, Dir);
            if (T < 0.0 || T > MaxCm) { SC_EXIT(SpellExit, "檔案", "T_0_0_T_MaxCm"); continue; }
            const double Perp = (To - Dir * T).Size();
            if (Perp < BestPerp) { BestPerp = Perp; Best = E; }
        }
        return EntityValue(Best);
    }

    // 當前鎖定目標：玩家的鎖敵（S-3，目前只能鎖 AEnemy）
    FRuneValue LockedTarget(const FRuneQuery&, const FSpellHostEnv& Env)
    {
        ISpellCasterHost* Host = Env.GetHost();
        UCombatantRegistrySubsystem* Reg = RegOf(Env);
        const ASkillCreatorCharacter* P = Host ? Cast<ASkillCreatorCharacter>(Host->HostActor()) : nullptr;
        AEnemy* T = P ? P->LockedTarget.Get() : nullptr;
        if (!T || !T->IsAlive() || !Reg) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "T_T_IsAlive_Reg", TEXT("")); return FRuneValue::Ent(-1); }
        return EntityValue(Reg->FindByActor(T));
    }

    // 攻擊者：最近一次（活動紀錄短窗內）對自己出手的實體。靠事件廣播裡的「對象」，所以只有會填對象的出招（敵人近戰與遠程）看得到；玩家自己的攻擊目前不填對象
    FRuneValue Attacker(const FRuneQuery&, const FSpellHostEnv& Env)
    {
        ISpellCasterHost* Host = Env.GetHost();
        UCombatantRegistrySubsystem* Reg = RegOf(Env);
        if (!Host || !Host->HostActor() || !Reg) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Host_Host_HostActor_Reg", TEXT("")); return FRuneValue::Ent(-1); }
        const uint32 SelfKey = Host->HostActor()->GetUniqueID();
        const TArray<Activity::FEvent> Recent = Activity::FEntityActionLog::Get().Recent(64);
        for (int32 i = Recent.Num() - 1; i >= 0; --i)
        {
            if (Recent[i].TargetKey != SelfKey || Recent[i].Category != FName(TEXT("attack"))) { SC_EXIT(SpellExit, "檔案", "Recent_i_TargetKey_SelfKey_Recent_i_Category_FName_TEXT_"); continue; }
            for (ICombatant* E : Reg->GetAllAlive())
                if (E->AsActor() && E->AsActor()->GetUniqueID() == Recent[i].EntityKey) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "E_AsActor_E_AsActor_GetUniqueID_Recent_i_EntityKey", TEXT("")); return EntityValue(E); }
        }
        return FRuneValue::Ent(-1);
    }

    FRuneValue Emotion(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        static const TArray<FName> Order = { FName(TEXT("joy")), FName(TEXT("disgust")), FName(TEXT("pleasure")), FName(TEXT("sorrow")),
                                             FName(TEXT("excitement")), FName(TEXT("fear")), FName(TEXT("anger")), FName(TEXT("apathy")) };   // 喜厭樂哀興懼怒漠
        ISpellCasterHost* Host = Env.GetHost();
        const int32 Idx = Order.IndexOfByKey(Q.Arg1);
        if (!Host || !Host->HostActor() || Idx == INDEX_NONE) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Host_Host_HostActor_Idx_INDEX_NONE", TEXT("")); return FRuneValue::Num(0.0); }
        const UEmotionComponent* Em = Host->HostActor()->FindComponentByClass<UEmotionComponent>();
        return FRuneValue::Num(Em ? Em->GetModel().P[Idx] : 0.f);   // 只讀施法者自己的情緒
    }

    FRuneValue RandomNum(const FRuneQuery& Q, const FSpellHostEnv&)
    {
        const double Lo = FMath::Min(Q.Num1, Q.Num2), Hi = FMath::Max(Q.Num1, Q.Num2);
        return FRuneValue::Num(FMath::FRandRange(Lo, Hi));
    }

    // 離地高度（格）：從腳底往下打射線；一路沒有地面＝64 格（上限）
    FRuneValue Height(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        ICombatant* C = ById(Env, Q.EntityId);
        AActor* A = C ? C->AsActor() : nullptr;
        UWorld* W = Env.World.Get();
        if (!A || !W) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "A_W", TEXT("")); return FRuneValue::Num(0.0); }
        float HalfH = 0.f;
        if (const ACharacter* Ch = Cast<ACharacter>(A)) if (Ch->GetCapsuleComponent()) HalfH = Ch->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const FVector Feet = A->GetActorLocation() - FVector(0, 0, HalfH);
        const double MaxCm = WorldScale::GeCm(64.f);
        FHitResult Hit;
        FCollisionQueryParams P(SCENE_QUERY_STAT(RuneHeight), false, A);
        if (W->LineTraceSingleByChannel(Hit, Feet, Feet - FVector(0, 0, MaxCm), ECC_WorldStatic, P))
            { SC_EXIT(SpellExit, "檔案", "W_LineTraceSingleByChannel_Hit_Feet_Feet_FVector_0_0_Max"); return FRuneValue::Num(Hit.Distance / 100.0); }
        return FRuneValue::Num(64.0);
    }

    // 準心命中點：攝影機前向射線打到的地方（沒打到就取最大距離處），換成 tile 座標
    FRuneValue AimPoint(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        ISpellCasterHost* Host = Env.GetHost();
        UWorld* W = Env.World.Get();
        if (!Host || !Host->HostActor() || !W) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Host_Host_HostActor_W", TEXT("")); return FRuneValue::Vec(FVector::ZeroVector); }
        const FVector Start = Host->HostActor()->GetActorLocation();
        const FVector Dir = Host->HostAimDir().GetSafeNormal();
        const FVector End = Start + Dir * WorldScale::GeCm(Q.Num1 > 0.f ? Q.Num1 : 30.f);
        FHitResult Hit;
        FCollisionQueryParams P(SCENE_QUERY_STAT(RuneAim), false, Host->HostActor());
        const FVector Pt = W->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, P) ? FVector(Hit.ImpactPoint) : End;
        const int32 H = Env.TileWorld ? Env.TileWorld->Height : WorldScale::DefaultWorldHeight;
        return FRuneValue::Vec(SpellHost::GridToVec(WorldScale::WorldToTile(Pt, H)));
    }

    // 連擊系列（UCombatStateSubsystem 的 per-entity 追蹤器）：讀「施法者自己」的連擊；玩家、敵人、NPC 都有
    const Combo::FComboTracker* OwnCombo(const FSpellHostEnv& Env, const UCombatStateSubsystem*& OutSub)
    {
        OutSub = nullptr;
        UWorld* W = Env.World.Get();
        UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
        ISpellCasterHost* Host = Env.GetHost();
        OutSub = GI ? GI->GetSubsystem<UCombatStateSubsystem>() : nullptr;
        if (!OutSub || !Host) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "OutSub_Host", TEXT("")); return nullptr; }
        const IElementalTarget* T = Host->HostCombatant().AsElementalTarget();
        return T ? OutSub->FindCombo(T->GetEntityId()) : nullptr;
    }
    FRuneValue ComboNum(const FRuneQuery&, const FSpellHostEnv& Env)
    {
        const UCombatStateSubsystem* Sub = nullptr; const Combo::FComboTracker* T = OwnCombo(Env, Sub);
        return FRuneValue::Num(T ? T->CountAt(Sub->ComboNow()) : 0);
    }
    FRuneValue ComboGap(const FRuneQuery&, const FSpellHostEnv& Env)
    {
        const UCombatStateSubsystem* Sub = nullptr; const Combo::FComboTracker* T = OwnCombo(Env, Sub);
        return FRuneValue::Num(T ? T->LastGapAt(Sub->ComboNow()) : 0.f);
    }
    // Num1＝BPM、Num2＝容許誤差（%）
    FRuneValue OnBeat(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        const UCombatStateSubsystem* Sub = nullptr; const Combo::FComboTracker* T = OwnCombo(Env, Sub);
        return FRuneValue::Bool(T && T->LastOnBeat(Sub->ComboNow(), Q.Num1, Q.Num2));
    }
    FRuneValue BeatStreak(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        const UCombatStateSubsystem* Sub = nullptr; const Combo::FComboTracker* T = OwnCombo(Env, Sub);
        return FRuneValue::Num(T ? T->BeatStreakAt(Sub->ComboNow(), Q.Num1, Q.Num2) : 0);
    }

    const UUndergroundSubsystem* UndergroundOf(const FSpellHostEnv& Env)
    {
        UWorld* W = Env.World.Get();
        return W ? W->GetSubsystem<UUndergroundSubsystem>() : nullptr;
    }
    // 所在深度層：Arg1＝深度帶 Id 或標籤；surface＝在地表（不在地下）；空＝在地下任何一層。目前只看玩家所在位置（敵人、NPC 之後再各自量測）
    FRuneValue DepthBandIs(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        const UUndergroundSubsystem* US = UndergroundOf(Env);
        if (!US) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "US", TEXT("")); return FRuneValue::Bool(false); }
        if (Q.Arg1.IsNone()) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Q_Arg1_IsNone", TEXT("")); return FRuneValue::Bool(US->IsUnderground()); }
        if (Q.Arg1 == FName(TEXT("surface"))) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Q_Arg1_FName_TEXT_surface", TEXT("")); return FRuneValue::Bool(!US->IsUnderground()); }
        return FRuneValue::Bool(US->IsUnderground() && (US->GetBandId() == Q.Arg1 || US->BandHasTag(Q.Arg1)));
    }
    FRuneValue DepthValue(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        const UUndergroundSubsystem* US = UndergroundOf(Env);
        if (!US) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "US", TEXT("")); return FRuneValue(); }
        const FString K = Q.Arg1.ToString();
        if (K == TEXT("fraction")) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "K_TEXT_fraction", TEXT("")); return FRuneValue::Num(US->GetFraction()); }
        if (K == TEXT("blend")) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "K_TEXT_blend", TEXT("")); return FRuneValue::Num(US->GetUndergroundBlend()); }
        return FRuneValue::Num(US->GetDepthUnits());
    }

    const UWeatherSubsystem* WeatherOf(const FSpellHostEnv& Env)
    {
        UWorld* W = Env.World.Get();
        return W ? W->GetSubsystem<UWeatherSubsystem>() : nullptr;
    }
    // 目前天氣：Arg1＝天氣 Id 或標籤（主天氣或底色的 Id／標籤相符就成立）；空＝有任何事件天氣（強度 > 0.1）
    FRuneValue WeatherIs(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        const UWeatherSubsystem* WS = WeatherOf(Env);
        if (!WS) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "WS", TEXT("")); return FRuneValue::Bool(false); }
        const Weather::FSample& S = WS->GetCurrent();
        if (Q.Arg1.IsNone()) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Q_Arg1_IsNone", TEXT("")); return FRuneValue::Bool(S.EventIdx >= 0 && S.EventIntensity > 0.1f); }
        const std::string Key(TCHAR_TO_UTF8(*Q.Arg1.ToString()));
        auto Match = [&](int Idx, bool bNeedIntensity) -> bool
        {
            if (Idx < 0) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Idx_0", TEXT("")); return false; }
            const Weather::FWeatherDef& D = WS->GetTable().Defs[size_t(Idx)];
            return (D.Id == Key || D.HasTag(Key)) && (!bNeedIntensity || S.EventIntensity > 0.1f);
        };
        return FRuneValue::Bool(Match(S.EventIdx, true) || Match(S.AmbientIdx, false));
    }
    FRuneValue WeatherValue(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        const UWeatherSubsystem* WS = WeatherOf(Env);
        if (!WS) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "WS", TEXT("")); return FRuneValue(); }
        const Weather::FSample& S = WS->GetCurrent();
        const FString K = Q.Arg1.ToString();
        if (K == TEXT("temperature")) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "K_TEXT_temperature", TEXT("")); return FRuneValue::Num(S.TemperatureC); }
        if (K == TEXT("wind_speed")) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "K_TEXT_wind_speed", TEXT("")); return FRuneValue::Num(S.WindSpeed); }
        if (K == TEXT("wind_dir")) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "K_TEXT_wind_dir", TEXT("")); return FRuneValue::Num(S.WindDirDeg); }
        if (K == TEXT("humidity")) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "K_TEXT_humidity", TEXT("")); return FRuneValue::Num(S.Humidity); }
        if (K == TEXT("uv")) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "K_TEXT_uv", TEXT("")); return FRuneValue::Num(S.UvIndex); }
        if (K == TEXT("aqi")) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "K_TEXT_aqi", TEXT("")); return FRuneValue::Num(S.Aqi); }
        if (K == TEXT("rain_chance")) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "K_TEXT_rain_chance", TEXT("")); return FRuneValue::Num(S.RainChancePct); }
        if (K == TEXT("intensity")) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "K_TEXT_intensity", TEXT("")); return FRuneValue::Num(S.EventIntensity); }
        if (K == TEXT("visibility")) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "K_TEXT_visibility", TEXT("")); return FRuneValue::Num(S.Visibility); }
        return FRuneValue();
    }

    const UGameClockSubsystem* ClockOf(const FSpellHostEnv& Env)
    {
        UWorld* W = Env.World.Get();
        UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
        return GI ? GI->GetSubsystem<UGameClockSubsystem>() : nullptr;
    }

    // 遊戲時間（UGameClockSubsystem）：kind＝hour 回 0～24 的小時（含分鐘小數）、day 回從第 1 天起算的累計天數
    FRuneValue GameTime(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        const UGameClockSubsystem* Clock = ClockOf(Env);
        if (!Clock) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Clock", TEXT("")); return FRuneValue(); }
        if (Q.Arg1 == TEXT("day")) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Q_Arg1_TEXT_day", TEXT("")); return FRuneValue::Num((double)(Clock->TotalTicks / UGameClockSubsystem::TicksPerDay) + 1.0); }
        return FRuneValue::Num((double)(Clock->TotalTicks % UGameClockSubsystem::TicksPerDay) / (double)UGameClockSubsystem::TicksPerHour);
    }

    FRuneValue Flag(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        if (Q.Arg1 == TEXT("day") || Q.Arg1 == TEXT("night"))
        {
            const UGameClockSubsystem* Clock = ClockOf(Env);
            if (!Clock) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Clock", TEXT("")); return FRuneValue::Bool(false); }
            return FRuneValue::Bool(Q.Arg1 == TEXT("day") ? Clock->IsDay() : !Clock->IsDay());
        }
        ICombatant* C = ById(Env, Q.EntityId);
        const ACharacter* Ch = C ? Cast<ACharacter>(C->AsActor()) : nullptr;
        if (!Ch || !Ch->GetCharacterMovement()) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Ch_Ch_GetCharacterMovement", TEXT("")); return FRuneValue::Bool(false); }
        const UCharacterMovementComponent* M = Ch->GetCharacterMovement();
        if (Q.Arg1 == TEXT("air")) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Q_Arg1_TEXT_air", TEXT("")); return FRuneValue::Bool(M->IsFalling()); }
        if (Q.Arg1 == TEXT("ground")) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Q_Arg1_TEXT_ground", TEXT("")); return FRuneValue::Bool(M->IsMovingOnGround()); }
        if (Q.Arg1 == TEXT("water")) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Q_Arg1_TEXT_water", TEXT("")); return FRuneValue::Bool(M->IsSwimming()); }
        return FRuneValue::Bool(false);
    }

    // 實體狀態（持有中）：Arg1＝狀態 Id；「剛施加／剛解除」走既有的 StatusEventFn（只支援自己）
    FRuneValue StatusHas(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        ICombatant* C = ById(Env, Q.EntityId);
        const USpecialStatusComponent* S = C ? C->GetSpecialStatusComp() : nullptr;
        return FRuneValue::Bool(S && S->HasStatus(Q.Arg1));
    }
    FRuneValue StatusStacks(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        ICombatant* C = ById(Env, Q.EntityId);
        const USpecialStatusComponent* S = C ? C->GetSpecialStatusComp() : nullptr;
        return FRuneValue::Num(S ? S->GetStackCount(Q.Arg1) : 0);
    }

    // 武器類別／物品：目前只看施法者自己手上的（其他實體沒有背包資料可讀）
    const UInventoryComponent* InvOf(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        ISpellCasterHost* Host = Env.GetHost();
        ICombatant* C = ById(Env, Q.EntityId);
        if (!Host || !C || C != &Host->HostCombatant()) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Host_C_C_Host_HostCombatant", TEXT("")); return nullptr; }
        return Host->HostInventory();
    }
    FRuneValue Weapon(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        const UInventoryComponent* Inv = InvOf(Q, Env);
        if (!Inv) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Inv", TEXT("")); return FRuneValue::Bool(false); }
        const FItemStack Held = Inv->GetActiveItem();
        if (Held.IsEmpty()) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Held_IsEmpty", TEXT("")); return FRuneValue::Bool(false); }
        for (const EWeaponCategory Cat : FItemRegistry::Get(Held.ItemId).WeaponCategories)
            if (Grip::ClassIdOf(Cat) == Q.Arg1) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Grip_ClassIdOf_Cat_Q_Arg1", TEXT("")); return FRuneValue::Bool(true); }
        return FRuneValue::Bool(false);
    }
    FRuneValue Item(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        const UInventoryComponent* Inv = InvOf(Q, Env);
        if (!Inv) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Inv", TEXT("")); return FRuneValue::Bool(false); }
        const FItemStack Held = Inv->GetActiveItem();   // 位置選項（手持／背包）先只支援手持；背包內容要核對物品欄 API（R4）
        return FRuneValue::Bool(!Held.IsEmpty() && NameEquals(StaticEnum<EItemId>(), (int64)Held.ItemId, Q.Arg1));
    }

    // 身上附著元素：目前讀本體元素（NativeElement）；附著中的元素要核對元素附著系統怎麼取（R4）
    bool ElementOf(ICombatant* C, FName ElementId)
    {
        const UElementalAuraComponent* Aura = C ? C->GetAuraComp() : nullptr;
        return Aura && Aura->NativeElement != ESkillElementType::None
            && NameEquals(StaticEnum<ESkillElementType>(), (int64)Aura->NativeElement, ElementId);
    }
    FRuneValue Element(const FRuneQuery& Q, const FSpellHostEnv& Env) { return FRuneValue::Bool(ElementOf(ById(Env, Q.EntityId), Q.Arg1)); }

    FRuneValue Material(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        ICombatant* C = ById(Env, Q.EntityId);
        AActor* A = C ? C->AsActor() : nullptr;
        FTileWorld3D* TW = Env.TileWorld;
        if (!A || !TW) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "A_TW", TEXT("")); return FRuneValue::Bool(false); }
        const FGridPos Pos = WorldScale::WorldToTile(A->GetActorLocation(), TW->Height);
        const EMaterialType M = TW->GetTile(Pos.X, Pos.Y + 1, Pos.Z);   // 腳下那一格（與起跳讀 JumpFactor 同一個取法）
        return FRuneValue::Bool(NameEquals(StaticEnum<EMaterialType>(), (int64)M, Q.Arg1));
    }

    // 實體種類：Arg1 與生物大類（玩家／NPC／獸…）或勢力 Id 相符。種類清單走資料（世界觀相關，之後會調整），這裡不寫死名稱
    bool KindMatches(ICombatant* C, FName KindId)
    {
        if (!C) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "C", TEXT("")); return false; }
        if (NameEquals(StaticEnum<ECreatureKind>(), (int64)C->GetCreatureKind(), KindId)) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "NameEquals_StaticEnum_ECreatureKind_int64_C_GetCreatureK", TEXT("")); return true; }
        return C->GetFactionId() != NAME_None && C->GetFactionId() == KindId;
    }
    FRuneValue Kind(const FRuneQuery& Q, const FSpellHostEnv& Env) { return FRuneValue::Bool(KindMatches(ById(Env, Q.EntityId), Q.Arg1)); }

    // 比對相同：兩個對象在所選項目上有共同的值（元素＝兩者本體元素相同且不是無；武器＝自己的手持與另一方…只支援有背包的自己；種類＝生物大類或勢力相同）
    FRuneValue Same(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        ICombatant* A = ById(Env, Q.EntityId);
        ICombatant* B = ById(Env, Q.EntityId2);
        if (!A || !B) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "A_B", TEXT("")); return FRuneValue::Bool(false); }
        if (Q.Arg1 == TEXT("element"))
        {
            const UElementalAuraComponent* X = A->GetAuraComp(); const UElementalAuraComponent* Y = B->GetAuraComp();
            SC_EXIT(SpellExit, "檔案", "Q_Arg1_TEXT");
            return FRuneValue::Bool(X && Y && X->NativeElement != ESkillElementType::None && X->NativeElement == Y->NativeElement);
        }
        if (Q.Arg1 == TEXT("kind"))
            { SC_EXIT(SpellExit, "檔案", "Q_Arg1_TEXT_kind"); return FRuneValue::Bool(A->GetCreatureKind() == B->GetCreatureKind() || (A->GetFactionId() != NAME_None && A->GetFactionId() == B->GetFactionId())); }
        return FRuneValue::Bool(false);   // 武器：其他實體沒有背包資料，先不支援
    }

    // 實體行為：活動紀錄短窗內，這個實體做過這個動作（或這個類別的動作）。視窗 0.3 秒
    FRuneValue Action(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        ICombatant* C = ById(Env, Q.EntityId);
        AActor* A = C ? C->AsActor() : nullptr;
        if (!A) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "A", TEXT("")); return FRuneValue::Bool(false); }
        return FRuneValue::Bool(Activity::FEntityActionLog::Get().Did(A->GetUniqueID(), Q.Arg1, ActivityHooks::NowSeconds(Env.World.Get()), 0.3f));
    }

    // 本幀受傷量：目前只有玩家自己的傷害有統計（UCombatStateSubsystem）；其他施法者讀 0
    FRuneValue HurtAmount(const FRuneQuery&, const FSpellHostEnv& Env)
    {
        ISpellCasterHost* Host = Env.GetHost();
        UWorld* W = Env.World.Get();
        if (!Host || !W || !Cast<ASkillCreatorCharacter>(Host->HostActor())) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "Host_W_Cast_ASkillCreatorCharacter_Host_HostActor", TEXT("")); return FRuneValue::Num(0.0); }
        if (UGameInstance* GI = W->GetGameInstance())
            if (const UCombatStateSubsystem* Sub = GI->GetSubsystem<UCombatStateSubsystem>())
                { SC_EXIT(SpellExit, "檔案", "const_UCombatStateSubsystem_Sub_GI_GetSubsystem_UCombatS"); return FRuneValue::Num(Sub->DamageTakenThisFrame); }
        return FRuneValue::Num(0.0);
    }

    // 能量剩餘：目前所有 MP 統一叫魔力，還沒有能量類別，先回傳施法者的總 MP（之後接能量類別）
    // 能量剩餘：Arg1＝能量類別（MP 類型 Id），空＝總 MP；施法者自己的
    FRuneValue Energy(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        ISpellCasterHost* Host = Env.GetHost();
        return FRuneValue::Num(Host ? Host->HostGetManaOf(Q.Arg1) : 0.f);
    }
    USpellCaster* CasterOf(const FSpellHostEnv& Env)
    {
        ISpellCasterHost* Host = Env.GetHost();
        AActor* A = Host ? Host->HostActor() : nullptr;
        return A ? A->FindComponentByClass<USpellCaster>() : nullptr;
    }
    // 本技能能量類別：最近一次施放的技能是否用到這個能量類別（空＝用到任何類別）
    FRuneValue SkillEnergy(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        const USpellCaster* C = CasterOf(Env);
        return FRuneValue::Bool(C && C->CurrentSpellUsesMana(Q.Arg1));
    }
    // 實體標記：對象身上有施法者放的標記（Arg1＝定義圖騰名，空＝任何標記；〔附加標記〕放的，只看自己放的）
    FRuneValue MarkHas(const FRuneQuery& Q, const FSpellHostEnv& Env)
    {
        const USpellCaster* C = CasterOf(Env);
        ICombatant* T = ById(Env, Q.EntityId);
        return FRuneValue::Bool(C && T && C->HasMarkOn(T->AsActor(), Q.Arg1));
    }

    void EnsureBuiltins()
    {
        static bool bDone = false;
        if (bDone) { SC_DECISION_CHANGE(SpellExit, "SpellHostRunes", false, "bDone", TEXT("")); return; }
        bDone = true;
        auto R = [](const TCHAR* Id, SpellHost::FRuneProviderFn Fn) { Providers().Add(FName(Id), MoveTemp(Fn)); };
        R(TEXT("rune_eye_enemy"), EyeEnemy);     R(TEXT("rune_locked"), LockedTarget);  R(TEXT("rune_attacker"), Attacker);
        R(TEXT("rune_emotion"), Emotion);        R(TEXT("rune_random"), RandomNum);     R(TEXT("rune_height"), Height);
        R(TEXT("rune_aim_point"), AimPoint);     R(TEXT("rune_flag"), Flag);            R(TEXT("rune_status"), StatusHas);
        R(TEXT("rune_status_stacks"), StatusStacks);  R(TEXT("rune_weapon"), Weapon);   R(TEXT("rune_item"), Item);
        R(TEXT("rune_element"), Element);        R(TEXT("rune_material"), Material);    R(TEXT("rune_kind"), Kind);
        R(TEXT("rune_hurt_amount"), HurtAmount);   R(TEXT("rune_same"), Same);              R(TEXT("rune_game_time"), GameTime);   R(TEXT("rune_combo"), ComboNum);   R(TEXT("rune_weather"), WeatherIs);   R(TEXT("rune_depth_band"), DepthBandIs);   R(TEXT("rune_depth_value"), DepthValue);   R(TEXT("rune_weather_value"), WeatherValue);   R(TEXT("rune_combo_gap"), ComboGap);   R(TEXT("rune_on_beat"), OnBeat);   R(TEXT("rune_beat_streak"), BeatStreak);   R(TEXT("rune_action"), Action);        R(TEXT("rune_energy"), Energy);   R(TEXT("rune_skill_energy"), SkillEnergy);   R(TEXT("rune_mark"), MarkHas);
    }
}

void SpellHost::RegisterRuneProvider(FName RuneId, FRuneProviderFn Fn)
{
    EnsureBuiltins();
    Providers().Add(RuneId, MoveTemp(Fn));
}

bool SpellHost::HasRuneProvider(FName RuneId)
{
    EnsureBuiltins();
    return Providers().Contains(RuneId);
}

TArray<FName> SpellHost::RegisteredRuneProviders()
{
    EnsureBuiltins();
    TArray<FName> Out; Providers().GetKeys(Out); Out.Sort(FNameLexicalLess());
    return Out;
}

void SpellHost::BindRunes(FExecutionContext& Ctx, const FSpellHostEnv& Env)
{
    EnsureBuiltins();

    Ctx.SelfEntityIdFn = [Env]() -> int32
    {
        ISpellCasterHost* Host = Env.GetHost();
        return Host ? Host->HostCombatant().AsElementalTarget()->GetEntityId() : -1;
    };

    // 「任意」的候選：活著、已註冊的實體（不設半徑），不含施法者自己。篩選 0 任意、1 友方（對施法者不敵對）、2 敵方（對施法者敵對）
    Ctx.EntityCandidatesFn = [Env](uint8 Filter) -> TArray<FEntityInfo>
    {
        TArray<FEntityInfo> Out;
        ISpellCasterHost* Host = Env.GetHost();
        UCombatantRegistrySubsystem* Reg = RegOf(Env);
        if (!Host || !Reg) { SC_DECISION_CHANGE(SpellExit, "SpellHost::BindRunes", false, "Host_Reg", TEXT("")); return Out; }
        ICombatant& Self = Host->HostCombatant();
        for (ICombatant* E : Reg->GetAllAlive())
        {
            if (E == &Self) { SC_EXIT(SpellExit, "SpellHost::BindRunes", "E_Self"); continue; }
            const bool bHostile = Self.IsHostileTo(*E);
            if (Filter == 1 && bHostile) { SC_EXIT(SpellExit, "SpellHost::BindRunes", "Filter_1_bHostile"); continue; }
            if (Filter == 2 && !bHostile) { SC_EXIT(SpellExit, "SpellHost::BindRunes", "Filter_2_bHostile"); continue; }
            Out.Add({ E->AsElementalTarget()->GetEntityId(), SpellHost::GridToVec(E->GetPosition()), E->GetHp(), E->GetMaxHp(), E->GetEntityMp(), E->GetEntityMaxMp() });
        }
        return Out;
    };

    // 半徑（格）內的投射物數量（以世界座標算，與 Grain 無關：1 格＝100 cm）
    // 自己身上某狀態本幀（或上一幀）剛施加／剛解除（符文「實體狀態」的事件形態；只支援施法者自己）
    Ctx.StatusEventFn = [Env](FName StatusId, bool bApplied) -> bool
    {
        ISpellCasterHost* Host = Env.GetHost();
        const USpecialStatusComponent* S = Host ? Host->HostCombatant().GetSpecialStatusComp() : nullptr;
        return S && S->StatusEventRecently(StatusId, bApplied);
    };

    Ctx.ProjectileCountFn = [Env](float Radius) -> int32
    {
        ISpellCasterHost* Host = Env.GetHost();
        UWorld* W = Env.World.Get();
        if (!Host || !Host->HostActor() || !W) { SC_DECISION_CHANGE(SpellExit, "SpellHost::BindRunes", false, "Host_Host_HostActor_W", TEXT("")); return 0; }
        const FVector O = Host->HostActor()->GetActorLocation();
        const double R2 = FMath::Square(WorldScale::GeCm(Radius));
        int32 N = 0;
        for (TActorIterator<ASpellProjectile> It(W); It; ++It)
            if (IsValid(*It) && FVector::DistSquared(It->GetActorLocation(), O) <= R2) ++N;
        return N;
    };

    Ctx.RuneQueryFn = [Env](const FRuneQuery& Q) -> FRuneValue
    {
        const SpellHost::FRuneProviderFn* Fn = Providers().Find(Q.RuneId);
        return Fn ? (*Fn)(Q, Env) : FRuneValue();   // 沒有提供者：回 None，執行端當 0／空
    };
}
