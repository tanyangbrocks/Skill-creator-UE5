#include "CaptureModel.h"
#include "CompanionSpace.h"
#include <cstdio>
#include <set>
static int Fails = 0, Passes = 0;
#define CHECK(c) do { if (c) ++Passes; else { ++Fails; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
using namespace Capture;
static bool Near(float A, float B, float E = 0.01f) { return std::fabs(A - B) <= E; }
static float P(float Hp, float Power, float Limit = 0.30f, float Bonus = 0.f, float St = 1.f) { FInput I; I.Power = Power; I.Limit = Limit; I.HpFrac = Hp; I.BonusPct = Bonus; I.StatusMul = St; return Evaluate(I).Chance; }
int main()
{
    // 門檻：必須「大於」
    { FInput I; I.Power = 0.30f; I.Limit = 0.30f; CHECK(!Evaluate(I).bCanAttempt); I.Power = 0.29f; CHECK(!Evaluate(I).bCanAttempt && Evaluate(I).Chance == 0.f); I.Power = 0.31f; CHECK(Evaluate(I).bCanAttempt); }
    // 計畫 §4-3 的表（限制 0.30）
    CHECK(Near(P(1.0f, 0.31f), 0.05f)); CHECK(Near(P(1.0f, 0.45f), 0.06f)); CHECK(Near(P(1.0f, 0.65f), 0.07f)); CHECK(Near(P(1.0f, 0.45f, 0.3f, 0.f, 1.5f), 0.09f));
    CHECK(Near(P(0.75f, 0.31f), 0.12f)); CHECK(Near(P(0.75f, 0.45f), 0.14f)); CHECK(Near(P(0.75f, 0.65f), 0.16f)); CHECK(Near(P(0.75f, 0.45f, 0.3f, 0.f, 1.5f), 0.21f));
    CHECK(Near(P(0.5f, 0.31f), 0.30f)); CHECK(Near(P(0.5f, 0.45f), 0.34f)); CHECK(Near(P(0.5f, 0.65f), 0.41f)); CHECK(Near(P(0.5f, 0.45f, 0.3f, 0.f, 1.5f), 0.52f));
    CHECK(Near(P(0.25f, 0.31f), 0.61f)); CHECK(Near(P(0.25f, 0.45f), 0.69f)); CHECK(Near(P(0.25f, 0.65f), 0.81f)); CHECK(Near(P(0.25f, 0.45f, 0.3f, 0.f, 1.5f), 0.98f));
    CHECK(Near(P(0.10f, 0.31f), 0.86f)); CHECK(P(0.10f, 0.45f) >= 0.97f);
    // HP 越低機率單調上升；上下限
    { float Prev = -1; for (float H = 1.f; H >= 0.f; H -= 0.05f) { float C = P(H, 0.5f); CHECK(C >= Prev - 1e-6f); Prev = C; } }
    CHECK(P(0.0f, 0.99f) <= MaxChance && P(1.0f, 0.3001f, 0.3f) >= MinChance);
    // 捕捉判定加成（±%）
    CHECK(P(0.5f, 0.45f, 0.3f, 20.f) > P(0.5f, 0.45f)); CHECK(P(0.5f, 0.45f, 0.3f, -20.f) < P(0.5f, 0.45f)); CHECK(P(0.5f, 0.45f, 0.3f, -500.f) >= MinChance);
    // 狀態倍率：取最大、不連乘
    CHECK(StatusMul({}) == 1.f); CHECK(StatusMul({ "Sleep" }) == 1.5f); CHECK(StatusMul({ "Sleep", "Paralysis", "Fear" }) == 1.5f);
    CHECK(StatusMul({ "Freeze" }) == 1.4f && StatusMul({ "Fear" }) == 1.25f && StatusMul({ "Stun" }) == 1.25f);
    CHECK(StatusMul({}, 2) == OtherDebuffMul && StatusMul({ "Fear" }, 3) == 1.25f);
    // 階級與天災
    CHECK(Tiers().size() == 8 && FindTier("tier_1")->Limit == 0.15f && FindTier("tier_8")->Limit == 1.05f && FindTier("tier_8")->CurveId == "calamity");
    { float Prev = 0; for (const FTier& T : Tiers()) { CHECK(T.Limit > Prev); Prev = T.Limit; CHECK(FindCurve(T.CurveId) != nullptr); } }
    { // 天災：需要捕捉力 > 1.05；殘血 10% 也只有約兩成；下限 0.5%
        FInput I; I.Power = 0.85f; I.Limit = FindTier("tier_8")->Limit; I.Curve = FindCurve("calamity"); I.bCalamity = true; CHECK(!Evaluate(I).bCanAttempt);
        I.Power = 1.06f; I.HpFrac = 0.10f; FOutput O = Evaluate(I); CHECK(O.bCanAttempt && Near(O.Chance, 0.20f * 1.01f, 0.01f));
        I.HpFrac = 1.0f; CHECK(Evaluate(I).Chance >= CalamityMinChance && Evaluate(I).Chance < 0.01f);
        I.HpFrac = 0.f; I.Power = 1.5f; CHECK(Evaluate(I).Chance < 0.6f);
    }
    CHECK(Near(NpcLimit(0), 0.25f) && Near(NpcLimit(40), 0.45f) && NpcLimit(1000) == 0.9f);
    // 三次搖晃：p＝34% → 每次約 70%
    { FInput I; I.Power = 0.45f; I.Limit = 0.30f; I.HpFrac = 0.5f; FOutput O = Evaluate(I); CHECK(Near(O.ShakeChance, std::cbrt(O.Chance), 1e-5f) && Near(O.ShakeChance, 0.70f, 0.01f));
      const float Ok[3] = { 0.1f, 0.2f, 0.3f }, F1[3] = { 0.99f, 0.1f, 0.1f }, F3[3] = { 0.1f, 0.1f, 0.99f };
      CHECK(RunShakes(O.ShakeChance, Ok) == 0 && RunShakes(O.ShakeChance, F1) == 1 && RunShakes(O.ShakeChance, F3) == 3);
      // 蒙地卡羅：三次都過的比例≈Chance
      unsigned Seed = 12345; auto R = [&] { Seed = Seed * 1664525u + 1013904223u; return float((Seed >> 8) & 0xFFFF) / 65536.f; };
      int Ok2 = 0, N = 40000; for (int i = 0; i < N; ++i) { float Rl[3] = { R(), R(), R() }; if (RunShakes(O.ShakeChance, Rl) == 0) ++Ok2; }
      CHECK(Near(float(Ok2) / float(N), O.Chance, 0.015f)); }
    // 小生物用網
    { FOutput O = EvaluateNet(0.25f, 0.30f, 0.f); CHECK(!O.bCanAttempt);   // 草網抓不了兔子
      O = EvaluateNet(0.45f, 0.30f, 0.f); CHECK(O.bCanAttempt && Near(O.Chance, 0.55f + 1.5f * 0.15f, 0.001f));
      CHECK(EvaluateNet(0.99f, 0.05f, 0.f).Chance == MaxChance); CHECK(EvaluateNet(0.101f, 0.10f, 0.f).Chance >= MinChance);
      CHECK(EvaluateNet(0.45f, 0.30f, 50.f).Chance > EvaluateNet(0.45f, 0.30f, 0.f).Chance); }
    // 道具與目標
    CHECK(DeviceAccepts(Device::Rope, Target::Beast) && DeviceAccepts(Device::Rope, Target::Npc) && DeviceAccepts(Device::Rope, Target::Construct));
    CHECK(!DeviceAccepts(Device::Rope, Target::Critter) && DeviceAccepts(Device::Net, Target::Critter) && !DeviceAccepts(Device::Net, Target::Beast) && !DeviceAccepts(Device::Net, Target::Npc));
    CHECK(!DeviceAccepts(Device::Rope, Target::Player) && !DeviceAccepts(Device::Net, Target::Player) && !DeviceAccepts(Device::Rope, Target::Summon));
    CHECK(Devices().size() == 6 && FindDevice("rope_leather")->Power == 0.45f && FindDevice("net_silk")->Kind == Device::Net && FindDevice("rope_hemp")->BreakOnUse == 1.f && FindDevice("net_grass")->BreakOnUse == NetBreakChance);
    // 草網（0.25）抓得到低掙脫小蟲，抓不到兔子；蛛絲網（0.45）抓得到所有；繩網最強
    { int Grass = 0, Silk = 0; for (const FCritter& C : Critters()) { if (FindDevice("net_grass")->Power > C.Escape) ++Grass; if (FindDevice("net_silk")->Power > C.Escape) ++Silk; } CHECK(Grass > 5 && Grass < 20 && Silk == 20); }
    // 小生物表
    { std::set<std::string> Ids; CHECK(Critters().size() == 20); for (const FCritter& C : Critters()) { CHECK(Ids.insert(C.Id).second && !C.Name.empty() && C.Hp >= 1 && C.Hp <= 10 && C.Escape > 0.f && C.Escape < 0.4f && C.Weight > 0.f && !C.Move.empty()); } CHECK(FindCritter("critter_rabbit") && FindCritter("critter_rabbit")->Escape == 0.30f && !FindCritter("nope")); }
    // 眷屬空間
    { Companion::FSpace S; CHECK(S.Capacity == 100 && S.Count() == 0 && !S.IsFull());
      Companion::FRecord A; A.RecordId = "a"; A.SpeciesId = "critter_rabbit"; A.Category = "critter"; A.CapturedAtTicks = 10;
      Companion::FRecord B; B.RecordId = "b"; B.SpeciesId = "beast_melee"; B.Category = "beast"; B.TierId = "tier_1"; B.CapturedAtTicks = 30;
      Companion::FRecord C2; C2.RecordId = "c"; C2.Category = "npc"; C2.IdentityBlob = "{}"; C2.CapturedAtTicks = 20;
      CHECK(S.Add(A) && S.Add(B) && S.Add(C2)); CHECK(!S.Add(A));   // Id 重複
      CHECK(S.Count() == 3 && S.CountOf("critter") == 1 && S.CountOf("beast") == 1 && S.CountOf("npc") == 1 && S.CountOf("x") == 0);
      auto All = S.Filter(); CHECK(All.size() == 3 && All[0]->RecordId == "b" && All[1]->RecordId == "c" && All[2]->RecordId == "a");   // 新到舊
      CHECK(S.Filter("beast").size() == 1 && S.Filter("npc")[0]->RecordId == "c");
      CHECK(S.Find("b") && !S.Find("z")); CHECK(S.Remove("b") && !S.Remove("b") && S.Count() == 2);
      S.Capacity = 2; CHECK(S.IsFull()); Companion::FRecord D; D.RecordId = "d"; CHECK(!S.Add(D));   // 滿了不能加
      CHECK(Companion::Categories().size() == 3); }
    // 存檔來回（含特殊字元、NPC 資料、標籤）
    { Companion::FSpace S; S.Capacity = 150;
      Companion::FRecord N; N.RecordId = "n1"; N.SpeciesId = "npc_miner"; N.Category = "npc"; N.DisplayName = "艾拉\t(礦工)\n"; N.Level = 12; N.Hp = 55.5f; N.MaxHp = 90.f; N.IdentityBlob = "{\"name\":\"a\\\\b\"}"; N.CapturedAtTicks = 1234567890123LL; N.CapturedWorldId = "w1"; N.DeviceId = "rope_silver"; N.Tags = { "rare", "witnessed" };
      Companion::FRecord B; B.RecordId = "b1"; B.SpeciesId = "beast_melee"; B.Category = "beast"; B.TierId = "tier_1"; B.Hp = 1.f; B.MaxHp = 50.f;
      S.Add(N); S.Add(B);
      Companion::FSpace R; CHECK(Companion::Deserialize(Companion::Serialize(S), R));
      CHECK(R.Capacity == 150 && R.Count() == 2 && R.Records[0].DisplayName == N.DisplayName && R.Records[0].IdentityBlob == N.IdentityBlob && R.Records[0].CapturedAtTicks == N.CapturedAtTicks);
      CHECK(R.Records[0].Tags.size() == 2 && R.Records[0].Tags[1] == "witnessed" && R.Records[0].Level == 12 && std::fabs(R.Records[0].Hp - 55.5f) < 1e-3f && R.Records[1].TierId == "tier_1");
      Companion::FSpace E; CHECK(Companion::Deserialize("", E) && E.Count() == 0 && E.Capacity == 100);   // 舊存檔沒有這欄
      Companion::FSpace Bad; CHECK(!Companion::Deserialize("V1\t100\nonly\ttwo\n", Bad) && Bad.Count() == 0);   // 壞行略過、回報不乾淨
      CHECK(!Companion::Deserialize("garbage", Bad)); }
    std::printf("capture tests: %d passed, %d failed\n", Passes, Fails);
    return Fails ? 1 : 0;
}
