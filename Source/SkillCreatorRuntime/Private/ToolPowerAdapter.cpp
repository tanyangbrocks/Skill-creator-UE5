#include "ToolPowerAdapter.h"
#include "DiagLog.h"
#include "ToolPower.h"
#include "UWeatherSubsystem.h"
#include "UGameClockSubsystem.h"
#include "USpecialStatusComponent.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "GameFramework/Actor.h"

namespace
{
    // 同一幀、同一個人只組一次情境（鎬力、斧力、鑽力、捕捉力每幀會被問很多次）
    ToolPower::FContext BuildContext(const AActor* Who)
    {
        static TWeakObjectPtr<const AActor> CachedWho;
        static uint64 CachedFrame = 0;
        static ToolPower::FContext Cached;
        if (CachedWho.Get() == Who && CachedFrame == GFrameCounter) { SC_EXIT(RuntimeExit, "檔案", "CachedWho_Get_Who_CachedFrame_GFrameCounter"); return Cached; }
        ToolPower::FContext C;
        if (const UWorld* W = Who->GetWorld())
        {
            if (const UWeatherSubsystem* WS = W->GetSubsystem<UWeatherSubsystem>())
            {
                const Weather::FSample& S = WS->GetCurrent();
                const int32 Idx = S.DominantIdx;   // 顯示用主要天氣（事件強度夠就是事件，否則底色）
                if (Idx >= 0 && static_cast<size_t>(Idx) < WS->GetTable().Defs.size()) C.Weather = WS->GetTable().Defs[static_cast<size_t>(Idx)].Id;
            }
            if (const UGameInstance* GI = W->GetGameInstance())
                if (const UGameClockSubsystem* Clk = GI->GetSubsystem<UGameClockSubsystem>()) C.bNight = !Clk->IsDay();
        }
        if (const USpecialStatusComponent* SS = Who->FindComponentByClass<USpecialStatusComponent>())
        {
            TArray<FStatusDisplaySnapshot> Snap;
            SS->GetStatusSnapshots(Snap);
            for (const FStatusDisplaySnapshot& X : Snap) C.Statuses.push_back(std::string(TCHAR_TO_UTF8(*X.StatusId.ToString())));
        }
        // 裝備標籤：之後由裝備資料提供（例如 hunter_gloves）；目前沒有任何裝備帶標籤
        CachedWho = Who; CachedFrame = GFrameCounter; Cached = C;
        return C;
    }
}

float ToolPowerAdapter::Get(const AActor* Who, FName PowerId, float Base)
{
    if (!Who || Base <= 0.f) { SC_EXIT(RuntimeExit, "ToolPowerAdapter::Get", "Who_Base_0_f"); return Base; }
    return ToolPower::Apply(std::string(TCHAR_TO_UTF8(*PowerId.ToString())), Base, BuildContext(Who));
}
