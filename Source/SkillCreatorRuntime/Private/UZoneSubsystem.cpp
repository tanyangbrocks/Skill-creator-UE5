#include "UZoneSubsystem.h"
#include "USpellCaster.h"
#include "ICombatant.h"
#include "ISpellCasterHost.h"
#include "UCombatantRegistrySubsystem.h"
#include "SpellArray.h"
#include "ManaPriority.h"
#include "WorldScale.h"
#include "UEffectPlayer.h"
#include "EffectIds.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UZoneSubsystem* UZoneSubsystem::Get(const UObject* WorldContext)
{
    const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
    return W ? W->GetSubsystem<UZoneSubsystem>() : nullptr;
}

void UZoneSubsystem::SpawnOrToggle(USpellCaster* Caster, TSharedPtr<FSpellArray> Spell, FName Define, const FZoneConfig& Cfg, FGridPos Center, AActor* AnchorActor, int32 SpellPriority, int32 ManaPrio)
{
    ISpellCasterHost* Host = Caster ? Caster->GetHost() : nullptr;
    AActor* Owner = Host ? Host->HostActor() : nullptr;
    if (!Owner || !Spell.IsValid()) return;
    const FString Key = FString::Printf(TEXT("%u|%s|%s"), Owner->GetUniqueID(), *Spell->Name, *Define.ToString());

    for (int32 i = 0; i < Zones.Num(); ++i)
    {
        if (Zones[i].Key != Key) continue;
        if (Cfg.Life == EZoneLife::Toggle)
        {
            UE_LOG(LogTemp, Log, TEXT("[Zone] 「%s」的領域被解除（開關）"), *Spell->Name);
            Zones.RemoveAt(i);
        }
        else
        {
            Zones[i].State.Remaining = Cfg.Seconds;   // 刷新壽命，不疊第二個
            Zones[i].Center = Center;
            UE_LOG(LogTemp, Log, TEXT("[Zone] 「%s」的領域刷新壽命"), *Spell->Name);
        }
        return;
    }

    // 上限：每位擁有者 3 個、世界 32 個，擠掉最舊的
    auto DropOldest = [this](TFunctionRef<bool(const FZone&)> Pred)
    {
        for (int32 i = 0; i < Zones.Num(); ++i) if (Pred(Zones[i])) { Zones.RemoveAt(i); return; }
    };
    int32 Mine = 0;
    for (const FZone& Z : Zones) if (Z.OwnerActor.Get() == Owner) ++Mine;
    if (Mine >= FZoneRules::MaxZonesPerOwner) DropOldest([Owner](const FZone& Z) { return Z.OwnerActor.Get() == Owner; });
    if (Zones.Num() >= FZoneRules::MaxZonesPerWorld) Zones.RemoveAt(0);

    FZone Z;
    Z.Caster = Caster; Z.OwnerActor = Owner; Z.AnchorActor = AnchorActor; Z.Spell = Spell; Z.Define = Define; Z.Key = Key;
    Z.Center = Center; Z.State.Init(Cfg); Z.Serial = ++SerialCounter;
    Z.Priority = SpellPriority + Cfg.PriorityBonus;
    Z.ManaPrio = ManaPrio;
    Zones.Add(MoveTemp(Z));
    // 特效：領域生成（2027-01-02，EffectId::Domain）。只在新生成時播一次，刷新與開關解除不播。位置＝領域中心 tile 轉世界座標（公分）。
    // 縮放＝半徑格數 ÷ 8（預設半徑 8 格＝素材原大小）【我補的，待看畫面】；特效時間取登記表 duration，不隨領域壽命同步（待看畫面）。
    if (UWorld* FxW = GetWorld())
        if (AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(FxW))
            if (FTileWorld3D* TW = VW->GetTileWorld())
                UEffectPlayer::PlayAt(FxW, FName(EffectId::Domain), WorldScale::TileToWorld(Center.X, Center.Y, Center.Z, TW->Height), FMath::Max(0.25f, Cfg.RadiusUnits / 8.f));
    UE_LOG(LogTemp, Log, TEXT("[Zone] 「%s」生成領域：半徑 %.0f 格、定義「%s」、%s；目前共 %d 個"), *Spell->Name, Cfg.RadiusUnits, *Define.ToString(),
           Cfg.Life == EZoneLife::Timed ? TEXT("限時") : Cfg.Life == EZoneLife::Toggle ? TEXT("開關") : TEXT("扣 MP 維持"), Zones.Num());
}

int32 UZoneSubsystem::DispelAt(const ICombatant& Caster, int32 MyManaPrio)
{
    int32 N = 0;
    for (int32 i = Zones.Num() - 1; i >= 0; --i)
    {
        // 「所在的領域」只看位置（不管領域的對象設定：自己放的、只對友方的也能解）
        const FGridPos P = Caster.GetPosition();
        const float R = Zones[i].State.Config.RadiusUnits * WorldScale::GrainCurrent;
        const float Dx = float(P.X - Zones[i].Center.X), Dz = float(P.Z - Zones[i].Center.Z);
        if (Dx * Dx + Dz * Dz <= R * R && FManaPriority::AtLeast(MyManaPrio, Zones[i].ManaPrio))
        {
            UE_LOG(LogTemp, Log, TEXT("[Zone] 「%s」的領域被解除"), Zones[i].Spell.IsValid() ? *Zones[i].Spell->Name : TEXT("?"));
            Zones.RemoveAt(i); ++N;
        }
    }
    return N;
}

int32 UZoneSubsystem::RemoveOwnedBy(const AActor* Owner, FName KeyFilter, int32 MyManaPrio)
{
    int32 N = 0;
    for (int32 i = Zones.Num() - 1; i >= 0; --i)
    {
        const FZone& Z = Zones[i];
        if (Z.OwnerActor.Get() != Owner || !FManaPriority::AtLeast(MyManaPrio, Z.ManaPrio)) continue;
        if (!KeyFilter.IsNone())
        {
            TArray<FName> Ids;
            if (Z.Spell.IsValid())
            {
                for (const FSpellSlot& S : Z.Spell->Slots) for (const FEngraveData& E : S.LocalEngravings) Ids.Add(E.EngraveId);
                for (const FEngraveData& E : Z.Spell->GlobalEngravings) Ids.Add(E.EngraveId);
            }
            if (!FZoneRules::SkillKeysFromEngraveIds(Ids).Contains(KeyFilter)) continue;
        }
        Zones.RemoveAt(i); ++N;
    }
    return N;
}

void UZoneSubsystem::GrantResist(AActor* Who, float Seconds, int32 ManaPrio)
{
    if (!Who || Seconds <= 0.f) return;
    FResist& R = Resists.FindOrAdd(Who);
    R.Remaining = FMath::Max(R.Remaining, Seconds);
    R.ManaPrio = FMath::Max(R.ManaPrio, ManaPrio);
}

bool UZoneSubsystem::IsResisting(const AActor* Who, int32 ZoneManaPrio) const
{
    const FResist* R = Who ? Resists.Find(const_cast<AActor*>(Who)) : nullptr;
    return R && R->Remaining > 0.f && FManaPriority::AtLeast(R->ManaPrio, ZoneManaPrio);
}

bool UZoneSubsystem::Covers(const FZone& Z, const ICombatant& Who, bool bIncludeOwn) const
{
    USpellCaster* Caster = Z.Caster.Get();
    ICombatant* OwnerC = Caster ? Caster->GetHostCombatant() : nullptr;
    if (!OwnerC) return false;
    const bool bIsOwner = (OwnerC == &Who);
    if (bIsOwner && !bIncludeOwn) return false;
    bool bOk = false;
    switch (Z.State.Config.Targets)
    {
    case EZoneTargets::Enemy: bOk = !bIsOwner && OwnerC->IsHostileTo(Who); break;
    case EZoneTargets::Ally:  bOk = !bIsOwner && !OwnerC->IsHostileTo(Who); break;
    case EZoneTargets::All:   bOk = true; break;
    case EZoneTargets::Self:  bOk = bIsOwner; break;
    }
    if (!bOk) return false;
    if (!bIsOwner && IsResisting(const_cast<ICombatant&>(Who).AsActor(), Z.ManaPrio)) return false;   // 抵擋領域
    const FGridPos P = Who.GetPosition();
    const float R = Z.State.Config.RadiusUnits * WorldScale::GrainCurrent;
    const float Dx = float(P.X - Z.Center.X), Dz = float(P.Z - Z.Center.Z);
    return Dx * Dx + Dz * Dz <= R * R;
}

bool UZoneSubsystem::IsCastBlocked(const ICombatant& Caster, const TArray<FName>& SkillKeys, int32 SkillPriority, int32 SkillManaPrio, FString& OutWhy) const
{
    // 先蒐集「蓋在這個人身上」的封鎖規則（含別人的領域之間的壓制判斷用）；自己的領域不擋自己
    TArray<FZoneBlockRule> Rules; TArray<const FZone*> Src;
    for (const FZone& Z : Zones)
    {
        if (Z.State.Config.BlockKey.IsNone() || !Covers(Z, Caster, false)) continue;
        FZoneBlockRule R; R.OwnerKey = Z.OwnerActor.IsValid() ? Z.OwnerActor->GetUniqueID() : 0; R.Serial = Z.Serial; R.Priority = Z.Priority; R.Key = Z.State.Config.BlockKey; R.ManaPrio = Z.ManaPrio;
        Rules.Add(R); Src.Add(&Z);
    }
    const int32 Hit = FZoneRules::FindBlocking(Rules, SkillKeys, SkillPriority, SkillManaPrio);
    if (Hit == INDEX_NONE) return false;
    const FZone& Z = *Src[Hit];
    OutWhy = FString::Printf(TEXT("領域封鎖：%s的「%s」封鎖了%s"), Z.OwnerActor.IsValid() ? *Z.OwnerActor->GetName() : TEXT("?"),
                             Z.Spell.IsValid() ? *Z.Spell->Name : TEXT("?"), Z.State.Config.BlockKey == FName(TEXT("all")) ? TEXT("所有技能") : Z.State.Config.BlockKey == FName(TEXT("mp_all")) ? TEXT("所有 MP") : *Z.State.Config.BlockKey.ToString());
    return true;
}

TArray<UZoneSubsystem::FZoneInfo> UZoneSubsystem::GetZonesAffecting(const ICombatant& Who) const
{
    TArray<FZoneInfo> Out;
    TArray<FZoneBlockRule> Rules; TArray<int32> RuleOf;   // 封鎖規則在 Rules 裡的位置（只算別人的領域；自己的不擋自己）
    for (int32 i = 0; i < Zones.Num(); ++i)
    {
        const FZone& Z = Zones[i];
        USpellCaster* Caster = Z.Caster.Get();
        ICombatant* OwnerC = Caster ? Caster->GetHostCombatant() : nullptr;
        if (!OwnerC || !Covers(Z, Who, true)) continue;
        FZoneInfo I;
        I.SpellName = Z.Spell.IsValid() ? Z.Spell->Name : FString();
        I.OwnerName = Z.OwnerActor.IsValid() ? Z.OwnerActor->GetName() : FString();
        I.bMine = (OwnerC == &Who);
        I.TimeLeft = Z.State.Config.Life == EZoneLife::Timed ? FMath::Max(0.f, Z.State.Remaining) : -1.f;
        if (!Z.State.Config.BlockKey.IsNone())
        {
            I.BlockText = Z.State.Config.BlockKey == FName(TEXT("all")) ? FString(TEXT("封鎖所有技能")) : Z.State.Config.BlockKey == FName(TEXT("mp_all")) ? FString(TEXT("封鎖所有 MP")) : FString::Printf(TEXT("封鎖 %s"), *Z.State.Config.BlockKey.ToString());
            if (!I.bMine)
            {
                FZoneBlockRule R; R.OwnerKey = Z.OwnerActor.IsValid() ? Z.OwnerActor->GetUniqueID() : 0; R.Serial = Z.Serial; R.Priority = Z.Priority; R.Key = Z.State.Config.BlockKey;
                RuleOf.Add(Out.Num()); Rules.Add(R);
            }
        }
        Out.Add(I);
    }
    for (int32 k = 0; k < Rules.Num(); ++k) Out[RuleOf[k]].bBlockSuppressed = FZoneRules::IsSuppressed(Rules, k);
    return Out;
}

void UZoneSubsystem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    for (auto It = Resists.CreateIterator(); It; ++It)
    {
        It->Value.Remaining -= DeltaTime;
        if (It->Value.Remaining <= 0.f || !It->Key.IsValid()) It.RemoveCurrent();
    }
    if (Zones.IsEmpty()) return;
    UWorld* W = GetWorld();
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    if (!Reg) return;
    const TArray<ICombatant*> All = Reg->GetAllAlive();

    for (int32 zi = Zones.Num() - 1; zi >= 0; --zi)
    {
        FZone& Z = Zones[zi];
        USpellCaster* Caster = Z.Caster.Get();
        ISpellCasterHost* Host = Caster ? Caster->GetHost() : nullptr;
        ICombatant* OwnerC = Host ? &Host->HostCombatant() : nullptr;
        if (!Caster || !OwnerC || !OwnerC->IsAlive()) { Zones.RemoveAt(zi); continue; }   // 擁有者沒了，領域跟著消失

        // 錨點
        if (Z.State.Config.Anchor == EZoneAnchor::Caster) Z.Center = OwnerC->GetPosition();
        else if (Z.State.Config.Anchor == EZoneAnchor::Target)
        {
            if (AActor* A = Z.AnchorActor.Get())
            {
                ICombatant* T = Reg->FindByActor(A);
                if (!T || !T->IsAlive()) { Zones.RemoveAt(zi); continue; }   // 目標沒了
                Z.Center = T->GetPosition();
            }
        }

        // 範圍內符合對象的實體
        const float RadiusTiles = Z.State.Config.RadiusUnits * WorldScale::GrainCurrent;
        TArray<int32> Inside;
        TMap<int32, ICombatant*> ById;
        for (ICombatant* C : All)
        {
            if (!C || !C->IsAlive()) continue;
            const bool bIsOwner = (C == OwnerC);
            bool bOk = false;
            switch (Z.State.Config.Targets)
            {
            case EZoneTargets::Enemy: bOk = !bIsOwner && OwnerC->IsHostileTo(*C); break;
            case EZoneTargets::Ally:  bOk = !bIsOwner && !OwnerC->IsHostileTo(*C); break;
            case EZoneTargets::All:   bOk = true; break;
            case EZoneTargets::Self:  bOk = bIsOwner; break;
            }
            if (!bOk) continue;
            if (!bIsOwner && IsResisting(C->AsActor(), Z.ManaPrio)) continue;   // 抵擋領域
            const FGridPos P = C->GetPosition();
            const float Dx = float(P.X - Z.Center.X), Dz = float(P.Z - Z.Center.Z);
            if (Dx * Dx + Dz * Dz > RadiusTiles * RadiusTiles) continue;
            const int32 Id = C->AsElementalTarget()->GetEntityId();
            Inside.Add(Id); ById.Add(Id, C);
        }

        // 持續扣 MP：每累積 1 秒收一次維持費，付不出來就消失
        if (Z.State.Config.Life == EZoneLife::Mp)
        {
            Z.UpkeepAccum += DeltaTime;
            while (Z.UpkeepAccum >= 1.f)
            {
                Z.UpkeepAccum -= 1.f;
                if (!Caster->PayZoneUpkeep(Z.State.Config.MpPerSecond))
                {
                    UE_LOG(LogTemp, Log, TEXT("[Zone] 「%s」的領域沒有 MP 維持，消失"), Z.Spell.IsValid() ? *Z.Spell->Name : TEXT("?"));
                    Z.State.Remaining = 0.f; Z.State.Config.Life = EZoneLife::Timed;   // 下面的壽命檢查會收掉
                    break;
                }
            }
        }

        FZoneEvents Ev;
        const bool bAlive = FZoneRules::Step(Z.State, DeltaTime, Inside, Ev);

        auto Fire = [&](const TArray<int32>& Ids)
        {
            for (int32 Id : Ids)
                if (ICombatant** C = ById.Find(Id))
                    if (!Z.Define.IsNone() && Z.Spell.IsValid()) Caster->RunDefineForEvent(*Z.Spell, Z.Define, **C);
        };
        Fire(Ev.Enter); Fire(Ev.Tick);
        // 離開的人已經不在 Inside 裡：要另外從全部實體找
        for (int32 Id : Ev.Exit)
            for (ICombatant* C : All)
                if (C && C->AsElementalTarget()->GetEntityId() == Id)
                {
                    if (!Z.Define.IsNone() && Z.Spell.IsValid()) Caster->RunDefineForEvent(*Z.Spell, Z.Define, *C);
                    break;
                }

        if (!bAlive) Zones.RemoveAt(zi);
    }
}
