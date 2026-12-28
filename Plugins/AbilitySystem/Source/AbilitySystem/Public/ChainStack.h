#pragma once
#include "CoreMinimal.h"

// ══════════════════════════════════════════════════════════════════
//  連鎖堆疊（docs/plan-ability-system.md §11.1、§11.2；2026-12-28 開始實作）
//
//  宣告型技能施放後進入「宣告窗口」：窗口內任何人（雙方）都可以再宣告宣告型技能，加一層到堆疊頂端，窗口重新計時；
//  窗口到期（或深度已滿）就關閉堆疊，從頂端往底部依序結算（後發動先結算，LIFO）。
//   - MP 在宣告時支付（由呼叫端 TryCast 負責），被無效化也不退。
//   - 被無效化的層還留在堆疊裡，結算時跳過，不影響深度，也不能被「無效的無效」復活。
//   - 優先級（§11.1）：結算時，若別人的某一層優先級比這一層高，這一層被壓制（不結算）。
//   - 結算中不可再宣告；深度上限是系統機制。
//  純邏輯，沒有 UObject、沒有遊戲依賴；施放效果、通知都由呼叫端用 TFunction 注入。
// ══════════════════════════════════════════════════════════════════

struct FChainLayer
{
    int32   Id = 0;                 // 由堆疊配發
    uint64  OwnerKey = 0;           // 誰宣告的（遊戲端給，例如 Actor 的唯一編號）
    FString Label;                  // 技能的唯一標籤（SkillKeyOf；不可打斷判斷用）
    FString DisplayName;            // 給玩家看的技能名稱（連鎖 UI）
    FString OwnerName;              // 宣告者的名字（連鎖 UI）
    bool    bOwnerIsPlayer = false; // 宣告者是不是玩家（連鎖 UI 分「你」與「對方」）
    int32   Priority = 0;           // 優先級（見 FChainPriority）
    float   WindowSec = 0.5f;       // 這一層加入後雙方可以再連鎖的時間
    bool    bNegated = false;       // 被無效化：結算時跳過
    bool    bSuppressed = false;    // 被更高優先級的別人壓制：結算時跳過
    bool    bResolved = false;
    // 結算：回傳後這一層算結算完。參數是堆疊與這一層在堆疊裡的位置（無效化刻印用它往下找目標）
    TFunction<void(class FChainStack&, int32 LayerIndex)> Resolve;
    // 被無效化或壓制時通知（只通知一次）
    TFunction<void(bool bSuppressed)> OnCancelled;
};

// 一層的最後結果（連鎖 UI 顯示用）
enum class EChainOutcome : uint8 { Resolved, Negated, Suppressed };

class ABILITYSYSTEM_API FChainStack
{
public:
    // 每一層有了最後結果（結算、被無效／打斷、被壓制）時呼叫；連鎖 UI 用它記錄「剛剛發生了什麼」
    TFunction<void(const FChainLayer&, EChainOutcome)> OnLayerFinished;
    // 目前這一輪窗口的總長（最後宣告那一層的 WindowSec）；UI 的時間條用 WindowRemaining()／WindowTotal()
    float WindowTotal() const { return CurrentWindow; }
    // 深度上限：純系統機制，玩家的技能改不了（設計稿「數值待調整」；我補的初值）
    static constexpr int32 MaxDepth = 8;

    // 目前有沒有開著的堆疊（還在宣告窗口內）；結算中不算「開著」（不可再連鎖）
    bool IsOpen() const { return Layers.Num() > 0 && !bResolving; }
    bool IsResolving() const { return bResolving; }
    int32 Depth() const { return Layers.Num(); }
    const TArray<FChainLayer>& GetLayers() const { return Layers; }

    // 能不能再宣告一層：沒開著＝可以（會開一個新的）；開著就看有沒有滿；結算中不行
    bool CanDeclare() const { return !bResolving && Layers.Num() < MaxDepth; }

    // 宣告一層（呼叫端已經付過 MP）。回傳這一層的編號；不能宣告回傳 INDEX_NONE。窗口重新計時為這一層的 WindowSec
    int32 Declare(FChainLayer Layer);

    // 每幀推進窗口計時；到期就結算。DeltaTime 用遊戲時間（暫停時為 0 就會停）
    void Tick(float DeltaTime);

    // 立刻結算（窗口提前關閉；例如雙方都選擇不連鎖）
    void CloseAndResolve();

    // ── 無效化 ──
    enum class ENegateScope : uint8 { None, Top, AllOpponent };
    // 從 AboveIndex 往下（不含它自己；AboveIndex＝Depth() 表示整個堆疊）無效化「別人」的層：
    //  Top＝只看緊鄰的上一層（AboveIndex−1）：是別人的、還沒結算也沒被無效，才無效；是自己的或已經無效就沒有作用（2026-12-28 你定案：緊鄰的一層）；
    //  AllOpponent＝所有別人的層（不含自己的）。已結算與已被無效的不算。回傳無效了幾層
    int32 NegateBelow(int32 AboveIndex, uint64 CasterKey, ENegateScope Scope);
    // 指定擁有者的所有還沒結算的層被取消（被打斷）；回傳取消了幾層
    int32 CancelOwner(uint64 OwnerKey);
    // 這個擁有者有沒有還在等結算的層
    bool HasPendingFor(uint64 OwnerKey) const;
    // 這個擁有者有沒有「這個標籤（技能）」還在等結算的層（不可打斷判斷用）
    bool HasPendingLabel(uint64 OwnerKey, const FString& Label) const;
    // 現在剩多少窗口時間
    float WindowRemaining() const { return Timer; }

private:
    void Resolve();
    void CancelLayer(FChainLayer& L, bool bSuppressed);

    TArray<FChainLayer> Layers;
    float Timer = 0.f;
    float CurrentWindow = 0.f;
    int32 NextId = 1;
    bool bResolving = false;
};

// 優先級（§11.1）：法則等級 > 屬性複合 > 單一屬性 > 純物理／無刻印。
// 能量符文（MP）類型的加成設計稿寫「依世界觀設定，待角色設計時定義」，還沒有資料，所以這裡不算。
namespace ChainPriority
{
    // 法則 Id（小寫，例如 time、create）→ 等級：根源 8、極限 7、天道 6、基軸 5；不是法則回傳 0
    ABILITYSYSTEM_API int32 LawTier(FName LawId);
    // 一組刻印編號（law_*、elem_*）算出優先級：有法則取最高的法則等級；沒有法則：兩種以上屬性＝2、一種＝1、沒有＝0
    ABILITYSYSTEM_API int32 FromEngraveIds(const TArray<FName>& EngraveIds);

    // ── 合併優先級（2026-12-28 你定案）：法則比所有能量層次都大；同階法則或都沒法則才看能量（MP）層次；最後才看屬性（複合＞單一＞無） ──
    // 連鎖壓制、持續封鎖、領域優先級都用這個合併後的數字（領域的「優先級加成」點數也加在這裡，只在前面都平手時有用）。
    ABILITYSYSTEM_API int32 LawTierOf(const TArray<FName>& EngraveIds);       // 最高法則等級，沒有法則 0
    ABILITYSYSTEM_API int32 ElementTierOf(const TArray<FName>& EngraveIds);   // 有元素 1、沒有 0（兩種以上不大於一種；不管有沒有法則）
    ABILITYSYSTEM_API int32 Compose(int32 LawTier, int32 ManaLayer, int32 ElementTier);   // 法則×10000＋MP 層次×100＋屬性
}
