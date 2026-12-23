#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "ExecutionContext.h"
#include "ExecutionLoop.h"
#include "SpellCompiler.h"

// P1.5 引擎補強（docs/plan-skill-node-graph.md 第十三節）的 VM 測試

namespace
{
    TUniquePtr<FBlockNode> Blk(EBlockType T)
    {
        TUniquePtr<FBlockNode> B = MakeUnique<FBlockNode>();
        B->Type = T;
        return B;
    }

    TUniquePtr<FBlockNode> ReadStat(EBlockType T, const TCHAR* Stat, const TCHAR* Var)
    {
        TUniquePtr<FBlockNode> B = Blk(T);
        FReadStatArgs A; A.StatName = FName(Stat); A.ResultVar = FName(Var);
        B->Params.Add("args", FInstancedStruct::Make<FReadStatArgs>(A));
        return B;
    }

    TUniquePtr<FBlockNode> SetVarBlock(const TCHAR* Var, float V)
    {
        TUniquePtr<FBlockNode> B = Blk(EBlockType::SetVar);
        FSetVarArgs A; A.VarName = FName(Var); A.Value = FNumRef::Lit(V);
        B->Params.Add("args", FInstancedStruct::Make<FSetVarArgs>(A));
        return B;
    }

    void RunToEnd(FExecutionContext& Ctx)
    {
        FExecutionLoop Loop;
        for (int32 i = 0; i < 5; ++i) { Loop.ResetTick(); Loop.Step(Ctx, 0.016f); }
    }
}

// ── ReadPlayerStat：讀玩家屬性進變數，並能與數值比較（含「大於」）─────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVmTest_ReadPlayerStat,
    "AbilitySystem.VM.ReadPlayerStat",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FVmTest_ReadPlayerStat::RunTest(const FString&)
{
    // 程式：讀 hp → h；如果 h > 100 則 big = 1，否則 big = 2
    auto Build = []()
    {
        TArray<TUniquePtr<FBlockNode>> Root;
        Root.Add(ReadStat(EBlockType::ReadPlayerStat, TEXT("hp"), TEXT("h")));
        TUniquePtr<FBlockNode> If = Blk(EBlockType::If);
        FConditionArgs C;
        C.Type = EConditionType::Compare; C.Left = FNumRef::Ref("h"); C.Right = FNumRef::Lit(100.f); C.Op = ">";
        If->Params.Add("cond", FInstancedStruct::Make<FConditionArgs>(C));
        If->ThenBranch.Add(SetVarBlock(TEXT("big"), 1.f));
        If->ElseBranch.Add(SetVarBlock(TEXT("big"), 2.f));
        Root.Add(MoveTemp(If));
        return FSpellCompiler::Compile(Root);
    };

    {
        FExecutionContext Ctx(Build());
        Ctx.PlayerStatsQuery = [](FName Key) { return Key == "hp" ? 150.f : 0.f; };
        RunToEnd(Ctx);
        TestEqual(TEXT("hp 讀進變數"), Ctx.InstanceVars.FindRef("h"), 150.f);
        TestEqual(TEXT("hp=150 > 100 → 走成立分支"), Ctx.InstanceVars.FindRef("big"), 1.f);
    }
    {
        FExecutionContext Ctx(Build());
        Ctx.PlayerStatsQuery = [](FName Key) { return Key == "hp" ? 80.f : 0.f; };
        RunToEnd(Ctx);
        TestEqual(TEXT("hp=80 → 走不成立分支"), Ctx.InstanceVars.FindRef("big"), 2.f);
    }
    {   // 沒有注入查詢函式：讀 0，不當掉
        FExecutionContext Ctx(Build());
        RunToEnd(Ctx);
        TestEqual(TEXT("沒有注入：讀 0"), Ctx.InstanceVars.FindRef("h"), 0.f);
        TestEqual(TEXT("沒有注入：0 > 100 不成立"), Ctx.InstanceVars.FindRef("big"), 2.f);
    }
    {   // 百分比屬性與其他屬性名
        TArray<TUniquePtr<FBlockNode>> Root;
        Root.Add(ReadStat(EBlockType::ReadPlayerStat, TEXT("mpPct"), TEXT("m")));
        FExecutionContext Ctx(FSpellCompiler::Compile(Root));
        Ctx.PlayerStatsQuery = [](FName Key) { return Key == "mpPct" ? 0.25f : -1.f; };
        RunToEnd(Ctx);
        TestEqual(TEXT("mpPct 讀進變數"), Ctx.InstanceVars.FindRef("m"), 0.25f);
    }
    return true;
}

// ── ReadTookDamage：本幀是否受傷（0／1）進變數 ─────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVmTest_ReadTookDamage,
    "AbilitySystem.VM.ReadTookDamage",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FVmTest_ReadTookDamage::RunTest(const FString&)
{
    auto Build = []()
    {
        TArray<TUniquePtr<FBlockNode>> Root;
        Root.Add(ReadStat(EBlockType::ReadTookDamage, TEXT(""), TEXT("hit")));
        return FSpellCompiler::Compile(Root);
    };
    {
        FExecutionContext Ctx(Build());
        Ctx.TookDamageThisTickFn = []() { return true; };
        RunToEnd(Ctx);
        TestEqual(TEXT("受傷 → 1"), Ctx.InstanceVars.FindRef("hit"), 1.f);
    }
    {
        FExecutionContext Ctx(Build());
        Ctx.TookDamageThisTickFn = []() { return false; };
        RunToEnd(Ctx);
        TestEqual(TEXT("沒受傷 → 0"), Ctx.InstanceVars.FindRef("hit"), 0.f);
    }
    {
        FExecutionContext Ctx(Build());
        RunToEnd(Ctx);
        TestEqual(TEXT("沒有注入 → 0"), Ctx.InstanceVars.FindRef("hit"), 0.f);
    }
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
