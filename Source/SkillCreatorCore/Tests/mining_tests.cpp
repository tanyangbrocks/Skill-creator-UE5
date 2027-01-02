#ifndef UE_MODULE_NAME   // 獨立測試程式（有 main，用 g++ 跑），不進 UBT 編譯
#include "MiningModel.h"
#include <cstdio>
static int Fails = 0, Passes = 0;
#define CHECK(c) do { if (c) ++Passes; else { ++Fails; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
using namespace Mining;
static bool Near(float A, float B, float E = 0.02f) { return std::fabs(A - B) <= E; }
static FCell C(const char* Mat, Cat Ct, float H, bool Ok = true) { FCell X; X.Mat = Mat; X.C = Ct; X.Hardness = H; X.bHarvestable = Ok; return X; }
static FToolInfo T(Tool K, float E, uint32_t W = 0) { FToolInfo X; X.Kind = K; X.Efficiency = E; X.WeaponMask = W; return X; }
// 1 格³ 的時間（單格重複 216 個 tile，Grain 6）
static float OneGrain(const char* Mat, Cat Ct, float H, const FToolInfo& Tl, int Grain3 = 216)
{
    std::vector<FCell> V((size_t)Grain3, C(Mat, Ct, H)); return Evaluate(V, Tl, (float)Grain3, 1.f).TimeSec;
}
int main()
{
    // 計畫表的數字
    CHECK(Near(OneGrain("Dirt_Dry", Cat::Soil, 1.f, T(Tool::Hand, 1.f)), 2.0f));
    CHECK(Near(OneGrain("Wood", Cat::Wood, 1.5f, T(Tool::Hand, 1.f)), 3.75f));
    CHECK(Near(OneGrain("Dirt_Dry", Cat::Soil, 1.f, T(Tool::Shovel, 1.f)), 1.0f));
    CHECK(Near(OneGrain("Dirt_Dry", Cat::Soil, 1.f, T(Tool::Shovel, 2.2f)), 0.45f));
    CHECK(Near(OneGrain("Sand", Cat::Soil, 0.5f, T(Tool::Shovel, 2.2f)), 0.19f, 0.03f));   // 沙有專用覆寫：鏟 1.2
    CHECK(Near(OneGrain("Dirt_Dry", Cat::Soil, 1.f, T(Tool::Pickaxe, 2.2f)), 1.3f, 0.05f));
    CHECK(Near(OneGrain("Stone_Cobble", Cat::Stone, 3.f, T(Tool::Pickaxe, 1.f)), 3.0f));
    CHECK(Near(OneGrain("Stone_Cobble", Cat::Stone, 3.f, T(Tool::Pickaxe, 2.2f)), 1.36f));
    CHECK(Near(OneGrain("Ore_Iron", Cat::Ore, 4.f, T(Tool::Pickaxe, 2.2f)), 1.82f));
    CHECK(Near(OneGrain("Wood", Cat::Wood, 1.5f, T(Tool::Axe, 2.2f)), 0.68f));
    CHECK(Near(OneGrain("Wood", Cat::Wood, 1.5f, T(Tool::Pickaxe, 2.2f)), 2.27f, 0.03f));
    CHECK(Near(OneGrain("Wood", Cat::Wood, 1.5f, T(Tool::Saw, 1.8f)), 0.69f, 0.03f));
    CHECK(Near(OneGrain("Ore_Diamond", Cat::Ore, 5.f, T(Tool::Pickaxe, 4.f)), 1.25f));
    CHECK(Near(OneGrain("Ore_Diamond", Cat::Ore, 5.f, T(Tool::Drill, 4.f)), 1.04f));
    CHECK(Near(OneGrain("Stone_Cobble", Cat::Stone, 3.f, T(Tool::Drill, 2.2f)), 1.14f));
    // Grain 不影響時間（Grain 16 的 1 格³＝4096 tile）
    CHECK(Near(OneGrain("Stone_Cobble", Cat::Stone, 3.f, T(Tool::Pickaxe, 2.2f), 4096), 1.36f));
    // 形狀放大：體積^0.5
    {
        auto Shape = [&](float Grains) { std::vector<FCell> V((size_t)(216.f * Grains), C("Stone_Cobble", Cat::Stone, 3.f)); return Evaluate(V, T(Tool::Pickaxe, 2.2f), 216.f, 1.f).TimeSec; };
        CHECK(Near(Shape(1.f), 1.36f)); CHECK(Near(Shape(8.f), 3.85f, 0.05f)); CHECK(Near(Shape(27.f), 7.07f, 0.1f)); CHECK(Near(Shape(125.f), 15.2f, 0.2f));
        CHECK(Shape(27.f) > Shape(8.f) && Shape(8.f) > Shape(1.f));
    }
    // 0.5 格立方（0.125 格³）不會瞬間：下限 0.12 秒
    { std::vector<FCell> V(27, C("Sand", Cat::Soil, 0.5f)); FResult R = Evaluate(V, T(Tool::Shovel, 4.f), 216.f, 1.f); CHECK(R.TimeSec >= MinTime - 1e-6f); }
    // 取最硬：混合材質取最難挖的那格
    {
        std::vector<FCell> V; for (int i = 0; i < 100; ++i) V.push_back(C("Dirt_Dry", Cat::Soil, 1.f)); V.push_back(C("Ore_Iron", Cat::Ore, 4.f));
        FResult R = Evaluate(V, T(Tool::Pickaxe, 2.2f), 216.f, 1.f);
        CHECK(R.WorstHardness == 4.f && Near(R.WorstMatch, 1.f));
        std::vector<FCell> Only; for (int i = 0; i < 101; ++i) Only.push_back(C("Dirt_Dry", Cat::Soil, 1.f));
        CHECK(R.TimeSec > Evaluate(Only, T(Tool::Pickaxe, 2.2f), 216.f, 1.f).TimeSec);
    }
    // 任何一格採集力不夠 → 整個變紅、不能採
    {
        std::vector<FCell> V(50, C("Dirt_Dry", Cat::Soil, 1.f)); V.push_back(C("Ancient_Stone", Cat::Stone, 4.5f, false));
        FResult R = Evaluate(V, T(Tool::Pickaxe, 2.2f), 216.f, 1.f); CHECK(R.bBlocked && R.TimeSec == 0.f);
    }
    // 速度倍率（疲勞）：SpeedMul 0.5 → 時間 ×2
    { std::vector<FCell> V(216, C("Stone_Cobble", Cat::Stone, 3.f)); float A = Evaluate(V, T(Tool::Pickaxe, 2.2f), 216.f, 1.f).TimeSec, B = Evaluate(V, T(Tool::Pickaxe, 2.2f), 216.f, 0.5f).TimeSec; CHECK(Near(B, A * 2.f, 0.01f)); }
    // 完美移除上限 2 秒
    CHECK(CapPerfectRemove(10.f) == 2.f && CapPerfectRemove(0.5f) == 0.5f);
    // 專用覆寫
    CHECK(Near(MatchFor(T(Tool::Shears, 1.8f), Cat::Wood, "Leaves", DefaultOverrides()), 2.0f));
    CHECK(Near(MatchFor(T(Tool::Axe, 1.f), Cat::Wood, "Leaves", DefaultOverrides()), 1.0f));   // 斧砍樹葉照類別表
    CHECK(Near(MatchFor(T(Tool::Shears, 1.8f), Cat::None, "Cobweb", DefaultOverrides()), 3.0f));
    CHECK(Near(MatchFor(T(Tool::Hand, 1.f, WeaponSword), Cat::None, "Cobweb", DefaultOverrides()), 1.5f));   // 拿劍割蛛網
    CHECK(Near(MatchFor(T(Tool::Hand, 1.f), Cat::None, "Cobweb", DefaultOverrides()), 0.5f));
    CHECK(Near(MatchFor(T(Tool::Hand, 1.f), Cat::Wood, "Wood_Rotten", DefaultOverrides()), 0.6f));   // 0.4 × 1.5
    CHECK(Near(MatchFor(T(Tool::Axe, 1.f), Cat::Wood, "Wood_Rotten", DefaultOverrides()), 1.5f));
    CHECK(Near(MatchFor(T(Tool::Hammer, 1.f), Cat::Stone, "Glass", DefaultOverrides()), 1.5f));
    CHECK(Near(MatchFor(T(Tool::Pickaxe, 1.f), Cat::None, "Ice", DefaultOverrides()), 1.2f));
    CHECK(Near(MatchFor(T(Tool::Shovel, 1.f), Cat::Soil, "Snow", DefaultOverrides()), 1.3f));
    CHECK(Near(MatchFor(T(Tool::Hand, 1.f), Cat::None, "Torch", DefaultOverrides()), 1.0f));
    CHECK(Near(MatchFor(T(Tool::Pickaxe, 1.f), Cat::Stone, "Stone_Cobble", DefaultOverrides()), 1.0f));
    // 匹配表：擅長＝1.0 以上；不擅長＜1
    CHECK(MatchBase(Tool::Shovel, Cat::Soil) == 1.f && MatchBase(Tool::Axe, Cat::Wood) == 1.f && MatchBase(Tool::Pickaxe, Cat::Ore) == 1.f);
    CHECK(MatchBase(Tool::Shovel, Cat::Stone) < 1.f && MatchBase(Tool::Hand, Cat::Stone) == 0.f);
    // 色塊顏色：匹配最高維持原色、低變橘
    CHECK(OrangeAmount(1.0f) == 0.f && OrangeAmount(1.2f) == 0.f && OrangeAmount(MatchLow) == 1.f && OrangeAmount(0.1f) == 1.f);
    CHECK(OrangeAmount(0.6f) > 0.f && OrangeAmount(0.6f) < 1.f && OrangeAmount(0.5f) > OrangeAmount(0.8f));
    // 色塊擴散：距離與亮度
    CHECK(ShapeDistance(ShapeKind::Cube, 0, 0, 0, 1, 1, 1) == 0.f && ShapeDistance(ShapeKind::Cube, 1, 0, 0, 1, 1, 1) == 1.f);
    CHECK(Near(ShapeDistance(ShapeKind::Sphere, 1, 1, 1, 1, 1, 1), 1.f) && Near(ShapeDistance(ShapeKind::Sphere, 1, 0, 0, 1, 1, 1), 0.577f, 0.01f));
    CHECK(Near(ShapeDistance(ShapeKind::Cylinder, 0, 1, 0, 1, 1, 1), 1.f) && Near(ShapeDistance(ShapeKind::Cylinder, 1, 0, 0, 1, 1, 1), 0.707f, 0.01f));
    CHECK(ShapeDistance(ShapeKind::Flat, 1, 5, 0, 1, 1, 1) == 1.f * 1.f || ShapeDistance(ShapeKind::Flat, 1, 5, 0, 1, 1, 1) <= 1.f);
    CHECK(FillAlpha(0.3f, 0.5f) == 1.f && FillAlpha(0.9f, 0.5f) == 0.f && FillAlpha(0.54f, 0.5f) > 0.4f && FillAlpha(0.54f, 0.5f) < 0.6f);
    // 進度單調：p 增加，亮的格子只增不減
    { float D = 0.6f; float Prev = 0.f; for (float P = 0.f; P <= 1.f; P += 0.05f) { float A = FillAlpha(D, P); CHECK(A >= Prev - 1e-6f); Prev = A; } }
    std::printf("mining tests: %d passed, %d failed\n", Passes, Fails);
    return Fails ? 1 : 0;
}
#endif
