#include "SkEdGraphConvert.h"
#include "DiagLog.h"

#include "SkEdEngineCatalog.h"
#include "SkEdExprConvert.h"
#include "SkEdStrings.h"
#include "Model/SkEdOps.h"
#include "Model/SkEdView.h"

namespace SkEd
{
	namespace
	{
		bool KindToEnum(const std::string& Kind, EGraphNodeKind& Out)
		{
			if (Kind == "Energy") { SC_EXIT(SkEdExit, "檔案", "Kind_Energy"); Out = EGraphNodeKind::Energy; return true; }
			if (Kind == "Define") { SC_EXIT(SkEdExit, "檔案", "Kind_Define"); Out = EGraphNodeKind::Define; return true; }
			if (Kind == "Structure") { SC_EXIT(SkEdExit, "檔案", "Kind_Structure"); Out = EGraphNodeKind::Structure; return true; }
			return false;
		}
		const char* KindToString(EGraphNodeKind Kind)
		{
			switch (Kind)
			{
			case EGraphNodeKind::Energy: return "Energy";
			case EGraphNodeKind::Define: return "Define";
			default: return "Structure";
			}
		}
		bool StructureToEnum(const std::string& S, EStructureKind& Out)
		{
			if (S == "If") { SC_EXIT(SkEdExit, "檔案", "S_If"); Out = EStructureKind::If; return true; }
			if (S == "Repeat") { SC_EXIT(SkEdExit, "檔案", "S_Repeat"); Out = EStructureKind::Repeat; return true; }
			if (S == "Branch") { SC_EXIT(SkEdExit, "檔案", "S_Branch"); Out = EStructureKind::Branch; return true; }
			if (S == "Execute") { SC_EXIT(SkEdExit, "檔案", "S_Execute"); Out = EStructureKind::Execute; return true; }
			if (S == "Choice") { SC_EXIT(SkEdExit, "檔案", "S_Choice"); Out = EStructureKind::Choice; return true; }
			if (S == "Require") { SC_EXIT(SkEdExit, "檔案", "S_Require"); Out = EStructureKind::Require; return true; }
			if (S == "Modify") { SC_EXIT(SkEdExit, "檔案", "S_Modify"); Out = EStructureKind::Modify; return true; }
			return false;
		}
		const char* StructureToString(EStructureKind K)
		{
			switch (K)
			{
			case EStructureKind::If: return "If";
			case EStructureKind::Repeat: return "Repeat";
			case EStructureKind::Branch: return "Branch";
			case EStructureKind::Choice: return "Choice";
			case EStructureKind::Require: return "Require";
			case EStructureKind::Modify: return "Modify";
			default: return "Execute";
			}
		}
		EIfTrigger TriggerToEnum(const std::string& S)
		{
			if (S == "RisingEdge") { SC_EXIT(SkEdExit, "檔案", "S_RisingEdge"); return EIfTrigger::RisingEdge; }
			if (S == "FallingEdge") { SC_EXIT(SkEdExit, "檔案", "S_FallingEdge"); return EIfTrigger::FallingEdge; }
			if (S == "FirstTrue") { SC_EXIT(SkEdExit, "檔案", "S_FirstTrue"); return EIfTrigger::FirstTrue; }
			return EIfTrigger::WhileTrue;
		}
		const char* TriggerToString(EIfTrigger T)
		{
			switch (T)
			{
			case EIfTrigger::RisingEdge: return "RisingEdge";
			case EIfTrigger::FallingEdge: return "FallingEdge";
			case EIfTrigger::FirstTrue: return "FirstTrue";
			default: return "WhileTrue";
			}
		}
		ERepeatMode RepeatToEnum(const std::string& S)
		{
			if (S == "While") { SC_EXIT(SkEdExit, "檔案", "S_While"); return ERepeatMode::While; }
			if (S == "Until") { SC_EXIT(SkEdExit, "檔案", "S_Until"); return ERepeatMode::Until; }
			if (S == "ForEachNearby") { SC_EXIT(SkEdExit, "檔案", "S_ForEachNearby"); return ERepeatMode::ForEachNearby; }
			return ERepeatMode::Count;
		}
		const char* RepeatToString(ERepeatMode M)
		{
			switch (M)
			{
			case ERepeatMode::While: return "While";
			case ERepeatMode::Until: return "Until";
			case ERepeatMode::ForEachNearby: return "ForEachNearby";
			default: return "Count";
			}
		}
		EBranchMode BranchToEnum(const std::string& S)
		{
			if (S == "Sequential") { SC_EXIT(SkEdExit, "檔案", "S_Sequential"); return EBranchMode::Sequential; }
			if (S == "OddEven") { SC_EXIT(SkEdExit, "檔案", "S_OddEven"); return EBranchMode::OddEven; }
			return EBranchMode::Random;
		}
		const char* BranchToString(EBranchMode M)
		{
			switch (M)
			{
			case EBranchMode::Sequential: return "Sequential";
			case EBranchMode::OddEven: return "OddEven";
			default: return "Random";
			}
		}
		ESpellForm FormToEnum(const std::string& S)
		{
			if (S == "Declare") { SC_EXIT(SkEdExit, "檔案", "S_Declare"); return ESpellForm::Declare; }
			if (S == "Passive") { SC_EXIT(SkEdExit, "檔案", "S_Passive"); return ESpellForm::Passive; }
			return ESpellForm::Instant;
		}
		const char* FormToString(ESpellForm F)
		{
			switch (F)
			{
			case ESpellForm::Declare: return "Declare";
			case ESpellForm::Passive: return "Passive";
			default: return "Instant";
			}
		}

		FString NodeTag(int Id) { return FString::Printf(TEXT("節點 #%d："), Id); }

		FModifierEntry ModToEntry(const Mod& M)
		{
			FModifierEntry E;
			E.Id = ToFName(M.Id);
			E.Option = ToFName(M.Option);
			E.Points = static_cast<float>(M.Points);
			E.Text = ToFString(M.Text);
			for (const auto& KV : M.Params) E.Params.Add(ToFName(KV.first), ToFString(KV.second));
			return E;
		}
		Mod EntryToMod(const FModifierEntry& E)
		{
			Mod M;
			M.Id = ToStd(E.Id);
			M.Option = E.Option.IsNone() ? std::string() : ToStd(E.Option);
			// 舊存檔的〔附加狀態〕霸體／無敵 → 〔附加增益〕（2026-12-28 正面狀態分出來）
			if (M.Id == "attach_status" && (M.Option == "SuperArmor" || M.Option == "Invincible")) M.Id = "attach_buff";
			M.Points = static_cast<int>(E.Points + 0.5f);
			M.Text = ToStd(E.Text);
			for (const TPair<FName, FString>& KV : E.Params) M.Params[ToStd(KV.Key)] = ToStd(KV.Value);
			return M;
		}

		// 把子運算式（已轉成引擎格式）整棵搬進 Whole 並接到 Parent 的 Slot：子索引整體位移
		void Graft(FEngraveExpr& Whole, int32 Parent, const TCHAR* Slot, const FEngraveExpr& Sub)
		{
			const int32 Offset = Whole.Nodes.Num();
			for (const FEngraveInst& Inst : Sub.Nodes)
			{
				FEngraveInst Copy = Inst;
				for (TPair<FName, FEngraveFill>& Fill : Copy.Fills)
				{
					if (Fill.Value.Child != INDEX_NONE)
					{
						Fill.Value.Child += Offset;
					}
				}
				Whole.Nodes.Add(Copy);
			}
			Whole.SetChild(Parent, FName(Slot), Sub.Root + Offset);
		}

		// 把編輯器運算式填進引擎刻印的一個插槽：單純數字直接填數字，其餘轉成子運算式再接上
		bool FillSlot(FEngraveExpr& Whole, int32 Parent, const TCHAR* Slot, const ExprPtr& Source, ESlotType SlotType, const FString& What, FString& Error)
		{
			if (!Source)
			{
				Error = What + TEXT("還沒有放");
				SC_EXIT(SkEdExit, "檔案", "Source");
				return false;
			}
			if (Source->K == "const")
			{
				Whole.SetNumber(Parent, FName(Slot), static_cast<float>(Source->Value));
				SC_EXIT(SkEdExit, "檔案", "Source_K");
				return true;
			}
			TArray<FString> Errors;
			FEngraveExpr Sub;
			if (!ToEngraveExpr(Source.get(), SlotType, Sub, Errors))
			{
				Error = What + TEXT("：") + (Errors.Num() > 0 ? Errors[0] : FString(TEXT("無法轉換")));
				SC_EXIT(SkEdExit, "檔案", "ToEngraveExpr_Source_get_SlotType_Sub_Errors");
				return false;
			}
			Graft(Whole, Parent, Slot, Sub);
			return true;
		}

		// 把一個流程刻印轉成引擎的流程運算式；回傳 false 並寫錯誤
		bool FlowToExpr(const Act& A, FEngraveExpr& Out, FString& Error)
		{
			std::string EngineId = FSkEdEngineCatalog::FlowToEngineId(A.Id);
			if (A.Id == "flow_loopctl")
			{
				EngineId = A.Option == "continue" ? "loop_continue" : "loop_break";
			}
			if (EngineId.empty())
			{
				Error = FString::Printf(TEXT("引擎還沒有流程刻印「%s」"), *ToFString(A.Id));
				SC_EXIT(SkEdExit, "檔案", "EngineId_empty");
				return false;
			}
			Out = FEngraveExpr();
			const int32 Inst = Out.Add(ToFName(EngineId));
			Out.Root = Inst;
			if (A.Id == "flow_setvar")
			{
				if (A.Param.empty())
				{
					Error = TEXT("「設定變數」還沒填變數名稱");
					SC_EXIT(SkEdExit, "檔案", "A_Param_empty");
					return false;
				}
				Out.SetText(Inst, FName(TEXT("name")), ToFName(A.Param));
				SC_EXIT(SkEdExit, "檔案", "A_Id");
				return FillSlot(Out, Inst, TEXT("value"), A.Value, ESlotType::Number, TEXT("「設定變數」的值"), Error);
			}
			if (A.Id == "flow_setprop")
			{
				Out.SetText(Inst, FName(TEXT("prop")), A.Option.empty() ? FName(TEXT("hp")) : ToFName(A.Option));
				return FillSlot(Out, Inst, TEXT("entity"), A.Entity, ESlotType::Entity, TEXT("「設定實體屬性」的實體"), Error)
					&& FillSlot(Out, Inst, TEXT("value"), A.Value, ESlotType::Number, TEXT("「設定實體屬性」的值"), Error);
			}
			if (A.Id == "flow_broadcast")
			{
				Out.SetText(Inst, FName(TEXT("signal")), ToFName(A.Param));
			}
			else if (A.Id == "flow_call")
			{
				Out.SetText(Inst, FName(TEXT("name")), ToFName(A.Param));
			}
			else if (A.Id == "flow_cast")
			{
				Out.SetText(Inst, FName(TEXT("spell")), ToFName(A.Param));
			}
			else if (A.Id == "flow_proj_rotate")
			{
				Out.SetText(Inst, FName(TEXT("arg")), ToFName(A.Param.empty() ? std::string("x 90") : A.Param));
			}
			else if (A.Id == "flow_proj_phase" || A.Id == "flow_proj_accel")
			{
				const bool bPh = A.Id == "flow_proj_phase";
				Out.SetNumber(Inst, FName(bPh ? TEXT("dist") : TEXT("percent")), A.Param.empty() ? (bPh ? 5.f : 50.f) : FCString::Atof(*ToFString(A.Param)));
			}
			else if (A.Id == "flow_proj_split")
			{
				Out.SetNumber(Inst, FName(TEXT("count")), A.Param.empty() ? 3.f : FCString::Atof(*ToFString(A.Param)));
			}
			else if (A.Id == "flow_wait" && !A.Param.empty())
			{
				Out.SetNumber(Inst, FName(TEXT("seconds")), FCString::Atof(*ToFString(A.Param)));
			}
			else if ((A.Id == "flow_anchor" || A.Id == "flow_rewind") && !A.Param.empty())
			{
				Out.SetNumber(Inst, FName(TEXT("radius")), FCString::Atof(*ToFString(A.Param)));
			}
			return true;
		}

		bool ActionToEntry(const Act& A, int NodeId, FActionEntry& Out, FConvertReport& Report)
		{
			Out = FActionEntry();
			for (const Mod& M : A.Mods)
			{
				Out.Mods.Add(ModToEntry(M));
			}
			if (A.Id.rfind("flow_", 0) == 0)
			{
				FString Error;
				if (!FlowToExpr(A, Out.Expr, Error))
				{
					Report.Errors.Add(NodeTag(NodeId) + Error);
					SC_EXIT(SkEdExit, "檔案", "FlowToExpr_A_Out_Expr_Error");
					return false;
				}
				SC_EXIT(SkEdExit, "檔案", "A_Id_rfind_0_0");
				return true;
			}
			if (A.Id == "act_teleport")
			{
				if (!A.Dest)
				{
					Report.Errors.Add(NodeTag(NodeId) + TEXT("瞬移還沒有填目的地"));
					SC_EXIT(SkEdExit, "檔案", "A_Dest");
					return false;
				}
				const char Type = TypeOf(A.Dest.get());
				const bool bEntity = Type == 'e';
				TArray<FString> Errors;
				FEngraveExpr DestExpr;
				if (!ToEngraveExpr(A.Dest.get(), bEntity ? ESlotType::Entity : ESlotType::Vector, DestExpr, Errors))
				{
					for (const FString& E : Errors)
					{
						Report.Errors.Add(NodeTag(NodeId) + TEXT("瞬移目的地：") + E);
					}
					SC_EXIT(SkEdExit, "檔案", "ToEngraveExpr_A_Dest_get_bEntity_ESlotType_Entity_ESlotT");
					return false;
				}
				// 把目的地運算式接到 teleport_to／move_to_entity 的插槽上：整棵樹搬進新運算式，子索引整體位移
				FEngraveExpr Whole;
				const int32 Root = Whole.Add(FName(bEntity ? TEXT("move_to_entity") : TEXT("teleport_to")));
				const int32 Offset = Whole.Nodes.Num();
				for (const FEngraveInst& Inst : DestExpr.Nodes)
				{
					FEngraveInst Copy = Inst;
					for (TPair<FName, FEngraveFill>& Fill : Copy.Fills)
					{
						if (Fill.Value.Child != INDEX_NONE)
						{
							Fill.Value.Child += Offset;
						}
					}
					Whole.Nodes.Add(Copy);
				}
				Whole.SetChild(Root, FName(bEntity ? TEXT("entity") : TEXT("dest")), DestExpr.Root + Offset);
				Whole.Root = Root;
				Out.Expr = Whole;
				SC_EXIT(SkEdExit, "檔案", "A_Id");
				return true;
			}
			if (FSkEdEngineCatalog::IsMergedAction(A.Id))
			{
				Out.MergedId = ToFName(A.Id);
				Out.Option = ToFName(A.Option);
				if (A.Id == "act_projectile" && !SkEd::ContainerNameOf(A).empty()) Out.DefineName = ToFName(SkEd::ContainerNameOf(A));   // 容器動作（2026-12-31）：名字來自〔呼叫此容器〕；回應它的定義圖騰由定義圖騰的選單決定。範圍不再是容器動作
				SC_EXIT(SkEdExit, "檔案", "FSkEdEngineCatalog_IsMergedAction_A_Id");
				return true;
			}
			Out.LegacyActionId = ToFName(A.Id);
			if (A.Id == "act_zone") Out.DefineName = ToFName(SkEd::ContainerNameOf(A));   // 領域容器：名字來自〔呼叫此容器〕
			return true;
		}
	}

	bool ToEngineGraph(const Graph& Source, const ISkEdCatalog& Catalog, FSpellGraph& OutGraph, FSpellGraphContents& OutContents, FConvertReport& Report)
	{
		(void)Catalog;
		OutGraph = FSpellGraph();
		OutContents.Reset();
		OutGraph.Form = FormToEnum(Source.Form);
		OutGraph.EntryNodeId = Source.Entry ? Source.Entry : INDEX_NONE;
		OutGraph.NextNodeId = Source.NextId;
		int32 EnergyCount = 0;
		for (const Node& N : Source.Nodes)
		{
			FGraphNode Out;
			Out.Id = N.Id;
			if (!KindToEnum(N.Kind, Out.Kind))
			{
				Report.Errors.Add(NodeTag(N.Id) + TEXT("節點種類不認得"));
				SC_EXIT(SkEdExit, "檔案", "KindToEnum_N_Kind_Out_Kind");
				continue;
			}
			if (Out.Kind == EGraphNodeKind::Energy)
			{
				EnergyCount++;
			}
			if (Out.Kind == EGraphNodeKind::Structure && !StructureToEnum(N.Structure, Out.Structure))
			{
				Report.Errors.Add(NodeTag(N.Id) + TEXT("結構圖騰種類不認得"));
				SC_EXIT(SkEdExit, "檔案", "Out_Kind_EGraphNodeKind_Structure_StructureToEnum_N_Stru");
				continue;
			}
			for (const auto& Link : N.Ports)
			{
				Out.Ports.Add(ToFName(Link.first), Link.second);
			}
			for (const std::string& Key : N.Mana)
			{
				Out.ManaTypes.Add(ToFName(Key));
			}
			Out.Name = N.Name.empty() ? NAME_None : ToFName(N.Name);
			Out.Stage = N.Stage;
			Out.IfTrigger = TriggerToEnum(N.Trigger);
			Out.RepeatMode = RepeatToEnum(N.Mode);
			Out.RepeatCount = N.Count;
			Out.BranchMode = BranchToEnum(N.BranchMode);
			Out.BranchArms = N.Arms;
			OutGraph.Nodes.Add(Out);
		}
		OutGraph.MaxEnergyTotems = FMath::Max(FSpellGraph::DefaultMaxEnergyTotems, EnergyCount);

		for (const Node& N : Source.Nodes)
		{
			auto It = Source.Contents.find(N.Id);
			if (It == Source.Contents.end())
			{
				SC_EXIT(SkEdExit, "檔案", "It_Source_Contents_end");
				continue;
			}
			const Content& C = It->second;
			FNodeContent Out;
			if (C.Cond)
			{
				TArray<FString> Errors;
				if (!ToEngraveExpr(C.Cond.get(), ESlotType::Condition, Out.Cond, Errors))
				{
					for (const FString& E : Errors)
					{
						Report.Errors.Add(NodeTag(N.Id) + E);
					}
				}
			}
			for (const Act& A : C.Actions)
			{
				if (A.Id == "act_attach_mark")
				{
					// 使前一個動作附加標記：併入前一個動作，變成它的 green_mark 修飾（名字＝〔呼叫此容器〕的名字，標記修飾一起搬過去）
					if (Out.Actions.Num() == 0)
					{
						Report.Errors.Add(NodeTag(N.Id) + TEXT("「使前一個動作附加標記」前面沒有動作可附加"));
						SC_EXIT(SkEdExit, "檔案", "Out_Actions_Num_0");
						continue;
					}
					FActionEntry& Prev = Out.Actions.Last();
					if (Prev.Expr.Root != INDEX_NONE && Prev.MergedId.IsNone() && Prev.LegacyActionId.IsNone())
					{
						Report.Errors.Add(NodeTag(N.Id) + TEXT("「使前一個動作附加標記」前面的動作不能附加標記"));
						SC_EXIT(SkEdExit, "檔案", "Prev_Expr_Root_INDEX_NONE_Prev_MergedId_IsNone_Prev_Lega");
						continue;
					}
					FModifierEntry MarkMod;
					MarkMod.Id = FName(TEXT("green_mark"));
					MarkMod.Text = ToFString(ContainerNameOf(A)).TrimStartAndEnd();
					if (MarkMod.Text.IsEmpty())
					{
						Report.Errors.Add(NodeTag(N.Id) + TEXT("「使前一個動作附加標記」還沒命名（掛〔呼叫此容器〕輸入名字）"));
						SC_EXIT(SkEdExit, "檔案", "MarkMod_Text_IsEmpty");
						continue;
					}
					Prev.Mods.Add(MarkMod);
					for (const Mod& M : A.Mods)
					{
						if (M.Id != "green_call_container")
						{
							Prev.Mods.Add(ModToEntry(M));   // 標記修飾（mark_duration、mark_stacks…）
						}
					}
					SC_EXIT(SkEdExit, "檔案", "A_Id");
					continue;
				}
				FActionEntry Entry;
				if (ActionToEntry(A, N.Id, Entry, Report))
				{
					Out.Actions.Add(Entry);
				}
			}
			if (!C.Mods.empty())
			{
				if (N.Kind == "Energy")
				{
					for (const Mod& M : C.Mods)
					{
						Out.GlobalMods.Add(ModToEntry(M));
					}
				}
				else if (N.Structure == "Modify")
				{
					// 改造圖騰：裡面的改造刻印存成 ModifyMods（2026-12-27）
					for (const Mod& M : C.Mods)
					{
						Out.ModifyMods.Add(ModToEntry(M));
					}
				}
				else
				{
					// 執行節點最前面的修飾沒有作用對象：畫面灰顯、不計點、不判定（使用者決定 2026-12-24），所以不存進引擎資料
					Report.Warnings.Add(NodeTag(N.Id) + TEXT("最前面的修飾沒有作用對象，不會存檔"));
				}
			}
			OutContents.Add(N.Id, Out);
		}
		if (!Source.Floats.empty())
		{
			Report.Warnings.Add(FString::Printf(TEXT("%d 個懸空的刻印沒有放進圖騰，不會存檔"), static_cast<int32>(Source.Floats.size())));
		}
		return Report.Ok();
	}

	bool FromEngineGraph(const FSpellGraph& Source, const FSpellGraphContents& Contents, const ISkEdCatalog& Catalog, Graph& OutGraph, FConvertReport& Report)
	{
		(void)Catalog;
		OutGraph = Graph();
		OutGraph.Form = FormToString(Source.Form);
		OutGraph.Entry = Source.EntryNodeId == INDEX_NONE ? 0 : Source.EntryNodeId;
		OutGraph.NextId = Source.NextNodeId;
		for (const FGraphNode& N : Source.Nodes)
		{
			Node Out;
			Out.Id = N.Id;
			Out.Kind = KindToString(N.Kind);
			Out.Structure = N.Kind == EGraphNodeKind::Structure ? StructureToString(N.Structure) : "";
			for (const TPair<FName, int32>& Link : N.Ports)
			{
				Out.Ports[ToStd(Link.Key)] = Link.Value;
			}
			for (const FName& Key : N.ManaTypes)
			{
				Out.Mana.push_back(ToStd(Key));
			}
			Out.Name = N.Name.IsNone() ? std::string() : ToStd(N.Name);
			Out.Stage = N.Stage;
			Out.Trigger = TriggerToString(N.IfTrigger);
			Out.Mode = RepeatToString(N.RepeatMode);
			Out.Count = N.RepeatCount;
			Out.BranchMode = BranchToString(N.BranchMode);
			Out.Arms = N.BranchArms;
			OutGraph.Nodes.push_back(Out);
			OutGraph.Contents[N.Id] = SkEd::Content();
		}
		for (const TPair<int32, FNodeContent>& Pair : Contents)
		{
			const int32 NodeId = Pair.Key;
			const FNodeContent& In = Pair.Value;
			SkEd::Content& C = OutGraph.Contents[NodeId];
			TArray<FString> Errors;
			if (In.Cond.Root != INDEX_NONE)
			{
				C.Cond = FromEngraveExpr(In.Cond, Errors);
			}
			for (const FActionEntry& Entry : In.Actions)
			{
				Act A;
				if (Entry.Expr.Root != INDEX_NONE)
				{
					const FString Def = Entry.Expr.Nodes.IsValidIndex(Entry.Expr.Root) ? Entry.Expr.Nodes[Entry.Expr.Root].DefId.ToString() : FString();
					const std::string FlowId = (Def == TEXT("loop_break") || Def == TEXT("loop_continue")) ? std::string("flow_loopctl") : FSkEdEngineCatalog::EngineToFlowId(ToStd(Def));
					if (!FlowId.empty())
					{
						A.Id = FlowId;
						const FEngraveInst& Inst = Entry.Expr.Nodes[Entry.Expr.Root];
						if (FlowId == "flow_loopctl")
						{
							A.Option = Def == TEXT("loop_continue") ? "continue" : "break";
						}
						if (FlowId == "flow_setvar" || FlowId == "flow_setprop")
						{
							if (const FEngraveFill* Name = Inst.Fills.Find(FName(TEXT("name"))))
							{
								A.Param = ToStd(Name->Text);
							}
							if (const FEngraveFill* Prop = Inst.Fills.Find(FName(TEXT("prop"))))
							{
								A.Option = ToStd(Prop->Text);
							}
							auto ReadSlot = [&](const TCHAR* Slot) -> ExprPtr
							{
								const FEngraveFill* Fill = Inst.Fills.Find(FName(Slot));
								if (!Fill)
								{
									SC_EXIT(SkEdExit, "檔案", "Fill");
									return nullptr;
								}
								if (Fill->Child != INDEX_NONE)
								{
									FEngraveExpr Sub = Entry.Expr;
									Sub.Root = Fill->Child;
									SC_EXIT(SkEdExit, "檔案", "Fill_Child_INDEX_NONE");
									return FromEngraveExpr(Sub, Errors);
								}
								return Fill->bHasNumber ? MakeConst(static_cast<double>(Fill->Number)) : nullptr;
							};
							A.Value = ReadSlot(TEXT("value"));
							if (FlowId == "flow_setprop")
							{
								A.Entity = ReadSlot(TEXT("entity"));
							}
						}
						if (const FEngraveFill* CallName = Inst.Fills.Find(FName(FlowId == "flow_call" ? TEXT("name") : TEXT("spell"))))
						{
							if (FlowId == "flow_call" || FlowId == "flow_cast")
							{
								A.Param = ToStd(CallName->Text);
							}
						}
						if (const FEngraveFill* Signal = Inst.Fills.Find(FName(TEXT("signal"))))
						{
							A.Param = ToStd(Signal->Text);
						}
						if (const FEngraveFill* Seconds = Inst.Fills.Find(FName(TEXT("seconds"))))
						{
							if (Seconds->bHasNumber) A.Param = ToStd(FString::SanitizeFloat(Seconds->Number));
						}
						if (const FEngraveFill* Radius = Inst.Fills.Find(FName(TEXT("radius"))))
						{
							if (Radius->bHasNumber) A.Param = ToStd(FString::SanitizeFloat(Radius->Number));
						}
					}
					else if (Def == TEXT("teleport_to") || Def == TEXT("move_to_entity"))
					{
						A.Id = "act_teleport";
						const FEngraveInst& Inst = Entry.Expr.Nodes[Entry.Expr.Root];
						const FEngraveFill* DestFill = Inst.Fills.Find(FName(Def == TEXT("teleport_to") ? TEXT("dest") : TEXT("entity")));
						if (DestFill && DestFill->Child != INDEX_NONE)
						{
							FEngraveExpr Sub = Entry.Expr;
							Sub.Root = DestFill->Child;
							A.Dest = FromEngraveExpr(Sub, Errors);
						}
					}
					else
					{
						Report.Warnings.Add(NodeTag(NodeId) + FString::Printf(TEXT("編輯器看不懂引擎的動作刻印「%s」，已略過"), *Def));
						SC_EXIT(SkEdExit, "檔案", "else");
						continue;
					}
				}
				else if (!Entry.MergedId.IsNone())
				{
					A.Id = ToStd(Entry.MergedId);
					A.Option = ToStd(Entry.Option);
					if (!Entry.DefineName.IsNone()) A.Param = ToStd(Entry.DefineName);
				}
				else
				{
					// 舊存檔可能直接用舊動作刻印編號（例如 act_area_fan）；換成合併形式（act_area＋fan）
					const std::string Legacy = ToStd(Entry.LegacyActionId);
					A.Id = Legacy;
					if (!Entry.DefineName.IsNone()) A.Param = ToStd(Entry.DefineName);
					for (const char* Family : { "act_summon", "act_area", "act_projectile", "act_technique" })
					{
						const std::string Prefix = std::string(Family) + "_";
						if (Legacy.rfind(Prefix, 0) == 0 && Legacy != "act_technique_shield")
						{
							A.Id = Family;
							A.Option = Legacy.substr(Prefix.size());
							SC_EXIT(SkEdExit, "檔案", "Legacy_rfind_Prefix_0_0_Legacy");
							break;
						}
					}
				}
				for (const FModifierEntry& M : Entry.Mods)
				{
					A.Mods.push_back(EntryToMod(M));
				}
				NormalizeMods(A.Mods);
				C.Actions.push_back(A);
			}
			for (const FModifierEntry& M : In.GlobalMods)
			{
				C.Mods.push_back(EntryToMod(M));
			}
			for (const FModifierEntry& M : In.ModifyMods)
			{
				C.Mods.push_back(EntryToMod(M));   // 改造圖騰的改造刻印：畫面上放在該節點的刻印盒（Content.Mods）
			}
			for (const FString& E : Errors)
			{
				Report.Warnings.Add(NodeTag(NodeId) + E);
			}
		}
		return true;
	}
}
