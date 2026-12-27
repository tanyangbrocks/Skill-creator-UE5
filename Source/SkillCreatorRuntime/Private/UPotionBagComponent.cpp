#include "UPotionBagComponent.h"

void UPotionBagComponent::UseAllBags()
{
    UE_LOG(LogTemp, Log, TEXT("[S-6] UPotionBagComponent::UseAllBags — stub, pending S-6"));
}

void UPotionBagComponent::TogglePanel()
{
    // ⚠ 實作真正的面板時（2026-12-27 N 鍵／Shift 的教訓）：
    //   ①開面板要切成「只給介面」輸入模式並顯示游標，關閉時還原——呼叫 ASkillCreatorHUD::ApplyModalInputMode()；
    //   ②面板要算進 ASkillCreatorHUD::IsAnyModalPanelOpen()；
    //   ③面板開著時按鍵到不了玩家控制器，要在 ASkillCreatorHUD.cpp 的 FPanelKeyForwarder::HandleKeyDownEvent 加上 Y 鍵，
    //     否則再按一次關不掉。
    UE_LOG(LogTemp, Log, TEXT("[S-6] UPotionBagComponent::TogglePanel — stub, pending S-6"));
}
