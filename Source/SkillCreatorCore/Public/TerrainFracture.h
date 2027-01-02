#pragma once
// 地形破裂：事件資料、破壞形式表、分塊純函數（docs/plan-terrain-fracture.md §三、§八、§九）
// 純計算、無世界依賴：材質密度／脆性／「破裂前這格是否被遮住」都由呼叫端用回呼提供，所以可單元測試。
// 座標一律是 tile 座標（Y 向下為「下」，上＝-Y）；距離與速度用「格」（遊戲單位，1 格＝GrainCurrent 個 tile）。
#include "CoreMinimal.h"
#include "MaterialType.h"

namespace TerrainFracture
{
    // 解析模式（plan §8.3）：Volume＝由體積＋力道算出被破壞的 tile（吃抗性、可合併、可分塊）；
    // Explicit＝來源直接給 tile 清單（挖掘、放置物、樹木倒塌），不抗性、不合併、不分塊
    enum class EResolveMode : uint8 { Volume, Explicit };

    // 破壞形式（資料表，用 FName 當 Id；新增形式不用改程式）
    struct FFormDef
    {
        FName        Id;
        EResolveMode Mode          = EResolveMode::Volume;
        float        Elongation    = 1.f;    // 分塊種子沿力的方向拉長倍數（>1 沿力方向拉長、<1 壓扁）
        float        DirectionMix  = 0.f;    // 碎塊飛行方向：0＝純向外，1＝純力方向
        float        BaseRateMin   = 20.f;   // 碎片數基礎比率（每材質單位，見 plan-debris-fragment §四）
        float        BaseRateMax   = 80.f;
        bool         bFracture     = true;   // false＝不分塊（挖掘）
    };

    struct SKILLCREATORCORE_API FFormRegistry
    {
        static const FFormDef* Find(FName Id);
        static const TArray<FFormDef>& All();
        // 常用 Id
        static FName Explosion();   // 爆炸
        static FName Slash();       // 斬擊
        static FName Crush();       // 碾壓
        static FName Impact();      // 衝擊（重攻擊、蓄力攻擊、投射物命中）
        static FName Mining();      // 挖掘（Explicit）
    };

    // 地形衝擊事件（plan §3.1／§8）
    struct FImpact
    {
        FIntVector Center    = FIntVector::ZeroValue;
        FVector    Direction = FVector::ZeroVector;   // tile 座標的力方向；零向量＝向外
        float      Force     = 0.f;                   // 力道（無單位；用擊退力 P 換算）
        FName      FormId;
        bool       bDestroyTerrain = true;
        uint32     Seed      = 0;                     // 同事件同結果（可重現）
        int32      Generation = 0;                    // 連鎖世代（碎塊砸地再生的碎塊 +1；docs/plan-地形受擊與形式.md §3-3）
    };

    struct FTileRef
    {
        FIntVector   Pos;
        EMaterialType Mat = EMaterialType::Air;
    };

    // 一塊碎塊
    struct FFragment
    {
        EMaterialType     Mat = EMaterialType::Air;
        TArray<FIntVector> Tiles;
        TArray<uint8>      NewFaceMasks;   // 與 Tiles 平行；位元 0..5＝+X,-X,+Y,-Y,+Z,-Z；1＝新裂面（破裂前被遮住、現在露出，plan §九）
        int32              NewFaceCount = 0;
        FVector            Centroid = FVector::ZeroVector;   // tile 座標
        FVector            Velocity = FVector::ZeroVector;   // 格/秒，tile 座標軸（Y 向下）
        float              Mass     = 0.f;                   // 密度（水＝1）× 體積（格³）
    };

    struct FSolveParams
    {
        TFunction<float(EMaterialType)>  DensityOf;        // 沒給＝1
        TFunction<float(EMaterialType)>  BrittlenessOf;    // 沒給＝1
        TFunction<bool(FIntVector)>      CoveredBefore;    // 破裂前這格是不是實心（會遮住鄰面）；沒給＝一律視為實心
        int32 MaxPieces        = 12;      // 單次事件最多幾塊（我補的，待確認）
        float PiecesPerForce   = 0.25f;   // 塊數＝1＋Floor(PiecesPerForce×力道×脆性)（我補的）
        float SpeedPerForce    = 1.0f;    // 格/秒 per 力道（我補的）
        float MassRef          = 1.0f;    // 質量衰減參考（我補的）
        float FalloffRefUnits  = 3.f;     // 距離衰減參考（格）
        float UpwardBias       = 0.35f;   // 飛行方向向上的偏置（我補的）
        float MinSpeed         = 2.f;     // 格/秒
        float MaxSpeed         = 30.f;    // 格/秒
    };

    // 把一批被破壞的 tile 依材質分組、再各自分成多塊，並算出每塊的新裂面與飛行速度。
    // 同輸入（含 Seed）同輸出。Explicit 模式或 bFracture=false 的形式：每種材質只出一塊（不分割）。
    SKILLCREATORCORE_API void Solve(const FImpact& Impact, const FFormDef& Form, const TArray<FTileRef>& Destroyed,
                                    const FSolveParams& Params, TArray<FFragment>& Out);

    // ── 新裂面外觀：燒紅的鐵 → 焦黑冒煙（plan §九；過渡手段，全材質共用，之後可整個換掉）──
    struct FHeatStyle
    {
        float HotEnd   = 3.f;    // 熾熱結束（秒）
        float CoolEnd  = 8.f;    // 冷卻結束、轉焦黑（秒）
        float SmokeEnd = 12.f;   // 煙停（秒）
        float HotIntensity  = 8.f;   // 剛噴發時自發光強度
        float WarmIntensity = 3.f;   // 熾熱結束時
        float CoolIntensity = 0.3f;  // 冷卻結束前最後的強度
        FLinearColor HotColor  = FLinearColor(1.0f, 0.62f, 0.2f);    // 亮橙白→橘紅
        FLinearColor WarmColor = FLinearColor(1.0f, 0.22f, 0.04f);
        FLinearColor DarkRed   = FLinearColor(0.35f, 0.03f, 0.0f);
        FLinearColor CharColor = FLinearColor(0.035f, 0.033f, 0.03f);  // 焦黑
        float SmokeDense = 1.f;  // 熾熱期煙量（0～1）
    };
    struct FHeatSample { FLinearColor Color; float Intensity = 0.f; float Smoke = 0.f; bool bFinal = false; };
    SKILLCREATORCORE_API FHeatSample SampleHeat(const FHeatStyle& Style, float AgeSeconds);
}
