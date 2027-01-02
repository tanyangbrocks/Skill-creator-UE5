#include "UPotionBagComponent.h"
#include "DiagLog.h"

void UPotionBagComponent::UseAllBags()
{
    SC_DIAG(PotionBagComponent, Info, TEXT("[S-6] UPotionBagComponent::UseAllBags — stub, pending S-6"));
}

void UPotionBagComponent::TogglePanel()
{
    // ⚠ 實作真正的面板時（2026-12-28 使用者決定的輸入規則）：Y 藥水袋是「非全螢幕」面板——
    //   ①面板要加進 ASkillCreatorHUD::ApplyModalInputMode() 裡的 bCursorPanel 清單；開關時呼叫 ApplyModalInputMode()，
    //     效果是游標出現、能點面板、鍵盤照常能操作（再按 Y 可關）、滑鼠不轉鏡頭；
    //   ②不要算進 IsAnyModalPanelOpen()（那只給 T 玩家面板與 M 地圖，才會擋鍵盤）；
    //   ③不需要在 FPanelKeyForwarder 加按鍵（鍵盤沒被擋）。
    SC_DIAG(PotionBagComponent, Info, TEXT("[S-6] UPotionBagComponent::TogglePanel — stub, pending S-6"));
}
