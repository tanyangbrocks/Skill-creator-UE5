#include "DropTable.h"
#include "DiagLog.h"

static TArray<FDropTableDef> BuildDropTables()
{
    TArray<FDropTableDef> Out;
    auto Add = [&Out](const TCHAR* Id) -> FDropTableDef& { FDropTableDef& D = Out.AddDefaulted_GetRef(); D.Id = FName(Id); return D; };
    auto E = [](EItemId Item, int32 Min, int32 Max, float Chance) { FDropEntry X; X.Item = Item; X.MinCount = Min; X.MaxCount = Max; X.Chance = Chance; return X; };

    // ── 敵人（戰鬥型態）：現在只有「腳下碎片」相容行為＋重裝的魔晶；獸皮（G2）、銅錢（貨幣）有了物品 Id 再追加 ──
    // 獸皮機率與數量（G2，【我補的】）：近戰 60%×1、遠程 40%×1、巡邏 50%×1、重裝 100%×2～3
    // 銅錢（小）數量見 docs/設定-貨幣與交易.md §七：近戰 1～4、遠程 2～6、巡邏 2～5、重裝 8～20（【我補的】）；重裝另有 5% 魔晶白
    { FDropTableDef& D = Add(TEXT("enemy_melee"));  D.bDropFootFragment = true; D.Entries.Add(E(EItemId::MaterialHide, 1, 1, 0.6f)); D.Entries.Add(E(EItemId::CoinCopper1, 1, 4, 1.f)); }
    { FDropTableDef& D = Add(TEXT("enemy_ranged")); D.bDropFootFragment = true; D.Entries.Add(E(EItemId::MaterialHide, 1, 1, 0.4f)); D.Entries.Add(E(EItemId::CoinCopper1, 2, 6, 1.f)); }
    { FDropTableDef& D = Add(TEXT("enemy_patrol")); D.bDropFootFragment = true; D.Entries.Add(E(EItemId::MaterialHide, 1, 1, 0.5f)); D.Entries.Add(E(EItemId::CoinCopper1, 2, 5, 1.f)); }
    { FDropTableDef& D = Add(TEXT("enemy_heavy"));  D.bDropFootFragment = true; D.Entries.Add(E(EItemId::MaterialHide, 2, 3, 1.f)); D.Entries.Add(E(EItemId::CoinCopper1, 8, 20, 1.f)); D.Entries.Add(E(EItemId::CoinMana1, 1, 1, 0.05f)); }

    // ── 牛、馬（你定：直接掉皮革；數值取自 docs/設定-白獸.md 的野牛、野馬）。生物還沒有實體，表先備好；Id 之後隨生物資料指定 ──
    { FDropTableDef& D = Add(TEXT("beast_wild_ox"));    D.Entries.Add(E(EItemId::MaterialLeather, 3, 3, 0.8f)); }
    { FDropTableDef& D = Add(TEXT("beast_wild_horse")); D.Entries.Add(E(EItemId::MaterialLeather, 2, 2, 0.6f)); }

    // ── 新角色出生贈送（G3，你定：基本劍出生贈送、不可合成）：機率 1 的條目就是必給 ──
    { FDropTableDef& D = Add(TEXT("start_new_character")); D.Entries.Add(E(EItemId::EquipBasicSword, 1, 1, 1.f)); }

    // ── 寶箱（三級；還沒有任何程式生成箱子，表先備好；護符 25% 等待 G3；銅錢等貨幣待加）──
    { FDropTableDef& D = Add(TEXT("chest_village"));
      D.Entries.Add(E(EItemId::MaterialStick, 1, 3, 1.f));
      D.Entries.Add(E(EItemId::ConsumableBerry, 2, 5, 1.f));
      D.Entries.Add(E(EItemId::CoinCopper1, 5, 30, 1.f));
      D.Entries.Add(E(EItemId::ToolBasicPick, 1, 1, 0.10f)); }                 // 【我補的】10% 工具
    { FDropTableDef& D = Add(TEXT("chest_citystate"));
      D.Entries.Add(E(EItemId::IngotIron, 1, 4, 1.f));
      D.Entries.Add(E(EItemId::CoinCopper1, 50, 200, 1.f));
      D.Entries.Add(E(EItemId::MaterialLeather, 1, 3, 0.6f));                  // 【我補的】
      D.Entries.Add(E(EItemId::EquipAmulet, 1, 1, 0.05f)); }                   // 【我補的】5% 護符
    { FDropTableDef& D = Add(TEXT("chest_liberation"));
      D.Entries.Add(E(EItemId::CoinMana1, 1, 3, 1.f));
      D.Entries.Add(E(EItemId::IngotIron, 2, 6, 1.f));
      D.Entries.Add(E(EItemId::EquipAmulet, 1, 1, 0.25f)); }                   // 【我補的】護符 25%
    return Out;
}

const TArray<FDropTableDef>& FDropTableRegistry::All()
{
    static const TArray<FDropTableDef> Tables = BuildDropTables();
    return Tables;
}

const FDropTableDef* FDropTableRegistry::Find(FName Id)
{
    for (const FDropTableDef& D : All()) if (D.Id == Id) return &D;
    return nullptr;
}

TArray<FRolledDrop> FDropTableRegistry::Roll(FName TableId, FRandomStream& Rng, float CommonMul, float RareMul, float RareThreshold)
{
    TArray<FRolledDrop> Out;
    const FDropTableDef* T = Find(TableId);
    if (!T) { SC_EXIT(CoreExit, "FDropTableRegistry::Roll", "T"); return Out; }
    for (const FDropEntry& E : T->Entries)
    {
        if (E.Item == EItemId::None || E.MaxCount <= 0) { SC_EXIT(CoreExit, "FDropTableRegistry::Roll", "E_Item_EItemId_None_E_MaxCount_0"); continue; }
        const float Eff = FMath::Clamp(E.Chance * FMath::Max(0.f, E.Chance <= RareThreshold ? RareMul : CommonMul), 0.f, 1.f);
        if (Eff < 1.f && Rng.FRand() >= Eff) { SC_EXIT(CoreExit, "FDropTableRegistry::Roll", "Eff_1_f_Rng_FRand_Eff"); continue; }
        const int32 Lo = FMath::Max(1, E.MinCount), Hi = FMath::Max(Lo, E.MaxCount);
        FRolledDrop R; R.Item = E.Item; R.Count = Rng.RandRange(Lo, Hi);
        Out.Add(R);
    }
    return Out;
}

FName FDropTableRegistry::EnemyTableId(int32 EnemyTypeIndex)
{
    switch (EnemyTypeIndex)
    {
    case 0: return TEXT("enemy_melee");
    case 1: return TEXT("enemy_ranged");
    case 2: return TEXT("enemy_patrol");
    case 3: return TEXT("enemy_heavy");
    default: return NAME_None;
    }
}
