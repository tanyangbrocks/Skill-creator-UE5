#include "GripData.h"
#include "DiagLog.h"

namespace Grip
{
    namespace
    {
        FGripDef G(const TCHAR* Id, FVector Grip, FRotator Rot, const TCHAR* Hold, const TCHAR* Finger)
        {
            FGripDef D; D.Id = FName(Id); D.GripPoint = Grip; D.Rot = Rot; D.HoldPose = FName(Hold); D.FingerPose = FName(Finger); return D;
        }
        FGripDef TwoHand(FGripDef D, FVector Second) { D.bTwoHanded = true; D.SecondGripPoint = Second; return D; }
        FGripDef Left(FGripDef D) { D.bLeftHand = true; return D; }

        const TArray<FGripDef>& Table()
        {
            static TArray<FGripDef> V;
            if (V.Num() == 0)
            {
                // 2027-01-03 量測修正：generate_models.py 產生的物品匯入 UE 後，長軸是物品本地 Y（劍尖朝 −Y、握把端在 +Y；用 scripts/probe_item_axes.py 量 SM_EquipBasicSword 得到），不是 Z。
                // 所以 GripPoint 的 Y 是「握把中心在 +Y 方向離物品原點多遠」。單手劍類（sword／dagger／blade）的 Rot 與 GripPoint 的 X、Z 由 Mixamo 右手骨頭軸向＋手指骨位置算出
                // （Rot＝劍尖朝拇指側、刃朝手指延伸方向、厚度沿手掌法線；握把中心落在手掌中心往掌心 2 公分）。其餘類別還是舊的 Z 軸假設，尚未換算（我補的，待實測）
                V.Add(G(TEXT("none"),     FVector(0, 0, 0),    FRotator(0, 0, 0), TEXT("none"), TEXT("")));
                V.Add(G(TEXT("sword"),    FVector(-2.0, 27.5, -7.0),  FRotator(12.0, 64.8, -2.6), TEXT("hold_1h_blade"), TEXT("grip_handle")));
                V.Add(G(TEXT("dagger"),   FVector(-2.0, 7.0, -7.0),   FRotator(12.0, 64.8, -2.6), TEXT("hold_1h_blade"), TEXT("grip_handle")));
                V.Add(G(TEXT("blade"),    FVector(-2.0, 25.0, -7.0),  FRotator(12.0, 64.8, -2.6), TEXT("hold_1h_blade"), TEXT("grip_handle")));
                V.Add(TwoHand(G(TEXT("halberd"), FVector(0, 0, -55), FRotator(0, 0, 0), TEXT("hold_2h_pole"), TEXT("grip_pole")), FVector(0, 0, -15)));
                V.Add(TwoHand(G(TEXT("spear"),   FVector(0, 0, -55), FRotator(0, 0, 0), TEXT("hold_2h_pole"), TEXT("grip_pole")), FVector(0, 0, -15)));
                V.Add(TwoHand(G(TEXT("staff"),   FVector(0, 0, -30), FRotator(0, 0, 0), TEXT("hold_2h_pole"), TEXT("grip_pole")), FVector(0, 0, 20)));
                V.Add(Left(G(TEXT("shield"), FVector(0, 0, 0), FRotator(0, 90, 0), TEXT("hold_shield"), TEXT("grip_strap"))));
                V.Add(G(TEXT("dart"),     FVector(0, 0, -3),   FRotator(0, 0, 0), TEXT("hold_light"), TEXT("pinch")));
                V.Add(Left(G(TEXT("bow"), FVector(0, 0, 0),    FRotator(0, 0, 0), TEXT("hold_bow"), TEXT("grip_handle"))));
                V.Add(G(TEXT("hammer"),   FVector(0, 0, -30),  FRotator(0, 0, 0), TEXT("hold_tool"), TEXT("grip_handle")));
                V.Add(G(TEXT("whip"),     FVector(0, 0, -10),  FRotator(0, 0, 0), TEXT("hold_light"), TEXT("grip_handle")));
                V.Add(G(TEXT("throw"),    FVector(0, 0, -3),   FRotator(0, 0, 0), TEXT("hold_light"), TEXT("pinch")));
                V.Add(G(TEXT("fan"),      FVector(0, 0, -6),   FRotator(0, 0, 0), TEXT("hold_light"), TEXT("grip_handle")));
                V.Add(G(TEXT("axe"),      FVector(0, 0, -18),  FRotator(0, 0, 0), TEXT("hold_tool"), TEXT("grip_handle")));
                V.Add(G(TEXT("hoe"),      FVector(0, 0, -20),  FRotator(0, 0, 0), TEXT("hold_tool"), TEXT("grip_handle")));
                V.Add(G(TEXT("shovel"),   FVector(0, 0, -25),  FRotator(0, 0, 0), TEXT("hold_tool"), TEXT("grip_handle")));
                V.Add(G(TEXT("pickaxe"),  FVector(0, 0, -20),  FRotator(0, 0, 0), TEXT("hold_tool"), TEXT("grip_handle")));
                V.Add(G(TEXT("drill"),    FVector(0, 0, -10),  FRotator(0, 0, 0), TEXT("hold_tool"), TEXT("grip_handle")));
                V.Add(G(TEXT("shears"),   FVector(0, 0, -6),   FRotator(0, 0, 0), TEXT("hold_light"), TEXT("grip_handle")));
                V.Add(G(TEXT("saw"),      FVector(0, 0, -8),   FRotator(0, 0, 0), TEXT("hold_tool"), TEXT("grip_handle")));
                V.Add(G(TEXT("brush"),    FVector(0, 0, -6),   FRotator(0, 0, 0), TEXT("hold_light"), TEXT("grip_handle")));
                V.Add(G(TEXT("gun"),      FVector(0, 0, -4),   FRotator(0, 0, 0), TEXT("hold_ranged"), TEXT("grip_handle")));
                V.Add(G(TEXT("other"),    FVector(0, 0, -5),   FRotator(0, 0, 0), TEXT("hold_light"), TEXT("grip_handle")));
                V.Add(G(TEXT("tool_hammer"), FVector(0, 0, -20), FRotator(0, 0, 0), TEXT("hold_tool"), TEXT("grip_handle")));   // 工具類的錘（≠武器類的鎚）
                V.Add(G(TEXT("consumable"),  FVector(0, 0, 0),   FRotator(0, 0, 0), TEXT("hold_light"), TEXT("pinch")));           // 食物、藥水、道具
                V.Add(G(TEXT("default"),     FVector(0, 0, -3),  FRotator(0, 0, 0), TEXT("hold_light"), TEXT("grip_handle")));     // 其他任何東西
            }
            return V;
        }
    }

    const TArray<FGripDef>& All() { return Table(); }

    FName ClassIdOf(EWeaponCategory C)
    {
        switch (C)
        {
        case EWeaponCategory::Sword:   return TEXT("sword");
        case EWeaponCategory::Dagger:  return TEXT("dagger");
        case EWeaponCategory::Blade:   return TEXT("blade");
        case EWeaponCategory::Halberd: return TEXT("halberd");
        case EWeaponCategory::Spear:   return TEXT("spear");
        case EWeaponCategory::Staff:   return TEXT("staff");
        case EWeaponCategory::Shield:  return TEXT("shield");
        case EWeaponCategory::Dart:    return TEXT("dart");
        case EWeaponCategory::Bow:     return TEXT("bow");
        case EWeaponCategory::Hammer:  return TEXT("hammer");
        case EWeaponCategory::Whip:    return TEXT("whip");
        case EWeaponCategory::Throw:   return TEXT("throw");
        case EWeaponCategory::Fan:     return TEXT("fan");
        case EWeaponCategory::Axe:     return TEXT("axe");
        case EWeaponCategory::Hoe:     return TEXT("hoe");
        case EWeaponCategory::Shovel:  return TEXT("shovel");
        case EWeaponCategory::Pickaxe: return TEXT("pickaxe");
        case EWeaponCategory::Drill:   return TEXT("drill");
        case EWeaponCategory::Shears:  return TEXT("shears");
        case EWeaponCategory::Saw:     return TEXT("saw");
        case EWeaponCategory::Brush:   return TEXT("brush");
        case EWeaponCategory::Gun:     return TEXT("gun");
        case EWeaponCategory::None:    return TEXT("none");
        default:                       return TEXT("other");
        }
    }

    FName ClassIdOf(EToolCategory C)
    {
        switch (C)
        {
        case EToolCategory::Shovel:  return TEXT("shovel");
        case EToolCategory::Axe:     return TEXT("axe");
        case EToolCategory::Pickaxe: return TEXT("pickaxe");
        case EToolCategory::Hoe:     return TEXT("hoe");
        case EToolCategory::Drill:   return TEXT("drill");
        case EToolCategory::Saw:     return TEXT("saw");
        case EToolCategory::Hammer:  return TEXT("tool_hammer");
        default:                     return NAME_None;
        }
    }

    const FGripDef& ForClass(FName ClassId)
    {
        for (const FGripDef& D : Table()) if (D.Id == ClassId) return D;
        for (const FGripDef& D : Table()) if (D.Id == FName(TEXT("default"))) return D;
        return Table()[0];
    }

    const FGripDef& ForItem(const FItemData& Item)
    {
        for (EWeaponCategory C : Item.WeaponCategories)
            if (C != EWeaponCategory::None) { SC_EXIT(CoreExit, "檔案", "C_EWeaponCategory_None"); return ForClass(ClassIdOf(C)); }
        const FName T = ClassIdOf(Item.ToolCategory);
        if (!T.IsNone()) { SC_EXIT(CoreExit, "檔案", "T_IsNone"); return ForClass(T); }
        if (Item.bIsConsumable || Item.bIsFood || Item.bIsPotion) { SC_EXIT(CoreExit, "檔案", "Item_bIsConsumable_Item_bIsFood_Item_bIsPotion"); return ForClass(TEXT("consumable")); }
        return ForClass(TEXT("default"));
    }
}
