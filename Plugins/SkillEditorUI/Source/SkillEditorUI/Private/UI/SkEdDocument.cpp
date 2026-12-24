#include "UI/SkEdDocument.h"

#include "HAL/PlatformTime.h"

#include "Adapter/SkEdGraphConvert.h"
#include "Model/SkEdLayoutDoc.h"
#include "Model/SkEdValidate.h"
#include "SkEdHostApi.h"

FSkEdDocument::FSkEdDocument()
{
	Graph = SkEd::MakeStarterGraph();
	History.Reset(Graph);
	PlayerLevel = FSkEdHost::Options().PlayerLevel;
	ManaTypeLimit = FSkEdHost::Options().ManaTypeLimit;
}

double FSkEdDocument::Now()
{
	return FPlatformTime::Seconds();
}

void FSkEdDocument::Commit()
{
	History.Commit(Graph);
	bDirty = true;
	OnChanged.Broadcast();
}

bool FSkEdDocument::Undo() { return Step(History.Undo(Graph)); }
bool FSkEdDocument::Redo() { return Step(History.Redo(Graph)); }

bool FSkEdDocument::Step(bool bDone)
{
	if (!bDone)
	{
		PushToast(TEXT("沒有更多步驟了"));
		return false;
	}
	if (!Graph.FindNode(SelectedNode))
	{
		SelectedNode = 0;
	}
	bDirty = true;
	Message.Reset();
	OnChanged.Broadcast();
	return true;
}

void FSkEdDocument::Relayout()
{
	SkEd::RelayoutGraph(Graph, SkEd::DefaultMeasure);
}

bool FSkEdDocument::Report(const SkEd::OpResult& Result)
{
	if (Result.bOk)
	{
		Message.Reset();
		return true;
	}
	Message = SkEd::ToFString(Result.Message);
	PushToast(Message, true);
	return false;
}

void FSkEdDocument::PushToast(const FString& Text, bool bError)
{
	FSkEdToast Toast;
	Toast.Text = Text;
	Toast.bError = bError;
	Toast.Expire = Now() + (bError ? 4.5 : 2.5);
	Toasts.Add(Toast);
	if (Toasts.Num() > 5)
	{
		Toasts.RemoveAt(0);
	}
	OnChanged.Broadcast();
}

void FSkEdDocument::MarkSpawn(int32 NodeId)
{
	SpawnTimes.Add(NodeId, Now());
}

void FSkEdDocument::MarkQuake()
{
	QuakeStart = Now();
}

bool FSkEdDocument::LoadFromEngine(const FSpellGraph& EngineGraph, const FSpellGraphContents& Contents, const FString& Name, const FString& LayoutJson)
{
	SkEd::Graph Loaded;
	SkEd::FConvertReport Report;
	if (!SkEd::FromEngineGraph(EngineGraph, Contents, Catalog, Loaded, Report))
	{
		Message = Report.Errors.Num() > 0 ? Report.Errors[0] : FString(TEXT("載入失敗"));
		return false;
	}
	// 引擎資料沒有座標：沒有上游的根節點橫向排開（同網頁原型載入時的做法），其餘依排版規則
	int RootIndex = 0;
	for (SkEd::Node& N : Loaded.Nodes)
	{
		if (!SkEd::ParentOf(Loaded, N.Id))
		{
			N.X = 80.f + static_cast<float>(RootIndex) * 520.f;
			N.Y = 60.f;
			++RootIndex;
		}
	}
	SkEd::RelayoutGraph(Loaded, SkEd::DefaultMeasure);
	if (!LayoutJson.IsEmpty())
	{
		std::vector<std::string> Warnings;
		std::string Error;
		if (!SkEd::ApplyLayout(SkEd::ToStd(LayoutJson), Loaded, Warnings, Error))
		{
			PushToast(TEXT("版面檔讀不了，已改用自動排版"), true);
		}
	}
	Graph = Loaded;
	SkillName = Name;
	SelectedNode = 0;
	History.Reset(Graph);
	bDirty = false;
	bEverSaved = true;
	Message.Reset();
	for (const FString& W : Report.Warnings)
	{
		PushToast(W);
	}
	OnChanged.Broadcast();
	return true;
}

TArray<FString> FSkEdDocument::TrySave()
{
	TArray<FString> Errors;
	for (const SkEd::Issue& Issue : SkEd::ValidateGraph(Graph, Catalog, ManaTypeLimit))
	{
		if (Issue.Severity == 'e')
		{
			Errors.Add(SkEd::ToFString(Issue.Message));
		}
	}
	if (SkillName.TrimStartAndEnd().IsEmpty())
	{
		Errors.Insert(TEXT("技能整構名稱必填"), 0);
	}
	if (Errors.Num() > 0)
	{
		return Errors;
	}
	FSpellGraph EngineGraph;
	FSpellGraphContents Contents;
	SkEd::FConvertReport Report;
	if (!SkEd::ToEngineGraph(Graph, Catalog, EngineGraph, Contents, Report))
	{
		return Report.Errors.Num() > 0 ? Report.Errors : TArray<FString>{ TEXT("轉成引擎格式失敗") };
	}
	for (const FGraphIssue& Issue : EngineGraph.Validate(ManaTypeLimit))
	{
		if (Issue.Severity == EGraphIssueSeverity::Error)
		{
			Errors.Add(Issue.Message);
		}
	}
	if (Errors.Num() > 0)
	{
		return Errors;
	}
	if (!FSkEdHost::OnSave().IsBound())
	{
		Errors.Add(TEXT("遊戲端還沒有提供儲存介面（FSkEdHost::OnSave）"));
		return Errors;
	}
	const FString Layout = SkEd::ToFString(SkEd::SerializeLayout(Graph));
	if (!FSkEdHost::OnSave().Execute(EngineGraph, Contents, SkillName, Layout))
	{
		Errors.Add(TEXT("遊戲端沒有存成功"));
		return Errors;
	}
	bDirty = false;
	bEverSaved = true;
	for (const FString& W : Report.Warnings)
	{
		PushToast(W);
	}
	PushToast(FString::Printf(TEXT("已儲存「%s」"), *SkillName));
	return Errors;
}

void FSkEdDocument::ClearAll()
{
	Graph = SkEd::Graph();
	SelectedNode = 0;
	Commit();
	PushToast(TEXT("已清空"));
}
