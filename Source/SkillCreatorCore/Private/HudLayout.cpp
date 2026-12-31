#include "HudLayout.h"

namespace HudLayout
{
    FResult Compute(float W, float H, const FParams& P)
    {
        FResult R;
        R.Ring = { P.M, P.M, P.S, P.S };
        R.Map  = { W - P.M - P.S, P.M, P.S, P.S };

        // 側邊面板：上緣＝環下緣＋G；下緣＝生存條頂端－G；左右同高
        const float Yp = P.M + P.S + P.G;
        const float Yb = FMath::Max(Yp + 1.f, H - P.SurvivalTopFromBottom - P.G);
        const float Hp = Yb - Yp;
        R.Quest = { P.M,           Yp, P.S, Hp };
        R.Equip = { W - P.M - P.S, Yp, P.S, Hp };

        // 中央欄：左右面板各往中間量出 G 之後剩下的長度
        const float Cx = R.Quest.Right() + P.G;
        const float Wc = FMath::Max(P.MinCell, R.Equip.X - P.G - Cx);

        // 上下：物品欄（上）＋小間距 g＋加工面板（下）＝面板高度；兩者高度相同（扣掉 g 後各半）
        const float Hi = (Hp - P.g) * 0.5f;
        const float Hc = Hp - P.g - Hi;
        R.Inventory = { Cx, Yp,            Wc, Hi };
        R.Crafting  = { Cx, Yp + Hi + P.g, Wc, Hc };

        // 格子：列數 r 取讓格子最大的值（格子正方形、格子數為整數，容納 TotalSlots 個），標題列在格子區上方
        const float GridH = FMath::Max(P.MinCell, Hi - P.HeaderH);
        int32 BestR = 1; float BestCell = 0.f;
        for (int32 r = 1; r <= P.TotalSlots; ++r)
        {
            const int32 cols = (P.TotalSlots + r - 1) / r;
            const float cell = FMath::Min(Wc / float(cols), GridH / float(r));
            if (cell > BestCell + 0.001f) { BestCell = cell; BestR = r; }
        }
        R.InvRows = BestR;
        R.InvCols = (P.TotalSlots + BestR - 1) / BestR;
        R.InvCell = BestCell;

        // 收起位置：側邊面板往外滑出螢幕、物品欄往上、加工面板往下
        R.QuestHidden     = R.Quest;     R.QuestHidden.X     = -(R.Quest.W + P.M);
        R.EquipHidden     = R.Equip;     R.EquipHidden.X     = W + P.M;
        R.InventoryHidden = R.Inventory; R.InventoryHidden.Y = -(R.Inventory.H + P.M);
        R.CraftingHidden  = R.Crafting;  R.CraftingHidden.Y  = H + P.M;
        return R;
    }
}
