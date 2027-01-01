#pragma once
// 程式化 UI 補間（docs/plan-hud-ui-layout.md U1）：不依賴 UMG 動畫資產，由 HUD 每幀 Tick。
// 滑入滑出（RenderTranslation）、縮放彈出（RenderScale＋透明度）、淡入淡出（透明度）。
#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class UWidget;

enum class EUiAnimKind : uint8
{
    Slide,   // 從 SlideOffset（相對最終位置）滑入／滑回；時長 0.25 秒
    Pop,     // 中心縮放 0.8↔1 ＋ 透明度；時長 0.18 秒
    Fade,    // 只淡入淡出；時長 0.12 秒
};

class SKILLCREATORRUNTIME_API FUiAnimator
{
public:
    // 播放顯示／收起。顯示：先設為可見再補間；收起：補間結束後設為 Collapsed。
    // 從目前的渲染狀態出發，所以中途反向不會跳動。
    // Target＝被補間的面板本體（縮放以它自己的中心為準）；Owner＝負責可見度的最外層 widget（可與 Target 相同）。
    void Play(UWidget* Target, UWidget* Owner, bool bShow, EUiAnimKind Kind, FVector2D SlideOffset = FVector2D::ZeroVector);
    void Tick(float DeltaTime);
    // 立刻收起、不播動畫（死亡等遊戲暫停時動畫不會跑）：取消該面板的補間、還原渲染狀態、設為 Collapsed
    void SnapClose(UWidget* Target, UWidget* Owner);

    // 正在收起（動畫還沒跑完）：這時 Visibility 仍是 Visible，呼叫端不能把它當成「開著」
    bool IsClosing(const UWidget* W) const;
    // 開著且沒有在收起
    bool IsOpen(const UWidget* W) const;

    static float Duration(EUiAnimKind Kind);
    static float EaseOut(float T) { const float U = 1.f - FMath::Clamp(T, 0.f, 1.f); return 1.f - U * U * U; }   // 先快後慢

private:
    struct FItem
    {
        TWeakObjectPtr<UWidget> W;       // 被補間的 Target
        TWeakObjectPtr<UWidget> Owner;   // 管可見度
        EUiAnimKind Kind = EUiAnimKind::Slide;
        bool  bShow = true;
        float T = 0.f, Dur = 0.25f;
        FVector2D FromTrans = FVector2D::ZeroVector, ToTrans = FVector2D::ZeroVector;
        float FromScale = 1.f, ToScale = 1.f, FromOpacity = 1.f, ToOpacity = 1.f;
    };
    TArray<FItem> Items;
};

class UUserWidget;

// 獨立彈出視窗（NPC 選項、對話、交易、詠唱框）的中心縮放彈出／縮回（0.18 秒，0.8↔1 加淡入淡出）。
// 不需要 HUD：用核心 Ticker 補間，結束後才真的 RemoveFromParent。
namespace UiPop
{
    SKILLCREATORRUNTIME_API void Open(UUserWidget* W);    // AddToViewport 之後呼叫
    SKILLCREATORRUNTIME_API void Close(UUserWidget* W);   // 取代 RemoveFromParent；重複呼叫無妨
}
