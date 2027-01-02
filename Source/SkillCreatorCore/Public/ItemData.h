#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ItemId.h"
#include "EquipmentSlot.h"
#include "MaterialType.h"
#include "ElementType.h"
#include "ItemData.generated.h"

// 工具類別（對應 docs/plan-item-crafting-system.md §四：木鏟/木斧/木鎬只對對應材質類別加速）
UENUM(BlueprintType)
enum class EToolCategory : uint8
{
    None,
    Shovel,
    Axe,
    Pickaxe,
    // 2026-12-25 追加（尾端）：整套工具＝鎬、斧、鏟、鋤、鑽、鋸，加上「錘」（工具的錘 ≠ 武器類別的鎚）
    Hoe,
    Drill,
    Saw,
    Hammer,
    // 2027-01-02 追加（尾端）：剪刀（剪樹葉、蛛網；docs/plan-採掘系統.md §3-5）
    Shears,
};

// 武器類別（docs/設定-武器類別.md，2026-12-23；共 22 類）。
// 一件物品可以同時屬於多個類別（例如戟兼具長槍與刀），所以 FItemData 存成陣列。
// 工具類也能當武器：同一個斧頭可以同時有 ToolCategory::Axe（採掘）與 WeaponCategory::Axe（戰技）。
// ⚠ 列舉值一旦寫進存檔就不可更名或重排；新增請加在最後面。
UENUM(BlueprintType)
enum class EWeaponCategory : uint8
{
    None,
    // 兵器類
    Sword,     // 劍
    Dagger,    // 匕
    Blade,     // 刀
    Halberd,   // 戟
    Spear,     // 槍（長槍）
    Staff,     // 棍
    Shield,    // 盾
    Dart,      // 鏢（暗器）
    Bow,       // 弓（弓箭）
    Hammer,    // 鎚
    Whip,      // 鞭
    Throw,     // 投（投擲）
    Fan,       // 扇
    // 工具類（也能當武器）
    Axe,       // 斧
    Hoe,       // 鋤
    Shovel,    // 鏟
    Pickaxe,   // 鎬
    Drill,     // 鑽
    Shears,    // 剪
    Saw,       // 鋸
    Brush,     // 刷
    // 器械類
    Gun,       // 槍（槍械）；與兵器類的 Spear（長槍）不同
};

// 武器類別的顯示名稱（提示玩家「你身上沒有XX」時用）
SKILLCREATORCORE_API FText WeaponCategoryDisplayName(EWeaponCategory Category);

// 物品定義（對應 Godot ItemData.cs record）
// IsPlaceable=true 時 PlaceAs 指定放置材質（None = 不可放置）
USTRUCT(BlueprintType)
struct SKILLCREATORCORE_API FItemData
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere) EItemId           Id             = EItemId::None;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FText             DisplayName;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool              bIsPlaceable   = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) EMaterialType     PlaceAs        = EMaterialType::Air;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool              bIsTool        = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32             ToolTier       = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float             MiningSpeedMult = 1.f;   // 舊欄位（過渡：MiningEfficiency 沒填時用它 ÷ 2.5）
    // 挖掘效率 E（2027-01-02；docs/plan-採掘系統.md §3-2）：採掘時間 ＝ 基準時間 × 硬度 ÷ (效率 × 匹配係數)；0＝沒填（徒手 1.0）
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float             MiningEfficiency = 0.f;
    // 捕捉道具（2027-01-02）：指向捕捉道具表（CaptureModel.h 的 Capture::Devices）的 Id；空＝不是捕捉道具。使用＝沿準心丟出
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName             CaptureDeviceId;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32             MaxStack       = 99999;

    // ── 裝備屬性（非裝備物品保持預設值）───────────────────────────
    // EquipSlot 改用 FName 對應 FEquipmentSlotRegistry 的 Id（NAME_None = 不可裝備），
    // 不再是固定 UENUM——武器不佔裝備欄，攻擊力走 bIsWeapon+AtkMult 即時計算（見下）
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName              EquipSlot = NAME_None;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float              AtkMult   = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float              DefFlat   = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float              MpBonus   = 0.f;

    // ── 分類旗標（2026-06-23 物品系統擴充，docs/plan-item-crafting-system.md §四）──
    // 物品可同時具備多個分類，沿用既有 bool flag 風格而非互斥 enum
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bIsWeapon     = false;  // ★武器：攻擊力 = Strength * AtkMult
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bIsMaterial   = false;  // ★材質：地圖採掘掉落物標籤
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bIsComponent  = false;  // ★素材：可用於加工標籤
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bIsConsumable = false;  // ★道具：左鍵使用（覆寫長按/短按分派）
    // 2026-12-25 追加：藥水類、食物類。兩者是 bIsConsumable 的子分類（要同時設 bIsConsumable＝true 才會走左鍵使用）；
    // 效果數值尚未設計，目前只是分類標籤（背包分頁／配方篩選用）。
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bIsPotion     = false;  // ★藥水類
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bIsFood       = false;  // ★食物類
    // 食物效果（bIsFood＝true 時使用；docs/設定-食物與藥水.md §三；數值是我補的，待確認）
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float FoodSatiety  = 0.f;    // 恢復飽足（0～100；飽足滿了不能吃）
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float FoodThirst   = 0.f;    // 順便恢復口渴
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float FoodHeal     = 0.f;    // 吃下後回血（飢餓解除後才結算）
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float FoodMp       = 0.f;    // 吃下後回 MP

    // 武器類別（可多個；空陣列＝不是任何類別的武器）。戰技發動等動作用它判斷玩家有沒有對應武器。
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<EWeaponCategory> WeaponCategories;
    bool HasWeaponCategory(EWeaponCategory C) const { return WeaponCategories.Contains(C); }

    // 工具類別化：只有類別匹配時 MiningSpeedMult 才加成，類別不匹配仍可挖但無加速
    UPROPERTY(EditAnywhere, BlueprintReadWrite) EToolCategory ToolCategory = EToolCategory::None;

    // 採集力（0～1；設定：docs/設定-地形材質與物品.md §三、§九）。手持的力 < 材質所需的力就不能採。
    // 2026-12-25 只加欄位與資料；挖掘判定（>1% 不能挖就整次取消、紅色高亮）還沒接，目前挖掘仍看 ToolTier。
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float PickPower  = 0.f;   // 鎬力
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float AxePower   = 0.f;   // 斧力
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float DrillPower = 0.f;   // 鑽力

    // 物品固有元素：使用/投擲→施加到目標；裝備武器→每次攻擊命中施加到對象；
    // 裝備防具/飾品→每次受擊時施加到攻擊者（接觸反應）
    UPROPERTY(EditAnywhere, BlueprintReadWrite) ESkillElementType Element = ESkillElementType::None;

    // 物品質量（kg 等比單位）：投擲衝擊力 / 浮沉 / 爆炸飛散（plan-gravity-system.md §二）
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Mass = 0.1f;

    // 可放置物的「放成 Actor」分支（寶箱/工作臺等不可塑形可放置物用，跟 PlaceAs(tile) 二選一）。
    // 用泛型 AActor 而不是 APlacedFixtureActor，避免 SkillCreatorCore（低層模組）反過來依賴
    // SkillCreatorRuntime（APlacedFixtureActor 所在模組）；OnPlace() 在 Runtime 端再做實際 Cast。
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TSubclassOf<AActor> PlaceAsActor = nullptr;

    // 可放置物再細分：可塑形（吃形狀選單）／不可塑形（固定單一 Actor），兩者天然互斥，
    // 不額外存資料，直接由 PlaceAs/PlaceAsActor 兩個既有欄位推導
    bool IsMoldablePlaceable()    const { return bIsPlaceable && PlaceAs != EMaterialType::Air; }
    bool IsNonMoldablePlaceable() const { return bIsPlaceable && PlaceAsActor != nullptr; }

    // 3D 展示用網格（APhysicalItemActor 顯示用）
    // 設定後優先於慣例路徑；空值 → 自動查 /Game/Items/SM_{EnumName}（placeholders）→ Engine BasicShape
    // 替換：匯入真實 FBX 到同路徑加 replace_existing=True，C++ 一行不用改
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FSoftObjectPath MeshPath;

    FItemData() = default;
};
