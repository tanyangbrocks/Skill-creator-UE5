#include "UI/SkEdDocument.h"
#include "DiagLog.h"

#include "HAL/PlatformTime.h"

#include "Adapter/SkEdGraphConvert.h"
#include "Model/SkEdLayoutDoc.h"
#include "Model/SkEdStyle.h"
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
	++Revision;
	PopNewIssues();
	OnChanged.Broadcast();
}

void FSkEdDocument::EnsureCaches()
{
	if (CacheRevision == Revision)
	{
		SC_EXIT(SkEdExit, "FSkEdDocument::EnsureCaches", "CacheRevision_Revision");
		return;
	}
	CacheRevision = Revision;
	ActiveCache = SkEd::ActiveNodes(Graph);
	IssueCache = SkEd::ValidateGraph(Graph, Catalog, ManaTypeLimit);
	BadCache.clear();
	for (const SkEd::Issue& I : IssueCache)
	{
		if (I.Severity == 'e' && I.NodeId != 0)
		{
			BadCache.insert(I.NodeId);
		}
	}
	ChainColor.clear();
	for (const SkEd::Node& N : Graph.Nodes)
	{
		if (N.Kind == "Energy" && !N.Mana.empty())
		{
			const uint32 Color = SkEd::Style::ManaColor(N.Mana.front());
			for (int Id : SkEd::ChainOf(Graph, N.Id))
			{
				ChainColor.emplace(Id, Color);   // 第一個傳到的顏色優先
			}
		}
	}
}

void FSkEdDocument::PopNewIssues(bool bSilent)
{
	EnsureCaches();
	TSet<FString> Now_;
	for (const SkEd::Issue& I : IssueCache)
	{
		const FString Key = FString(I.Severity == 'e' ? TEXT("e") : TEXT("w")) + SkEd::ToFString(I.Message);
		Now_.Add(Key);
		if (!bSilent && !LastIssueKeys.Contains(Key))
		{
			PushToast(FString(I.Severity == 'e' ? TEXT("錯誤：") : TEXT("警告：")) + SkEd::ToFString(I.Message), I.Severity == 'e');
		}
	}
	LastIssueKeys = MoveTemp(Now_);
}

bool FSkEdDocument::Undo() { return Step(History.Undo(Graph), true); }
bool FSkEdDocument::Redo() { return Step(History.Redo(Graph), false); }

bool FSkEdDocument::Step(bool bDone, bool bUndo)
{
	if (!bDone)
	{
		PushToast(bUndo ? TEXT("沒有更早的步驟") : TEXT("沒有可重做的步驟"));
		SC_EXIT(SkEdExit, "FSkEdDocument::Step", "bDone");
		return false;
	}
	if (!Graph.FindNode(SelectedNode))
	{
		SelectedNode = 0;
	}
	bDirty = true;
	Message.Reset();
	++Revision;
	PopNewIssues();
	OnChanged.Broadcast();
	return true;
}

void FSkEdDocument::Relayout()
{
	// 節點大小由 Slate 排版量出來、畫布每幀寫回（Node.W/H），這裡不能再用預設大小覆蓋
	SkEd::RelayoutGraph(Graph, SkEd::MeasureFn());
}

bool FSkEdDocument::Report(const SkEd::OpResult& Result)
{
	if (Result.bOk)
	{
		Message.Reset();
		SC_EXIT(SkEdExit, "FSkEdDocument::Report", "Result_bOk");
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
	Toast.Expire = Now() + 2.0;   // 原型：所有提示 2 秒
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
		SC_EXIT(SkEdExit, "FSkEdDocument::LoadFromEngine", "SkEd_FromEngineGraph_EngineGraph_Contents_Catalog_Loaded");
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
	++Revision;
	PopNewIssues(true);
	for (const FString& W : Report.Warnings)
	{
		PushToast(W);
	}
	OnChanged.Broadcast();
	return true;
}

bool FSkEdDocument::GroupHasContent(int32 Index) const
{
	if (Index == ActiveGroup)
	{
		SC_EXIT(SkEdExit, "FSkEdDocument::GroupHasContent", "Index_ActiveGroup");
		return !Graph.Nodes.empty();
	}
	return Index >= 0 && Index < GroupCount && Groups[Index].bUsed && !Groups[Index].Graph.Nodes.empty();
}

bool FSkEdDocument::SwitchGroup(int32 Index)
{
	if (Index < 0 || Index >= GroupCount || Index == ActiveGroup)
	{
		SC_EXIT(SkEdExit, "FSkEdDocument::SwitchGroup", "Index_0_Index_GroupCount_Index_ActiveGroup");
		return false;
	}
	FGroupState& Cur = Groups[ActiveGroup];
	Cur.bUsed = true;
	Cur.Graph = Graph;
	Cur.History = History;
	Cur.SkillName = SkillName;
	Cur.bDirty = bDirty;
	Cur.bEverSaved = bEverSaved;

	FGroupState& To = Groups[Index];
	if (To.bUsed)
	{
		Graph = To.Graph;
		History = To.History;
		SkillName = To.SkillName;
		bDirty = To.bDirty;
		bEverSaved = To.bEverSaved;
	}
	else
	{
		Graph = SkEd::Graph();
		History.Reset(Graph);
		SkillName.Reset();
		bDirty = false;
		bEverSaved = false;
	}
	ActiveGroup = Index;
	SelectedNode = 0;
	HotNode = 0;
	SpawnTimes.Empty();
	FxQueue.Empty();
	Message.Reset();
	++Revision;
	PopNewIssues(true);
	PushToast(FString::Printf(TEXT("技能組 %d"), Index + 1));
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
		SC_EXIT(SkEdExit, "FSkEdDocument::TrySave", "Errors_Num_0");
		return Errors;
	}
	FSpellGraph EngineGraph;
	FSpellGraphContents Contents;
	SkEd::FConvertReport Report;
	if (!SkEd::ToEngineGraph(Graph, Catalog, EngineGraph, Contents, Report))
	{
		SC_EXIT(SkEdExit, "FSkEdDocument::TrySave", "SkEd_ToEngineGraph_Graph_Catalog_EngineGraph_Contents_Re");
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
		SC_EXIT(SkEdExit, "FSkEdDocument::TrySave", "Errors_Num_0");
		return Errors;
	}
	if (!FSkEdHost::OnSave().IsBound())
	{
		Errors.Add(TEXT("遊戲端還沒有提供儲存介面（FSkEdHost::OnSave）"));
		SC_EXIT(SkEdExit, "FSkEdDocument::TrySave", "FSkEdHost_OnSave_IsBound");
		return Errors;
	}
	const FString Layout = SkEd::ToFString(SkEd::SerializeLayout(Graph));
	if (!FSkEdHost::OnSave().Execute(EngineGraph, Contents, SkillName, Layout))
	{
		Errors.Add(TEXT("遊戲端沒有存成功"));
		SC_EXIT(SkEdExit, "FSkEdDocument::TrySave", "FSkEdHost_OnSave_Execute_EngineGraph_Contents_SkillName_");
		return Errors;
	}
	bDirty = false;
	bEverSaved = true;
	for (const FString& W : Report.Warnings)
	{
		PushToast(W);
	}
	// 儲存成功不跳訊息（2026-12-31 你定案）：面板直接跳回技能整構列表
	return Errors;
}

void FSkEdDocument::ClearAll()
{
	Graph = SkEd::Graph();
	SelectedNode = 0;
	Commit();
	PushToast(TEXT("已清空"));
}
