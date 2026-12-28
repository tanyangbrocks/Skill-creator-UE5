#pragma once
#include "CoreMinimal.h"

// NPC／Boss 名字（2026-12-27）：名字用資料池隨機組合，並依身份（子類）選用符合的風格；顯示格式「【身份】名字」。
// 世界觀相關・之後會調整：名字池、風格、各子類用哪種風格全是資料（NPCNaming.cpp），演算法不認得具體名字。
// 以 NPC Id（或 Boss 的實體名）為種子，同一個 NPC 每次出現都是同一個名字（存檔不用另外記）。
// 名字在任何情況下都有：LLM 生成身份失敗、沒有大腦、直接走備援時，一樣會組出名字。

namespace NPCName
{
    // 依子類 Id 與種子組出名字（例如「克勞德」「米拉・韋恩」「疤面卡爾」）。RaceId 預留給種族風格（現在全種族共用 common 池）
    SKILLCREATORCORE_API FString Compose(FName SubtypeId, FName RaceId, uint32 Seed);
    // Boss／命名魔獸的名字（風格 boss：稱號＋名）
    SKILLCREATORCORE_API FString ComposeBoss(uint32 Seed);
    // 身份名稱：子類的顯示名稱（例如「吟遊詩人」「馬車商人」）；查不到回 FallbackRole，再查不到回「旅人」
    SKILLCREATORCORE_API FString RoleTitle(FName SubtypeId, const FString& FallbackRole);
    // 顯示用：【身份】名字
    SKILLCREATORCORE_API FString Label(const FString& Role, const FString& Name);
}
