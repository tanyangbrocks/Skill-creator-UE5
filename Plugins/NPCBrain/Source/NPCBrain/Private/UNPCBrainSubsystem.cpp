#include "UNPCBrainSubsystem.h"
#include "DiagLog.h"
#include "NPCBrainSettings.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Containers/Ticker.h"

UNPCBrainSubsystem* UNPCBrainSubsystem::Get(const UObject* WorldCtx)
{
	if (!WorldCtx) { SC_EXIT(NpcExit, "UNPCBrainSubsystem::Get", "WorldCtx"); return nullptr; }
	const UWorld* World = GEngine->GetWorldFromContextObject(
		WorldCtx, EGetWorldErrorMode::ReturnNull);
	return World ? World->GetSubsystem<UNPCBrainSubsystem>() : nullptr;
}

bool UNPCBrainSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

void UNPCBrainSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	const UNPCBrainSettings* S = UNPCBrainSettings::Get();
	if (!S->bAutoLaunchServer) { SC_EXIT(NpcExit, "UNPCBrainSubsystem::Initialize", "S_bAutoLaunchServer"); return; }

	if (!ServerProcess.Launch(S->LlamaServerExePath, S->ModelPath,
	                          S->Port, S->ContextSize, S->NumThreads))
	{
		SC_DIAG(NPCBrainSubsystem, Warn, TEXT("NPCBrain: Server launch failed — check Project Settings > NPC Brain"));
		return;
	}

	InferenceClient.Configure(ServerProcess.GetBaseUrl());
	ReadyPollEndTime = FPlatformTime::Seconds() + S->ReadyTimeoutSeconds;

	// Poll /health every 0.5s until server is ready or timeout
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UNPCBrainSubsystem::PollServerTick), 0.5f);
}

void UNPCBrainSubsystem::Deinitialize()
{
	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}
	ServerProcess.Shutdown();
	Super::Deinitialize();
}

bool UNPCBrainSubsystem::PollServerTick(float /*DeltaTime*/)
{
	if (bServerReady) { SC_EXIT(NpcExit, "UNPCBrainSubsystem::PollServerTick", "bServerReady"); return false; }

	if (FPlatformTime::Seconds() > ReadyPollEndTime)
	{
		SC_DIAG(NPCBrainSubsystem, Error, TEXT("NPCBrain: Server did not become ready within timeout. "
		            "Check llama-server output or increase ReadyTimeoutSeconds."));
		TickerHandle.Reset();
		SC_EXIT(NpcExit, "UNPCBrainSubsystem::PollServerTick", "FPlatformTime_Seconds_ReadyPollEndTime");
		return false;
	}

	if (!ServerProcess.IsRunning())
	{
		SC_DIAG(NPCBrainSubsystem, Error, TEXT("NPCBrain: llama-server process exited unexpectedly."));
		TickerHandle.Reset();
		SC_EXIT(NpcExit, "UNPCBrainSubsystem::PollServerTick", "ServerProcess_IsRunning");
		return false;
	}

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req =
		FHttpModule::Get().CreateRequest();
	Req->SetURL(ServerProcess.GetBaseUrl() + TEXT("/health"));
	Req->SetVerb(TEXT("GET"));
	Req->SetTimeout(1.0f);

	// BindWeakLambda: lambda won't fire if this UObject is GC'd
	// 不在 lambda 中直接移除 TickerHandle（可能此時 Deinitialize 已 Reset），
	// 改為只設 bServerReady，下一個 PollServerTick 偵測後自行 return false 移除
	Req->OnProcessRequestComplete().BindWeakLambda(this,
		[this](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOK)
		{
			if (bServerReady) { SC_EXIT(NpcExit, "UNPCBrainSubsystem::PollServerTick", "bServerReady"); return; }
			if (bOK && Resp && Resp->GetResponseCode() == 200)
			{
				bServerReady = true;
				SC_DIAG(NPCBrainSubsystem, Info, TEXT("NPCBrain: Server ready — LLM inference available"));
				OnServerReady.Broadcast();
			}
		});

	Req->ProcessRequest();
	return true; // Keep ticking
}

void UNPCBrainSubsystem::SendMessages(
	const TArray<FNPCMessage>& Messages,
	FOnInferenceComplete       OnComplete,
	FOnInferenceError          OnError,
	float Temperature,
	int32 MaxTokens)
{
	if (!bServerReady)
	{
		OnError.ExecuteIfBound(503, TEXT("NPCBrain: server not ready yet"));
		SC_EXIT(NpcExit, "UNPCBrainSubsystem::SendMessages", "bServerReady");
		return;
	}
	InferenceClient.SendMessages(Messages, MoveTemp(OnComplete), MoveTemp(OnError),
	                              Temperature, MaxTokens);
}
