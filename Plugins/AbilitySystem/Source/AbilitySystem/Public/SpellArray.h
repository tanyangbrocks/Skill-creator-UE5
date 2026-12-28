#pragma once
#include "EngraveParams.h"
#include "CoreMinimal.h"
#include "ManaType.h"
#include "FBlockNode.h"
#include "SkillModify.h"
#include "SpellArray.generated.h"

// 容器施放方式（對應 Godot ContainerType.cs）
// 數值 0-5 對齊 Godot enum 順序（DirectCast/Projectile/Contact/SummonMinion/SummonTurret/SummonGuardian），
// Area 為 UE5 額外擴充值，放在尾端避免與 Godot 既有數值序衝突（2026-06-20 Round3 D-4 修正）。
UENUM(BlueprintType)
enum class EContainerType : uint8
{
    DirectCast      UMETA(DisplayName="直接施放"),
    Projectile      UMETA(DisplayName="投射物"),
    Contact         UMETA(DisplayName="接觸命中"),     // 即時近戰：前方掃描 + 元素 CA
    SummonMinion    UMETA(DisplayName="召喚·精靈"),    // TODO-STUB: 召喚物 AI 未實作
    SummonTurret    UMETA(DisplayName="召喚·砲台"),    // TODO-STUB: 召喚物 AI 未實作
    SummonGuardian  UMETA(DisplayName="召喚·護衛"),    // TODO-STUB: 召喚物 AI 未實作
    Area            UMETA(DisplayName="區域"),         // UE5 擴充值，Godot 無對應
};

// 刻印顏色分類（對應 Godot EngraveColor.cs）
UENUM(BlueprintType)
enum class EEngraveColor : uint8
{
    Action    UMETA(DisplayName="行動（自動插入）"),  // 行動刻印，技能因子基礎效果自動插入
    Black     UMETA(DisplayName="黑（邏輯）"),        // 邏輯積木刻印
    White     UMETA(DisplayName="白（傷害）"),        // 傷害型
    Orange    UMETA(DisplayName="橙（控制）"),        // 控制型（擊退/減速/凍結/牽引）
    Blue      UMETA(DisplayName="藍（改造）"),        // 技能因子改造（多段/被動/不可打斷/軌跡）
    Red       UMETA(DisplayName="紅（侵略）"),        // 侵略效果（暈眩/瞬殺/斷招）
    Green     UMETA(DisplayName="綠（輔助）"),        // 輔助效果（護盾/治療/替代效果）
    Purple    UMETA(DisplayName="紫（額外操作）"),    // 額外操作（選擇型/節奏輸入）
    Yellow    UMETA(DisplayName="黃（能力限制）"),    // 能力限制
    Elemental UMETA(DisplayName="元素"),              // 屬性刻印（11 元素）
    Law       UMETA(DisplayName="法則"),              // 法則刻印（時間/空間/造化等）
    // 2026-12-27 新增（尾端追加）：只對特定動作有效果的修飾刻印類型
    Projectile UMETA(DisplayName="青（投射物修飾）"),  // 穿透、軌跡記錄、軌跡回播；裝在投射物上才有效果，其他也能裝、只是沒效果
    Technique  UMETA(DisplayName="赭（戰技修飾）"),    // 戰技專用的修飾；目前還沒有刻印歸這類
    // 2026-12-28 新增（尾端追加）：特殊修飾的其餘三種
    Zone       UMETA(DisplayName="天藍（領域修飾）"),  // 領域容器的設定（範圍、存續、觸發、持續規則封鎖…）
    Summon     UMETA(DisplayName="草綠（召喚物修飾）"), // 召喚物專用的修飾；目前還沒有刻印歸這類
    Mark       UMETA(DisplayName="粉（標記修飾）"),    // 標記專用的修飾；目前還沒有刻印歸這類
    Form       UMETA(DisplayName="金（型態修飾）"),    // 型態專用的修飾（2026-12-28 新增分頁）；目前還沒有刻印歸這類
};

// 刻印縮放曲線類型（對應 Godot ScalingType.cs）
UENUM(BlueprintType)
enum class EScalingType : uint8
{
    Hyperbolic UMETA(DisplayName="雙曲線（1 - 1/(1+ax)）"),  // 傷害/概率類
    Linear     UMETA(DisplayName="線性（base + x*k）"),      // 輔助類
};

// 技能因子類型（對應 Godot TotemType.cs）
UENUM(BlueprintType)
enum class ETotemType : uint8
{
    Area         UMETA(DisplayName="範圍"),       // 施放形狀（扇形/周身/遠距圓形/射線）
    Technique    UMETA(DisplayName="武技"),       // 近戰招式（劍技/拳擊/盾防）
    Projectile   UMETA(DisplayName="投射物"),     // 發射投射物
    Passive      UMETA(DisplayName="被動"),       // 持續執行
    Morph        UMETA(DisplayName="變幻"),       // 角色狀態改變
    Displacement UMETA(DisplayName="位移"),       // 衝刺/瞬移/閃避
    Summon       UMETA(DisplayName="召喚"),       // 召喚實體
    Domain       UMETA(DisplayName="領域"),       // 改變環境/地形/天候
    Custom       UMETA(DisplayName="自定義"),     // 語意由刻印決定
};

// 刻印分類（對應 Godot EngraveColor.cs:19 — EngraveCategory { Modifier, Action }）
// 數值順序對齊 Godot：Modifier=0, Action=1（2026-06-20 Round3 D-7 修正，原為 Action=0/Modifier=1/多餘Other=2）
UENUM(BlueprintType)
enum class EEngraveCategory : uint8
{
    Modifier  UMETA(DisplayName="修飾"),   // white_/blue_/elem_/orange_/red_/yellow_
    Action    UMETA(DisplayName="行動"),   // act_* 刻印：決定效果類型
    Remodel   UMETA(DisplayName="改造"),   // 改造類刻印（2026-12-28 獨立成一類，和運算刻印同級）：只能放在改造圖騰；blue_multi／blue_chargeable／blue_no_interrupt／blue_quick_cancel／blue_declare_window／blue_toggle。序號只能尾端追加
};

// 刻印觸發時機（對應 Godot EngraveColor.cs:22 — EngraveTrigger { OnCast, OnHit, OnTick, OnExpire }）
// 補回 Godot 的 OnExpire（持續型技能因子結束時的收尾效果），移除無對應語意的 None
// （2026-06-20 Round3 D-7 修正）
UENUM(BlueprintType)
enum class EEngraveTrigger : uint8
{
    OnCast   UMETA(DisplayName="施放時"),
    OnHit    UMETA(DisplayName="命中時"),
    OnTick   UMETA(DisplayName="每幀"),
    OnExpire UMETA(DisplayName="結束時"),
};

// 刻印資料（對應 Godot EngraveData.cs）
// 2026-06-20 Round3 D-8 修正：補回 DisplayName/IsGlobal/BaseCost/RequiredPlayerLevel/Element/
// IsRestriction/TotalAbilityPointCost 七項欄位，CalculateEffect() 改為依 Scaling 分支
// Hyperbolic/Linear 雙公式（原本不分支，寫死單一線性公式）。
USTRUCT(BlueprintType)
struct FEngraveData
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere) FName            EngraveId;
    UPROPERTY(EditAnywhere) FText             DisplayName;
    UPROPERTY(EditAnywhere) int32            Points      = 0;          // PointsInvested
    UPROPERTY(EditAnywhere) EEngraveColor    Color       = EEngraveColor::White;
    UPROPERTY(EditAnywhere) EEngraveCategory Category    = EEngraveCategory::Modifier;
    UPROPERTY(EditAnywhere) EEngraveTrigger  Trigger     = EEngraveTrigger::OnCast;
    UPROPERTY(EditAnywhere) EScalingType     Scaling     = EScalingType::Hyperbolic;
    // Hyperbolic 的 a 值 / Linear 的 k 值（對應 Godot ScalingCoefficient）
    UPROPERTY(EditAnywhere) float            ScalingCoefficient = 1.f;
    // Linear 公式的基礎值（對應 Godot BaseEffect）
    UPROPERTY(EditAnywhere) float            BaseEffect  = 0.f;
    // 局部或全域（對應 Godot IsGlobal）
    UPROPERTY(EditAnywhere) bool             bIsGlobal   = false;
    // 刻印建構基礎成本（對應 Godot BaseCost，預設 1）
    UPROPERTY(EditAnywhere) int32            BaseCost    = 1;
    // 解鎖所需玩家等級（對應 Godot RequiredPlayerLevel）
    UPROPERTY(EditAnywhere) int32            RequiredPlayerLevel = 0;
    // 屬性元素 ID（Elemental 刻印專用；對應 Godot Element）。
    // 技能核心不知道有哪些元素，只傳遞名稱；NAME_None = 無元素。元素清單與反應規則由遊戲端定義。
    // 欄位名維持 Element（存檔 JSON 鍵相容）；名稱與舊列舉項目同名（Fire、Ice…），舊存檔的字串值可直接讀回。
    UPROPERTY(EditAnywhere) FName            Element     = NAME_None;
    // 是否為限制型（黃色）：加入後回收能力點而非消耗（對應 Godot IsRestriction）
    UPROPERTY(EditAnywhere) bool             bIsRestriction = false;
    // 詠唱刻印（yellow_chant_*）的咒語文字；其他刻印是空的（2026-12-27）
    UPROPERTY(EditAnywhere) FString          ChantText;
    // 多參數刻印的參數值（docs/plan-multi-param-engraving.md；參數宣告在 FEngraveParams）；舊式刻印是空的（2026-12-28）
    UPROPERTY(EditAnywhere) TMap<FName, FString> Params;

    // 根據投入點計算效果值：Hyperbolic=1-1/(1+a*x)，Linear=base+x*k（對應 Godot EngraveData.cs:44-49）
    float CalculateEffect() const
    {
        switch (Scaling)
        {
        case EScalingType::Hyperbolic: return 1.f - 1.f / (1.f + ScalingCoefficient * (float)Points);
        case EScalingType::Linear:     return BaseEffect + (float)Points * ScalingCoefficient;
        default:                       return 0.f;
        }
    }

    // 總能力點影響：限制型為負（回收），普通為正（消耗）（對應 Godot EngraveData.cs:39-41）
    int32 TotalAbilityPointCost() const
    {
        const int32 Extra = Params.IsEmpty() ? 0 : FEngraveParams::ExtraCost(EngraveId, Params);   // 多參數刻印：選單選項的額外成本
        const int32 Pts = FEngraveParams::UsesPoints(EngraveId) ? Points : 0;                       // 沒有點數欄的多參數刻印（開關切換）不計點
        return bIsRestriction ? -(BaseCost + Pts + Extra) : (BaseCost + Pts + Extra);
    }
};

// 技能因子資料（對應 Godot TotemData.cs）
USTRUCT(BlueprintType)
struct FTotemData
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere) FName       TotemId;                               // 唯一識別 ID
    UPROPERTY(EditAnywhere) FText       DisplayName;                           // 顯示名稱
    UPROPERTY(EditAnywhere) ETotemType  Type    = ETotemType::Custom;          // 因子類型
    UPROPERTY(EditAnywhere) int32       BaseAbilityPointCost = 10;             // 基礎能力點消耗
    UPROPERTY(EditAnywhere) int32       RequiredPlayerLevel  = 1;              // 解鎖所需玩家等級

    bool IsValid() const { return !TotemId.IsNone(); }
};

// 技能因子插槽（對應 Godot SpellSlot.cs）
USTRUCT(BlueprintType)
struct FSpellSlot
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere) FName          Name;            // 插槽名稱（空 = 自動命名 slot_N）
    UPROPERTY(EditAnywhere) FName          TotemId;         // 技能因子 ID（空 = 插槽為空）
    UPROPERTY(EditAnywhere) ETotemType     TotemType   = ETotemType::Custom; // 因子類型（編輯器填入）
    UPROPERTY(EditAnywhere) FName          ManaTypeKey;     // MP 類型 key（None = 未指定）
    // W-6 AbilityPointCost：放入技能因子時從 FTotemData.BaseAbilityPointCost 複製
    UPROPERTY(EditAnywhere) int32          AbilityPointCost = 0;
    UPROPERTY(EditAnywhere) TArray<FEngraveData> LocalEngravings;

    bool IsEmpty() const { return TotemId.IsNone(); }
};

// 技能整構（對應 Godot SpellArray.cs）
// 玩家設計的完整能力單元：插槽 + 積木 + 全域刻印 + 設定
USTRUCT(BlueprintType)
struct FSpellArray
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere) FString                Name;
    UPROPERTY(EditAnywhere) TArray<FSpellSlot>     Slots;
    UPROPERTY(EditAnywhere) TArray<FEngraveData>   GlobalEngravings;
    UPROPERTY(EditAnywhere) EAbilityActivationType ActivationType = EAbilityActivationType::None;
    UPROPERTY(EditAnywhere) EContainerType         Container      = EContainerType::DirectCast;
    UPROPERTY(EditAnywhere) float                  CastDelay      = 0.3f;
    UPROPERTY(EditAnywhere) float                  BaseMpCost     = 0.f;
    UPROPERTY(EditAnywhere) FString                NextInCombo;   // 空字串 = 連段終止
    UPROPERTY(EditAnywhere) int32                  SceneUseLimit  = 0; // 0 = 無限制

    // 容器效果（最深 SafetyGuard::MaxContainerDepth 層）
    // TUniquePtr 不能加 UPROPERTY → 用 TSharedPtr 讓 BP/序列化可見
    TSharedPtr<FSpellArray> ContainerEffect;

    // W-6B：每個技能整構最多可使用的 MP 種類上限
    static constexpr int32 MaxManaTypes = 3;

    bool IsValid() const { return !Name.IsEmpty() && Slots.ContainsByPredicate([](const FSpellSlot& S){ return !S.IsEmpty(); }); }

    // 是否為被動技能：任一插槽的 TotemType == Passive
    bool IsPassive() const
    {
        return Slots.ContainsByPredicate([](const FSpellSlot& S){
            return !S.IsEmpty() && S.TotemType == ETotemType::Passive;
        });
    }

    // 收集此技能整構（含容器效果）已指定的 ManaTypeKey 集合（去重）
    TSet<FName> GetUsedManaTypes(bool bRecursive = true) const
    {
        TSet<FName> Result;
        for (const FSpellSlot& S : Slots)
            if (!S.ManaTypeKey.IsNone()) Result.Add(S.ManaTypeKey);
        if (bRecursive && ContainerEffect.IsValid())
        {
            TSet<FName> Inner = ContainerEffect->GetUsedManaTypes(true);
            Result.Append(Inner);
        }
        return Result;
    }

    // MP 種類數是否在上限內（預設 MaxManaTypes = 3）
    bool IsValidManaTypeCount(int32 Limit = MaxManaTypes) const
    {
        return (int32)GetUsedManaTypes().Num() <= Limit;
    }

    // 是否有任何非空非被動插槽尚未綁定 MP 類型（對應 Godot SpellArray.HasUnboundMpBlocks）
    bool HasUnboundMpBlocks() const
    {
        for (const FSpellSlot& S : Slots)
        {
            if (S.IsEmpty()) continue;
            if (S.TotemType == ETotemType::Passive) continue;
            if (S.ManaTypeKey.IsNone()) return true;
        }
        return false;
    }

    // 主要元素：掃 GlobalEngravings 再掃各槽 LocalEngravings，取第一個 Element != None
    // 對應 Godot SpellArray.cs:76-87 PrimaryElement 計算屬性；不再用獨立欄位
    FName PrimaryElement() const
    {
        for (const FEngraveData& E : GlobalEngravings)
            if (!E.Element.IsNone()) return E.Element;
        for (const FSpellSlot& Slot : Slots)
            for (const FEngraveData& E : Slot.LocalEngravings)
                if (!E.Element.IsNone()) return E.Element;
        return NAME_None;
    }

    // 新模型（節點圖＋刻印內容）的 JSON 字串，內容是 FSpellGraphDocSaveData
    // （FSpellSaveSystem::SaveGraphDocToString／LoadGraphDocFromString 轉換）。
    // 空字串＝這個技能還是舊模型（插槽＋積木），行為與以前完全相同；舊存檔沒有這個欄位，讀入就是空字串。
    // ⚠ 目前只是存放處：編譯與施放還沒有讀它（接線排在新編輯器之後），所以填了也不會影響技能行為。
    UPROPERTY() FString GraphDocJson;
    // 「改造」圖騰的結果（多段、可儲存次數、不可打斷、快速取消）；沒有改造圖騰時是預設值。存圖時由 FNodeContentLowering::ReadModifyConfig 填
    UPROPERTY() FSkillModifyConfig ModifyConfig;
    // 新面板（SkillEditorUI）的版面側檔（節點座標等，JSON 文字）；空字串＝沒有，面板自動排版。2026-12-26 追加。
    UPROPERTY() FString GraphLayoutJson;
    bool HasGraphDoc() const { return !GraphDocJson.IsEmpty(); }

    // 積木樹的 JSON 持久化字串（FSpellSaveSystem 在存讀檔時於 Blocks ↔ BlocksJson 互轉）
    UPROPERTY() FString BlocksJson;

    // 積木 AST 根節點。TUniquePtr 不可 UPROPERTY，用 TSharedPtr 包裝使 FSpellArray 保持可複製
    // （複製時共享相同的積木樹；由積木編輯器儲存後呼叫 SetBlocks() 寫入）
    TSharedPtr<TArray<TUniquePtr<FBlockNode>>> Blocks;

    void SetBlocks(TArray<TUniquePtr<FBlockNode>> InBlocks)
    {
        Blocks = MakeShared<TArray<TUniquePtr<FBlockNode>>>(MoveTemp(InBlocks));
    }
};
