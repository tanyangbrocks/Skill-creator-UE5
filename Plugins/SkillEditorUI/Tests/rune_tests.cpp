#include "SkEdRunes.h"
#include <cstdio>
using namespace SkEd;
static int Fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++Fails; } } while (0)
int main()
{
	CHECK(AllRunes().size() == 31);
	{   // 型別
		CHECK(TypeOf(MakeRune("rune_emotion", {{"emotion","anger"}}).get()) == 'n');
		CHECK(TypeOf(MakeRune("rune_flag").get()) == 'b');
		CHECK(TypeOf(MakeRune("rune_eye_enemy").get()) == 'e');
		CHECK(TypeOf(MakeRune("rune_anchor", {{"name","a"}}).get()) == 'v');
		CHECK(TypeOf(MakeRune("rune_attr", {{"subject","self"},{"attr","hp"}}).get()) == 'n');
		CHECK(TypeOf(MakeRune("rune_attr", {{"subject","self"},{"attr","pos"}}).get()) == 'v');
	}
	{   // 放進比較
		ExprPtr C = MakeCmp(MakeRune("rune_emotion", {{"emotion","anger"}}), ">", MakeConst(50));
		std::vector<std::string> Pr; CollectTypeProblems(C.get(), 'b', Pr);
		CHECK(Pr.empty());
		CHECK(ExprText(C.get()) == "情緒值（怒） > 50");
		CHECK(!HasHole(C.get()));
	}
	{   // 必填參數沒填＝有洞
		ExprPtr R = MakeRune("rune_status", {{"subject","self"},{"mode","has"}});
		CHECK(HasHole(R.get()));
		R->Params["status"] = "burn";
		CHECK(!HasHole(R.get()));
	}
	{   // 文字
		CHECK(RuneText(MakeRune("rune_attr", {{"subject","self"},{"attr","hp"}}).get()) == "自己的血量");
		CHECK(RuneText(MakeRune("rune_attr", {{"subject","nearest"},{"nth","1"},{"radius","10"},{"attr","hp"}}).get()) == "第 2 近的敵人的血量");
		CHECK(RuneText(MakeRune("rune_attr", {{"subject","enemy"},{"attr","hp"}}).get()) == "敵方的血量");
		CHECK(RuneText(MakeRune("rune_any", {{"filter","enemy"}}).get()) == "任意敵方");
		CHECK(RuneText(MakeRune("rune_near_count", {{"radius","10"}}).get()) == "附近敵人數量（10）");
	}
	{   // 多值對象
		CHECK(RuneUsesMultiSubject(MakeRune("rune_attr", {{"subject","enemy"}}).get()));
		CHECK(!RuneUsesMultiSubject(MakeRune("rune_attr", {{"subject","self"}}).get()));
		CHECK(RuneUsesMultiSubject(MakeRune("rune_any").get()));
	}
	{   // 遷移：自己.血量 > 50 → rune_attr
		ExprPtr Old = MakeCmp(MakeAttr(MakeSelfEntity(), "血量"), ">", MakeConst(50));
		ExprPtr New = MigrateToRunes(Old);
		CHECK(New && New->A && New->A->K == "rune" && New->A->Name == "rune_attr");
		CHECK(New->A->Params.at("subject") == "self" && New->A->Params.at("attr") == "hp");
		CHECK(Old->A->K == "attr");   // 舊樹不被修改
		CHECK(TypeOf(New->A.get()) == 'n');
		// 最近敵人的攻擊力
		ExprPtr N2 = MigrateToRunes(MakeAttr(MakeNearestEntity(2, 8), "攻擊力"));
		CHECK(N2->K == "rune" && N2->Params.at("subject") == "nearest" && N2->Params.at("nth") == "2" && N2->Params.at("radius") == "8" && N2->Params.at("attr") == "attack");
		// 位置
		ExprPtr N3 = MigrateToRunes(MakeAttr(MakeSelfEntity(), "位置"));
		CHECK(TypeOf(N3.get()) == 'v');
		// 附近數量與狀態
		ExprPtr N4 = MigrateToRunes(MakeNear("投射物", 6));
		CHECK(N4->K == "rune" && N4->Name == "rune_near_projectile_count" && N4->Params.at("radius") == "6");
		ExprPtr St = MakeExpr("st"); St->Name = "burn"; St->Op = "解除";
		ExprPtr N5 = MigrateToRunes(St);
		CHECK(N5->Name == "rune_status" && N5->Params.at("mode") == "removed" && N5->Params.at("status") == "burn");
		// 轉不了的保留：attr 的實體是別的運算式
		ExprPtr Odd = MakeAttr(MakeExpr("epos"), "血量");
		ExprPtr N6 = MigrateToRunes(Odd);
		CHECK(N6->K == "attr");
		// 且／或 裡的子樹也轉
		ExprPtr And = MakeExpr("and"); And->A = MakeCmp(MakeNear("敵人", 5), ">", MakeConst(0)); And->B = MakeExpr("hurt");
		ExprPtr N7 = MigrateToRunes(And);
		CHECK(N7->A->A->K == "rune" && N7->B->K == "hurt");
	}
	std::printf(Fails ? "有失敗\n" : "OK\n");
	return Fails ? 1 : 0;
}
