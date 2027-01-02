// 各生物的 ICapturable 實作（2027-01-02；docs/plan-生物捕捉系統.md §三）：獸、NPC；小生物在 ACritter.cpp。
#include "ABeastCharacter.h"
#include "DiagLog.h"
#include "ANPCCharacter.h"
#include "ACritter.h"
#include "AEnemyManager.h"
#include "JsonObjectConverter.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Engine/World.h"

namespace
{
    std::string U8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
    FString Json(const UStruct* Def, const void* Data)
    {
        FString Out;
        FJsonObjectConverter::UStructToJsonObjectString(Def, Data, Out, 0, 0, 0, nullptr, false);
        return Out;
    }
}

ICapturable* CaptureUtil::AsCapturable(AActor* A)
{
    if (!A || !IsValid(A)) { SC_EXIT(RuntimeExit, "CaptureUtil::AsCapturable", "A_IsValid_A"); return nullptr; }
    ICapturable* C = nullptr;
    if (ABeastCharacter* B = Cast<ABeastCharacter>(A)) { if (B->IsAlive()) C = B; }
    else if (ANPCCharacter* N = Cast<ANPCCharacter>(A)) { if (N->IsAlive()) C = N; }
    else if (ACritter* K = Cast<ACritter>(A)) C = K;
    return (C && C->IsCapturable()) ? C : nullptr;
}

// ══ 獸 ══
FName ABeastCharacter::GetTierId() const
{
    if (!TierId.IsNone()) { SC_EXIT(RuntimeExit, "ABeastCharacter::GetTierId", "TierId_IsNone"); return TierId; }
    if (Category == ESpawnCategory::Boss) { SC_EXIT(RuntimeExit, "ABeastCharacter::GetTierId", "Category_ESpawnCategory_Boss"); return TEXT("tier_4"); }
    if (Category == ESpawnCategory::Named) { SC_EXIT(RuntimeExit, "ABeastCharacter::GetTierId", "Category_ESpawnCategory_Named"); return TEXT("tier_3"); }
    switch (Type)
    {
    case EEnemyType::Heavy:  return TEXT("tier_3");
    case EEnemyType::Patrol: return TEXT("tier_2");
    default:                 return TEXT("tier_1");   // 近戰、遠程
    }
}
FName ABeastCharacter::GetCaptureSpeciesId() const
{
    FString T = StaticEnum<EEnemyType>() ? StaticEnum<EEnemyType>()->GetNameStringByValue(static_cast<int64>(Type)) : FString(TEXT("melee"));
    return FName(*(FString(TEXT("beast_")) + T.ToLower()));
}
FString ABeastCharacter::GetCaptureDisplayName() const
{
    const FString Given = GetDisplayLabel();
    if (!Given.IsEmpty()) { SC_EXIT(RuntimeExit, "ABeastCharacter::GetCaptureDisplayName", "Given_IsEmpty"); return Given; }
    FString TypeName, KindName;
    if (const UEnum* ET = StaticEnum<EEnemyType>()) TypeName = ET->GetDisplayNameTextByValue(static_cast<int64>(Type)).ToString();
    if (const UEnum* EK = StaticEnum<EBeastKind>()) KindName = EK->GetDisplayNameTextByValue(static_cast<int64>(BeastKind)).ToString();
    return TypeName + KindName;
}
float ABeastCharacter::GetCaptureLimit() const
{
    const Capture::FTier* T = Capture::FindTier(U8(GetTierId().ToString()));
    return T ? T->Limit : 0.3f;
}
FName ABeastCharacter::GetCaptureCurveId() const
{
    const Capture::FTier* T = Capture::FindTier(U8(GetTierId().ToString()));
    return T ? FName(UTF8_TO_TCHAR(T->CurveId.c_str())) : FName(TEXT("standard"));
}
void ABeastCharacter::OnCaptureBegin(float Seconds) { if (GetWorld()) CaptureBoundUntil = GetWorld()->GetTimeSeconds() + Seconds; }
void ABeastCharacter::OnCaptureFailed(AActor*)
{
    CaptureBoundUntil = 0.0;
    // 掙脫後對玩家敵對 30 秒（本來就敵對的不變；中立的 30 秒後恢復原本的）
    const EHostility Prev = Hostility;
    Hostility = EHostility::Hostile;
    if (Prev != EHostility::Hostile && GetWorld())
    {
        TWeakObjectPtr<ABeastCharacter> Weak(this);
        GetWorldTimerManager().SetTimer(CaptureHostileTimer, FTimerDelegate::CreateLambda([Weak, Prev]() { if (ABeastCharacter* B = Weak.Get()) B->Hostility = Prev; }), Capture::FailHostileSeconds, false);
    }
}
void ABeastCharacter::OnCaptureSucceeded(AActor*)
{
    if (GetWorld())
        for (TActorIterator<AEnemyManager> It(GetWorld()); It; ++It) { It->ReleaseCaptured(this); return; }
    Destroy();
}
void ABeastCharacter::FillCompanionRecord(Companion::FRecord& Out) const
{
    Out.SpeciesId = U8(GetCaptureSpeciesId().ToString());
    Out.Category = "beast";
    Out.DisplayName = U8(GetCaptureDisplayName());
    Out.TierId = U8(GetTierId().ToString());
    Out.Level = 1;
    Out.Hp = Hp; Out.MaxHp = MaxHp;
    Out.StatsBlob = U8(Json(FCharacterStats::StaticStruct(), &Stats));
}

// ══ NPC ══
FName ANPCCharacter::GetCaptureSpeciesId() const
{
    return SubtypeId.IsNone() ? FName(TEXT("npc")) : FName(*(FString(TEXT("npc_")) + SubtypeId.ToString().ToLower()));
}
FString ANPCCharacter::GetCaptureDisplayName() const { return GetDisplayLabel(); }
float   ANPCCharacter::GetCaptureLimit() const { return Capture::NpcLimit(GetNpcLevel()); }
FName   ANPCCharacter::GetCaptureCurveId() const { return TEXT("standard"); }
void    ANPCCharacter::OnCaptureBegin(float Seconds) { if (GetWorld()) CaptureBoundUntil = GetWorld()->GetTimeSeconds() + Seconds; }
void ANPCCharacter::OnCaptureFailed(AActor*)
{
    CaptureBoundUntil = 0.0;
    AddAffection(Capture::NpcFailAffection);   // 好感 −20
    Disposition = ENPCDisposition::Hostile;    // 翻臉（逃跑版本看性格，之後再分）
}
void ANPCCharacter::OnCaptureSucceeded(AActor*) { Destroy(); }
void ANPCCharacter::FillCompanionRecord(Companion::FRecord& Out) const
{
    Out.SpeciesId = U8(GetCaptureSpeciesId().ToString());
    Out.Category = "npc";
    Out.DisplayName = U8(GetCaptureDisplayName());
    Out.Level = GetNpcLevel();
    Out.Hp = Hp; Out.MaxHp = MaxHp;
    Out.StatsBlob = U8(Json(FCharacterStats::StaticStruct(), &Stats));
    Out.IdentityBlob = U8(Json(FNPCIdentity::StaticStruct(), &Identity));   // NPC 完整資料（名字、性格、背景…）；釋放時用來還原
}
