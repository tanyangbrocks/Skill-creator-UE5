#pragma once
#include "CoreMinimal.h"
#include "SpellArray.h"

// 技能因子 + 刻印完整資料庫（對應 Godot UI/TotemLibrary.cs）。
// 積木編輯器 UMG 重做的 Phase 0 前置——Palette 沒有這份資料表就沒有東西可以列。
// 純靜態資料，不依賴任何 UI/UObject，AbilitySystem plugin 內（不是 SkillCreatorUI，
// 因為 FSpellSlotSync 已經需要查這份表，UI plugin 不能反過來被低層 plugin 依賴）。
class ABILITYSYSTEM_API FTotemLibrary
{
public:
    // 29 個技能因子（Godot UI/TotemLibrary.cs:15-65；標頭註解寫「27種」是 Godot 自己的過時註解，
    // 實際數量以 new TotemData 出現次數核實為 29）
    static const TArray<FTotemData>& AllTotems();

    // 117 個刻印（Godot UI/TotemLibrary.cs:71-213；標頭註解寫「90種」同樣是過時註解，
    // 實際數量以 new EngraveData 出現次數核實為 117）
    static const TArray<FEngraveData>& AllEngravings();

    // 哪些 Action 刻印雙擊後要進入容器效果編輯（Godot TotemLibrary.cs:219-229）
    static const TSet<FName>& ContainerActionIds();

    // 技能因子 Id → 預設自動插入的 Action 刻印 Id（Godot TotemLibrary.cs:235-266）
    static const TMap<FName, FName>& DefaultActionEngraveId();

    static const FTotemData*   FindTotem(FName Id);
    static const FEngraveData* FindEngraving(FName Id);

    // ── 遊戲端追加內容 ───────────────────────────────────────────
    // 內建的 29 個圖騰、117 個刻印是技能核心的預設詞彙（對照 Godot）；遊戲端可在模組啟動時追加自己的。
    // Id 為空或已存在 → 略過並回傳 false，不覆蓋內建內容。
    // ⚠️ 只能在啟動階段呼叫：FindTotem / FindEngraving 回傳陣列內的指標，追加可能使既有指標失效。
    // ⚠️ 追加後 AllTotems() / AllEngravings() 的數量會增加；AbilitySystemTests 內的 29／117 筆檢查是針對內建內容。
    static bool RegisterTotem(FTotemData Data);
    static bool RegisterEngraving(FEngraveData Data);
    // 追加「雙擊後進入容器效果編輯」的 Action 刻印 Id
    static bool RegisterContainerActionId(FName ActionEngraveId);
    // 追加「技能因子 Id → 預設自動插入的 Action 刻印 Id」
    static bool RegisterDefaultActionEngraveId(FName TotemId, FName ActionEngraveId);

private:
    static TArray<FTotemData>&   MutableTotems();
    static TArray<FEngraveData>& MutableEngravings();
    static TSet<FName>&          MutableContainerActionIds();
    static TMap<FName, FName>&   MutableDefaultActionEngraveId();
};
