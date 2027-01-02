// 情緒系統自動測試（2026-12-31；docs/設定-情緒系統.md）
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "EmotionModel.h"
#include "EmotionData.h"
using namespace Emotion;
namespace { enum : int32 { E_Xi = 0, E_Yan = 1, E_Le = 2, E_Ai = 3, E_Xing = 4, E_Ju = 5, E_Nu = 6, E_Mo = 7 }; }   // 與 EmotionData.cpp 內同名的匿名列舉分開，避免依賴 unity build 的洩漏

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEmotionModelTest, "SkillCreatorCore.Emotion.Model",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FEmotionModelTest::RunTest(const FString&)
{
    {   // κ＝1：退回互斥
        FModel M; M.Params.Kappa = 1.f;
        M.P[0] = 50.f;   // 喜 50
        FDelta D; D.V[1] = 30.f;   // 推厭 30
        M.ApplyImpulse(D);
        TestTrue(TEXT("κ=1：推厭會把喜削掉"), M.P[0] < 25.f && M.P[1] > 0.f);
        TestTrue(TEXT("κ=1：喜厭不會同時大"), FMath::Min(M.P[0], M.P[1]) < 30.f);
    }
    {   // κ＝0.3：可以同時存在，產生矛盾量
        FModel M;
        FDelta A; A.V[0] = 60.f; M.ApplyImpulse(A);
        FDelta B; B.V[1] = 40.f; M.ApplyImpulse(B);
        TestTrue(TEXT("喜、厭同時有值"), M.P[0] > 20.f && M.P[1] > 20.f);
        TestTrue(TEXT("矛盾量＝兩側較小者"), FMath::IsNearlyEqual(M.Conflict(0), FMath::Min(M.P[0], M.P[1]), 1e-3f));
        TestTrue(TEXT("|N|＋C＝max(正,負)"), FMath::IsNearlyEqual(FMath::Abs(M.Net(0)) + M.Conflict(0), FMath::Max(M.P[0], M.P[1]), 1e-3f));
        const FClassification& C = M.Classify();
        TestTrue(TEXT("掛上愛恨交織矛盾標籤"), C.bConflict[0] && C.ConflictCount == 1);
    }
    {   // 同時雙邊推
        FModel M; FDelta D; D.Both(1, 25.f, 20.f); M.ApplyImpulse(D);
        TestTrue(TEXT("兩側同時推＝悲喜交集"), M.P[E_Le] > 10.f && M.P[E_Ai] > 10.f);
    }
    {   // 飽和：滿了推不動
        FModel M; M.P[6] = 100.f; FDelta D; D.V[6] = 50.f; M.ApplyImpulse(D);
        TestTrue(TEXT("夾在 100"), M.P[6] <= 100.f);
    }
    {   // 衰減：向基線回歸；睡覺較快
        FModel A, B; A.P[6] = B.P[6] = 80.f;
        A.Tick(30.f, false); B.Tick(30.f, true);
        TestTrue(TEXT("怒的半衰期 30 秒＝剩約 40"), FMath::Abs(A.P[6] - 40.f) < 1.f);
        TestTrue(TEXT("睡覺衰減更快"), B.P[6] < A.P[6]);
        FModel C; C.Params.Baseline[E_Le] = 15.f; for (int32 i = 0; i < 20; ++i) C.Tick(600.f);
        TestTrue(TEXT("長時間後回到基線"), FMath::Abs(C.P[E_Le] - 15.f) < 0.5f);
    }
    {   // 念頭：拉高基線、到期消失
        FModel M; FThought T; T.Id = TEXT("t"); T.Remaining = 100.f; T.Offset[E_Ai] = 20.f; M.AddThought(T);
        float B[NumValues]; M.ComputeBaseline(B);
        TestEqual(TEXT("念頭拉高哀的基線"), B[E_Ai], 20.f);
        M.AddThought(T);
        TestEqual(TEXT("同 Id 不疊加"), M.Thoughts.Num(), 1);
        M.Tick(101.f);
        TestEqual(TEXT("念頭到期移除"), M.Thoughts.Num(), 0);
    }
    {   // 分類與遲滯
        FModel M; M.P[E_Le] = 30.f;   // 樂 30 → 淨 +30 活躍（淡）
        FClassification C = M.Classify();
        TestTrue(TEXT("樂 30＝樂單軸、淡"), C.ActiveCount == 1 && C.Sign[1] == 1 && C.Tier == 1);
        M.P[E_Le] = 22.f; C = M.Classify();
        TestTrue(TEXT("遲滯：22 仍活躍"), C.ActiveCount == 1);
        M.P[E_Le] = 18.f; C = M.Classify();
        TestTrue(TEXT("掉到 18 解除"), C.ActiveCount == 0 && C.TypeKey == 40);
        M.P[E_Nu] = 80.f; C = M.Classify();
        TestTrue(TEXT("怒 80＝濃"), C.Tier == 3 && C.DominantPair == 3);
        TestTrue(TEXT("總強度＝max 相加"), FMath::IsNearlyEqual(C.Total, 80.f + 18.f, 1e-3f));
    }
    {   // 占比
        FModel M; M.P[0] = 30.f; M.P[2] = 10.f;
        TestTrue(TEXT("占比總和 1"), FMath::IsNearlyEqual(M.Share(0) + M.Share(2), 1.f, 1e-4f));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEmotionDataTest, "SkillCreatorCore.Emotion.Data",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FEmotionDataTest::RunTest(const FString&)
{
    TSet<FName> Ids;
    int32 Counts[5] = { 0, 0, 0, 0, 0 };
    for (int32 K = 0; K < 81; ++K)
    {
        const FTypeDef& T = TypeByKey(K);
        TestTrue(*FString::Printf(TEXT("類型 %d 有名稱"), K), T.Key == K && !T.Names[0].IsEmpty() && !T.Names[1].IsEmpty() && !T.Names[2].IsEmpty());
        Ids.Add(T.Id);
        if (T.Axes >= 0 && T.Axes <= 4) ++Counts[T.Axes];
    }
    TestEqual(TEXT("81 個不同 Id"), Ids.Num(), 81);
    TestTrue(TEXT("0/1/2/3/4 軸 = 1/8/24/32/16"), Counts[0] == 1 && Counts[1] == 8 && Counts[2] == 24 && Counts[3] == 32 && Counts[4] == 16);
    {   // 鍵與符號互相對得起來：喜樂＝(+,+,0,0)
        int8 S[NumPairs] = { 1, 1, 0, 0 };
        TestEqual(TEXT("喜樂＝幸福"), TypeByKey(TypeKeyOf(S)).Names[1], FString(TEXT("幸福")));
        int8 S2[NumPairs] = { 0, 0, 0, 0 };
        TestEqual(TEXT("全 0＝平靜"), TypeKeyOf(S2), 40);
    }
    {   // 事件、人格
        TestTrue(TEXT("找得到事件與念頭"), FindEvent(TEXT("betrayed")) && FindThought(TEXT("betrayed")) && FindStressor(TEXT("hungry")));
        TestEqual(TEXT("18 個人格特質"), AllTraits().Num(), 18);
        FParams P = BuildParams({ FName(TEXT("cheerful")), FName(TEXT("vivid")) });
        TestTrue(TEXT("樂天＋情緒鮮明：樂基線 15、κ 0.1"), P.Baseline[E_Le] == 15.f && FMath::IsNearlyEqual(P.Kappa, 0.1f));
        FParams P2 = BuildParams({ FName(TEXT("composed")), FName(TEXT("resolute")) });
        TestEqual(TEXT("承受上限疊加"), P2.BreakLimit, DefaultBreakLimit + 100.f);
    }
    {   // 效果
        FModel M; M.P[E_Nu] = 60.f; FClassification C = M.Classify();
        FModifiers Fx = ComputeModifiers(C);
        TestTrue(TEXT("憤怒·中：攻擊 +10%、防禦 −5%"), FMath::IsNearlyEqual(Fx.AttackMul, 1.10f) && FMath::IsNearlyEqual(Fx.DefenseMul, 0.95f));
        M.P[E_Nu] = 90.f; C = M.Classify(); Fx = ComputeModifiers(C);
        TestTrue(TEXT("暴怒·濃：攻擊 +20%、不能詠唱"), FMath::IsNearlyEqual(Fx.AttackMul, 1.20f) && Fx.bCannotChant);
        FModel Z; Z.Classify();
        TestTrue(TEXT("平靜：沒有修飾"), FMath::IsNearlyEqual(ComputeModifiers(Z.Last()).AttackMul, 1.f));
    }
    {   // 失控
        FModel M; M.P[E_Nu] = 80.f;
        const FBreakDef* B = PickBreak(M);
        TestTrue(TEXT("怒 80 → 狂暴"), B && B->Id == FName(TEXT("rage")));
        M.P[E_Nu] = 40.f;
        TestTrue(TEXT("怒 40 不失控"), PickBreak(M) == nullptr);
    }
    {   // 側寫
        FModel M; M.P[E_Nu] = 80.f; const FClassification& C = M.Classify();
        TArray<FCause> Causes;
        FCause A; A.Id = TEXT("hungry"); A.Reason = TEXT("餓了一天。"); A.Kind = 1; A.V[E_Nu] = 10.f; Causes.Add(A);
        FCause B; B.Id = TEXT("betrayed"); B.Reason = TEXT("被背叛。"); B.Kind = 0; B.V[E_Nu] = 8.f; Causes.Add(B);
        const FProfile P = BuildProfile(C, M, TEXT("艾倫"), Causes);
        TestTrue(TEXT("定調句含名字"), P.Headline.Contains(TEXT("艾倫")));
        TestEqual(TEXT("兩句分層解釋"), P.Reasons.Num(), 2);
        // 矛盾
        FModel X; X.P[E_Xi] = 60.f; X.P[E_Yan] = 45.f; const FClassification& XC = X.Classify();
        FCause G; G.Id = TEXT("g"); G.Reason = TEXT("他救過我。"); G.V[E_Xi] = 10.f; FCause H; H.Id = TEXT("h"); H.Reason = TEXT("他背叛過我。"); H.V[E_Yan] = 10.f;
        const FProfile XP = BuildProfile(XC, X, TEXT("艾倫"), { G, H });
        TestTrue(TEXT("矛盾：左右兩側理由各一句"), XP.Reasons.Num() == 2 && XP.Reasons[0].Contains(TEXT("救")) && XP.Reasons[1].Contains(TEXT("背叛")));
        TestTrue(TEXT("標籤含愛恨交織"), XP.TypeLabel.Contains(TEXT("愛恨交織")) || XP.TypeLabel.Contains(TEXT("猶疑")) || XP.TypeLabel.Contains(TEXT("又愛又恨")));
    }
    return true;
}
#endif
