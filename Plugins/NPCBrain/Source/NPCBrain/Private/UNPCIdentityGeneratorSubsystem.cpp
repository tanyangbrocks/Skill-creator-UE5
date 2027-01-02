#include "UNPCIdentityGeneratorSubsystem.h"
#include "DiagLog.h"
#include "NPCNaming.h"
#include "UNPCBrainSubsystem.h"
#include "NPCBrainSettings.h"
#include "JsonObjectConverter.h"
#include "RaceRegistry.h"

UNPCIdentityGeneratorSubsystem* UNPCIdentityGeneratorSubsystem::Get(const UObject* WorldCtx)
{
	if (!WorldCtx) { SC_EXIT(NpcExit, "UNPCIdentityGeneratorSubsystem::Get", "WorldCtx"); return nullptr; }
	const UWorld* World = GEngine->GetWorldFromContextObject(
		WorldCtx, EGetWorldErrorMode::ReturnNull);
	return World ? World->GetSubsystem<UNPCIdentityGeneratorSubsystem>() : nullptr;
}

bool UNPCIdentityGeneratorSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

void UNPCIdentityGeneratorSubsystem::LoadOrGenerate(FName NPCId, FName SubtypeId, FOnIdentityReady OnReady)
{
	FNPCIdentity Existing;
	if (FNPCIdentity::Load(NPCId, Existing))
	{
		OnReady.ExecuteIfBound(Existing);
		SC_EXIT(NpcExit, "UNPCIdentityGeneratorSubsystem::LoadOrGenerate", "FNPCIdentity_Load_NPCId_Existing");
		return;
	}

	RequestGeneration(NPCId, SubtypeId, OnReady);
}

FName UNPCIdentityGeneratorSubsystem::PickRandomRaceId()
{
	// 不再讓 LLM 自由發明種族名稱：直接從 FRaceRegistry（W-10 角色創建用，164 種）
	// 隨機抽一個，跟玩家角色創建系統共用同一份種族表（docs/plan-base-npc-system.md §三）。
	TArray<FName> AllRaceIds;
	for (const FRaceSystemDefinition& System : FRaceRegistry::AllSystems())
		for (const FRaceDefinition* Race : FRaceRegistry::RacesInSystem(System.SystemId))
			if (Race) AllRaceIds.Add(Race->Id);

	if (AllRaceIds.IsEmpty()) { SC_EXIT(NpcExit, "UNPCIdentityGeneratorSubsystem::PickRandomRaceId", "AllRaceIds_IsEmpty"); return NAME_None; }
	return AllRaceIds[FMath::RandRange(0, AllRaceIds.Num() - 1)];
}

void UNPCIdentityGeneratorSubsystem::RequestGeneration(FName NPCId, FName SubtypeId, FOnIdentityReady OnReady)
{
	UNPCBrainSubsystem* Brain = UNPCBrainSubsystem::Get(this);
	if (!Brain)
	{
		SC_DIAG(NPCIdentityGeneratorSubsystem, Warn, TEXT("NPCBrain: brain subsystem unavailable for '%s' — using fallback identity"), *NPCId.ToString());
		MakeFallbackIdentity(NPCId, SubtypeId, OnReady);   // 沒有大腦也要有身份：否則 NPC 沒有模型、物品與名字（2026-12-27）
		SC_EXIT(NpcExit, "UNPCIdentityGeneratorSubsystem::RequestGeneration", "Brain");
		return;
	}

	const FName RaceId = PickRandomRaceId();
	const FRaceDefinition* RaceDef = FRaceRegistry::Find(RaceId);

	const UNPCBrainSettings* S = UNPCBrainSettings::Get();

	TArray<FNPCMessage> Messages;
	FNPCMessage Sys;
	Sys.Role    = ENPCMessageRole::System;
	Sys.Content = S->WorldviewSystemPrompt;
	Messages.Add(Sys);

	// 把抽到的種族設定餵進 prompt，讓生成的背景故事符合該種族的既定描述
	// （docs/plan-base-npc-system.md §三第 3 點）
	FNPCMessage User;
	User.Role = ENPCMessageRole::User;
	User.Content = RaceDef
		? FString::Printf(TEXT("請生成一位新 NPC 的身分。這名 NPC 的種族是「%s」：%s"),
			*RaceDef->DisplayName.ToString(), *RaceDef->Description.ToString())
		: TEXT("請生成一位新 NPC 的身分。");
	Messages.Add(User);

	FOnInferenceComplete OnComplete;
	OnComplete.BindLambda([this, NPCId, SubtypeId, RaceId, OnReady](const FString& Response)
	{
		ParseAndSave(NPCId, SubtypeId, RaceId, Response, OnReady);
	});

	FOnInferenceError OnError;
	OnError.BindLambda([this, NPCId, SubtypeId, OnReady](int32 Code, const FString& Err)
	{
		SC_DIAG(NPCIdentityGeneratorSubsystem, Warn, TEXT("NPCBrain: identity generation failed for '%s': [%d] %s — using fallback identity"),
			*NPCId.ToString(), Code, *Err);
		MakeFallbackIdentity(NPCId, SubtypeId, OnReady);   // LLM 失敗也要有身份（2026-12-27）
	});

	Brain->SendMessages(Messages, OnComplete, OnError);
}

// 沒有 LLM（或生成失敗）時的備援身份：隨機種族、隨機組合的名字（依身份風格）、身份名稱來自子類表。
// 這樣沒有大腦的環境（獨立執行檔沒開 LLM 伺服器）NPC 一樣能出現、有模型、有物品與名字。
void UNPCIdentityGeneratorSubsystem::MakeFallbackIdentity(FName NPCId, FName SubtypeId, FOnIdentityReady OnReady)
{
	FNPCIdentity Identity;
	Identity.NPCId     = NPCId;
	Identity.SubtypeId = SubtypeId;
	Identity.RaceId    = PickRandomRaceId();
	const FRaceDefinition* RaceDef = FRaceRegistry::Find(Identity.RaceId);
	Identity.Species   = RaceDef ? RaceDef->DisplayName.ToString() : TEXT("人類");
	Identity.Role      = NPCName::RoleTitle(SubtypeId, TEXT(""));
	Identity.Name      = NPCName::Compose(SubtypeId, Identity.RaceId, FCrc::StrCrc32(*NPCId.ToString()));
	Identity.Backstory = TEXT("（沒有大腦生成的背景，備援身份）");
	Identity.Save();
	OnReady.ExecuteIfBound(Identity);
}

void UNPCIdentityGeneratorSubsystem::ParseAndSave(
	FName NPCId, FName SubtypeId, FName RaceId, const FString& LlmResponseJson, FOnIdentityReady OnReady)
{
	FNPCIdentity Identity;
	Identity.NPCId     = NPCId;
	Identity.SubtypeId = SubtypeId;
	Identity.RaceId    = RaceId;

	// LLM JSON 回應不包含 npcId/subtypeId/raceId 這些 key，JsonObjectStringToUStruct 只會
	// 設定 JSON 裡實際出現的欄位，上面預先設好的三個值不會被覆寫。
	if (!FJsonObjectConverter::JsonObjectStringToUStruct(LlmResponseJson, &Identity, 0, 0))
	{
		SC_DIAG(NPCIdentityGeneratorSubsystem, Warn, TEXT("NPCBrain: failed to parse identity JSON for '%s'. Raw response: %s — using fallback identity"),
			*NPCId.ToString(), *LlmResponseJson);
		MakeFallbackIdentity(NPCId, SubtypeId, OnReady);
		SC_EXIT(NpcExit, "UNPCIdentityGeneratorSubsystem::ParseAndSave", "FJsonObjectConverter_JsonObjectStringToUStruct_LlmRespon");
		return;
	}

	if (!Identity.Save())
	{
		SC_DIAG(NPCIdentityGeneratorSubsystem, Error, TEXT("NPCBrain: failed to save identity for '%s'"),
			*NPCId.ToString());
	}

	OnReady.ExecuteIfBound(Identity);
}
