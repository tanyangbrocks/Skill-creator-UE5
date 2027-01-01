#pragma once
#include "CoreMinimal.h"
#include "ItemId.h"

// 掉落表（2026-12-27；docs/審查-合成與來源缺口.md G8）
// 資料表以 FName Id 為 key；敵人類型、寶箱各自指向一張表，演算法不認得具體名稱（哪種敵人掉什麼是資料）。
// ⚠ 數值皆【我補的，待確認】；敵人、寶箱的對應與名稱屬世界觀相關、之後會調整，全部放資料，不寫死在邏輯裡。
// 貨幣（銅錢等）還沒有物品 Id（docs/設定-貨幣與交易.md 只是草案）；貨幣物品加入 EItemId 後在表裡追加條目即可。

struct FDropEntry
{
    EItemId Item   = EItemId::None;
    int32   MinCount = 1;
    int32   MaxCount = 1;
    float   Chance   = 1.f;    // 0～1，每個條目獨立判定
};

struct FDropTableDef
{
    FName Id;
    TArray<FDropEntry> Entries;
    // 暫行做法的相容開關：掉「腳下方塊的碎片」×1（原 AEnemyManager 的行為）。獸皮、貨幣等有了來源後各表可關掉。
    bool bDropFootFragment = false;
};

struct FRolledDrop
{
    EItemId Item  = EItemId::None;
    int32   Count = 0;
};

struct SKILLCREATORCORE_API FDropTableRegistry
{
    // 查不到回 nullptr
    static const FDropTableDef* Find(FName Id);
    static const TArray<FDropTableDef>& All();

    // 依條目機率擲一次；Rng 由呼叫端提供（測試可固定種子）。查不到表回空陣列。
    // 機率倍率（星恩、魔神夜；2027-01-01）：Chance ≤ RareThreshold 的條目視為「稀有」乘 RareMul，其餘乘 CommonMul；結果夾在 0～1（機率 1 的保底條目 CommonMul ≥ 1 時不變）
    static TArray<FRolledDrop> Roll(FName TableId, FRandomStream& Rng, float CommonMul = 1.f, float RareMul = 1.f, float RareThreshold = 0.2f);

    // 資料表 Id 的慣例名稱（敵人戰鬥型態、寶箱等級）；Id 放資料、不用列舉。
    static FName EnemyTableId(int32 EnemyTypeIndex);   // 0 近戰、1 遠程、2 巡邏、3 重裝（對應 EEnemyType 的順序）
};
