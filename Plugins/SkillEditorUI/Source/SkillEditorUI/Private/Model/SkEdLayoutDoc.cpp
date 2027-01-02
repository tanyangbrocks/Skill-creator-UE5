#include "SkEdLayoutDoc.h"
#include "DiagLog.h"

#include "SkEdJson.h"

namespace SkEd
{
	namespace
	{
		JsonValue ExprToJson(const ExprPtr& E)
		{
			if (!E)
			{
				SC_EXIT(SkEdExit, "檔案", "E");
				return JsonValue();
			}
			JsonValue O = JsonValue::MakeObject();
			O.Set("k", JsonValue::MakeString(E->K));
			if (!E->Op.empty()) O.Set("op", JsonValue::MakeString(E->Op));
			if (!E->Name.empty()) O.Set("name", JsonValue::MakeString(E->Name));
			if (!E->Comp.empty()) O.Set("comp", JsonValue::MakeString(E->Comp));
			if (!E->What.empty()) O.Set("what", JsonValue::MakeString(E->What));
			if (E->Value != 0.0) O.Set("v", JsonValue::MakeNumber(E->Value));
			if (E->Radius != 0.0) O.Set("r", JsonValue::MakeNumber(E->Radius));
			if (E->Index != 0) O.Set("i", JsonValue::MakeNumber(E->Index));
			auto Child = [&O](const char* Key, const ExprPtr& P) { if (P) O.Set(Key, ExprToJson(P)); };
			Child("a", E->A); Child("b", E->B); Child("e", E->E); Child("s", E->S); Child("x", E->X); Child("y", E->Y); Child("z", E->Z);
			return O;
		}

		ExprPtr ExprFromJson(const JsonValue& V, int Depth = 0)
		{
			if (V.Kind != JsonValue::Type::Object || Depth > 32)
			{
				SC_EXIT(SkEdExit, "檔案", "V_Kind_JsonValue_Type_Object_Depth_32");
				return nullptr;
			}
			ExprPtr E = MakeExpr(V.StringOr("k", ""));
			E->Op = V.StringOr("op", "");
			E->Name = V.StringOr("name", "");
			E->Comp = V.StringOr("comp", "");
			E->What = V.StringOr("what", "");
			E->Value = V.NumberOr("v", 0.0);
			E->Radius = V.NumberOr("r", 0.0);
			E->Index = static_cast<int>(V.NumberOr("i", 0.0));
			auto Child = [&V, Depth](const char* Key) -> ExprPtr { const JsonValue* C = V.Find(Key); return C ? ExprFromJson(*C, Depth + 1) : nullptr; };
			E->A = Child("a"); E->B = Child("b"); E->E = Child("e"); E->S = Child("s"); E->X = Child("x"); E->Y = Child("y"); E->Z = Child("z");
			return E;
		}

		JsonValue ModToJson(const Mod& M)
		{
			JsonValue O = JsonValue::MakeObject();
			O.Set("id", JsonValue::MakeString(M.Id));
			O.Set("opt", JsonValue::MakeString(M.Option));
			O.Set("pts", JsonValue::MakeNumber(M.Points));
			if (!M.Text.empty()) O.Set("txt", JsonValue::MakeString(M.Text));
			if (!M.Params.empty())
			{
				JsonValue Pr = JsonValue::MakeObject();
				for (const auto& KV : M.Params) Pr.Set(KV.first, JsonValue::MakeString(KV.second));
				O.Set("prm", Pr);
			}
			O.Set("gx", JsonValue::MakeNumber(M.GridX));
			O.Set("gy", JsonValue::MakeNumber(M.GridY));
			return O;
		}

		Mod ModFromJson(const JsonValue& V)
		{
			Mod M;
			M.Id = V.StringOr("id", "");
			M.Option = V.StringOr("opt", "");
			M.Points = static_cast<int>(V.NumberOr("pts", 1.0));
			M.Text = V.StringOr("txt", "");
			if (const JsonValue* Pr = V.Find("prm"))
				for (const auto& KV : Pr->Members) M.Params[KV.first] = KV.second.Text;
			M.GridX = static_cast<int>(V.NumberOr("gx", -1.0));
			M.GridY = static_cast<int>(V.NumberOr("gy", -1.0));
			return M;
		}

		JsonValue ActToJson(const Act& A)
		{
			JsonValue O = JsonValue::MakeObject();
			O.Set("id", JsonValue::MakeString(A.Id));
			O.Set("opt", JsonValue::MakeString(A.Option));
			O.Set("param", JsonValue::MakeString(A.Param));
			if (A.Dest) O.Set("dest", ExprToJson(A.Dest));
			if (A.Value) O.Set("value", ExprToJson(A.Value));
			if (A.Entity) O.Set("entity", ExprToJson(A.Entity));
			JsonValue Mods = JsonValue::MakeArray();
			for (const Mod& M : A.Mods)
			{
				Mods.Add(ModToJson(M));
			}
			O.Set("mods", Mods);
			return O;
		}

		Act ActFromJson(const JsonValue& V)
		{
			Act A;
			A.Id = V.StringOr("id", "");
			A.Option = V.StringOr("opt", "");
			A.Param = V.StringOr("param", "");
			if (const JsonValue* Dest = V.Find("dest"))
			{
				A.Dest = ExprFromJson(*Dest);
			}
			if (const JsonValue* Value = V.Find("value"))
			{
				A.Value = ExprFromJson(*Value);
			}
			if (const JsonValue* Entity = V.Find("entity"))
			{
				A.Entity = ExprFromJson(*Entity);
			}
			if (const JsonValue* Mods = V.Find("mods"))
			{
				for (const JsonValue& M : Mods->Items)
				{
					A.Mods.push_back(ModFromJson(M));
				}
			}
			return A;
		}
	}

	std::string SerializeLayout(const Graph& G)
	{
		JsonValue Root = JsonValue::MakeObject();
		Root.Set("version", JsonValue::MakeNumber(LayoutDocVersion));

		JsonValue Nodes = JsonValue::MakeArray();   // 只存沒有上游的根節點：其餘節點的位置由結構算出
		for (const Node& N : G.Nodes)
		{
			if (ParentOf(G, N.Id))
			{
				SC_EXIT(SkEdExit, "檔案", "ParentOf_G_N_Id");
				continue;
			}
			JsonValue O = JsonValue::MakeObject();
			O.Set("id", JsonValue::MakeNumber(N.Id));
			O.Set("x", JsonValue::MakeNumber(static_cast<double>(N.X)));
			O.Set("y", JsonValue::MakeNumber(static_cast<double>(N.Y)));
			Nodes.Add(O);
		}
		Root.Set("roots", Nodes);

		JsonValue Cells = JsonValue::MakeArray();   // 修飾格子：以（節點、第幾個動作、第幾個修飾）定位，並記修飾 id 供核對
		for (const Node& N : G.Nodes)
		{
			auto It = G.Contents.find(N.Id);
			if (It == G.Contents.end())
			{
				SC_EXIT(SkEdExit, "檔案", "It_G_Contents_end");
				continue;
			}
			for (size_t Ai = 0; Ai < It->second.Actions.size(); Ai++)
			{
				const Act& A = It->second.Actions[Ai];
				for (size_t Mi = 0; Mi < A.Mods.size(); Mi++)
				{
					if (A.Mods[Mi].GridX < 0)
					{
						SC_EXIT(SkEdExit, "檔案", "A_Mods_Mi_GridX_0");
						continue;
					}
					JsonValue O = JsonValue::MakeObject();
					O.Set("node", JsonValue::MakeNumber(N.Id));
					O.Set("action", JsonValue::MakeNumber(static_cast<double>(Ai)));
					O.Set("mod", JsonValue::MakeNumber(static_cast<double>(Mi)));
					O.Set("modId", JsonValue::MakeString(A.Mods[Mi].Id));
					O.Set("gx", JsonValue::MakeNumber(A.Mods[Mi].GridX));
					O.Set("gy", JsonValue::MakeNumber(A.Mods[Mi].GridY));
					Cells.Add(O);
				}
			}
		}
		Root.Set("cells", Cells);

		JsonValue Floats = JsonValue::MakeArray();
		for (const Floating& F : G.Floats)
		{
			JsonValue O = JsonValue::MakeObject();
			O.Set("id", JsonValue::MakeNumber(F.Id));
			O.Set("type", JsonValue::MakeString(std::string(1, F.Type)));
			O.Set("x", JsonValue::MakeNumber(static_cast<double>(F.X)));
			O.Set("y", JsonValue::MakeNumber(static_cast<double>(F.Y)));
			O.Set(F.Type == 'a' ? "action" : "mod", F.Type == 'a' ? ActToJson(F.Action) : ModToJson(F.Modifier));
			Floats.Add(O);
		}
		Root.Set("floats", Floats);
		Root.Set("nextFloatId", JsonValue::MakeNumber(G.NextFloatId));
		return WriteJson(Root);
	}

	bool ApplyLayout(const std::string& Json, Graph& G, std::vector<std::string>& OutWarnings, std::string& OutError)
	{
		JsonValue Root;
		if (!ParseJson(Json, Root, OutError))
		{
			OutError = "編輯器版面檔讀不了：" + OutError;
			SC_EXIT(SkEdExit, "檔案", "ParseJson_Json_Root_OutError");
			return false;
		}
		if (Root.Kind != JsonValue::Type::Object)
		{
			OutError = "編輯器版面檔的最外層不是物件";
			SC_EXIT(SkEdExit, "檔案", "Root_Kind_JsonValue_Type_Object");
			return false;
		}
		if (static_cast<int>(Root.NumberOr("version", 0.0)) > LayoutDocVersion)
		{
			OutError = "編輯器版面檔的版本比這個程式新，無法讀取";
			SC_EXIT(SkEdExit, "檔案", "static_cast_int_Root_NumberOr_0_0_LayoutDocVersion");
			return false;
		}
		// 驗證完才開始修改，確保失敗時圖不變
		if (const JsonValue* Roots = Root.Find("roots"))
		{
			for (const JsonValue& Item : Roots->Items)
			{
				const int Id = static_cast<int>(Item.NumberOr("id", -1.0));
				Node* N = G.FindNode(Id);
				if (!N)
				{
					OutWarnings.push_back("版面檔提到節點 #" + std::to_string(Id) + "，但圖裡已經沒有它");
					SC_EXIT(SkEdExit, "檔案", "N");
					continue;
				}
				N->X = static_cast<float>(Item.NumberOr("x", static_cast<double>(N->X)));
				N->Y = static_cast<float>(Item.NumberOr("y", static_cast<double>(N->Y)));
			}
		}
		std::set<std::pair<int, int>> Touched;   // （節點, 動作）：套完格子後整理一次
		if (const JsonValue* Cells = Root.Find("cells"))
		{
			for (const JsonValue& Item : Cells->Items)
			{
				const int NodeId = static_cast<int>(Item.NumberOr("node", -1.0));
				const int Ai = static_cast<int>(Item.NumberOr("action", -1.0));
				const int Mi = static_cast<int>(Item.NumberOr("mod", -1.0));
				auto It = G.Contents.find(NodeId);
				bool bOk = It != G.Contents.end() && Ai >= 0 && Ai < static_cast<int>(It->second.Actions.size());
				if (bOk)
				{
					const Act& A = It->second.Actions[static_cast<size_t>(Ai)];
					bOk = Mi >= 0 && Mi < static_cast<int>(A.Mods.size()) && A.Mods[static_cast<size_t>(Mi)].Id == Item.StringOr("modId", "");
				}
				if (!bOk)
				{
					OutWarnings.push_back("節點 #" + std::to_string(NodeId) + " 的修飾格子位置對不上（動作或修飾已經改過），略過");
					SC_EXIT(SkEdExit, "檔案", "bOk");
					continue;
				}
				Mod& M = It->second.Actions[static_cast<size_t>(Ai)].Mods[static_cast<size_t>(Mi)];
				M.GridX = static_cast<int>(Item.NumberOr("gx", -1.0));
				M.GridY = static_cast<int>(Item.NumberOr("gy", -1.0));
				Touched.insert({ NodeId, Ai });
			}
		}
		for (const auto& Key : Touched)
		{
			NormalizeMods(G.Contents[Key.first].Actions[static_cast<size_t>(Key.second)].Mods);
		}
		G.Floats.clear();
		if (const JsonValue* Floats = Root.Find("floats"))
		{
			for (const JsonValue& Item : Floats->Items)
			{
				Floating F;
				F.Id = static_cast<int>(Item.NumberOr("id", 0.0));
				const std::string Type = Item.StringOr("type", "a");
				F.Type = Type.empty() ? 'a' : Type[0];
				F.X = static_cast<float>(Item.NumberOr("x", 0.0));
				F.Y = static_cast<float>(Item.NumberOr("y", 0.0));
				if (F.Type == 'a')
				{
					if (const JsonValue* A = Item.Find("action")) F.Action = ActFromJson(*A);
				}
				else if (const JsonValue* M = Item.Find("mod"))
				{
					F.Modifier = ModFromJson(*M);
				}
				G.Floats.push_back(F);
			}
		}
		G.NextFloatId = static_cast<int>(Root.NumberOr("nextFloatId", static_cast<double>(G.NextFloatId)));
		for (const Floating& F : G.Floats)
		{
			if (F.Id >= G.NextFloatId)
			{
				G.NextFloatId = F.Id + 1;
			}
		}
		return true;
	}
}
